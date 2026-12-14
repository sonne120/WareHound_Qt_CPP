// SPDX-License-Identifier: MIT
#pragma once

#include "net/jwt.h"
#include "net/stream_publisher.h"
#include "packet/packet.h"

#include <QList>
#include <QLoggingCategory>
#include <QTcpServer>
#include <QThread>
#include <atomic>
#include <memory>
#include <optional>

Q_DECLARE_LOGGING_CATEGORY(lcStream)

namespace wh::net {

class IoWorker;

class StreamServer : public QTcpServer, public IStreamPublisher
{
    Q_OBJECT
public:
    struct Options
    {
        int threads = 2;
        std::optional<jwt::Verifier> verifier;
        QString requiredScope = QStringLiteral("stream:read");
        int authTimeoutMs = 5000;
        qint64 softLimitBytes = 4 * 1024 * 1024;
        qint64 hardLimitBytes = 32 * 1024 * 1024;
    };

    explicit StreamServer(Options options, QObject *parent = nullptr);
    ~StreamServer() override;

    bool start(const QHostAddress &address, quint16 port);
    void stop();

    int clientCount() const { return m_clients.load(); }
    quint64 droppedFrames() const { return m_dropped.load(); }

    void publish(const QList<Packet> &batch) override;

    static QByteArray encodeBatch(const QList<Packet> &batch);

    QString implementationName() const override { return QStringLiteral("Qt sockets, %1 I/O threads").arg(m_threads.size()); }
    bool startListening(const QHostAddress &a, quint16 p, QString *error) override
    {
        const bool ok = start(a, p);
        if (!ok && error) *error = errorString();
        return ok;
    }
    void stopListening() override { stop(); }
    bool isListening() const override { return QTcpServer::isListening(); }
    quint16 port() const override { return serverPort(); }
    int clients() const override { return clientCount(); }
    quint64 dropped() const override { return droppedFrames(); }

signals:
    void clientCountChanged(int count);

protected:
    void incomingConnection(qintptr fd) override;

private:
    Options                 m_options;
    QList<QThread *>        m_threads;
    QList<IoWorker *>       m_workers;
    qsizetype               m_next = 0;
    std::atomic<int>        m_clients{0};
    std::atomic<quint64>    m_dropped{0};

    friend class IoWorker;
    friend class Session;
};

}
