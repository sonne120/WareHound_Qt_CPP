// SPDX-License-Identifier: MIT
#include "stream_server.h"

#include "net/frame_codec.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QTcpSocket>
#include <QTimer>

Q_LOGGING_CATEGORY(lcStream, "warehound.stream")

namespace wh::net {

// ---- Session: one client, lives in exactly one IoWorker thread ----------
class Session : public QObject
{
    Q_OBJECT
public:
    Session(qintptr fd, StreamServer *server, QObject *parent)
        : QObject(parent), m_server(server), m_authenticated(!server->m_options.verifier)
    {
        if (!m_sock.setSocketDescriptor(fd)) { deleteLater(); return; }
        m_sock.setSocketOption(QAbstractSocket::LowDelayOption, 1);
        m_sock.setSocketOption(QAbstractSocket::KeepAliveOption, 1);

        connect(&m_sock, &QTcpSocket::readyRead, this, &Session::onReadyRead);
        connect(&m_sock, &QTcpSocket::disconnected, this, &QObject::deleteLater);

        if (!m_authenticated) {
            m_authTimer.setSingleShot(true);
            connect(&m_authTimer, &QTimer::timeout, this, [this] {
                sendJson({{QStringLiteral("type"), QStringLiteral("error")},
                          {QStringLiteral("message"), QStringLiteral("authentication timeout")}});
                m_sock.disconnectFromHost();
            });
            m_authTimer.start(server->m_options.authTimeoutMs);
        }
        sendJson({{QStringLiteral("type"), QStringLiteral("hello")},
                  {QStringLiteral("server"), QStringLiteral("WareHound")},
                  {QStringLiteral("auth"), !m_authenticated}});
        qCInfo(lcStream) << "client connected" << m_sock.peerAddress().toString();
    }

    bool isAuthenticated() const { return m_authenticated; }

