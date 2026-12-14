/*
 * This content is released under the MIT License as specified in
 * https://raw.githubusercontent.com/gabime/spdlog/master/LICENSE
 */
#include "includes.h"
#include "spdlog/sinks/hourly_file_sink.h"

#ifdef SPDLOG_USE_STD_FORMAT
using filename_memory_buf_t = std::basic_string<spdlog::filename_t::value_type>;
#else
using filename_memory_buf_t = fmt::basic_memory_buffer<spdlog::filename_t::value_type, 250>;
#endif

#ifdef SPDLOG_WCHAR_FILENAMES
std::string filename_buf_to_utf8string(const filename_memory_buf_t &w) {
    spdlog::memory_buf_t buf;
    spdlog::details::os::wstr_to_utf8buf(spdlog::wstring_view_t(w.data(), w.size()), buf);
    return SPDLOG_BUF_TO_STRING(buf);
}
#else
std::string filename_buf_to_utf8string(const filename_memory_buf_t &w) {
    return SPDLOG_BUF_TO_STRING(w);
}
#endif

TEST_CASE("daily_logger with dateonly calculator", "[daily_logger]") {
    using sink_type =
        spdlog::sinks::daily_file_sink<std::mutex, spdlog::sinks::daily_filename_calculator>;

    prepare_logdir();

    // calculate filename (time based)
    spdlog::filename_t basename = SPDLOG_FILENAME_T("test_logs/daily_dateonly");
    std::tm tm = spdlog::details::os::localtime();
    filename_memory_buf_t w;
    spdlog::fmt_lib::format_to(std::back_inserter(w), SPDLOG_FILENAME_T("{}_{:04d}-{:02d}-{:02d}"),
                               basename, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);

    auto logger = spdlog::create<sink_type>("logger", basename, 0, 0);
    for (int i = 0; i < 10; ++i) {
        logger->info("Test message {}", i);
    }
    logger->flush();

    require_message_count(filename_buf_to_utf8string(w), 10);
}

struct custom_daily_file_name_calculator {
    static spdlog::filename_t calc_filename(const spdlog::filename_t &basename, const tm &now_tm) {
        return spdlog::fmt_lib::format(SPDLOG_FILENAME_T("{}{:04d}{:02d}{:02d}"), basename,
                                       now_tm.tm_year + 1900, now_tm.tm_mon + 1, now_tm.tm_mday);
    }
};

TEST_CASE("daily_logger with custom calculator", "[daily_logger]") {
    using sink_type = spdlog::sinks::daily_file_sink<std::mutex, custom_daily_file_name_calculator>;

    prepare_logdir();

    // calculate filename (time based)
    spdlog::filename_t basename = SPDLOG_FILENAME_T("test_logs/daily_dateonly");
    std::tm tm = spdlog::details::os::localtime();
    filename_memory_buf_t w;
    spdlog::fmt_lib::format_to(std::back_inserter(w), SPDLOG_FILENAME_T("{}{:04d}{:02d}{:02d}"),
                               basename, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);

    auto logger = spdlog::create<sink_type>("logger", basename, 0, 0);
    for (int i = 0; i < 10; ++i) {
        logger->info("Test message {}", i);
    }

    logger->flush();

    require_message_count(filename_buf_to_utf8string(w), 10);
}

/*
 * File name calculations
 */

TEST_CASE("rotating_file_sink::calc_filename1", "[rotating_file_sink]") {
    auto filename =
        spdlog::sinks::rotating_file_sink_st::calc_filename(SPDLOG_FILENAME_T("rotated.txt"), 3);
    REQUIRE(filename == SPDLOG_FILENAME_T("rotated.3.txt"));
}

TEST_CASE("rotating_file_sink::calc_filename2", "[rotating_file_sink]") {
    auto filename =
        spdlog::sinks::rotating_file_sink_st::calc_filename(SPDLOG_FILENAME_T("rotated"), 3);
    REQUIRE(filename == SPDLOG_FILENAME_T("rotated.3"));
}

TEST_CASE("rotating_file_sink::calc_filename3", "[rotating_file_sink]") {
    auto filename =
        spdlog::sinks::rotating_file_sink_st::calc_filename(SPDLOG_FILENAME_T("rotated.txt"), 0);
    REQUIRE(filename == SPDLOG_FILENAME_T("rotated.txt"));
}

