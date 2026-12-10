// Copyright(c) 2015-present, Gabi Melman & spdlog contributors.
// Distributed under the MIT License (http://opensource.org/licenses/MIT)

#pragma once

#include <spdlog/common.h>
#include <spdlog/details/file_helper.h>
#include <spdlog/details/null_mutex.h>
#include <spdlog/details/os.h>
#include <spdlog/details/synchronous_factory.h>
#include <spdlog/fmt/chrono.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/sinks/base_sink.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

SPDLOG_NAMESPACE_BEGIN
namespace sinks {

/*
 * Generator of daily log file names in format basename_YYYY-MM-DD.ext
 */
struct daily_filename_calculator {
    // Create filename of the form basename_YYYY-MM-DD.ext
    static filename_t calc_filename(const filename_t &filename, const tm &now_tm) {
        filename_t basename, ext;
        std::tie(basename, ext) = details::file_helper::split_by_extension(filename);
        return fmt_lib::format(SPDLOG_FMT_STRING(SPDLOG_FILENAME_T("{}_{:04d}-{:02d}-{:02d}{}")),
                               basename, now_tm.tm_year + 1900, now_tm.tm_mon + 1, now_tm.tm_mday,
                               ext);
    }

    // Check whether filename (a file name without its directory) was generated
    // for base_filename.
    static bool matches_filename(const filename_t &base_filename, const filename_t &filename) {
        using value_type = filename_t::value_type;
        filename_t basename, ext;
        std::tie(basename, ext) = details::file_helper::split_by_extension(base_filename);

        const size_t date_pos = basename.size() + 1;
        if (filename.size() != date_pos + 10 + ext.size()) {
            return false;
        }
        if (filename.compare(0, basename.size(), basename) != 0 ||
            filename[basename.size()] != static_cast<value_type>('_')) {
            return false;
        }
        if (filename[date_pos + 4] != static_cast<value_type>('-') ||
            filename[date_pos + 7] != static_cast<value_type>('-')) {
            return false;
        }
        const auto is_digit = [](value_type ch) {
            return ch >= static_cast<value_type>('0') && ch <= static_cast<value_type>('9');
        };
        for (size_t i = 0; i < 10; ++i) {
            if (i != 4 && i != 7 && !is_digit(filename[date_pos + i])) {
                return false;
            }
        }
        const int month = (filename[date_pos + 5] - static_cast<value_type>('0')) * 10 +
                          (filename[date_pos + 6] - static_cast<value_type>('0'));
        const int day = (filename[date_pos + 8] - static_cast<value_type>('0')) * 10 +
                        (filename[date_pos + 9] - static_cast<value_type>('0'));
        if (month < 1 || month > 12 || day < 1 || day > 31) {
            return false;
        }
        return filename.compare(date_pos + 10, ext.size(), ext) == 0;
    }
};

/*
 * Generator of daily log file names with strftime format.
 * Usages:
 *    auto sink =
 * std::make_shared<spdlog::sinks::daily_file_format_sink_mt>("myapp-%Y-%m-%d:%H:%M:%S.log", hour,
 * minute);" auto logger = spdlog::daily_logger_format_mt("loggername, "myapp-%Y-%m-%d:%X.log",
 * hour,  minute)"
 *
 */
struct daily_filename_format_calculator {
    static filename_t calc_filename(const filename_t &file_path, const tm &now_tm) {
#if defined(_WIN32) && defined(SPDLOG_WCHAR_FILENAMES)
        std::wstringstream stream;
#else
        std::stringstream stream;
#endif
        stream << std::put_time(&now_tm, file_path.c_str());
        return stream.str();
    }

    // Check whether filename was generated from the strftime pattern file_path
    // by parsing it back and comparing the round-trip result.
    static bool matches_filename(const filename_t &file_path, const filename_t &filename) {
        tm parsed_tm{};
        std::basic_istringstream<filename_t::value_type> stream(filename);
        stream >> std::get_time(&parsed_tm, file_path.c_str());
        if (stream.fail() || stream.peek() != std::char_traits<filename_t::value_type>::eof()) {
            return false;
        }
        return calc_filename(file_path, parsed_tm) == filename;
    }
};

namespace detail {
template <typename Calculator, typename = void>
struct has_matches_filename : std::false_type {};

template <typename Calculator>
struct has_matches_filename<Calculator,
                            decltype(void(Calculator::matches_filename(
                                std::declval<const filename_t &>(),
                                std::declval<const filename_t &>())))> : std::true_type {};
}  // namespace detail

/*
 * Rotating file sink based on date.
 * If truncate != false , the created file will be truncated.
 * If max_files > 0, retain only the last max_files matching files and delete
 * the older ones on rotation. Sinks whose calculator provides matches_filename()
 * scan the directory; custom calculators without it only delete the files this
 * sink generated itself, so unrelated files are never touched.
 */
template <typename Mutex, typename FileNameCalc = daily_filename_calculator>
class daily_file_sink final : public base_sink<Mutex> {
public:
    // create daily file sink which rotates on given time
    daily_file_sink(filename_t base_filename,
                    int rotation_hour,
                    int rotation_minute,
                    bool truncate = false,
                    uint16_t max_files = 0,
                    const file_event_handlers &event_handlers = {},
                    size_t buffer_size = 0)
        : base_filename_(std::move(base_filename)),
          rotation_h_(rotation_hour),
          rotation_m_(rotation_minute),
          file_helper_{event_handlers},
          truncate_(truncate),
          max_files_(max_files) {
        if (rotation_hour < 0 || rotation_hour > 23 || rotation_minute < 0 ||
            rotation_minute > 59) {
            throw_spdlog_ex("daily_file_sink: Invalid rotation time in ctor");
        }

        file_helper_.set_buffer_size(buffer_size);
        auto now = log_clock::now();
        const auto new_filename = FileNameCalc::calc_filename(base_filename_, now_tm(now));
        file_helper_.open(new_filename, truncate_);
        rotation_tp_ = next_rotation_tp_();

        if (max_files_ > 0 && !has_exact_match_()) {
            init_own_files_(now);
        }
    }

