#include "includes.h"
#include "test_sink.h"
#include <regex>
#include <chrono>

using spdlog::memory_buf_t;

SPDLOG_CONSTEXPR_FUNC spdlog::string_view_t to_string_view(const memory_buf_t &buf)
    SPDLOG_NOEXCEPT {
    return spdlog::string_view_t{buf.data(), buf.size()};
}

// log to str and return it
template <typename... Args>
static std::string log_to_str(const std::string &msg, const Args &...args) {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("pattern_tester", oss_sink);
    oss_logger.set_level(spdlog::level::info);

    oss_logger.set_formatter(
        std::unique_ptr<spdlog::formatter>(new spdlog::pattern_formatter(args...)));

    oss_logger.info(msg);
    return oss.str();
}

// log to str and return it with time
template <typename... Args>
static std::string log_to_str_with_time(spdlog::log_clock::time_point log_time,
                                        const std::string &msg,
                                        const Args &...args) {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("pattern_tester", oss_sink);
    oss_logger.set_level(spdlog::level::info);

    oss_logger.set_formatter(
        std::unique_ptr<spdlog::formatter>(new spdlog::pattern_formatter(args...)));

    oss_logger.log(log_time, {}, spdlog::level::info, msg);
    return oss.str();
}

TEST_CASE("first timestamp at epoch", "[pattern_formatter][epoch]") {
    const auto epoch = spdlog::log_clock::from_time_t(0);
    REQUIRE(log_to_str_with_time(epoch, "message", "%Y-%m-%d %H:%M:%S %v",
                                 spdlog::pattern_time_type::utc,
                                 "") == "1970-01-01 00:00:00 message");
}

TEST_CASE("full formatter first timestamp at epoch", "[pattern_formatter][epoch]") {
    const auto epoch = spdlog::log_clock::from_time_t(0);
    REQUIRE(log_to_str_with_time(epoch + std::chrono::milliseconds(123), "message", "%+",
                                 spdlog::pattern_time_type::utc, "") ==
            "[1970-01-01 00:00:00.123] [pattern_tester] [info] message");
}

TEST_CASE("timestamp cache across epoch", "[pattern_formatter][epoch]") {
    std::ostringstream oss;
    auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger logger("epoch", sink);
    logger.set_formatter(std::unique_ptr<spdlog::formatter>(new spdlog::pattern_formatter(
        "%Y-%m-%d %H:%M:%S.%e %v", spdlog::pattern_time_type::utc, "\n")));
    const auto epoch = spdlog::log_clock::from_time_t(0);
    logger.log(epoch, {}, spdlog::level::info, "first");
    logger.log(epoch + std::chrono::milliseconds(123), {}, spdlog::level::info, "same second");
    logger.log(epoch + std::chrono::seconds(1), {}, spdlog::level::info, "next second");
    logger.log(epoch, {}, spdlog::level::info, "back to epoch");
    REQUIRE(oss.str() ==
            "1970-01-01 00:00:00.000 first\n"
            "1970-01-01 00:00:00.123 same second\n"
            "1970-01-01 00:00:01.000 next second\n"
            "1970-01-01 00:00:00.000 back to epoch\n");
}

TEST_CASE("nonzero initial timestamp", "[pattern_formatter][epoch_control]") {
    const auto time = spdlog::log_clock::from_time_t(1);
    REQUIRE(log_to_str_with_time(time, "message", "%Y-%m-%d %H:%M:%S %v",
                                 spdlog::pattern_time_type::utc,
                                 "") == "1970-01-01 00:00:01 message");
    REQUIRE(log_to_str_with_time(spdlog::log_clock::from_time_t(0), "message", "%v",
                                 spdlog::pattern_time_type::utc, "") == "message");
}

TEST_CASE("full formatter millis within the same second", "[pattern_formatter]") {
    std::ostringstream oss;
    auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger logger("logger", sink);
    logger.set_formatter(std::unique_ptr<spdlog::formatter>(
        new spdlog::pattern_formatter(spdlog::pattern_time_type::utc, "\n")));
    // 2026-07-14 12:34:56 UTC, decreasing millis so stale digits would show
    const auto base = spdlog::log_clock::from_time_t(1784032496);
    logger.log(base + std::chrono::milliseconds(999), {}, spdlog::level::info, "a");
    logger.log(base + std::chrono::milliseconds(42), {}, spdlog::level::info, "b");
    logger.log(base + std::chrono::milliseconds(7), {}, spdlog::level::info, "c");
    logger.log(base, {}, spdlog::level::info, "d");
    REQUIRE(oss.str() ==
            "[2026-07-14 12:34:56.999] [logger] [info] a\n"
            "[2026-07-14 12:34:56.042] [logger] [info] b\n"
            "[2026-07-14 12:34:56.007] [logger] [info] c\n"
            "[2026-07-14 12:34:56.000] [logger] [info] d\n");
}