// regex supported only from gcc 4.9 and above
#if defined(_MSC_VER) || !(__GNUC__ <= 4 && __GNUC_MINOR__ < 9)

#include <regex>

TEST_CASE("daily_file_sink::daily_filename_calculator", "[daily_file_sink]") {
    // daily_YYYY-MM-DD_hh-mm.txt
    auto filename = spdlog::sinks::daily_filename_calculator::calc_filename(
        SPDLOG_FILENAME_T("daily.txt"), spdlog::details::os::localtime());
    // date regex based on https://www.regular-expressions.info/dates.html
    std::basic_regex<spdlog::filename_t::value_type> re(
        SPDLOG_FILENAME_T(R"(^daily_(19|20)\d\d-(0[1-9]|1[012])-(0[1-9]|[12][0-9]|3[01])\.txt$)"));
    std::match_results<spdlog::filename_t::const_iterator> match;
    REQUIRE(std::regex_match(filename, match, re));
}
#endif

TEST_CASE("daily_file_sink::daily_filename_format_calculator", "[daily_file_sink]") {
    std::tm tm = spdlog::details::os::localtime();
    // example-YYYY-MM-DD.log
    auto filename = spdlog::sinks::daily_filename_format_calculator::calc_filename(
        SPDLOG_FILENAME_T("example-%Y-%m-%d.log"), tm);

    REQUIRE(filename ==
            spdlog::fmt_lib::format(SPDLOG_FILENAME_T("example-{:04d}-{:02d}-{:02d}.log"),
                                    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday));
}

/* Test removal of old files */
static spdlog::details::log_msg create_msg(std::chrono::seconds offset) {
    using spdlog::log_clock;
    spdlog::details::log_msg msg{"test", spdlog::level::info, "Hello Message"};
    msg.time = log_clock::now() + offset;
    return msg;
}

static void test_rotate(int days_to_run, uint16_t max_days, uint16_t expected_n_files) {
    using spdlog::log_clock;
    using spdlog::details::log_msg;
    using spdlog::sinks::daily_file_sink_st;

    prepare_logdir();

    spdlog::filename_t basename = SPDLOG_FILENAME_T("test_logs/daily_rotate.txt");
    daily_file_sink_st sink{basename, 2, 30, true, max_days};

    // simulate messages with 24 intervals

    for (int i = 0; i < days_to_run; i++) {
        auto offset = std::chrono::seconds{24 * 3600 * i};
        sink.log(create_msg(offset));
    }

    REQUIRE(count_files("test_logs") == static_cast<size_t>(expected_n_files));
}

TEST_CASE("daily_logger rotate", "[daily_file_sink]") {
    int days_to_run = 1;
    test_rotate(days_to_run, 0, 1);
    test_rotate(days_to_run, 1, 1);
    test_rotate(days_to_run, 3, 1);
    test_rotate(days_to_run, 10, 1);

    days_to_run = 10;
    test_rotate(days_to_run, 0, 10);
    test_rotate(days_to_run, 1, 1);
    test_rotate(days_to_run, 3, 3);
    test_rotate(days_to_run, 9, 9);
    test_rotate(days_to_run, 10, 10);
    test_rotate(days_to_run, 11, 10);
    test_rotate(days_to_run, 20, 10);
}

TEST_CASE("hourly rotation follows message timestamps", "[hourly_file_sink]") {
    prepare_logdir();

    bool truncate = false;
    uint16_t max_files = 0;
    SECTION("append") {}
    SECTION("truncate") { truncate = true; }
    SECTION("retain only the current file") { max_files = 1; }

    size_t opens = 0;
    spdlog::file_event_handlers handlers;
    handlers.after_open = [&](const spdlog::filename_t &, std::FILE *) { ++opens; };
    spdlog::sinks::hourly_file_sink_st sink{
        SPDLOG_FILENAME_T("test_logs/hourly.txt"), truncate, max_files, handlers};
    sink.log(create_msg(std::chrono::seconds(0)));

    // Use a future local noon so the messages stay in the same hour, without sleeping.
    auto future = spdlog::log_clock::now() + std::chrono::hours(48);
    auto date = spdlog::details::os::localtime(spdlog::log_clock::to_time_t(future));
    date.tm_hour = 12;
    date.tm_min = 0;
    date.tm_sec = 0;
    date.tm_isdst = -1;
    spdlog::details::log_msg msg{"test", spdlog::level::info, "Hello Message"};
    msg.time = spdlog::log_clock::from_time_t(std::mktime(&date));
    sink.log(msg);
    auto first_filename = sink.filename();
    msg.time += std::chrono::seconds(1);
    sink.log(msg);
    sink.flush();

    REQUIRE(spdlog::details::os::path_exists(first_filename));
    require_message_count(spdlog::details::os::filename_to_str(first_filename), 2);
    REQUIRE(opens == 2);

    // The next hour must still rotate, and retention must remove only the old file.
    msg.time += std::chrono::hours(1);
    sink.log(msg);
    sink.flush();
    REQUIRE(sink.filename() != first_filename);
    require_message_count(spdlog::details::os::filename_to_str(sink.filename()), 1);
    REQUIRE(opens == 3);
    REQUIRE(spdlog::details::os::path_exists(first_filename) == (max_files == 0));
}

