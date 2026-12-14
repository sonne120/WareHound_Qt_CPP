// SPDX-License-Identifier: MIT
#include "synthetic_source.h"

#include "packet/frame_parser.h"

#include <QtEndian>

namespace wh::capture {
namespace {

void put16(QByteArray &b, int off, quint16 v) { qToBigEndian(v, b.data() + off); }

void ethernet(QByteArray &f, quint16 etherType, quint8 host)
{
    const char dst[6] = {'\x3c', '\x22', '\xfb', '\x10', '\x20', char(host)};
    const char src[6] = {'\xa4', '\x83', '\xe7', '\x01', '\x02', char(host ^ 0x5A)};
    f.replace(0, 6, QByteArrayView(dst, 6));
    f.replace(6, 6, QByteArrayView(src, 6));
    put16(f, 12, etherType);
}

void ipv4(QByteArray &f, quint8 proto, quint16 totalLen, const quint8 src[4], const quint8 dst[4])
{
    f[14] = char(0x45);
    put16(f, 16, totalLen);
    f[22] = char(64);
    f[23] = char(proto);
    for (int i = 0; i < 4; ++i) { f[26 + i] = char(src[i]); f[30 + i] = char(dst[i]); }
}

} // namespace

SyntheticSource::SyntheticSource(QObject *parent) : ICaptureSource(parent)
{
    connect(&m_batcher, &PacketBatcher::batchReady, this, &ICaptureSource::packetsReady);
    connect(&m_timer, &QTimer::timeout, this, &SyntheticSource::tick);
    m_timer.setInterval(20);
}

SyntheticSource::~SyntheticSource() { stop(); }

QList<InterfaceInfo> SyntheticSource::interfaces() const
{
    return {{QStringLiteral("demo0"), QStringLiteral("demo0 — synthetic traffic (no root needed)")}};
}

bool SyntheticSource::start(const CaptureOptions &options)
{
    if (isRunning()) return false;
    m_options = options;
    m_received.store(0);
    m_batcher.configure(options.batchInterval, options.maxPending);
    m_batcher.start();
    m_timer.start();
    emit started();
    return true;
}

void SyntheticSource::stop()
{
    if (!isRunning()) return;
    m_timer.stop();
    m_batcher.stop();
    emit stopped();
}

CaptureCounters SyntheticSource::counters() const { return {m_received.load(), 0, m_batcher.dropped()}; }

void SyntheticSource::tick()
{
    m_carry += m_pps * m_timer.interval() / 1000.0;
    const int n = int(m_carry);
    m_carry -= n;
    for (int i = 0; i < n; ++i) {
        const quint64 no = m_received.fetch_add(1) + 1;
        const QByteArray f = makeFrame(m_rng, no);
        if (auto p = FrameParser::parse(reinterpret_cast<const std::uint8_t *>(f.constData()), std::size_t(f.size()),
                                        no, QDateTime::currentDateTime(), LinkType::Ethernet, m_options.keepRawBytes))
            m_batcher.push(std::move(*p));
    }
}

QByteArray SyntheticSource::makeFrame(QRandomGenerator &rng, quint64 n)
{
    static const quint8 lan[4][4] = {{192, 168, 1, 10}, {192, 168, 1, 23}, {192, 168, 1, 42}, {192, 168, 1, 77}};
    static const quint8 wan[5][4] = {{142, 250, 74, 46}, {140, 82, 121, 4}, {1, 1, 1, 1}, {151, 101, 1, 69}, {13, 107, 42, 14}};
    static const quint16 ports[]  = {443, 443, 443, 80, 22, 8080, 5222};

    const quint8 *src = lan[rng.bounded(4)];
    const quint8 *dst = wan[rng.bounded(5)];
    const int kind = int(rng.bounded(100));

    if (kind < 55) {                                             // TCP
        const int payload = int(rng.bounded(1200));
        QByteArray f(14 + 20 + 20 + payload, '\0');
        ethernet(f, 0x0800, src[3]);
        const bool outbound = rng.bounded(2);
        ipv4(f, 6, quint16(40 + payload), outbound ? src : dst, outbound ? dst : src);
        const quint16 svc = ports[rng.bounded(7)];
        const quint16 eph = quint16(49152 + rng.bounded(16000));
        put16(f, 34, outbound ? eph : svc);
        put16(f, 36, outbound ? svc : eph);
        f[46] = char(0x50);
        static const quint8 flags[] = {0x10, 0x18, 0x18, 0x10, 0x02, 0x12, 0x11};
        f[47] = char(flags[rng.bounded(7)]);
        return f;
    }
    if (kind < 75) {                                             // DNS / QUIC over UDP
        const bool dns = rng.bounded(2);
        const int payload = dns ? 40 : int(rng.bounded(1200));
        QByteArray f(14 + 20 + 8 + payload, '\0');
        ethernet(f, 0x0800, src[3]);
        ipv4(f, 17, quint16(28 + payload), src, dns ? wan[2] : dst);
        put16(f, 34, quint16(50000 + rng.bounded(10000)));
        put16(f, 36, dns ? 53 : 443);
        put16(f, 38, quint16(8 + payload));
        return f;
    }
    if (kind < 85) {                                             // ARP who-has
        QByteArray f(14 + 28, '\0');
        ethernet(f, 0x0806, 0xff);
        put16(f, 14, 1); put16(f, 16, 0x0800); f[18] = 6; f[19] = 4; put16(f, 20, 1);
        for (int i = 0; i < 4; ++i) { f[28 + i] = char(src[i]); f[38 + i] = char(lan[(n + 1) % 4][i]); }
        return f;
    }
    if (kind < 93) {                                             // ICMP echo
        QByteArray f(14 + 20 + 8 + 56, '\0');
        ethernet(f, 0x0800, src[3]);
        ipv4(f, 1, 84, src, dst);
        f[34] = char(n % 2 ? 8 : 0);
        return f;
    }
    QByteArray f(14 + 40 + 8 + 32, '\0');                         // IPv6 / ICMPv6 neighbour solicitation
    ethernet(f, 0x86DD, 0x33);
    f[14] = char(0x60);
    put16(f, 18, 8 + 32);
    f[20] = char(58);
    f[21] = char(255);
    f[22] = char(0xfe); f[23] = char(0x80); f[37] = char(src[3]);
    f[38] = char(0xff); f[39] = char(0x02); f[53] = char(1);
    f[54] = char(135);
    return f;
}

} // namespace wh::capture
