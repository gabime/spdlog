//
// Copyright(c) 2015 Gabi Melman.
// Distributed under the MIT License (http://opensource.org/licenses/MIT)
//

#pragma once

#include <cctype>
#include <cstddef>
#include <cstring>
#include <spdlog/common.h>

#if defined(__has_include)
#if __has_include(<version>)
#include <version>
#endif
#endif

#if __cpp_lib_span >= 202002L
#include <span>
#endif

//
// Support for logging binary data as hex
// format flags, any combination of the following:
// {:X} - print in uppercase.
// {:s} - don't separate each byte with space.
// {:p} - don't print the position on each line start.
// {:n} - don't split the output to lines.
// {:a} - show ASCII if :n is not set

//
// Examples:
//
// std::vector<char> v(200, 0x0b);
// logger->info("Some buffer {}", spdlog::to_hex(v));
// char buf[128];
// logger->info("Some buffer {:X}", spdlog::to_hex(std::begin(buf), std::end(buf)));
// logger->info("Some buffer {:X}", spdlog::to_hex(std::begin(buf), std::end(buf), 16));

SPDLOG_NAMESPACE_BEGIN
namespace details {

// Two-character hex lookup tables for byte values 0x00..0xFF:
// table[2 * b] = hex[b >> 4], table[2 * b + 1] = hex[b & 0x0f].
inline const char* hex_pair_table(bool uppercase) SPDLOG_NOEXCEPT {
    static SPDLOG_CONSTEXPR char upper[513] =
        "000102030405060708090A0B0C0D0E0F"
        "101112131415161718191A1B1C1D1E1F"
        "202122232425262728292A2B2C2D2E2F"
        "303132333435363738393A3B3C3D3E3F"
        "404142434445464748494A4B4C4D4E4F"
        "505152535455565758595A5B5C5D5E5F"
        "606162636465666768696A6B6C6D6E6F"
        "707172737475767778797A7B7C7D7E7F"
        "808182838485868788898A8B8C8D8E8F"
        "909192939495969798999A9B9C9D9E9F"
        "A0A1A2A3A4A5A6A7A8A9AAABACADAEAF"
        "B0B1B2B3B4B5B6B7B8B9BABBBCBDBEBF"
        "C0C1C2C3C4C5C6C7C8C9CACBCCCDCECF"
        "D0D1D2D3D4D5D6D7D8D9DADBDCDDDEDF"
        "E0E1E2E3E4E5E6E7E8E9EAEBECEDEEEF"
        "F0F1F2F3F4F5F6F7F8F9FAFBFCFDFEFF";
    static SPDLOG_CONSTEXPR char lower[513] =
        "000102030405060708090a0b0c0d0e0f"
        "101112131415161718191a1b1c1d1e1f"
        "202122232425262728292a2b2c2d2e2f"
        "303132333435363738393a3b3c3d3e3f"
        "404142434445464748494a4b4c4d4e4f"
        "505152535455565758595a5b5c5d5e5f"
        "606162636465666768696a6b6c6d6e6f"
        "707172737475767778797a7b7c7d7e7f"
        "808182838485868788898a8b8c8d8e8f"
        "909192939495969798999a9b9c9d9e9f"
        "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf"
        "b0b1b2b3b4b5b6b7b8b9babbbcbdbebf"
        "c0c1c2c3c4c5c6c7c8c9cacbcccdcecf"
        "d0d1d2d3d4d5d6d7d8d9dadbdcdddedf"
        "e0e1e2e3e4e5e6e7e8e9eaebecedeeef"
        "f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff";
    return uppercase ? upper : lower;
}

// Format a byte offset matching "{:04X}: " into out (caller provides >= sizeof(size_t) * 2 + 2
// bytes). Returns the number of bytes written.
inline std::size_t format_hex_position(char* out, std::size_t pos) SPDLOG_NOEXCEPT {
    if (pos <= 0xFFFFu) {
        const char* pairs = hex_pair_table(true);
        const char* hi = pairs + ((pos >> 8) & 0xFFu) * 2u;
        const char* lo = pairs + (pos & 0xFFu) * 2u;
        out[0] = hi[0];
        out[1] = hi[1];
        out[2] = lo[0];
        out[3] = lo[1];
        out[4] = ':';
        out[5] = ' ';
        return 6;
    }

    static SPDLOG_CONSTEXPR char hex_upper[17] = "0123456789ABCDEF";
    char tmp[sizeof(std::size_t) * 2 + 2];
    char* p = tmp + sizeof(tmp);
    *--p = ' ';
    *--p = ':';
    std::size_t v = pos;
    while (v != 0) {
        *--p = hex_upper[v & 0x0Fu];
        v >>= 4;
    }
    const std::size_t n = static_cast<std::size_t>((tmp + sizeof(tmp)) - p);
    std::memcpy(out, p, n);
    return n;
}

template <typename It>
class dump_info {
public:
    dump_info(It range_begin, It range_end, size_t size_per_line)
        : begin_(range_begin),
          end_(range_end),
          size_per_line_(size_per_line) {}

