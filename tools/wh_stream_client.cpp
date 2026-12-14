// SPDX-License-Identifier: MIT
// wh-stream-client: a Qt-free consumer of the WareHound live stream.
// Plain POSIX sockets + the header-only FrameCodec shared with the server.
//
//   wh-stream-client [host] [port] [token]
//   token defaults to $WAREHOUND_STREAM_TOKEN; omit it for an open server.
#include "net/frame_codec.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
volatile std::sig_atomic_t g_stop = 0;

class Socket
{
public:
    explicit Socket(int fd) : m_fd(fd) {}
    ~Socket() { if (m_fd >= 0) ::close(m_fd); }
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;
    int get() const { return m_fd; }

private:
    int m_fd;
};

int connectTo(const char *host, const char *port)
{
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;                   // IPv4 or IPv6
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *res = nullptr;
    if (const int rc = ::getaddrinfo(host, port, &hints, &res); rc != 0) {
        std::fprintf(stderr, "resolve %s: %s\n", host, ::gai_strerror(rc));
        return -1;
    }
    int fd = -1;
    for (addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        if (::connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        ::close(fd);
        fd = -1;
    }
    ::freeaddrinfo(res);
    return fd;
}

bool sendAll(int fd, const std::string &data)
{
    std::size_t off = 0;
    while (off < data.size()) {
        const ssize_t n = ::send(fd, data.data() + off, data.size() - off, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        off += std::size_t(n);
    }
    return true;
}
} // namespace

int main(int argc, char **argv)
{
    const char *host  = argc > 1 ? argv[1] : "127.0.0.1";
    const char *port  = argc > 2 ? argv[2] : "9555";
    const char *token = argc > 3 ? argv[3] : std::getenv("WAREHOUND_STREAM_TOKEN");

    std::signal(SIGINT, [](int) { g_stop = 1; });
    std::signal(SIGPIPE, SIG_IGN);

    Socket sock(connectTo(host, port));
    if (sock.get() < 0) { std::perror("connect"); return 1; }

    wh::net::FrameCodec codec;
    if (token && *token && !sendAll(sock.get(), wh::net::FrameCodec::encode(std::string("AUTH ") + token)))
        return 1;

    char buf[64 * 1024];
    unsigned long frames = 0;
    while (!g_stop) {
        const ssize_t n = ::recv(sock.get(), buf, sizeof buf, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;                         // server closed or error
        codec.feed(std::string_view(buf, std::size_t(n)));
        try {
            while (auto frame = codec.next()) {
                ++frames;
                std::printf("%s\n", frame->c_str());   // one JSON document per line
                std::fflush(stdout);
            }
        } catch (const std::exception &e) {
            std::fprintf(stderr, "protocol error: %s\n", e.what());
            return 2;
        }
    }
    std::fprintf(stderr, "disconnected after %lu frames\n", frames);
    return 0;
}
