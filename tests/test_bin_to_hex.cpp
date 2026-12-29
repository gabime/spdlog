#include "includes.h"
#include "test_sink.h"
#include "spdlog/fmt/bin_to_hex.h"

TEST_CASE("to_hex", "[to_hex]") {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("oss", oss_sink);

    std::vector<unsigned char> v{9, 0xa, 0xb, 0xc, 0xff, 0xff};
    oss_logger.info("{}", spdlog::to_hex(v));

    auto output = oss.str();
    REQUIRE(ends_with(output,
                      "0000: 09 0a 0b 0c ff ff" + std::string(spdlog::details::os::default_eol)));
}

TEST_CASE("to_hex_upper", "[to_hex]") {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("oss", oss_sink);

    std::vector<unsigned char> v{9, 0xa, 0xb, 0xc, 0xff, 0xff};
    oss_logger.info("{:X}", spdlog::to_hex(v));

    auto output = oss.str();
    REQUIRE(ends_with(output,
                      "0000: 09 0A 0B 0C FF FF" + std::string(spdlog::details::os::default_eol)));
}

TEST_CASE("to_hex_no_delimiter", "[to_hex]") {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("oss", oss_sink);

    std::vector<unsigned char> v{9, 0xa, 0xb, 0xc, 0xff, 0xff};
    oss_logger.info("{:sX}", spdlog::to_hex(v));

    auto output = oss.str();
    REQUIRE(
        ends_with(output, "0000: 090A0B0CFFFF" + std::string(spdlog::details::os::default_eol)));
}

TEST_CASE("to_hex_show_ascii", "[to_hex]") {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("oss", oss_sink);

    std::vector<unsigned char> v{9, 0xa, 0xb, 0x41, 0xc, 0x4b, 0xff, 0xff};
    oss_logger.info("{:Xsa}", spdlog::to_hex(v, 8));

    REQUIRE(ends_with(oss.str(), "0000: 090A0B410C4BFFFF  ...A.K.." +
                                     std::string(spdlog::details::os::default_eol)));
}

TEST_CASE("to_hex_different_size_per_line", "[to_hex]") {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("oss", oss_sink);

    std::vector<unsigned char> v{9, 0xa, 0xb, 0x41, 0xc, 0x4b, 0xff, 0xff};

    oss_logger.info("{:Xsa}", spdlog::to_hex(v, 10));
    REQUIRE(ends_with(oss.str(), "0000: 090A0B410C4BFFFF  ...A.K.." +
                                     std::string(spdlog::details::os::default_eol)));

    oss_logger.info("{:Xs}", spdlog::to_hex(v, 10));
    REQUIRE(ends_with(oss.str(),
                      "0000: 090A0B410C4BFFFF" + std::string(spdlog::details::os::default_eol)));

    oss_logger.info("{:Xsa}", spdlog::to_hex(v, 6));
    REQUIRE(ends_with(
        oss.str(), "0000: 090A0B410C4B  ...A.K" + std::string(spdlog::details::os::default_eol) +
                       "0006: FFFF          .." + std::string(spdlog::details::os::default_eol)));

    oss_logger.info("{:Xs}", spdlog::to_hex(v, 6));
    REQUIRE(ends_with(oss.str(), "0000: 090A0B410C4B" +
                                     std::string(spdlog::details::os::default_eol) + "0006: FFFF" +
                                     std::string(spdlog::details::os::default_eol)));
}

TEST_CASE("to_hex_no_ascii", "[to_hex]") {
    std::ostringstream oss;
    auto oss_sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    spdlog::logger oss_logger("oss", oss_sink);

    std::vector<unsigned char> v{9, 0xa, 0xb, 0x41, 0xc, 0x4b, 0xff, 0xff};
    oss_logger.info("{:Xs}", spdlog::to_hex(v, 8));

    REQUIRE(ends_with(oss.str(),
                      "0000: 090A0B410C4BFFFF" + std::string(spdlog::details::os::default_eol)));

    oss_logger.info("{:Xsna}", spdlog::to_hex(v, 8));

    REQUIRE(
        ends_with(oss.str(), "090A0B410C4BFFFF" + std::string(spdlog::details::os::default_eol)));
}

TEST_CASE("to_hex_all_byte_values_and_case", "[to_hex]") {
    std::vector<unsigned char> all(256);
    for (size_t i = 0; i < 256; ++i) {
        all[i] = static_cast<unsigned char>(i);
    }

    const char* lower_digits = "0123456789abcdef";
    const char* upper_digits = "0123456789ABCDEF";
    std::string expected_lower;
    std::string expected_upper;
    std::string expected_delim;
    for (size_t i = 0; i < 256; ++i) {
        if (i != 0) {
            expected_delim.push_back(' ');
        }
        expected_lower.push_back(lower_digits[(i >> 4) & 0x0f]);
        expected_lower.push_back(lower_digits[i & 0x0f]);
        expected_upper.push_back(upper_digits[(i >> 4) & 0x0f]);
        expected_upper.push_back(upper_digits[i & 0x0f]);
        expected_delim.push_back(lower_digits[(i >> 4) & 0x0f]);
        expected_delim.push_back(lower_digits[i & 0x0f]);
    }

    REQUIRE(spdlog::fmt_lib::format("{:ns}", spdlog::to_hex(all)) == expected_lower);
    REQUIRE(spdlog::fmt_lib::format("{:Xns}", spdlog::to_hex(all)) == expected_upper);
    REQUIRE(spdlog::fmt_lib::format("{:n}", spdlog::to_hex(all)) == expected_delim);
}