    // do not use begin() and end() to avoid collision with fmt/ranges
    It get_begin() const { return begin_; }
    It get_end() const { return end_; }
    size_t size_per_line() const { return size_per_line_; }

private:
    It begin_, end_;
    size_t size_per_line_;
};
}  // namespace details

// create a dump_info that wraps the given container
template <typename Container>
inline details::dump_info<typename Container::const_iterator> to_hex(const Container &container,
                                                                     size_t size_per_line = 32) {
    static_assert(sizeof(typename Container::value_type) == 1,
                  "sizeof(Container::value_type) != 1");
    using Iter = typename Container::const_iterator;
    return details::dump_info<Iter>(std::begin(container), std::end(container), size_per_line);
}

#if __cpp_lib_span >= 202002L

template <typename Value, size_t Extent>
inline details::dump_info<typename std::span<Value, Extent>::iterator> to_hex(
    const std::span<Value, Extent> &container, size_t size_per_line = 32) {
    using Container = std::span<Value, Extent>;
    static_assert(sizeof(typename Container::value_type) == 1,
                  "sizeof(Container::value_type) != 1");
    using Iter = typename Container::iterator;
    return details::dump_info<Iter>(std::begin(container), std::end(container), size_per_line);
}

#endif

// create dump_info from ranges
template <typename It>
inline details::dump_info<It> to_hex(const It range_begin,
                                     const It range_end,
                                     size_t size_per_line = 32) {
    return details::dump_info<It>(range_begin, range_end, size_per_line);
}

SPDLOG_NAMESPACE_END

namespace
#ifdef SPDLOG_USE_STD_FORMAT
    std
#else
    fmt