TEST_CASE("full formatter second rollover and time going back", "[pattern_formatter]") {
    std::ostringstream oss;
    auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger logger("logger", sink);
    logger.set_formatter(std::unique_ptr<spdlog::formatter>(
        new spdlog::pattern_formatter(spdlog::pattern_time_type::utc, "\n")));
    const auto base = spdlog::log_clock::from_time_t(1784032496);
    logger.log(base + std::chrono::milliseconds(999), {}, spdlog::level::info, "a");
    logger.log(base + std::chrono::milliseconds(1001), {}, spdlog::level::info, "b");
    logger.log(base + std::chrono::milliseconds(4005), {}, spdlog::level::info, "c");
    logger.log(base + std::chrono::milliseconds(500), {}, spdlog::level::info, "d");
    REQUIRE(oss.str() ==
            "[2026-07-14 12:34:56.999] [logger] [info] a\n"
            "[2026-07-14 12:34:57.001] [logger] [info] b\n"
            "[2026-07-14 12:35:00.005] [logger] [info] c\n"
            "[2026-07-14 12:34:56.500] [logger] [info] d\n");
}

TEST_CASE("full formatter color range with cached timestamp", "[pattern_formatter]") {
    spdlog::pattern_formatter formatter(spdlog::pattern_time_type::utc, "");
    const auto log_time =
        spdlog::log_clock::from_time_t(1784032496) + std::chrono::milliseconds(123);
    // second iteration hits the timestamp cache
    for (int i = 0; i < 2; ++i) {
        spdlog::details::log_msg msg(log_time, spdlog::source_loc{}, "logger", spdlog::level::warn,
                                     "msg");
        memory_buf_t formatted;
        formatter.format(msg, formatted);
        REQUIRE(to_string_view(formatted) == "[2026-07-14 12:34:56.123] [logger] [warning] msg");
        REQUIRE(msg.color_range_start == 36);
        REQUIRE(msg.color_range_end == 43);
    }
}

TEST_CASE("custom eol", "[pattern_formatter]") {
    std::string msg = "Hello custom eol test";
    std::string eol = ";)";
    REQUIRE(log_to_str(msg, "%v", spdlog::pattern_time_type::local, ";)") == msg + eol);
}

TEST_CASE("empty format", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "", spdlog::pattern_time_type::local, "").empty());
}

TEST_CASE("empty format2", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "", spdlog::pattern_time_type::local, "\n") == "\n");
}

TEST_CASE("level", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%l] %v", spdlog::pattern_time_type::local, "\n") ==
            "[info] Some message\n");
}

TEST_CASE("short level", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%L] %v", spdlog::pattern_time_type::local, "\n") ==
            "[I] Some message\n");
}

TEST_CASE("name", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester] Some message\n");
}

TEST_CASE("date MM/DD/YY ", "[pattern_formatter]") {
    auto now_tm = spdlog::details::os::localtime();
    std::stringstream oss;
    oss << std::setfill('0') << std::setw(2) << now_tm.tm_mon + 1 << "/" << std::setw(2)
        << now_tm.tm_mday << "/" << std::setw(2) << (now_tm.tm_year + 1900) % 1000
        << " Some message\n";
    REQUIRE(log_to_str("Some message", "%D %v", spdlog::pattern_time_type::local, "\n") ==
            oss.str());
}

TEST_CASE("12 hour clock", "[pattern_formatter]") {
    using std::chrono::hours;
    using std::chrono::minutes;
    const auto midnight = spdlog::log_clock::time_point{};  // 1970-01-01 00:00 UTC
    const auto utc = spdlog::pattern_time_type::utc;

    REQUIRE(log_to_str_with_time(midnight + minutes(30), "", "%I %r", utc, "\n") ==
            "12 12:30:00 AM\n");
    REQUIRE(log_to_str_with_time(midnight + hours(1), "", "%I %r", utc, "\n") ==
            "01 01:00:00 AM\n");
    REQUIRE(log_to_str_with_time(midnight + hours(12) + minutes(30), "", "%I %r", utc, "\n") ==
            "12 12:30:00 PM\n");
    REQUIRE(log_to_str_with_time(midnight + hours(23), "", "%I %r", utc, "\n") ==
            "11 11:00:00 PM\n");
}

// Each date/time flag on its own, so a flag that fails to request localtime is caught.
// %+ is covered by "full formatter first timestamp at epoch".
TEST_CASE("date time flags standalone", "[pattern_formatter]") {
    const auto tp = spdlog::log_clock::from_time_t(1709823849);  // Thu Mar 7 15:04:09 2024 UTC
    const auto utc = spdlog::pattern_time_type::utc;

    REQUIRE(log_to_str_with_time(tp, "", "%a", utc, "") == "Thu");
    REQUIRE(log_to_str_with_time(tp, "", "%A", utc, "") == "Thursday");
    REQUIRE(log_to_str_with_time(tp, "", "%b", utc, "") == "Mar");
    REQUIRE(log_to_str_with_time(tp, "", "%h", utc, "") == "Mar");
    REQUIRE(log_to_str_with_time(tp, "", "%B", utc, "") == "March");
    REQUIRE(log_to_str_with_time(tp, "", "%c", utc, "") == "Thu Mar 7 15:04:09 2024");
    REQUIRE(log_to_str_with_time(tp, "", "%C", utc, "") == "24");
    REQUIRE(log_to_str_with_time(tp, "", "%Y", utc, "") == "2024");
    REQUIRE(log_to_str_with_time(tp, "", "%x", utc, "") == "03/07/24");
    REQUIRE(log_to_str_with_time(tp, "", "%m", utc, "") == "03");
    REQUIRE(log_to_str_with_time(tp, "", "%d", utc, "") == "07");
    REQUIRE(log_to_str_with_time(tp, "", "%H", utc, "") == "15");
    REQUIRE(log_to_str_with_time(tp, "", "%I", utc, "") == "03");
    REQUIRE(log_to_str_with_time(tp, "", "%M", utc, "") == "04");
    REQUIRE(log_to_str_with_time(tp, "", "%S", utc, "") == "09");
    REQUIRE(log_to_str_with_time(tp, "", "%p", utc, "") == "PM");
    REQUIRE(log_to_str_with_time(tp, "", "%r", utc, "") == "03:04:09 PM");
    REQUIRE(log_to_str_with_time(tp, "", "%R", utc, "") == "15:04");
    REQUIRE(log_to_str_with_time(tp, "", "%X", utc, "") == "15:04:09");
}