TEST_CASE("to_hex_chunk_boundaries_and_ascii_padding", "[to_hex]") {
    const std::string eol(spdlog::details::os::default_eol);

    // Small inputs exercising direct fast path (<= 8 B) and buffered path (> 8 B)
    std::vector<unsigned char> tiny{0x01, 0x23, 0xab, 0xcd};
    REQUIRE(spdlog::fmt_lib::format("{:ns}", spdlog::to_hex(tiny)) == "0123abcd");
    REQUIRE(spdlog::fmt_lib::format("{:n}", spdlog::to_hex(tiny)) == "01 23 ab cd");
    REQUIRE(spdlog::fmt_lib::format("{:p}", spdlog::to_hex(tiny)) == eol + "01 23 ab cd");

    std::vector<unsigned char> nine{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09};
    REQUIRE(spdlog::fmt_lib::format("{:ns}", spdlog::to_hex(nine)) == "010203040506070809");
    REQUIRE(spdlog::fmt_lib::format("{:n}", spdlog::to_hex(nine)) == "01 02 03 04 05 06 07 08 09");
    REQUIRE(spdlog::fmt_lib::format("{}", spdlog::to_hex(nine)) ==
            eol + "0000: 01 02 03 04 05 06 07 08 09");

    // Empty input without ascii
    std::vector<unsigned char> empty;
    REQUIRE(spdlog::fmt_lib::format("{}", spdlog::to_hex(empty)).empty());
    REQUIRE(spdlog::fmt_lib::format("{:n}", spdlog::to_hex(empty)).empty());

    // Zero size_per_line falls back to 1 byte per line (matching existing behavior)
    std::vector<unsigned char> two{0x41, 0x42};
    REQUIRE(spdlog::fmt_lib::format("{}", spdlog::to_hex(two, 0)) ==
            eol + "0000: 41" + eol + "0001: 42");

    // Multi-line delimited ASCII padding (3 spaces per missing byte) and long blank pad (> 256 B)
    std::vector<unsigned char> v(130, 0x41);
    const std::string out_delim = spdlog::fmt_lib::format("{:a}", spdlog::to_hex(v, 128));
    const std::string expected_line1 = eol + "0000: " + [&]() {
        std::string s;
        for (int i = 0; i < 128; ++i) {
            if (i != 0) s += ' ';
            s += "41";
        }
        return s;
    }() + "  " + std::string(128, 'A');
    const std::string expected_line2 = eol + "0080: 41 41" + std::string(126 * 3, ' ') + "  AA";
    REQUIRE(out_delim == expected_line1 + expected_line2);

    // Multi-line undelimited ASCII padding (2 spaces per missing byte)
    const std::string out_nodelim = spdlog::fmt_lib::format("{:sa}", spdlog::to_hex(v, 128));
    const std::string expected_nd1 = eol + "0000: " + [&]() {
        std::string s;
        for (int i = 0; i < 128; ++i) s += "41";
        return s;
    }() + "  " + std::string(128, 'A');
    const std::string expected_nd2 = eol + "0080: 4141" + std::string(126 * 2, ' ') + "  AA";
    REQUIRE(out_nodelim == expected_nd1 + expected_nd2);
}

TEST_CASE("to_hex_large_position_header", "[to_hex]") {
    const std::string eol(spdlog::details::os::default_eol);
    // Exceeds 0xFFFF with hex digits >= 8 ('9', 'A', 'F') in the 5-digit offset header
    std::vector<unsigned char> big(0x10100, 0x5a);
    const std::string out = spdlog::fmt_lib::format("{}", spdlog::to_hex(big, 16));
    REQUIRE(out.find(eol + "0000: 5a 5a") == 0);
    REQUIRE(out.find(eol + "FFF0: 5a 5a") != std::string::npos);
    REQUIRE(out.find(eol + "10000: 5a 5a") != std::string::npos);
    REQUIRE(out.find(eol + "100A0: 5a 5a") != std::string::npos);
    REQUIRE(out.find(eol + "100F0: 5a 5a") != std::string::npos);
}

TEST_CASE("to_hex_direct_char_buffer_iterator", "[to_hex]") {
    const std::string eol(spdlog::details::os::default_eol);
    // Large enough to trigger multiple 256-byte staging buffer flushes via bulk flush path
    std::vector<unsigned char> v(160, 0x2f);
    char raw_buf[1024] = {};
    auto res =
        spdlog::fmt_lib::format_to_n(raw_buf, sizeof(raw_buf), "{:Xs}", spdlog::to_hex(v, 16));
    std::string expected;
    std::string row16;
    for (int i = 0; i < 16; ++i) {
        row16 += "2F";
    }
    const char* hex = "0123456789ABCDEF";
    for (size_t row = 0; row < 10; ++row) {
        expected += eol;
        expected += "00";
        expected.push_back(hex[row]);
        expected += "0: ";
        expected += row16;
    }
    REQUIRE(static_cast<size_t>(res.size) == expected.size());
    REQUIRE(std::string(raw_buf, static_cast<size_t>(res.size)) == expected);
}
