#include "includes.h"

#ifndef _WIN32
#include <spdlog/details/tcp_client.h>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

struct fd_guard {
    explicit fd_guard(int value) : fd(value) {}
    ~fd_guard() {
        if (fd >= 0) ::close(fd);
    }
    int fd;
};

struct fd_limit_guard {
    rlimit original{};
    bool changed = false;

    fd_limit_guard() {
        if (::getrlimit(RLIMIT_NOFILE, &original) == 0 && original.rlim_cur <= FD_SETSIZE &&
            original.rlim_max > FD_SETSIZE) {
            auto raised = original;
            raised.rlim_cur = FD_SETSIZE + 1;
            changed = ::setrlimit(RLIMIT_NOFILE, &raised) == 0;
        }
    }

    ~fd_limit_guard() {
        if (changed) ::setrlimit(RLIMIT_NOFILE, &original);
    }
};

TEST_CASE("tcp_client timeout supports high file descriptors", "[tcp_sink]") {
    fd_limit_guard limit;
    fd_guard listener(::socket(AF_INET, SOCK_STREAM, 0));
    REQUIRE(listener.fd >= 0);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    REQUIRE(::bind(listener.fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0);
    REQUIRE(::listen(listener.fd, 1) == 0);

    socklen_t addr_len = sizeof(addr);
    REQUIRE(::getsockname(listener.fd, reinterpret_cast<sockaddr *>(&addr), &addr_len) == 0);

    fd_guard socket_fd(::socket(AF_INET, SOCK_STREAM, 0));
    REQUIRE(socket_fd.fd >= 0);
    fd_guard high_fd(::fcntl(socket_fd.fd, F_DUPFD, FD_SETSIZE));
    if (high_fd.fd < 0) {
        WARN("file descriptor limit is too low for the high-fd test");
        return;
    }

    spdlog::details::tcp_client client;
    REQUIRE(client.connect_socket_with_timeout(
                high_fd.fd, reinterpret_cast<sockaddr *>(&addr), addr_len, 1000) == 0);
}
#else
#include <spdlog/details/tcp_client-windows.h>

struct socket_guard {
    explicit socket_guard(SOCKET value)
        : fd(value) {}
    ~socket_guard() {
        if (fd != INVALID_SOCKET) ::closesocket(fd);
    }
    SOCKET fd;
};

TEST_CASE("tcp_client timeout reports refused Windows connections", "[tcp_sink]") {
    spdlog::details::tcp_client client;
    socket_guard bound(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(bound.fd != INVALID_SOCKET);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(::bind(bound.fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0);
    int addr_len = sizeof(addr);
    REQUIRE(::getsockname(bound.fd, reinterpret_cast<sockaddr *>(&addr), &addr_len) == 0);

    socket_guard outbound(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(outbound.fd != INVALID_SOCKET);
    timeval timeout{3, 0};
    auto result = client.connect_socket_with_timeout(
        outbound.fd, reinterpret_cast<sockaddr *>(&addr), addr_len, timeout);
    auto error = ::WSAGetLastError();
    REQUIRE(result == SOCKET_ERROR);
    REQUIRE(error == WSAECONNREFUSED);
}

TEST_CASE("tcp_client timeout connects to Windows listeners", "[tcp_sink]") {
    spdlog::details::tcp_client client;
    socket_guard listener(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(listener.fd != INVALID_SOCKET);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(::bind(listener.fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0);
    REQUIRE(::listen(listener.fd, 1) == 0);
    int addr_len = sizeof(addr);
    REQUIRE(::getsockname(listener.fd, reinterpret_cast<sockaddr *>(&addr), &addr_len) == 0);

    socket_guard outbound(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(outbound.fd != INVALID_SOCKET);
    timeval timeout{3, 0};
    REQUIRE(client.connect_socket_with_timeout(outbound.fd, reinterpret_cast<sockaddr *>(&addr),
                                               addr_len, timeout) == 0);
}

#ifndef SPDLOG_NO_EXCEPTIONS
TEST_CASE("tcp_client falls back to numeric code when FormatMessageA fails", "[tcp_sink]") {
    struct testable_tcp_client : spdlog::details::tcp_client {
        using spdlog::details::tcp_client::throw_winsock_error_;
    };

    constexpr int unknown_error = 0x20000000;  // customer-defined bit; absent from system table
    try {
        testable_tcp_client::throw_winsock_error_("connect failed", unknown_error);
        FAIL("expected spdlog_ex");
    } catch (const spdlog::spdlog_ex &ex) {
        REQUIRE(std::string(ex.what()) == "tcp_sink - connect failed: error 536870912");
    }

    try {
        testable_tcp_client::throw_winsock_error_("connect failed", WSAECONNREFUSED);
        FAIL("expected spdlog_ex");
    } catch (const spdlog::spdlog_ex &ex) {
        const std::string what = ex.what();
        REQUIRE(what.find("tcp_sink - connect failed: ") == 0);
        REQUIRE(what.size() > std::string("tcp_sink - connect failed: ").size());
        REQUIRE(what.find("error " + std::to_string(WSAECONNREFUSED)) == std::string::npos);
    }
}
#endif
#endif