// see test_timezone.cpp for actual UTC offset calculation tests
TEST_CASE("UTC offset", "[pattern_formatter]") {
    using namespace std::chrono_literals;
    const auto now = std::chrono::system_clock::now();
    std::string result =
        log_to_str_with_time(now, "Some message", "%z", spdlog::pattern_time_type::local, "\n");

#ifndef SPDLOG_NO_TZ_OFFSET
    // Match format: +HH:MM or -HH:MM
    std::regex re(R"([+-]\d{2}:[0-5]\d\n)");
    REQUIRE(std::regex_match(result, re));
#else
    REQUIRE(result == "+??:??\n");
#endif
}

TEST_CASE("color range test1", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>(
        "%^%v%$", spdlog::pattern_time_type::local, "\n");

    memory_buf_t buf;
    spdlog::fmt_lib::format_to(std::back_inserter(buf), "Hello");
    memory_buf_t formatted;
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info,
                                 spdlog::string_view_t(buf.data(), buf.size()));
    formatter->format(msg, formatted);
    REQUIRE(msg.color_range_start == 0);
    REQUIRE(msg.color_range_end == 5);
    REQUIRE(log_to_str("hello", "%^%v%$", spdlog::pattern_time_type::local, "\n") == "hello\n");
}

TEST_CASE("color range test2", "[pattern_formatter]") {
    auto formatter =
        std::make_shared<spdlog::pattern_formatter>("%^%$", spdlog::pattern_time_type::local, "\n");
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "");
    memory_buf_t formatted;
    formatter->format(msg, formatted);
    REQUIRE(msg.color_range_start == 0);
    REQUIRE(msg.color_range_end == 0);
    REQUIRE(log_to_str("", "%^%$", spdlog::pattern_time_type::local, "\n") == "\n");
}

TEST_CASE("color range test3", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>("%^***%$");
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "ignored");
    memory_buf_t formatted;
    formatter->format(msg, formatted);
    REQUIRE(msg.color_range_start == 0);
    REQUIRE(msg.color_range_end == 3);
}

TEST_CASE("color range test4", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>(
        "XX%^YYY%$", spdlog::pattern_time_type::local, "\n");
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "ignored");

    memory_buf_t formatted;
    formatter->format(msg, formatted);
    REQUIRE(msg.color_range_start == 2);
    REQUIRE(msg.color_range_end == 5);
    REQUIRE(log_to_str("ignored", "XX%^YYY%$", spdlog::pattern_time_type::local, "\n") ==
            "XXYYY\n");
}

TEST_CASE("color range test5", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>("**%^");
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "ignored");
    memory_buf_t formatted;
    formatter->format(msg, formatted);
    REQUIRE(msg.color_range_start == 2);
    REQUIRE(msg.color_range_end == 0);
}

TEST_CASE("color range test6", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>("**%$");
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "ignored");
    memory_buf_t formatted;
    formatter->format(msg, formatted);
    REQUIRE(msg.color_range_start == 0);
    REQUIRE(msg.color_range_end == 2);
}

TEST_CASE("color range around cached time flags", "[pattern_formatter]") {
    spdlog::pattern_formatter formatter("[%^%H:%M:%S%$] %v", spdlog::pattern_time_type::utc, "");
    const auto log_time = spdlog::log_clock::from_time_t(3661);
    // second iteration hits the time cache
    for (int i = 0; i < 2; ++i) {
        spdlog::details::log_msg msg(log_time, spdlog::source_loc{}, "test", spdlog::level::info,
                                     "msg");
        memory_buf_t formatted;
        formatter.format(msg, formatted);
        REQUIRE(to_string_view(formatted) == "[01:01:01] msg");
        REQUIRE(msg.color_range_start == 1);
        REQUIRE(msg.color_range_end == 9);
    }
}

//
// Test padding
//

TEST_CASE("level_left_padded", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%8l] %v", spdlog::pattern_time_type::local, "\n") ==
            "[    info] Some message\n");
    REQUIRE(log_to_str("Some message", "[%8!l] %v", spdlog::pattern_time_type::local, "\n") ==
            "[    info] Some message\n");
}

TEST_CASE("level_right_padded", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%-8l] %v", spdlog::pattern_time_type::local, "\n") ==
            "[info    ] Some message\n");
    REQUIRE(log_to_str("Some message", "[%-8!l] %v", spdlog::pattern_time_type::local, "\n") ==
            "[info    ] Some message\n");
}

TEST_CASE("level_center_padded", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%=8l] %v", spdlog::pattern_time_type::local, "\n") ==
            "[  info  ] Some message\n");
    REQUIRE(log_to_str("Some message", "[%=8!l] %v", spdlog::pattern_time_type::local, "\n") ==
            "[  info  ] Some message\n");
}