    filename_t filename() {
        std::lock_guard<Mutex> lock(base_sink<Mutex>::mutex_);
        return file_helper_.filename();
    }

    void set_buffer_size(size_t buffer_size) {
        std::lock_guard<Mutex> lock(base_sink<Mutex>::mutex_);
        file_helper_.set_buffer_size(buffer_size);
    }

    size_t buffer_size() {
        std::lock_guard<Mutex> lock(base_sink<Mutex>::mutex_);
        return file_helper_.buffer_size();
    }

protected:
    void sink_it_(const details::log_msg &msg) override {
        auto time = msg.time;
        bool should_rotate = time >= rotation_tp_;
        if (should_rotate) {
            const auto new_filename = FileNameCalc::calc_filename(base_filename_, now_tm(time));
            file_helper_.open(new_filename, truncate_);
            rotation_tp_ = next_rotation_tp_();
            if (max_files_ > 0 && !has_exact_match_()) {
                own_files_.push_back(new_filename);
            }
        }
        memory_buf_t formatted;
        base_sink<Mutex>::formatter_->format(msg, formatted);
        file_helper_.write(formatted);

        // Do the cleaning only at the end because it might throw on failure.
        if (should_rotate && max_files_ > 0) {
            delete_old_();
        }
    }

    void flush_() override { file_helper_.flush(); }

private:
    tm now_tm(log_clock::time_point tp) {
        time_t tnow = log_clock::to_time_t(tp);
        return details::os::localtime(tnow);
    }

    log_clock::time_point next_rotation_tp_() {
        auto now = log_clock::now();
        tm date = now_tm(now);
        date.tm_hour = rotation_h_;
        date.tm_min = rotation_m_;
        date.tm_sec = 0;
        auto rotation_time = log_clock::from_time_t(std::mktime(&date));
        if (rotation_time > now) {
            return rotation_time;
        }
        return {rotation_time + std::chrono::hours(24)};
    }

    static bool matches_filename_(const filename_t &base_name, const filename_t &filename) {
        return matches_filename_impl_(base_name, filename,
                                      detail::has_matches_filename<FileNameCalc>{});
    }

    static bool matches_filename_impl_(const filename_t &base_name,
                                       const filename_t &filename,
                                       std::true_type) {
        return FileNameCalc::matches_filename(base_name, filename);
    }

    // Custom calculators that do not provide matches_filename() cannot identify
    // their own files unambiguously, so nothing is ever considered a match.
    static bool matches_filename_impl_(const filename_t &, const filename_t &, std::false_type) {
        return false;
    }

    static bool has_exact_match_() { return detail::has_matches_filename<FileNameCalc>::value; }

    // For custom calculators without matches_filename(), remember the files this
    // sink generated (oldest first), including existing ones from the same run.
    void init_own_files_(log_clock::time_point time) {
        while (own_files_.size() < static_cast<size_t>(max_files_)) {
            auto filename = FileNameCalc::calc_filename(base_filename_, now_tm(time));
            if (!details::os::path_exists(filename)) {
                break;
            }
            own_files_.push_back(std::move(filename));
            time -= std::chrono::hours(24);
        }
        std::reverse(own_files_.begin(), own_files_.end());
    }

