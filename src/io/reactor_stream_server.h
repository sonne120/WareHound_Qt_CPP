// SPDX-License-Identifier: MIT
#pragma once

#include "io/reactor.h"
#include "net/jwt.h"
#include "net/stream_publisher.h"

#include <atomic>
#include <memory>
#include <optional>
#include <thread>
#include <unordered_map>

namespace wh::io {

// The same wire protocol as net::StreamServer, written directly on
// non-blocking POSIX sockets and the Reactor (epoll on Linux):
//
//   reactor thread
//     listen fd  --Readable--> accept4() until EAGAIN, TCP_NODELAY
//     client fd  --Readable--> recv() until EAGAIN -> FrameCodec -> AUTH/PING
//                --Writable--> flush pending bytes; Writable interest is on
//                              ONLY while the per-client buffer is non-empty
//   GUI thread
//     publish() -> encode once -> reactor.post(task) -> fan out
class ReactorStreamServer final : public net::IStreamPublisher
{
public:
    struct Options
    {
        std::optional<net::jwt::Verifier> verifier;
        QString     requiredScope   = QStringLiteral("stream:read");
        int         authTimeoutMs   = 5000;
        std::size_t softLimitBytes  = 4 * 1024 * 1024;
        std::size_t hardLimitBytes  = 32 * 1024 * 1024;
    };

    explicit ReactorStreamServer(Options options);
    ~ReactorStreamServer() override;

    QString implementationName() const override;
    bool startListening(const QHostAddress &address, quint16 port, QString *error) override;
    void stopListening() override;
    bool isListening() const override { return m_running.load(); }
    quint16 port() const override { return m_port; }
    void publish(const QList<Packet> &batch) override;
    int clients() const override { return m_clients.load(); }
    quint64 dropped() const override { return m_dropped.load(); }

private:
    struct Conn;
    void threadMain();
    void acceptAll();
    void onClient(int fd, std::uint32_t events);
    void handleMessage(Conn &c, const std::string &msg);
    void queue(Conn &c, const std::string &frame, bool control = false);
    void flush(Conn &c);
    void closeConn(int fd);
    void sendJson(Conn &c, const QJsonObject &o);
    void expireUnauthenticated();

    Options                                    m_options;
    std::unique_ptr<Reactor>                   m_reactor;
    Fd                                         m_listen;
    std::unordered_map<int, std::unique_ptr<Conn>> m_conns;   // reactor thread only
    std::thread                                m_thread;
    std::atomic<bool>                          m_running{false};
    std::atomic<int>                           m_clients{0};
    std::atomic<quint64>                       m_dropped{0};
    quint16                                    m_port = 0;
};

} // namespace wh::io