TEST_CASE("short level_left_padded", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%3L] %v", spdlog::pattern_time_type::local, "\n") ==
            "[  I] Some message\n");
    REQUIRE(log_to_str("Some message", "[%3!L] %v", spdlog::pattern_time_type::local, "\n") ==
            "[  I] Some message\n");
}

TEST_CASE("short level_right_padded", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%-3L] %v", spdlog::pattern_time_type::local, "\n") ==
            "[I  ] Some message\n");
    REQUIRE(log_to_str("Some message", "[%-3!L] %v", spdlog::pattern_time_type::local, "\n") ==
            "[I  ] Some message\n");
}

TEST_CASE("short level_center_padded", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%=3L] %v", spdlog::pattern_time_type::local, "\n") ==
            "[ I ] Some message\n");
    REQUIRE(log_to_str("Some message", "[%=3!L] %v", spdlog::pattern_time_type::local, "\n") ==
            "[ I ] Some message\n");
}

TEST_CASE("left_padded_short", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%3n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester] Some message\n");
    REQUIRE(log_to_str("Some message", "[%3!n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pat] Some message\n");
}

TEST_CASE("right_padded_short", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%-3n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester] Some message\n");
    REQUIRE(log_to_str("Some message", "[%-3!n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pat] Some message\n");
}

TEST_CASE("center_padded_short", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%=3n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester] Some message\n");
    REQUIRE(log_to_str("Some message", "[%=3!n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pat] Some message\n");
}

TEST_CASE("left_padded_huge", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%-300n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester                                                  ] Some message\n");

    REQUIRE(log_to_str("Some message", "[%-300!n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester                                                  ] Some message\n");
}

TEST_CASE("left_padded_max", "[pattern_formatter]") {
    REQUIRE(log_to_str("Some message", "[%-64n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester                                                  ] Some message\n");

    REQUIRE(log_to_str("Some message", "[%-64!n] %v", spdlog::pattern_time_type::local, "\n") ==
            "[pattern_tester                                                  ] Some message\n");
}

// Test padding + truncate flag

TEST_CASE("paddinng_truncate", "[pattern_formatter]") {
    REQUIRE(log_to_str("123456", "%6!v", spdlog::pattern_time_type::local, "\n") == "123456\n");
    REQUIRE(log_to_str("123456", "%5!v", spdlog::pattern_time_type::local, "\n") == "12345\n");
    REQUIRE(log_to_str("123456", "%7!v", spdlog::pattern_time_type::local, "\n") == " 123456\n");

    REQUIRE(log_to_str("123456", "%-6!v", spdlog::pattern_time_type::local, "\n") == "123456\n");
    REQUIRE(log_to_str("123456", "%-5!v", spdlog::pattern_time_type::local, "\n") == "12345\n");
    REQUIRE(log_to_str("123456", "%-7!v", spdlog::pattern_time_type::local, "\n") == "123456 \n");

    REQUIRE(log_to_str("123456", "%=6!v", spdlog::pattern_time_type::local, "\n") == "123456\n");
    REQUIRE(log_to_str("123456", "%=5!v", spdlog::pattern_time_type::local, "\n") == "12345\n");
    REQUIRE(log_to_str("123456", "%=7!v", spdlog::pattern_time_type::local, "\n") == "123456 \n");

    REQUIRE(log_to_str("123456", "%0!v", spdlog::pattern_time_type::local, "\n") == "\n");
}

TEST_CASE("padding_date_time", "[pattern_formatter]") {
    const auto utc = spdlog::pattern_time_type::utc;
    // Sun Aug 3 15:35:46 2014 UTC (single digit day of month)
    auto tp = std::chrono::system_clock::from_time_t(1407080146);
    REQUIRE(log_to_str_with_time(tp, "", "[%c]", utc, "") == "[Sun Aug 3 15:35:46 2014]");
    REQUIRE(log_to_str_with_time(tp, "", "[%25c]", utc, "") == "[  Sun Aug 3 15:35:46 2014]");
    REQUIRE(log_to_str_with_time(tp, "", "[%-25c]", utc, "") == "[Sun Aug 3 15:35:46 2014  ]");
    REQUIRE(log_to_str_with_time(tp, "", "[%23!c]", utc, "") == "[Sun Aug 3 15:35:46 2014]");
    REQUIRE(log_to_str_with_time(tp, "", "[%10!c]", utc, "") == "[Sun Aug 3 ]");

    // Sun Aug 17 15:35:46 2014 UTC (two digit day of month)
    tp = std::chrono::system_clock::from_time_t(1408289746);
    REQUIRE(log_to_str_with_time(tp, "", "[%25c]", utc, "") == "[ Sun Aug 17 15:35:46 2014]");
    REQUIRE(log_to_str_with_time(tp, "", "[%24!c]", utc, "") == "[Sun Aug 17 15:35:46 2014]");
}

TEST_CASE("padding_epoch_seconds", "[pattern_formatter]") {
    const auto utc = spdlog::pattern_time_type::utc;
    auto tp = std::chrono::system_clock::from_time_t(12345);
    REQUIRE(log_to_str_with_time(tp, "", "[%E]", utc, "") == "[12345]");
    REQUIRE(log_to_str_with_time(tp, "", "[%8E]", utc, "") == "[   12345]");
    REQUIRE(log_to_str_with_time(tp, "", "[%-8E]", utc, "") == "[12345   ]");
    REQUIRE(log_to_str_with_time(tp, "", "[%5!E]", utc, "") == "[12345]");
    REQUIRE(log_to_str_with_time(tp, "", "[%3!E]", utc, "") == "[123]");
}

TEST_CASE("padding_truncate_funcname", "[pattern_formatter]") {
    spdlog::sinks::test_sink_st test_sink;

    const char *pattern = "%v [%5!!]";
    auto formatter = std::unique_ptr<spdlog::formatter>(new spdlog::pattern_formatter(pattern));
    test_sink.set_formatter(std::move(formatter));

    spdlog::details::log_msg msg1{spdlog::source_loc{"ignored", 1, "func"}, "test_logger",
                                  spdlog::level::info, "message"};
    test_sink.log(msg1);
    REQUIRE(test_sink.lines()[0] == "message [ func]");

    spdlog::details::log_msg msg2{spdlog::source_loc{"ignored", 1, "function"}, "test_logger",
                                  spdlog::level::info, "message"};
    test_sink.log(msg2);
    REQUIRE(test_sink.lines()[1] == "message [funct]");
}

TEST_CASE("padding_funcname", "[pattern_formatter]") {
    spdlog::sinks::test_sink_st test_sink;

    const char *pattern = "%v [%10!]";
    auto formatter = std::unique_ptr<spdlog::formatter>(new spdlog::pattern_formatter(pattern));
    test_sink.set_formatter(std::move(formatter));

    spdlog::details::log_msg msg1{spdlog::source_loc{"ignored", 1, "func"}, "test_logger",
                                  spdlog::level::info, "message"};
    test_sink.log(msg1);
    REQUIRE(test_sink.lines()[0] == "message [      func]");

    spdlog::details::log_msg msg2{spdlog::source_loc{"ignored", 1, "func567890123"}, "test_logger",
                                  spdlog::level::info, "message"};
    test_sink.log(msg2);
    REQUIRE(test_sink.lines()[1] == "message [func567890123]");
}

TEST_CASE("clone-default-formatter", "[pattern_formatter]") {
    auto formatter_1 = std::make_shared<spdlog::pattern_formatter>();
    auto formatter_2 = formatter_1->clone();
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "some message");

    memory_buf_t formatted_1;
    memory_buf_t formatted_2;
    formatter_1->format(msg, formatted_1);
    formatter_2->format(msg, formatted_2);

    REQUIRE(to_string_view(formatted_1) == to_string_view(formatted_2));
}

