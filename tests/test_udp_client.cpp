#include "includes.h"

#if defined(_WIN32) && !defined(SPDLOG_NO_EXCEPTIONS)
#include <spdlog/details/udp_client-windows.h>

TEST_CASE("udp_client reports invalid Windows address with WSAEINVAL", "[udp_sink]") {
    char expected_buf[512] = {};
    ::FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                     WSAEINVAL, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), expected_buf,
                     sizeof(expected_buf), nullptr);

    ::WSASetLastError(0);
    std::string caught_msg;
    try {
        spdlog::details::udp_client client("not-an-ip", 1234);
        FAIL("Expected spdlog_ex for invalid IPv4 address");
    } catch (const spdlog::spdlog_ex &ex) {
        caught_msg = ex.what();
    }

    REQUIRE(caught_msg == spdlog::fmt_lib::format("udp_sink - error: Invalid address!: {}",
                                                  expected_buf));
}
#endif