    void sendFrame(const QByteArray &frame)
    {
        if (!m_authenticated || m_sock.state() != QAbstractSocket::ConnectedState) return;
        const qint64 queued = m_sock.bytesToWrite();
        if (queued > m_server->m_options.hardLimitBytes) {         // hopelessly slow consumer
            qCWarning(lcStream) << "client too slow, disconnecting" << m_sock.peerAddress().toString();
            m_sock.abort();
            return;
        }
        if (queued > m_server->m_options.softLimitBytes) {         // backpressure: drop, don't buffer
            m_server->m_dropped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        m_sock.write(frame);
    }

private:
    void onReadyRead()
    {
        const QByteArray chunk = m_sock.readAll();
        m_codec.feed({chunk.constData(), std::size_t(chunk.size())});
        try {
            while (auto f = m_codec.next()) handle(QByteArray::fromStdString(*f));
        } catch (const std::exception &e) {
            qCWarning(lcStream) << "protocol violation:" << e.what();
            m_sock.abort();
        }
    }

    void handle(const QByteArray &msg)
    {
        if (msg == "PING") { writeRaw("PONG"); return; }
        if (msg.startsWith("AUTH ") && m_server->m_options.verifier) {
            const auto result = m_server->m_options.verifier->verify(msg.mid(5));
            if (const QString *err = std::get_if<QString>(&result)) return deny(*err);
            const jwt::Principal &p = std::get<jwt::Principal>(result);
            if (!m_server->m_options.requiredScope.isEmpty() && !p.scopes.contains(m_server->m_options.requiredScope))
                return deny(QStringLiteral("insufficient scope"));
            m_authenticated = true;
            m_authTimer.stop();
            sendJson({{QStringLiteral("type"), QStringLiteral("authenticated")},
                      {QStringLiteral("subject"), p.subject}});
            return;
        }
        if (!m_authenticated) return deny(QStringLiteral("authentication required"));
    }

    void deny(const QString &why)
    {
        sendJson({{QStringLiteral("type"), QStringLiteral("error")}, {QStringLiteral("message"), why}});
        m_sock.disconnectFromHost();                    // flushes the error first
    }

    void sendJson(const QJsonObject &o) { writeRaw(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
    void writeRaw(const QByteArray &payload)
    {
        const std::string f = FrameCodec::encode({payload.constData(), std::size_t(payload.size())});
        m_sock.write(f.data(), qint64(f.size()));
    }

    StreamServer *m_server;
    QTcpSocket    m_sock;
    FrameCodec    m_codec{64 * 1024};                    // clients only send tiny control frames
    QTimer        m_authTimer;
    bool          m_authenticated;
};

// ---- IoWorker: owns the sessions of one thread --------------------------
class IoWorker : public QObject
{
    Q_OBJECT
public:
    explicit IoWorker(StreamServer *server) : m_server(server) {}

    void adopt(qintptr fd)
    {
        auto *s = new Session(fd, m_server, this);       // created IN this thread
        connect(s, &QObject::destroyed, this, [this] { changeCount(-1); });
        changeCount(+1);
    }

    void broadcast(const QByteArray &frame)
    {
        for (Session *s : findChildren<Session *>(Qt::FindDirectChildrenOnly)) s->sendFrame(frame);
    }

    void closeAll()
    {
        for (Session *s : findChildren<Session *>(Qt::FindDirectChildrenOnly)) delete s;
    }

signals:
    void countChanged(int delta);

private:
    void changeCount(int delta)
    {
        m_server->m_clients.fetch_add(delta);
        emit countChanged(delta);
    }
    StreamServer *m_server;
};

// ---- StreamServer -------------------------------------------------------
StreamServer::StreamServer(Options options, QObject *parent)
    : QTcpServer(parent), m_options(std::move(options))
{
    for (int i = 0; i < std::max(1, m_options.threads); ++i) {
        auto *t = new QThread(this);
        t->setObjectName(QStringLiteral("stream-io-%1").arg(i));
        auto *w = new IoWorker(this);                    // no parent: moved to the thread
        w->moveToThread(t);
        connect(t, &QThread::finished, w, &QObject::deleteLater);
        connect(w, &IoWorker::countChanged, this, [this] { emit clientCountChanged(m_clients.load()); });
        t->start();
        m_threads << t;
        m_workers << w;
    }
}

StreamServer::~StreamServer()
{
    stop();
    for (QThread *t : std::as_const(m_threads)) { t->quit(); t->wait(); }
}

bool StreamServer::start(const QHostAddress &address, quint16 port)
{
    if (isListening()) return true;
    if (!listen(address, port)) {
        qCWarning(lcStream) << "listen failed:" << errorString();
        return false;
    }
    qCInfo(lcStream) << "streaming on" << serverAddress().toString() << serverPort()
                     << (m_options.verifier ? "(JWT required)" : "(no auth)");
    return true;
}

void StreamServer::stop()
{
    if (isListening()) close();
    for (IoWorker *w : std::as_const(m_workers))
        QMetaObject::invokeMethod(w, &IoWorker::closeAll, Qt::BlockingQueuedConnection);
}

void StreamServer::incomingConnection(qintptr fd)
{
    IoWorker *w = m_workers[m_next++ % m_workers.size()];
    QMetaObject::invokeMethod(w, [w, fd] { w->adopt(fd); }, Qt::QueuedConnection);
}

QByteArray StreamServer::encodeBatch(const QList<Packet> &batch)
{
    QJsonArray items;
    for (const Packet &p : batch) {
        items.append(QJsonObject{
            {QStringLiteral("no"), qint64(p->number)},
            {QStringLiteral("ts"), p->timestamp.toMSecsSinceEpoch()},
            {QStringLiteral("src"), p->srcIp},   {QStringLiteral("sport"), p->srcPort},
            {QStringLiteral("dst"), p->dstIp},   {QStringLiteral("dport"), p->dstPort},
            {QStringLiteral("proto"), p->protocol}, {QStringLiteral("len"), qint64(p->length)},
            {QStringLiteral("info"), p->info},
        });
    }
    const QByteArray json = QJsonDocument(QJsonObject{{QStringLiteral("type"), QStringLiteral("packets")},
                                                      {QStringLiteral("items"), items}})
                                .toJson(QJsonDocument::Compact);
    const std::string f = FrameCodec::encode({json.constData(), std::size_t(json.size())});
    return QByteArray(f.data(), qsizetype(f.size()));
}

void StreamServer::publish(const QList<Packet> &batch)
{
    if (batch.isEmpty() || m_clients.load() == 0) return;     // nothing to do, no JSON cost
    const QByteArray frame = encodeBatch(batch);              // serialise once
    for (IoWorker *w : std::as_const(m_workers))
        QMetaObject::invokeMethod(w, [w, frame] { w->broadcast(frame); }, Qt::QueuedConnection);
}

} // namespace wh::net

#include "stream_server.moc"