TEST_CASE("clone-default-formatter2", "[pattern_formatter]") {
    auto formatter_1 = std::make_shared<spdlog::pattern_formatter>("%+");
    auto formatter_2 = formatter_1->clone();
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "some message");

    memory_buf_t formatted_1;
    memory_buf_t formatted_2;
    formatter_1->format(msg, formatted_1);
    formatter_2->format(msg, formatted_2);

    REQUIRE(to_string_view(formatted_1) == to_string_view(formatted_2));
}

TEST_CASE("clone-formatter", "[pattern_formatter]") {
    auto formatter_1 = std::make_shared<spdlog::pattern_formatter>("%D %X [%] [%n] %v");
    auto formatter_2 = formatter_1->clone();
    std::string logger_name = "test";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "some message");

    memory_buf_t formatted_1;
    memory_buf_t formatted_2;
    formatter_1->format(msg, formatted_1);
    formatter_2->format(msg, formatted_2);

    REQUIRE(to_string_view(formatted_1) == to_string_view(formatted_2));
}

TEST_CASE("clone-formatter-2", "[pattern_formatter]") {
    using spdlog::pattern_time_type;
    auto formatter_1 = std::make_shared<spdlog::pattern_formatter>(
        "%D %X [%] [%n] %v", pattern_time_type::utc, "xxxxxx\n");
    auto formatter_2 = formatter_1->clone();
    std::string logger_name = "test2";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "some message");

    memory_buf_t formatted_1;
    memory_buf_t formatted_2;
    formatter_1->format(msg, formatted_1);
    formatter_2->format(msg, formatted_2);

    REQUIRE(to_string_view(formatted_1) == to_string_view(formatted_2));
}

class custom_test_flag : public spdlog::custom_flag_formatter {
public:
    explicit custom_test_flag(std::string txt)
        : some_txt{std::move(txt)} {}

    void format(const spdlog::details::log_msg &,
                const std::tm &tm,
                spdlog::memory_buf_t &dest) override {
        if (some_txt == "throw_me") {
            throw spdlog::spdlog_ex("custom_flag_exception_test");
        } else if (some_txt == "time") {
            auto formatted = spdlog::fmt_lib::format("{:d}:{:02d}{:s}", tm.tm_hour % 12, tm.tm_min,
                                                     tm.tm_hour / 12 ? "PM" : "AM");
            dest.append(formatted.data(), formatted.data() + formatted.size());
            return;
        }
        some_txt = std::string(padinfo_.width_, ' ') + some_txt;
        dest.append(some_txt.data(), some_txt.data() + some_txt.size());
    }
    spdlog::details::padding_info get_padding_info() { return padinfo_; }

    std::string some_txt;

