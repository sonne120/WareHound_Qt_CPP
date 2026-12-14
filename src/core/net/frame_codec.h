// SPDX-License-Identifier: MIT
// Length-prefixed framing: [uint32 big-endian length][payload].
// Pure C++17, no Qt: shared by the Qt stream server, the tests and any
// non-Qt client (Swift, .NET, Python) that wants to consume the stream.
#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace wh::net {

class FrameCodec
{
public:
    static constexpr std::size_t kHeader = 4;

    // Default fits big packet batches (clients); servers pass 64 KiB for inbound control frames.
    explicit FrameCodec(std::uint32_t maxPayload = 16u << 20) : m_max(maxPayload) {}

    static std::string encode(std::string_view payload)
    {
        const auto n = static_cast<std::uint32_t>(payload.size());
        std::string out;
        out.reserve(kHeader + n);
        out.push_back(char(n >> 24));
        out.push_back(char(n >> 16));
        out.push_back(char(n >> 8));
        out.push_back(char(n));
        out.append(payload);
        return out;
    }

    void feed(std::string_view bytes) { m_buf.append(bytes); }

    // nullopt: need more bytes. Throws std::length_error on an oversized
    // frame - the caller must drop the connection (protects against OOM).
    std::optional<std::string> next()
    {
        const std::size_t avail = m_buf.size() - m_pos;
        if (avail < kHeader) { compact(); return std::nullopt; }

        const auto *p = reinterpret_cast<const unsigned char *>(m_buf.data() + m_pos);
        const std::uint32_t n = (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16)
                              | (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]);
        if (n > m_max) throw std::length_error("frame too large");
        if (avail < kHeader + n) { compact(); return std::nullopt; }

        std::string payload = m_buf.substr(m_pos + kHeader, n);
        m_pos += kHeader + n;
        return payload;
    }

    std::size_t buffered() const { return m_buf.size() - m_pos; }

private:
    void compact()
    {
        if (m_pos == 0) return;
        m_buf.erase(0, m_pos);
        m_pos = 0;
    }

    std::string   m_buf;
    std::size_t   m_pos = 0;
    std::uint32_t m_max;
};

} // namespace wh::net
