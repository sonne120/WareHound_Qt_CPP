// SPDX-License-Identifier: MIT
#include "reactor_stream_server.h"

#include "net/frame_codec.h"
#include "net/stream_server.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#  define MSG_NOSIGNAL 0        // macOS: SO_NOSIGPIPE is set per socket instead
#endif

namespace wh::io {

using Clock = std::chrono::steady_clock;

struct ReactorStreamServer::Conn
{
    Fd                 fd;
    net::FrameCodec    codec{64 * 1024};
    std::string        out;              // bytes not yet accepted by the kernel
    bool               authenticated = false;
    bool               wantWrite     = false;
    Clock::time_point  authDeadline;
};

namespace {

void setNonBlocking(int fd)
{
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    const int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}

std::string frameOf(const QByteArray &payload)
{
    return net::FrameCodec::encode({payload.constData(), std::size_t(payload.size())});
}

} // namespace

ReactorStreamServer::ReactorStreamServer(Options options) : m_options(std::move(options)) {}

ReactorStreamServer::~ReactorStreamServer() { stopListening(); }

QString ReactorStreamServer::implementationName() const
{
    return QStringLiteral("POSIX sockets on %1 reactor")
        .arg(QString::fromLatin1(Reactor::name(Reactor::availableBackends().front())));
}

bool ReactorStreamServer::startListening(const QHostAddress &address, quint16 port, QString *error)
{
    if (m_running.load()) return true;
    auto fail = [&](const char *what) {
        if (error) *error = QStringLiteral("%1: %2").arg(QLatin1String(what), QString::fromLocal8Bit(std::strerror(errno)));
        m_listen.reset();
        return false;
    };

    m_listen.reset(::socket(AF_INET, SOCK_STREAM, 0));
    if (!m_listen.valid()) return fail("socket");
    setNonBlocking(m_listen.get());
    const int one = 1;
    ::setsockopt(m_listen.get(), SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port   = htons(port);
    sa.sin_addr.s_addr = address == QHostAddress::Any || address == QHostAddress::AnyIPv4
                             ? htonl(INADDR_ANY) : htonl(address.toIPv4Address());
    if (::bind(m_listen.get(), reinterpret_cast<sockaddr *>(&sa), sizeof sa) < 0) return fail("bind");
    if (::listen(m_listen.get(), SOMAXCONN) < 0) return fail("listen");

    socklen_t len = sizeof sa;
    ::getsockname(m_listen.get(), reinterpret_cast<sockaddr *>(&sa), &len);
    m_port = ntohs(sa.sin_port);

    m_reactor = std::make_unique<Reactor>();
    m_reactor->add(m_listen.get(), Event::Readable, [this](std::uint32_t) { acceptAll(); });
    m_running.store(true);
    m_thread = std::thread(&ReactorStreamServer::threadMain, this);
    return true;
}

void ReactorStreamServer::stopListening()
{
    if (!m_running.exchange(false)) return;
    m_reactor->stop();
    if (m_thread.joinable()) m_thread.join();
    m_conns.clear();                      // ~Fd closes every client socket
    m_clients.store(0);
    m_reactor.reset();
    m_listen.reset();
    m_port = 0;
}

void ReactorStreamServer::threadMain()
{
    while (!m_reactor->stopRequested()) {
        m_reactor->poll(std::chrono::milliseconds(250));
        expireUnauthenticated();
    }
}

void ReactorStreamServer::acceptAll()
{
    for (;;) {
        const int c = ::accept(m_listen.get(), nullptr, nullptr);
        if (c < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            if (errno == EINTR || errno == ECONNABORTED) continue;
            return;                                         // EMFILE etc: try again on next wake-up
        }
        setNonBlocking(c);
        const int one = 1;
        ::setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);

        auto conn = std::make_unique<Conn>();
        conn->fd.reset(c);
        conn->authenticated = !m_options.verifier;
        conn->authDeadline  = Clock::now() + std::chrono::milliseconds(m_options.authTimeoutMs);
        Conn &ref = *conn;
        m_conns.emplace(c, std::move(conn));
        m_clients.fetch_add(1);
        m_reactor->add(c, Event::Readable, [this, c](std::uint32_t ev) { onClient(c, ev); });

        sendJson(ref, {{QStringLiteral("type"), QStringLiteral("hello")},
                       {QStringLiteral("server"), QStringLiteral("WareHound")},
                       {QStringLiteral("auth"), !ref.authenticated}});
    }
}

void ReactorStreamServer::onClient(int fd, std::uint32_t events)
{
    auto it = m_conns.find(fd);
    if (it == m_conns.end()) return;
    Conn &c = *it->second;

    if (events & Event::Error) { closeConn(fd); return; }
    if (events & Event::Writable) { flush(c); if (!m_conns.count(fd)) return; }

    if (events & (Event::Readable | Event::Hangup)) {
        char buf[16 * 1024];
        for (;;) {
            const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
            if (n > 0) { c.codec.feed({buf, std::size_t(n)}); continue; }
            if (n == 0) { closeConn(fd); return; }         // orderly shutdown
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            if (errno == EINTR) continue;
            closeConn(fd);
            return;
        }
        try {
            while (auto msg = c.codec.next()) {
                handleMessage(c, *msg);
                if (!m_conns.count(fd)) return;            // handler closed the connection
            }
        } catch (const std::length_error &) {
            closeConn(fd);                                 // oversized frame = protocol violation
        }
    }
}

void ReactorStreamServer::handleMessage(Conn &c, const std::string &msg)
{
    if (msg == "PING") { queue(c, frameOf("PONG"), true); return; }
    if (msg.rfind("AUTH ", 0) == 0 && m_options.verifier) {
        const auto r = m_options.verifier->verify(QByteArray::fromStdString(msg.substr(5)));
        QString why;
        if (const QString *err = std::get_if<QString>(&r)) why = *err;
        else if (!m_options.requiredScope.isEmpty()
                 && !std::get<net::jwt::Principal>(r).scopes.contains(m_options.requiredScope))
            why = QStringLiteral("insufficient scope");
        if (!why.isEmpty()) {
            sendJson(c, {{QStringLiteral("type"), QStringLiteral("error")}, {QStringLiteral("message"), why}});
            flush(c);
            closeConn(c.fd.get());
            return;
        }
        c.authenticated = true;
        sendJson(c, {{QStringLiteral("type"), QStringLiteral("authenticated")},
                     {QStringLiteral("subject"), std::get<net::jwt::Principal>(r).subject}});
        return;
    }
    if (!c.authenticated) {
        sendJson(c, {{QStringLiteral("type"), QStringLiteral("error")},
                     {QStringLiteral("message"), QStringLiteral("authentication required")}});
        flush(c);
        closeConn(c.fd.get());
    }
}

void ReactorStreamServer::sendJson(Conn &c, const QJsonObject &o)
{
    queue(c, frameOf(QJsonDocument(o).toJson(QJsonDocument::Compact)), true);
}

void ReactorStreamServer::queue(Conn &c, const std::string &frame, bool control)
{
    if (!control) {
        if (!c.authenticated) return;
        if (c.out.size() > m_options.hardLimitBytes) { closeConn(c.fd.get()); return; }
        if (c.out.size() > m_options.softLimitBytes) { m_dropped.fetch_add(1); return; }
    }
    c.out += frame;
    flush(c);
}

void ReactorStreamServer::flush(Conn &c)
{
    const int fd = c.fd.get();
    while (!c.out.empty()) {
        const ssize_t w = ::send(fd, c.out.data(), c.out.size(), MSG_NOSIGNAL);
        if (w > 0) { c.out.erase(0, std::size_t(w)); continue; }
        if (w < 0 && errno == EINTR) continue;
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (!c.wantWrite) { m_reactor->modify(fd, Event::Readable | Event::Writable); c.wantWrite = true; }
            return;
        }
        closeConn(fd);
        return;
    }
    if (c.wantWrite) { m_reactor->modify(fd, Event::Readable); c.wantWrite = false; }
}

void ReactorStreamServer::closeConn(int fd)
{
    m_reactor->remove(fd);
    if (m_conns.erase(fd)) m_clients.fetch_sub(1);
}

void ReactorStreamServer::expireUnauthenticated()
{
    if (!m_options.verifier) return;
    const auto now = Clock::now();
    std::vector<int> expired;
    for (const auto &[fd, c] : m_conns)
        if (!c->authenticated && now > c->authDeadline) expired.push_back(fd);
    for (int fd : expired) closeConn(fd);
}

void ReactorStreamServer::publish(const QList<Packet> &batch)
{
    if (!m_running.load() || batch.isEmpty() || m_clients.load() == 0) return;
    const QByteArray frame = net::StreamServer::encodeBatch(batch);     // serialise on the GUI thread, once
    auto shared = std::make_shared<const std::string>(frame.constData(), std::size_t(frame.size()));
    m_reactor->post([this, shared] {
        std::vector<int> fds;
        fds.reserve(m_conns.size());
        for (const auto &[fd, c] : m_conns) fds.push_back(fd);
        for (int fd : fds)
            if (auto it = m_conns.find(fd); it != m_conns.end()) queue(*it->second, *shared);
    });
}

} // namespace wh::io