    std::unique_ptr<custom_flag_formatter> clone() const override {
        return spdlog::details::make_unique<custom_test_flag>(some_txt);
    }
};
// test clone with custom flag formatters
TEST_CASE("clone-custom_formatter", "[pattern_formatter]") {
    auto formatter_1 = std::make_shared<spdlog::pattern_formatter>();
    formatter_1->add_flag<custom_test_flag>('t', "custom_output").set_pattern("[%n] [%t] %v");
    auto formatter_2 = formatter_1->clone();
    std::string logger_name = "logger-name";
    spdlog::details::log_msg msg(logger_name, spdlog::level::info, "some message");

    memory_buf_t formatted_1;
    memory_buf_t formatted_2;
    formatter_1->format(msg, formatted_1);
    formatter_2->format(msg, formatted_2);

    auto expected = spdlog::fmt_lib::format("[logger-name] [custom_output] some message{}",
                                            spdlog::details::os::default_eol);

    REQUIRE(to_string_view(formatted_1) == expected);
    REQUIRE(to_string_view(formatted_2) == expected);
}

//
// Test source location formatting
//

#ifdef _WIN32
static const char *const test_path = "\\a\\b\\c/myfile.cpp";
#else
static const char *const test_path = "/a/b//myfile.cpp";
#endif

TEST_CASE("short filename formatter-1", "[pattern_formatter]") {
    spdlog::pattern_formatter formatter("%s", spdlog::pattern_time_type::local, "");
    memory_buf_t formatted;
    std::string logger_name = "logger-name";
    spdlog::source_loc source_loc{test_path, 123, "some_func()"};
    spdlog::details::log_msg msg(source_loc, "logger-name", spdlog::level::info, "Hello");
    formatter.format(msg, formatted);

    REQUIRE(to_string_view(formatted) == "myfile.cpp");
}

TEST_CASE("short filename formatter-2", "[pattern_formatter]") {
    spdlog::pattern_formatter formatter("%s:%#", spdlog::pattern_time_type::local, "");
    memory_buf_t formatted;
    std::string logger_name = "logger-name";
    spdlog::source_loc source_loc{"myfile.cpp", 123, "some_func()"};
    spdlog::details::log_msg msg(source_loc, "logger-name", spdlog::level::info, "Hello");
    formatter.format(msg, formatted);

    REQUIRE(to_string_view(formatted) == "myfile.cpp:123");
}

TEST_CASE("short filename formatter-3", "[pattern_formatter]") {
    spdlog::pattern_formatter formatter("%s %v", spdlog::pattern_time_type::local, "");
    memory_buf_t formatted;
    std::string logger_name = "logger-name";
    spdlog::source_loc source_loc{"", 123, "some_func()"};
    spdlog::details::log_msg msg(source_loc, "logger-name", spdlog::level::info, "Hello");
    formatter.format(msg, formatted);

    REQUIRE(to_string_view(formatted) == " Hello");
}

TEST_CASE("full filename formatter", "[pattern_formatter]") {
    spdlog::pattern_formatter formatter("%g", spdlog::pattern_time_type::local, "");
    memory_buf_t formatted;
    std::string logger_name = "logger-name";
    spdlog::source_loc source_loc{test_path, 123, "some_func()"};
    spdlog::details::log_msg msg(source_loc, "logger-name", spdlog::level::info, "Hello");
    formatter.format(msg, formatted);

    REQUIRE(to_string_view(formatted) == test_path);
}

TEST_CASE("custom flags", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->add_flag<custom_test_flag>('t', "custom1")
        .add_flag<custom_test_flag>('u', "custom2")
        .set_pattern("[%n] [%t] [%u] %v");

    memory_buf_t formatted;

    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");
    formatter->format(msg, formatted);
    auto expected = spdlog::fmt_lib::format("[logger-name] [custom1] [custom2] some message{}",
                                            spdlog::details::os::default_eol);

    REQUIRE(to_string_view(formatted) == expected);
}

TEST_CASE("custom flags-padding", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->add_flag<custom_test_flag>('t', "custom1")
        .add_flag<custom_test_flag>('u', "custom2")
        .set_pattern("[%n] [%t] [%5u] %v");

    memory_buf_t formatted;

    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");
    formatter->format(msg, formatted);
    auto expected = spdlog::fmt_lib::format("[logger-name] [custom1] [     custom2] some message{}",
                                            spdlog::details::os::default_eol);

    REQUIRE(to_string_view(formatted) == expected);
}

class payload_flag : public spdlog::custom_flag_formatter {
public:
    void format(const spdlog::details::log_msg &msg,
                const std::tm &,
                spdlog::memory_buf_t &dest) override {
        dest.append(msg.payload.data(), msg.payload.data() + msg.payload.size());
    }

    std::unique_ptr<custom_flag_formatter> clone() const override {
        return spdlog::details::make_unique<payload_flag>();
    }
};

TEST_CASE("custom flag overriding a time flag", "[pattern_formatter]") {
    auto formatter =
        std::make_shared<spdlog::pattern_formatter>(spdlog::pattern_time_type::utc, "");
    formatter->add_flag<payload_flag>('M').set_pattern("%H:%M:%S");
    const auto log_time = spdlog::log_clock::from_time_t(3661);

    spdlog::details::log_msg msg1(log_time, spdlog::source_loc{}, "test", spdlog::level::info,
                                  "first");
    memory_buf_t formatted1;
    formatter->format(msg1, formatted1);
    REQUIRE(to_string_view(formatted1) == "01:first:01");

    // same second: the custom flag must not be served from the time cache
    spdlog::details::log_msg msg2(log_time, spdlog::source_loc{}, "test", spdlog::level::info,
                                  "second");
    memory_buf_t formatted2;
    formatter->format(msg2, formatted2);
    REQUIRE(to_string_view(formatted2) == "01:second:01");
}

