/*
 * This content is released under the MIT License as specified in
 * https://raw.githubusercontent.com/gabime/spdlog/master/LICENSE
 */
#include "includes.h"

#define TEST_FILENAME "test_logs/file_helper_test.txt"

using spdlog::details::file_helper;

static void write_with_helper(file_helper &helper, size_t howmany) {
    spdlog::memory_buf_t formatted;
    spdlog::fmt_lib::format_to(std::back_inserter(formatted), "{}", std::string(howmany, '1'));
    helper.write(formatted);
    helper.flush();
}

TEST_CASE("file_helper_filename", "[file_helper::filename()]") {
    prepare_logdir();

    file_helper helper;
    spdlog::filename_t target_filename = SPDLOG_FILENAME_T(TEST_FILENAME);
    helper.open(target_filename);
    REQUIRE(helper.filename() == target_filename);
}

TEST_CASE("file_helper_size", "[file_helper::size()]") {
    prepare_logdir();
    spdlog::filename_t target_filename = SPDLOG_FILENAME_T(TEST_FILENAME);
    size_t expected_size = 123;
    {
        file_helper helper;
        helper.open(target_filename);
        write_with_helper(helper, expected_size);
        REQUIRE(static_cast<size_t>(helper.size()) == expected_size);
    }
    REQUIRE(get_filesize(TEST_FILENAME) == expected_size);
}

TEST_CASE("file_helper_reopen", "[file_helper::reopen()]") {
    prepare_logdir();
    spdlog::filename_t target_filename = SPDLOG_FILENAME_T(TEST_FILENAME);
    file_helper helper;
    helper.open(target_filename);
    write_with_helper(helper, 12);
    REQUIRE(helper.size() == 12);
    helper.reopen(true);
    REQUIRE(helper.size() == 0);
}

TEST_CASE("file_helper_reopen2", "[file_helper::reopen(false)]") {
    prepare_logdir();
    spdlog::filename_t target_filename = SPDLOG_FILENAME_T(TEST_FILENAME);
    size_t expected_size = 14;
    file_helper helper;
    helper.open(target_filename);
    write_with_helper(helper, expected_size);
    REQUIRE(helper.size() == expected_size);
    helper.reopen(false);
    REQUIRE(helper.size() == expected_size);
}

static void test_split_ext(const spdlog::filename_t::value_type *fname,
                           const spdlog::filename_t::value_type *expect_base,
                           const spdlog::filename_t::value_type *expect_ext) {
    spdlog::filename_t filename(fname);
    spdlog::filename_t expected_base(expect_base);
    spdlog::filename_t expected_ext(expect_ext);

    spdlog::filename_t basename;
    spdlog::filename_t ext;
    std::tie(basename, ext) = file_helper::split_by_extension(filename);
    REQUIRE(basename == expected_base);
    REQUIRE(ext == expected_ext);
}