#endif
{

template <typename T>
struct formatter<SPDLOG_NAMESPACE::details::dump_info<T>, char> {
    char delimiter = ' ';
    bool put_newlines = true;
    bool put_delimiters = true;
    bool use_uppercase = false;
    bool put_positions = true;  // position on start of each line
    bool show_ascii = false;

    // parse the format string flags
    template <typename ParseContext>
    SPDLOG_CONSTEXPR_FUNC auto parse(ParseContext &ctx) -> decltype(ctx.begin()) {
        auto it = ctx.begin();
        while (it != ctx.end() && *it != '}') {
            switch (*it) {
                case 'X':
                    use_uppercase = true;
                    break;
                case 's':
                    put_delimiters = false;
                    break;
                case 'p':
                    put_positions = false;
                    break;
                case 'n':
                    put_newlines = false;
                    show_ascii = false;
                    break;
                case 'a':
                    if (put_newlines) {
                        show_ascii = true;
                    }
                    break;
            }

            ++it;
        }
        return it;
    }

    // format the given bytes range as hex
    template <typename FormatContext, typename Container>
    auto format(const SPDLOG_NAMESPACE::details::dump_info<Container> &the_range,
                FormatContext &ctx) const -> decltype(ctx.out()) {
        const char* hex_pairs = SPDLOG_NAMESPACE::details::hex_pair_table(use_uppercase);

#if !defined(SPDLOG_USE_STD_FORMAT) && FMT_VERSION < 60000
        auto inserter = ctx.begin();
#else
        auto inserter = ctx.out();
#endif

        const auto range_begin = the_range.get_begin();
        const auto range_end = the_range.get_end();
        const std::size_t total_n = static_cast<std::size_t>(range_end - range_begin);

        // Direct unbuffered path for tiny single-line inputs (<= 8 bytes without ASCII):
        // avoids 256-byte staging buffer setup and string_view flush overhead on short dumps.
        if (!show_ascii && total_n <= 8u) {
            if (total_n == 0u) {
                return inserter;
            }
            const int size_per_line = static_cast<int>(the_range.size_per_line());
            const std::size_t step =
                size_per_line > 0 ? static_cast<std::size_t>(size_per_line) : 1u;
            if (!put_newlines || total_n <= step) {
                if (put_newlines) {
#ifdef _WIN32
                    *inserter++ = '\r';
#endif
                    *inserter++ = '\n';
                    if (put_positions) {
                        *inserter++ = '0';
                        *inserter++ = '0';
                        *inserter++ = '0';
                        *inserter++ = '0';
                        *inserter++ = ':';
                        *inserter++ = ' ';
                    }
                }
                auto cur = range_begin;
                const auto first_ch = static_cast<unsigned char>(*cur++);
                const char* first_hp = hex_pairs + static_cast<std::size_t>(first_ch) * 2u;
                *inserter++ = first_hp[0];
                *inserter++ = first_hp[1];
                if (put_delimiters) {
                    for (; cur != range_end; ++cur) {
                        const auto ch = static_cast<unsigned char>(*cur);
                        const char* hp = hex_pairs + static_cast<std::size_t>(ch) * 2u;
                        *inserter++ = delimiter;
                        *inserter++ = hp[0];
                        *inserter++ = hp[1];
                    }
                } else {
                    for (; cur != range_end; ++cur) {
                        const auto ch = static_cast<unsigned char>(*cur);
                        const char* hp = hex_pairs + static_cast<std::size_t>(ch) * 2u;
                        *inserter++ = hp[0];
                        *inserter++ = hp[1];
                    }
                }
                return inserter;
            }
        }

        return format_buffered(the_range, ctx, inserter, hex_pairs);
    }

    // put newline(and position header)
    template <typename It>
    void put_newline(It inserter, std::size_t pos) const {
#ifdef _WIN32
        *inserter++ = '\r';
#endif
        *inserter++ = '\n';

        if (put_positions) {
            char pos_buf[sizeof(std::size_t) * 2 + 2];
            const std::size_t n = SPDLOG_NAMESPACE::details::format_hex_position(pos_buf, pos);
            for (std::size_t k = 0; k < n; ++k) {
                *inserter++ = pos_buf[k];
            }
        }
    }

private:
    template <typename FormatContext, typename Container, typename OutputIt>
    OutputIt format_buffered(const SPDLOG_NAMESPACE::details::dump_info<Container>& the_range,
                             FormatContext& ctx,
                             OutputIt inserter,
                             const char* hex_pairs) const {
#if defined(SPDLOG_USE_STD_FORMAT) || FMT_VERSION >= 60000
        SPDLOG_NAMESPACE::fmt_lib::formatter<SPDLOG_NAMESPACE::string_view_t, char> sv_formatter;
#else
        (void)ctx;
#endif

        static SPDLOG_CONSTEXPR std::size_t buf_cap = 256;
        char buf[buf_cap];
        std::size_t buf_len = 0;

        auto flush_buf = [&]() {
            if (buf_len == 0) {
                return;
            }
#if !defined(SPDLOG_USE_STD_FORMAT) && FMT_VERSION < 60000
            for (std::size_t k = 0; k < buf_len; ++k) {
                *inserter++ = buf[k];
            }
#else
            ctx.advance_to(inserter);
            inserter = sv_formatter.format(SPDLOG_NAMESPACE::string_view_t(buf, buf_len), ctx);
#endif
            buf_len = 0;
        };

        auto ensure_space = [&](std::size_t need) {
            if (buf_len + need > buf_cap) {
                flush_buf();
            }
        };

        auto append_newline_pos = [&](std::size_t pos) {
            ensure_space(sizeof(std::size_t) * 2 + 4);
#ifdef _WIN32
            buf[buf_len++] = '\r';
#endif
            buf[buf_len++] = '\n';
            if (put_positions) {
                buf_len += SPDLOG_NAMESPACE::details::format_hex_position(buf + buf_len, pos);
            }
        };

        auto append_hex_range = [&](Container first, Container last) {
            if (first == last) {
                return;
            }
            Container cur = first;
            ensure_space(2);
            const auto first_ch = static_cast<unsigned char>(*cur++);
            const char* first_hp = hex_pairs + static_cast<std::size_t>(first_ch) * 2u;
            buf[buf_len++] = first_hp[0];
            buf[buf_len++] = first_hp[1];

            if (put_delimiters) {
                while (cur != last) {
                    std::size_t avail = (buf_cap - buf_len) / 3u;
                    if (avail == 0) {
                        flush_buf();
                        avail = buf_cap / 3u;
                    }
                    const std::size_t rem = static_cast<std::size_t>(last - cur);
                    const std::size_t chunk = rem < avail ? rem : avail;
                    char* out = buf + buf_len;
                    for (std::size_t k = 0; k < chunk; ++k) {
                        const auto ch = static_cast<unsigned char>(*cur++);
                        const char* hp = hex_pairs + static_cast<std::size_t>(ch) * 2u;
                        out[0] = delimiter;
                        out[1] = hp[0];
                        out[2] = hp[1];
                        out += 3;
                    }
                    buf_len = static_cast<std::size_t>(out - buf);
                }
            } else {
                while (cur != last) {
                    std::size_t avail = (buf_cap - buf_len) / 2u;
                    if (avail == 0) {
                        flush_buf();
                        avail = buf_cap / 2u;
                    }
                    const std::size_t rem = static_cast<std::size_t>(last - cur);
                    const std::size_t chunk = rem < avail ? rem : avail;
                    char* out = buf + buf_len;
                    for (std::size_t k = 0; k < chunk; ++k) {
                        const auto ch = static_cast<unsigned char>(*cur++);
                        const char* hp = hex_pairs + static_cast<std::size_t>(ch) * 2u;
                        out[0] = hp[0];
                        out[1] = hp[1];
                        out += 2;
                    }
                    buf_len = static_cast<std::size_t>(out - buf);
                }
            }
        };

        auto append_ascii_range = [&](Container first, Container last) {
            ensure_space(2);
            buf[buf_len++] = delimiter;
            buf[buf_len++] = delimiter;
            Container cur = first;
            while (cur != last) {
                std::size_t avail = buf_cap - buf_len;
                if (avail == 0) {
                    flush_buf();
                    avail = buf_cap;
                }
                const std::size_t rem = static_cast<std::size_t>(last - cur);
                const std::size_t chunk = rem < avail ? rem : avail;
                char* out = buf + buf_len;
                for (std::size_t k = 0; k < chunk; ++k) {
                    const auto raw = *cur++;
                    const auto pc = static_cast<unsigned char>(raw);
                    *out++ = std::isprint(pc) ? static_cast<char>(raw) : '.';
                }
                buf_len = static_cast<std::size_t>(out - buf);
            }
        };

        const auto range_begin = the_range.get_begin();
        const auto range_end = the_range.get_end();

        if (!put_newlines) {
            append_hex_range(range_begin, range_end);
            flush_buf();
            return inserter;
        }

        const int size_per_line = static_cast<int>(the_range.size_per_line());
        const std::size_t step = size_per_line > 0 ? static_cast<std::size_t>(size_per_line) : 1u;
        auto start_of_line = range_begin;
        auto cur = range_begin;

        while (cur != range_end) {
            const std::size_t rem = static_cast<std::size_t>(range_end - cur);
            const std::size_t line_n = rem < step ? rem : step;
            const auto line_end = cur + static_cast<std::ptrdiff_t>(line_n);

            append_newline_pos(static_cast<std::size_t>(cur - range_begin));
            append_hex_range(cur, line_end);
            start_of_line = cur;
            cur = line_end;

            if (show_ascii && cur != range_end) {
                append_ascii_range(start_of_line, cur);
            }
        }

        if (show_ascii)  // add ascii to last line
        {
            if (range_end - range_begin > size_per_line) {
                const auto blank_num = size_per_line - (range_end - start_of_line);
                if (blank_num > 0) {
                    std::size_t pad_chars =
                        static_cast<std::size_t>(blank_num) * (put_delimiters ? 3u : 2u);
                    while (pad_chars > 0) {
                        std::size_t avail = buf_cap - buf_len;
                        if (avail == 0) {
                            flush_buf();
                            avail = buf_cap;
                        }
                        const std::size_t chunk = pad_chars < avail ? pad_chars : avail;
                        std::memset(buf + buf_len, static_cast<unsigned char>(delimiter), chunk);
                        buf_len += chunk;
                        pad_chars -= chunk;
                    }
                }
            }
            append_ascii_range(start_of_line, range_end);
        }

        flush_buf();
        return inserter;
    }
};
}  // namespace std