    std::vector<filename_t> scan_matching_files_() {
        const auto sep_pos = base_filename_.find_last_of(details::os::folder_seps_filename);
        filename_t dir;
        filename_t base_name;
        if (sep_pos == filename_t::npos) {
            base_name = base_filename_;
        } else {
            // Keep the trailing separator so "/daily.txt" stays rooted at "/"
            // instead of degrading to the current directory.
            dir = base_filename_.substr(0, sep_pos + 1);
            base_name = base_filename_.substr(sep_pos + 1);
        }

        std::vector<std::pair<std::time_t, filename_t>> candidates;
        for (auto &name : details::os::list_directory(dir)) {
            if (!matches_filename_(base_name, name)) {
                continue;
            }
            filename_t path = dir;
            path += name;
            candidates.emplace_back(details::os::file_mtime(path), std::move(path));
        }

        std::sort(candidates.begin(), candidates.end(),
                  [](const std::pair<std::time_t, filename_t> &lhs,
                     const std::pair<std::time_t, filename_t> &rhs) {
                      if (lhs.first != rhs.first) {
                          return lhs.first < rhs.first;
                      }
                      return lhs.second < rhs.second;
                  });

        std::vector<filename_t> files;
        files.reserve(candidates.size());
        for (auto &candidate : candidates) {
            files.push_back(std::move(candidate.second));
        }
        return files;
    }

    // Keep only the newest max_files_ matching files. Older files (including
    // ones left over from previous runs) are deleted on rotation.
    // Throw spdlog_ex on failure to delete an old file.
    void delete_old_() {
        using details::os::filename_to_str;
        using details::os::remove_if_exists;

        if (!has_exact_match_()) {
            while (own_files_.size() > static_cast<size_t>(max_files_)) {
                auto old_filename = std::move(own_files_.front());
                own_files_.erase(own_files_.begin());
                if (remove_if_exists(old_filename) != 0) {
                    throw_spdlog_ex("Failed removing daily file " + filename_to_str(old_filename),
                                    errno);
                }
            }
            return;
        }

        auto files = scan_matching_files_();
        if (files.size() <= static_cast<size_t>(max_files_)) {
            return;
        }
        const size_t to_remove = files.size() - static_cast<size_t>(max_files_);
        for (size_t i = 0; i < to_remove; ++i) {
            if (remove_if_exists(files[i]) != 0) {
                throw_spdlog_ex("Failed removing daily file " + filename_to_str(files[i]), errno);
            }
        }
    }

    filename_t base_filename_;
    int rotation_h_;
    int rotation_m_;
    log_clock::time_point rotation_tp_;
    details::file_helper file_helper_;
    bool truncate_;
    uint16_t max_files_;
    // Files generated by this sink, used when the calculator has no exact matcher.
    std::vector<filename_t> own_files_;
};

using daily_file_sink_mt = daily_file_sink<std::mutex>;
using daily_file_sink_st = daily_file_sink<details::null_mutex>;
using daily_file_format_sink_mt = daily_file_sink<std::mutex, daily_filename_format_calculator>;
using daily_file_format_sink_st =
    daily_file_sink<details::null_mutex, daily_filename_format_calculator>;

}  // namespace sinks

//
// factory functions
//
template <typename Factory = synchronous_factory>
inline std::shared_ptr<logger> daily_logger_mt(const std::string &logger_name,
                                               const filename_t &filename,
                                               int hour = 0,
                                               int minute = 0,
                                               bool truncate = false,
                                               uint16_t max_files = 0,
                                               const file_event_handlers &event_handlers = {},
                                               size_t buffer_size = 0) {
    return Factory::template create<sinks::daily_file_sink_mt>(
        logger_name, filename, hour, minute, truncate, max_files, event_handlers, buffer_size);
}

template <typename Factory = synchronous_factory>
inline std::shared_ptr<logger> daily_logger_format_mt(
    const std::string &logger_name,
    const filename_t &filename,
    int hour = 0,
    int minute = 0,
    bool truncate = false,
    uint16_t max_files = 0,
    const file_event_handlers &event_handlers = {},
    size_t buffer_size = 0) {
    return Factory::template create<sinks::daily_file_format_sink_mt>(
        logger_name, filename, hour, minute, truncate, max_files, event_handlers, buffer_size);
}

template <typename Factory = synchronous_factory>
inline std::shared_ptr<logger> daily_logger_st(const std::string &logger_name,
                                               const filename_t &filename,
                                               int hour = 0,
                                               int minute = 0,
                                               bool truncate = false,
                                               uint16_t max_files = 0,
                                               const file_event_handlers &event_handlers = {},
                                               size_t buffer_size = 0) {
    return Factory::template create<sinks::daily_file_sink_st>(
        logger_name, filename, hour, minute, truncate, max_files, event_handlers, buffer_size);
}

template <typename Factory = synchronous_factory>
inline std::shared_ptr<logger> daily_logger_format_st(
    const std::string &logger_name,
    const filename_t &filename,
    int hour = 0,
    int minute = 0,
    bool truncate = false,
    uint16_t max_files = 0,
    const file_event_handlers &event_handlers = {},
    size_t buffer_size = 0) {
    return Factory::template create<sinks::daily_file_format_sink_st>(
        logger_name, filename, hour, minute, truncate, max_files, event_handlers, buffer_size);
}
SPDLOG_NAMESPACE_END