TEST_CASE("file_helper_split_by_extension", "[file_helper::split_by_extension()]") {
    test_split_ext(SPDLOG_FILENAME_T("mylog.txt"), SPDLOG_FILENAME_T("mylog"),
                   SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T(".mylog.txt"), SPDLOG_FILENAME_T(".mylog"),
                   SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T(".mylog"), SPDLOG_FILENAME_T(".mylog"), SPDLOG_FILENAME_T(""));
    test_split_ext(SPDLOG_FILENAME_T("/aaa/bb.d/mylog"), SPDLOG_FILENAME_T("/aaa/bb.d/mylog"),
                   SPDLOG_FILENAME_T(""));
    test_split_ext(SPDLOG_FILENAME_T("/aaa/bb.d/mylog.txt"), SPDLOG_FILENAME_T("/aaa/bb.d/mylog"),
                   SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T("aaa/bbb/ccc/mylog.txt"),
                   SPDLOG_FILENAME_T("aaa/bbb/ccc/mylog"), SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T("aaa/bbb/ccc/mylog."), SPDLOG_FILENAME_T("aaa/bbb/ccc/mylog."),
                   SPDLOG_FILENAME_T(""));
    test_split_ext(SPDLOG_FILENAME_T("aaa/bbb/ccc/.mylog.txt"),
                   SPDLOG_FILENAME_T("aaa/bbb/ccc/.mylog"), SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T("/aaa/bbb/ccc/mylog.txt"),
                   SPDLOG_FILENAME_T("/aaa/bbb/ccc/mylog"), SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T("/aaa/bbb/ccc/.mylog"),
                   SPDLOG_FILENAME_T("/aaa/bbb/ccc/.mylog"), SPDLOG_FILENAME_T(""));
    test_split_ext(SPDLOG_FILENAME_T("../mylog.txt"), SPDLOG_FILENAME_T("../mylog"),
                   SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T(".././mylog.txt"), SPDLOG_FILENAME_T(".././mylog"),
                   SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T(".././mylog.txt/xxx"), SPDLOG_FILENAME_T(".././mylog.txt/xxx"),
                   SPDLOG_FILENAME_T(""));
    test_split_ext(SPDLOG_FILENAME_T("/mylog.txt"), SPDLOG_FILENAME_T("/mylog"),
                   SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T("//mylog.txt"), SPDLOG_FILENAME_T("//mylog"),
                   SPDLOG_FILENAME_T(".txt"));
    test_split_ext(SPDLOG_FILENAME_T(""), SPDLOG_FILENAME_T(""), SPDLOG_FILENAME_T(""));
    test_split_ext(SPDLOG_FILENAME_T("."), SPDLOG_FILENAME_T("."), SPDLOG_FILENAME_T(""));
    test_split_ext(SPDLOG_FILENAME_T("..txt"), SPDLOG_FILENAME_T("."), SPDLOG_FILENAME_T(".txt"));
}

TEST_CASE("file_event_handlers", "[file_helper]") {
    enum class flags { before_open, after_open, before_close, after_close };
    prepare_logdir();

    spdlog::filename_t test_filename = SPDLOG_FILENAME_T(TEST_FILENAME);
    // define event handles that update vector of flags when called
    std::vector<flags> events;
    spdlog::file_event_handlers handlers;
    handlers.before_open = [&](spdlog::filename_t filename) {
        REQUIRE(filename == test_filename);
        events.push_back(flags::before_open);
    };
    handlers.after_open = [&](spdlog::filename_t filename, std::FILE *fstream) {
        REQUIRE(filename == test_filename);
        REQUIRE(fstream);
        fputs("after_open\n", fstream);
        events.push_back(flags::after_open);
    };
    handlers.before_close = [&](spdlog::filename_t filename, std::FILE *fstream) {
        REQUIRE(filename == test_filename);
        REQUIRE(fstream);
        fputs("before_close\n", fstream);
        events.push_back(flags::before_close);
    };
    handlers.after_close = [&](spdlog::filename_t filename) {
        REQUIRE(filename == test_filename);
        events.push_back(flags::after_close);
    };
    {
        spdlog::details::file_helper helper{handlers};
        REQUIRE(events.empty());

        helper.open(test_filename);
        REQUIRE(events == std::vector<flags>{flags::before_open, flags::after_open});

        events.clear();
        helper.close();
        REQUIRE(events == std::vector<flags>{flags::before_close, flags::after_close});
        REQUIRE(file_contents(TEST_FILENAME) == "after_open\nbefore_close\n");

        helper.reopen(true);
        events.clear();
    }
    // make sure that the file_helper destructor calls the close callbacks if needed
    REQUIRE(events == std::vector<flags>{flags::before_close, flags::after_close});
    REQUIRE(file_contents(TEST_FILENAME) == "after_open\nbefore_close\n");
}

#ifndef SPDLOG_NO_EXCEPTIONS
TEST_CASE("file_helper_open", "[file_helper]") {
    prepare_logdir();
    spdlog::filename_t target_filename = SPDLOG_FILENAME_T(TEST_FILENAME);
    file_helper helper;
    helper.open(target_filename);
    helper.close();

    target_filename += SPDLOG_FILENAME_T("/invalid");
    REQUIRE_THROWS_AS(helper.open(target_filename), spdlog::spdlog_ex);
}
#endif  // SPDLOG_NO_EXCEPTIONS