TEST_CASE("custom flags-exception", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->add_flag<custom_test_flag>('t', "throw_me")
        .add_flag<custom_test_flag>('u', "custom2")
        .set_pattern("[%n] [%t] [%u] %v");

    memory_buf_t formatted;
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");
    CHECK_THROWS_AS(formatter->format(msg, formatted), spdlog::spdlog_ex);
}

TEST_CASE("override need_localtime", "[pattern_formatter]") {
    auto formatter =
        std::make_shared<spdlog::pattern_formatter>(spdlog::pattern_time_type::local, "\n");
    formatter->add_flag<custom_test_flag>('t', "time").set_pattern("%t> %v");

    {
        memory_buf_t formatted;
        spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                     "some message");
        formatter->format(msg, formatted);
        REQUIRE(to_string_view(formatted) == "0:00AM> some message\n");
    }

    {
        formatter->need_localtime();

        auto now_tm = spdlog::details::os::localtime();
        std::stringstream oss;
        oss << (now_tm.tm_hour % 12) << ":" << std::setfill('0') << std::setw(2) << now_tm.tm_min
            << (now_tm.tm_hour / 12 ? "PM" : "AM") << "> some message\n";

        memory_buf_t formatted;
        spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                     "some message");
        formatter->format(msg, formatted);
        REQUIRE(to_string_view(formatted) == oss.str());
    }
}

#ifndef SPDLOG_NO_TLS
TEST_CASE("mdc context shared with formatters", "[pattern_formatter]") {
    // Use a fresh thread so earlier tests cannot have initialized its MDC.
    bool initially_empty = false;
    bool formatting_keeps_empty = false;
    bool context_created = false;
    std::string explicit_output;
    std::string full_output;
    std::thread worker([&]() {
        initially_empty = !spdlog::mdc::has_context();
        spdlog::pattern_formatter formatter("%+");
        spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                     "some message");
        memory_buf_t formatted;
        formatter.format(msg, formatted);
        formatting_keeps_empty = !spdlog::mdc::has_context();

        spdlog::mdc::put("mdc_key", "mdc_value");
        context_created = spdlog::mdc::has_context();
        formatted.clear();
        formatter.format(msg, formatted);
        full_output.assign(formatted.data(), formatted.size());

        formatter.set_pattern("%&");
        formatted.clear();
        formatter.format(msg, formatted);
        explicit_output.assign(formatted.data(), formatted.size());
    });
    worker.join();

    REQUIRE(initially_empty);
    REQUIRE(formatting_keeps_empty);
    REQUIRE(context_created);
    REQUIRE(full_output.find("mdc_key:mdc_value") != std::string::npos);
    REQUIRE(explicit_output == std::string("mdc_key:mdc_value") + spdlog::details::os::default_eol);
}

TEST_CASE("mdc formatter test-1", "[pattern_formatter]") {
    spdlog::mdc::put("mdc_key_1", "mdc_value_1");
    spdlog::mdc::put("mdc_key_2", "mdc_value_2");

    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->set_pattern("[%n] [%l] [%&] %v");

    memory_buf_t formatted;
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");
    formatter->format(msg, formatted);

    auto expected = spdlog::fmt_lib::format(
        "[logger-name] [info] [mdc_key_1:mdc_value_1 mdc_key_2:mdc_value_2] some message{}",
        spdlog::details::os::default_eol);
    REQUIRE(to_string_view(formatted) == expected);

    SECTION("Tear down") { spdlog::mdc::clear(); }
}

TEST_CASE("mdc formatter value update", "[pattern_formatter]") {
    spdlog::mdc::put("mdc_key_1", "mdc_value_1");
    spdlog::mdc::put("mdc_key_2", "mdc_value_2");

    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->set_pattern("[%n] [%l] [%&] %v");

    memory_buf_t formatted_1;
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");
    formatter->format(msg, formatted_1);

    auto expected = spdlog::fmt_lib::format(
        "[logger-name] [info] [mdc_key_1:mdc_value_1 mdc_key_2:mdc_value_2] some message{}",
        spdlog::details::os::default_eol);

    REQUIRE(to_string_view(formatted_1) == expected);

    spdlog::mdc::put("mdc_key_1", "new_mdc_value_1");
    memory_buf_t formatted_2;
    formatter->format(msg, formatted_2);
    expected = spdlog::fmt_lib::format(
        "[logger-name] [info] [mdc_key_1:new_mdc_value_1 mdc_key_2:mdc_value_2] some message{}",
        spdlog::details::os::default_eol);

    REQUIRE(to_string_view(formatted_2) == expected);

    SECTION("Tear down") { spdlog::mdc::clear(); }
}