static spdlog::filename_t hourly_filename_at(const spdlog::filename_t &basename,
                                             spdlog::log_clock::time_point tp) {
    auto t = spdlog::log_clock::to_time_t(tp);
    return spdlog::sinks::hourly_filename_calculator::calc_filename(
        basename, spdlog::details::os::localtime(t));
}

static void write_seed_file(const spdlog::filename_t &filename, const char *content) {
    spdlog::details::file_helper helper;
    helper.open(filename, true);
    spdlog::memory_buf_t buf;
    spdlog::details::fmt_helper::append_string_view(content, buf);
    helper.write(buf);
    helper.close();
}

static spdlog::log_clock::time_point future_local_noon() {
    auto future = spdlog::log_clock::now() + std::chrono::hours(48);
    auto date = spdlog::details::os::localtime(spdlog::log_clock::to_time_t(future));
    date.tm_hour = 12;
    date.tm_min = 0;
    date.tm_sec = 0;
    date.tm_isdst = -1;
    return spdlog::log_clock::from_time_t(std::mktime(&date));
}

TEST_CASE("hourly retention does not count removed empty init file", "[hourly_file_sink]") {
    const spdlog::filename_t basename = SPDLOG_FILENAME_T("test_logs/hourly_retain.txt");

    auto setup_with_prior_files = [&](bool seed_two_prior, bool seed_init_file,
                                      spdlog::log_clock::time_point &init_time,
                                      spdlog::filename_t &prev2_file,
                                      spdlog::filename_t &prev1_file,
                                      spdlog::filename_t &init_file,
                                      std::unique_ptr<spdlog::sinks::hourly_file_sink_st> &sink) {
        for (int attempt = 0; attempt < 2; ++attempt) {
            prepare_logdir();
            init_time = spdlog::log_clock::now();
            init_file = hourly_filename_at(basename, init_time);

            auto prev1_tp = init_time - std::chrono::hours(1);
            if (hourly_filename_at(basename, prev1_tp) == init_file) {
                prev1_tp -= std::chrono::hours(1);
            }
            prev1_file = hourly_filename_at(basename, prev1_tp);

            auto prev2_tp = prev1_tp - std::chrono::hours(1);
            if (hourly_filename_at(basename, prev2_tp) == prev1_file) {
                prev2_tp -= std::chrono::hours(1);
            }
            prev2_file = hourly_filename_at(basename, prev2_tp);

            if (seed_two_prior) {
                write_seed_file(prev2_file, "two hours ago\n");
            }
            write_seed_file(prev1_file, "one hour ago\n");
            if (seed_init_file) {
                write_seed_file(init_file, "existing init\n");
            }

            sink.reset(new spdlog::sinks::hourly_file_sink_st{basename, false, 2});
            if (sink->filename() == init_file) {
                return;
            }
        }
        REQUIRE(sink->filename() == init_file);
    };

    spdlog::log_clock::time_point init_time;
    spdlog::filename_t prev2_file, prev1_file, init_file;
    std::unique_ptr<spdlog::sinks::hourly_file_sink_st> sink;

    SECTION("idle startup hour with one prior file retains prior file on rotation") {
        setup_with_prior_files(false, false, init_time, prev2_file, prev1_file, init_file, sink);

        spdlog::details::log_msg msg{"test", spdlog::level::info, "rotated"};
        msg.time = future_local_noon();
        sink->log(msg);
        sink->flush();
        auto first_rotated = sink->filename();

        REQUIRE_FALSE(spdlog::details::os::path_exists(init_file));
        REQUIRE(spdlog::details::os::path_exists(prev1_file));
        REQUIRE(file_contents(spdlog::details::os::filename_to_str(prev1_file)) ==
                "one hour ago\n");
        REQUIRE(spdlog::details::os::path_exists(first_rotated));
        REQUIRE(count_files("test_logs") == 2);

        msg.time += std::chrono::hours(1);
        sink->log(msg);
        sink->flush();

        REQUIRE_FALSE(spdlog::details::os::path_exists(prev1_file));
        REQUIRE(spdlog::details::os::path_exists(first_rotated));
        REQUIRE(spdlog::details::os::path_exists(sink->filename()));
        REQUIRE(count_files("test_logs") == 2);
    }

    SECTION("idle startup hour with two prior files deletes the oldest on rotation") {
        setup_with_prior_files(true, false, init_time, prev2_file, prev1_file, init_file, sink);

        spdlog::details::log_msg msg{"test", spdlog::level::info, "rotated"};
        msg.time = future_local_noon();
        sink->log(msg);
        sink->flush();

        REQUIRE_FALSE(spdlog::details::os::path_exists(init_file));
        REQUIRE_FALSE(spdlog::details::os::path_exists(prev2_file));
        REQUIRE(spdlog::details::os::path_exists(prev1_file));
        REQUIRE(spdlog::details::os::path_exists(sink->filename()));
        REQUIRE(count_files("test_logs") == 2);
    }

    SECTION("writing to empty init file tracks it and enforces max_files") {
        setup_with_prior_files(true, false, init_time, prev2_file, prev1_file, init_file, sink);

        spdlog::details::log_msg init_msg{"test", spdlog::level::info, "in startup hour"};
        init_msg.time = init_time;
        sink->log(init_msg);
        sink->flush();

        REQUIRE_FALSE(spdlog::details::os::path_exists(prev2_file));
        REQUIRE(spdlog::details::os::path_exists(prev1_file));
        REQUIRE(spdlog::details::os::path_exists(init_file));
        REQUIRE(count_files("test_logs") == 2);

        spdlog::details::log_msg msg{"test", spdlog::level::info, "rotated"};
        msg.time = future_local_noon();
        sink->log(msg);
        sink->flush();
        auto first_rotated = sink->filename();

        REQUIRE_FALSE(spdlog::details::os::path_exists(prev1_file));
        REQUIRE(spdlog::details::os::path_exists(init_file));
        REQUIRE(spdlog::details::os::path_exists(first_rotated));
        REQUIRE(count_files("test_logs") == 2);

        msg.time += std::chrono::hours(1);
        sink->log(msg);
        sink->flush();

        REQUIRE_FALSE(spdlog::details::os::path_exists(init_file));
        REQUIRE(spdlog::details::os::path_exists(first_rotated));
        REQUIRE(spdlog::details::os::path_exists(sink->filename()));
        REQUIRE(count_files("test_logs") == 2);
    }

    SECTION("existing non-empty init file is retained and rotated normally") {
        setup_with_prior_files(false, true, init_time, prev2_file, prev1_file, init_file, sink);

        spdlog::details::log_msg init_msg{"test", spdlog::level::info, "in startup hour"};
        init_msg.time = init_time;
        sink->log(init_msg);
        sink->flush();
        REQUIRE(spdlog::details::os::path_exists(prev1_file));
        REQUIRE(spdlog::details::os::path_exists(init_file));
        REQUIRE(count_files("test_logs") == 2);

        spdlog::details::log_msg msg{"test", spdlog::level::info, "rotated"};
        msg.time = future_local_noon();
        sink->log(msg);
        sink->flush();
        auto first_rotated = sink->filename();

        REQUIRE_FALSE(spdlog::details::os::path_exists(prev1_file));
        REQUIRE(spdlog::details::os::path_exists(init_file));
        REQUIRE(spdlog::details::os::path_exists(first_rotated));
        REQUIRE(count_files("test_logs") == 2);

        msg.time += std::chrono::hours(1);
        sink->log(msg);
        sink->flush();

        REQUIRE_FALSE(spdlog::details::os::path_exists(init_file));
        REQUIRE(spdlog::details::os::path_exists(first_rotated));
        REQUIRE(spdlog::details::os::path_exists(sink->filename()));
        REQUIRE(count_files("test_logs") == 2);
    }
}