TEST_CASE("file_helper_buffer_resize_events", "[file_helper]") {
    prepare_logdir();
    int opens = 0;
    int closes = 0;
    spdlog::file_event_handlers handlers;
    handlers.after_open = [&](spdlog::filename_t, std::FILE *stream) {
        ++opens;
        std::fputs("opened\n", stream);
    };
    handlers.before_close = [&](spdlog::filename_t, std::FILE *stream) {
        ++closes;
        std::fputs("closed\n", stream);
    };
    file_helper helper{handlers};
    helper.set_buffer_size(64 * 1024);
    REQUIRE(helper.buffer_size() == 64 * 1024);
    REQUIRE(opens == 0);
    helper.open(SPDLOG_FILENAME_T(TEST_FILENAME), true);
    spdlog::memory_buf_t formatted;
    spdlog::fmt_lib::format_to(std::back_inserter(formatted), "{}", "pending\n");
    helper.write(formatted);

    helper.set_buffer_size(128 * 1024);
    REQUIRE(opens == 2);
    REQUIRE(closes == 1);
    helper.set_buffer_size(128 * 1024);
    REQUIRE(opens == 2);
    REQUIRE(closes == 1);
    helper.flush();
    REQUIRE(file_contents(TEST_FILENAME) == "opened\npending\nclosed\nopened\n");

    helper.close();
    REQUIRE(closes == 2);
    helper.set_buffer_size(0);
    REQUIRE(helper.buffer_size() == 0);
    REQUIRE(opens == 2);
    REQUIRE(file_contents(TEST_FILENAME) == "opened\npending\nclosed\nopened\nclosed\n");
}

#if !defined(SPDLOG_NO_EXCEPTIONS) && defined(_MSC_VER)
#include <cstdlib>
#ifdef _DEBUG
#include <crtdbg.h>
#endif

namespace {
struct scoped_msvc_invalid_param_handler {
    _invalid_parameter_handler prev_handler_;
#ifdef _DEBUG
    int prev_report_mode_;
#endif
    scoped_msvc_invalid_param_handler()
        : prev_handler_(_set_thread_local_invalid_parameter_handler(
              [](const wchar_t *, const wchar_t *, const wchar_t *, unsigned int, uintptr_t) {}))
#ifdef _DEBUG
          ,
          prev_report_mode_(_CrtSetReportMode(_CRT_ASSERT, 0))
#endif
    {
    }
    ~scoped_msvc_invalid_param_handler() {
#ifdef _DEBUG
        _CrtSetReportMode(_CRT_ASSERT, prev_report_mode_);
#endif
        _set_thread_local_invalid_parameter_handler(prev_handler_);
    }
};
}  // namespace

TEST_CASE("file_helper_setvbuf_failure_closes_file", "[file_helper]") {
    prepare_logdir();
    scoped_msvc_invalid_param_handler suppress_assert;
    int after_open_calls = 0;
    int before_close_calls = 0;
    int after_close_calls = 0;
    spdlog::file_event_handlers handlers;
    handlers.after_open = [&](spdlog::filename_t, std::FILE *) { ++after_open_calls; };
    handlers.before_close = [&](spdlog::filename_t, std::FILE *) { ++before_close_calls; };
    handlers.after_close = [&](spdlog::filename_t) { ++after_close_calls; };

    file_helper helper{handlers};
    // MSVC's setvbuf rejects buffer sizes smaller than 2 bytes.
    helper.set_buffer_size(1);
    REQUIRE_THROWS_AS(helper.open(SPDLOG_FILENAME_T(TEST_FILENAME), true), spdlog::spdlog_ex);
    REQUIRE(after_open_calls == 0);
    REQUIRE(before_close_calls == 0);
    REQUIRE(after_close_calls == 0);
    // The failed open must not leave fd_ open.
    REQUIRE_THROWS_AS(helper.size(), spdlog::spdlog_ex);
}
#endif  // !defined(SPDLOG_NO_EXCEPTIONS) && defined(_MSC_VER)