TEST_CASE("mdc different threads", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->set_pattern("[%n] [%l] [%&] %v");
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");

    memory_buf_t formatted_2;

    auto lambda_1 = [formatter, msg]() {
        spdlog::mdc::put("mdc_key", "thread_1_id");
        memory_buf_t formatted;
        formatter->format(msg, formatted);

        auto expected =
            spdlog::fmt_lib::format("[logger-name] [info] [mdc_key:thread_1_id] some message{}",
                                    spdlog::details::os::default_eol);

        REQUIRE(to_string_view(formatted) == expected);
    };

    auto lambda_2 = [formatter, msg]() {
        spdlog::mdc::put("mdc_key", "thread_2_id");
        memory_buf_t formatted;
        formatter->format(msg, formatted);

        auto expected =
            spdlog::fmt_lib::format("[logger-name] [info] [mdc_key:thread_2_id] some message{}",
                                    spdlog::details::os::default_eol);

        REQUIRE(to_string_view(formatted) == expected);
    };

    std::thread thread_1(lambda_1);
    std::thread thread_2(lambda_2);

    thread_1.join();
    thread_2.join();

    SECTION("Tear down") { spdlog::mdc::clear(); }
}

TEST_CASE("mdc remove key", "[pattern_formatter]") {
    spdlog::mdc::put("mdc_key_1", "mdc_value_1");
    spdlog::mdc::put("mdc_key_2", "mdc_value_2");
    spdlog::mdc::remove("mdc_key_1");

    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->set_pattern("[%n] [%l] [%&] %v");

    memory_buf_t formatted;
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");
    formatter->format(msg, formatted);

    auto expected =
        spdlog::fmt_lib::format("[logger-name] [info] [mdc_key_2:mdc_value_2] some message{}",
                                spdlog::details::os::default_eol);
    REQUIRE(to_string_view(formatted) == expected);

    SECTION("Tear down") { spdlog::mdc::clear(); }
}

TEST_CASE("mdc empty", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    formatter->set_pattern("[%n] [%l] [%&] %v");

    memory_buf_t formatted;
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");
    formatter->format(msg, formatted);

    auto expected = spdlog::fmt_lib::format("[logger-name] [info] [] some message{}",
                                            spdlog::details::os::default_eol);
    REQUIRE(to_string_view(formatted) == expected);

    SECTION("Tear down") { spdlog::mdc::clear(); }
}

TEST_CASE("mdc context is created lazily", "[pattern_formatter]") {
    auto formatter = std::make_shared<spdlog::pattern_formatter>();
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "some message");

    SECTION("full formatter does not create the context when mdc is unused") {
        bool context_created = true;
        std::thread worker([formatter, msg, &context_created]() {
            memory_buf_t formatted;
            formatter->format(msg, formatted);
            context_created = spdlog::mdc::has_context();
        });
        worker.join();

        REQUIRE_FALSE(context_created);
    }

    SECTION("full formatter renders mdc values set on the same thread") {
        bool context_created = false;
        bool rendered = false;
        std::thread worker([formatter, msg, &context_created, &rendered]() {
            spdlog::mdc::put("mdc_key", "mdc_value");
            spdlog::mdc::get_context()["direct_key"] = "direct_value";
            context_created = spdlog::mdc::has_context();

            memory_buf_t formatted;
            formatter->format(msg, formatted);
            std::string output(to_string_view(formatted).data(), to_string_view(formatted).size());
            rendered =
                output.find("[direct_key:direct_value mdc_key:mdc_value]") != std::string::npos;
        });
        worker.join();

        REQUIRE(context_created);
        REQUIRE(rendered);
    }
}
#endif

// Skip under MSVC iterator debugging because vector() is noexcept yet allocates _Container_proxy.
#if !defined(SPDLOG_NO_EXCEPTIONS) && !(defined(_WIN32) && defined(SPDLOG_SHARED_LIB)) && \
    !(defined(_ITERATOR_DEBUG_LEVEL) && _ITERATOR_DEBUG_LEVEL > 0)
#include <cstdlib>
#include <new>
namespace {
int g_alloc_fail_countdown = -1;

struct alloc_fail_guard {
    explicit alloc_fail_guard(int n) { g_alloc_fail_countdown = n; }
    ~alloc_fail_guard() { g_alloc_fail_countdown = -1; }
};
}  // namespace

void* operator new(std::size_t size) {
    if (g_alloc_fail_countdown == 0) {
        g_alloc_fail_countdown = -1;
        throw std::bad_alloc();
    }
    if (g_alloc_fail_countdown > 0) {
        --g_alloc_fail_countdown;
    }
    if (void* ptr = std::malloc(size ? size : 1)) {
        return ptr;
    }
    throw std::bad_alloc();
}

void operator delete(void* ptr) noexcept { std::free(ptr); }
#if defined(__cpp_sized_deallocation)
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
#endif

TEST_CASE("set_pattern stays usable after bad_alloc during coalescing", "[pattern_formatter]") {
    spdlog::details::log_msg msg(spdlog::source_loc{}, "logger-name", spdlog::level::info,
                                 "message");
    bool saw_bad_alloc = false;
    bool completed = false;
    for (int n = 0; n < 200; ++n) {
        spdlog::pattern_formatter formatter;
        bool caught = false;
        {
            alloc_fail_guard guard(n);
            try {
                formatter.set_pattern("%Y-%m-%d %H:%M:%S %v");
            } catch (const std::bad_alloc&) {
                caught = true;
            }
        }
        if (!caught) {
            completed = true;
            break;
        }
        saw_bad_alloc = true;
        memory_buf_t formatted;
        formatter.format(msg, formatted);
    }
    REQUIRE(saw_bad_alloc);
    REQUIRE(completed);
}
#endif