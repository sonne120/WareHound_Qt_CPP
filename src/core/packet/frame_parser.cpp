// SPDX-License-Identifier: MIT
#include "frame_parser.h"

#include <QStringList>
#include <array>
#include <cstdio>

namespace wh {
namespace {

constexpr quint16 kEtherIPv4 = 0x0800;
constexpr quint16 kEtherARP  = 0x0806;
constexpr quint16 kEtherIPv6 = 0x86DD;
constexpr quint16 kEtherVlan = 0x8100;
constexpr quint16 kEtherQinQ = 0x88A8;

inline quint16 rd16(const std::uint8_t *p) { return quint16((p[0] << 8) | p[1]); }

QString macToString(const std::uint8_t *m)
{
    std::array<char, 18> buf{};
    std::snprintf(buf.data(), buf.size(), "%02x:%02x:%02x:%02x:%02x:%02x",
                  m[0], m[1], m[2], m[3], m[4], m[5]);
    return QString::fromLatin1(buf.data());
}

QString ipv4ToString(const std::uint8_t *p)
{
    std::array<char, 16> buf{};
    std::snprintf(buf.data(), buf.size(), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
    return QString::fromLatin1(buf.data());
}

// RFC 5952-ish compression of the longest run of zero groups.
QString ipv6ToString(const std::uint8_t *p)
{
    std::array<quint16, 8> g{};
    for (int i = 0; i < 8; ++i) g[i] = rd16(p + 2 * i);

    int bestStart = -1, bestLen = 0;
    for (int i = 0; i < 8;) {
        if (g[i] != 0) { ++i; continue; }
        int j = i;
        while (j < 8 && g[j] == 0) ++j;
        if (j - i > bestLen && j - i > 1) { bestStart = i; bestLen = j - i; }
        i = j;
    }

    QString out;
    for (int i = 0; i < 8; ++i) {
        if (i == bestStart) {
            out += i == 0 ? QStringLiteral("::") : QStringLiteral(":");
            i += bestLen - 1;
            continue;
        }
        out += QString::number(g[i], 16);
        if (i != 7) out += QLatin1Char(':');
    }
    return out;
}

QString tcpFlagsToString(quint8 f)
{
    QStringList names;
    if (f & TcpFlag::SYN) names << QStringLiteral("SYN");
    if (f & TcpFlag::ACK) names << QStringLiteral("ACK");
    if (f & TcpFlag::FIN) names << QStringLiteral("FIN");
    if (f & TcpFlag::RST) names << QStringLiteral("RST");
    if (f & TcpFlag::PSH) names << QStringLiteral("PSH");
    if (f & TcpFlag::URG) names << QStringLiteral("URG");
    return names.join(QStringLiteral(", "));
}

QString icmpInfo(const std::uint8_t *l4, std::size_t len, bool v6)
{
    if (len < 2) return {};
    const quint8 type = l4[0], code = l4[1];
    if (!v6) {
        switch (type) {
        case 0:  return QStringLiteral("Echo reply");
        case 3:  return QStringLiteral("Destination unreachable (code %1)").arg(code);
        case 8:  return QStringLiteral("Echo request");
        case 11: return QStringLiteral("Time exceeded");
        default: return QStringLiteral("type %1 code %2").arg(type).arg(code);
        }
    }
    switch (type) {
    case 128: return QStringLiteral("Echo request");
    case 129: return QStringLiteral("Echo reply");
    case 133: return QStringLiteral("Router solicitation");
    case 134: return QStringLiteral("Router advertisement");
    case 135: return QStringLiteral("Neighbor solicitation");
    case 136: return QStringLiteral("Neighbor advertisement");
    default:  return QStringLiteral("type %1 code %2").arg(type).arg(code);
    }
}

bool isIpv6ExtensionHeader(quint8 next)
{
    return next == 0 || next == 43 || next == 60 || next == 51; // HbH, Routing, DstOpts, AH
}

// Parses L4 (TCP/UDP/ICMP) into f. `l4` may be null when the IP layer says
// there is no transport payload (e.g. a non-first IPv4 fragment).
void parseTransport(PacketFields &f, const std::uint8_t *l4, std::size_t l4len, bool v6)
{
    f.protocol = FrameParser::protocolName(f.ipProto);
    QString detail;

    switch (f.ipProto) {
    case 6: // TCP
        if (l4 && l4len >= 20) {
            f.srcPort  = rd16(l4);
            f.dstPort  = rd16(l4 + 2);
            f.tcpFlags = l4[13] & 0x3F;
            const QString flags = tcpFlagsToString(f.tcpFlags);
            if (!flags.isEmpty()) detail = QStringLiteral("[%1]").arg(flags);
        }
        break;
    case 17: // UDP
        if (l4 && l4len >= 8) {
            f.srcPort = rd16(l4);
            f.dstPort = rd16(l4 + 2);
            if (f.srcPort == 53 || f.dstPort == 53) f.protocol = QStringLiteral("DNS");
            else if (f.srcPort == 443 || f.dstPort == 443) f.protocol = QStringLiteral("QUIC");
            else if (f.dstPort == 5353 || f.srcPort == 5353) f.protocol = QStringLiteral("mDNS");
        }
        break;
    case 1:
    case 58:
        if (l4) detail = icmpInfo(l4, l4len, v6);
        break;
    default:
        break;
    }

    if (f.srcPort || f.dstPort) {
        f.info = QStringLiteral("%1 %2:%3 → %4:%5")
                     .arg(f.protocol, f.srcIp).arg(f.srcPort).arg(f.dstIp).arg(f.dstPort);
    } else {
        f.info = QStringLiteral("%1 %2 → %3").arg(f.protocol, f.srcIp, f.dstIp);
    }
    if (!detail.isEmpty()) f.info += QLatin1Char(' ') + detail;
}

void parseIpv4(PacketFields &f, const std::uint8_t *l3, std::size_t len)
{
    if (len < 20) { f.protocol = QStringLiteral("IPv4"); f.info = QStringLiteral("Truncated IPv4"); return; }
    const std::size_t ihl = std::size_t(l3[0] & 0x0F) * 4;
    if (ihl < 20 || ihl > len) { f.protocol = QStringLiteral("IPv4"); f.info = QStringLiteral("Bad IPv4 header"); return; }

    f.ipProto = l3[9];
    f.srcIp   = ipv4ToString(l3 + 12);
    f.dstIp   = ipv4ToString(l3 + 16);

    // Only the first fragment carries the transport header.
    const quint16 fragOffset = rd16(l3 + 6) & 0x1FFF;
    const std::size_t totalLen = std::min<std::size_t>(rd16(l3 + 2), len);
    const bool hasL4 = fragOffset == 0 && totalLen > ihl;
    parseTransport(f, hasL4 ? l3 + ihl : nullptr, hasL4 ? totalLen - ihl : 0, false);
    if (fragOffset != 0) f.info += QStringLiteral(" (fragment)");
}

void parseIpv6(PacketFields &f, const std::uint8_t *l3, std::size_t len)
{
    if (len < 40) { f.protocol = QStringLiteral("IPv6"); f.info = QStringLiteral("Truncated IPv6"); return; }
    f.srcIp = ipv6ToString(l3 + 8);
    f.dstIp = ipv6ToString(l3 + 24);

    quint8 next = l3[6];
    std::size_t off = 40;
    // Walk extension headers so ports are found behind Hop-by-Hop etc.
    for (int guard = 0; guard < 8 && isIpv6ExtensionHeader(next); ++guard) {
        if (off + 2 > len) break;
        const std::size_t extLen = next == 51 ? (std::size_t(l3[off + 1]) + 2) * 4
                                              : (std::size_t(l3[off + 1]) + 1) * 8;
        next = l3[off];
        off += extLen;
    }
    if (next == 44 && off + 8 <= len) {              // Fragment header
        const bool firstFragment = (rd16(l3 + off + 2) & 0xFFF8) == 0;
        next = l3[off];
        off += 8;
        if (!firstFragment) { f.ipProto = next; parseTransport(f, nullptr, 0, true); return; }
    }
    f.ipProto = next;
    parseTransport(f, off <= len ? l3 + off : nullptr, off <= len ? len - off : 0, true);
}

void parseArp(PacketFields &f, const std::uint8_t *p, std::size_t len)
{
    f.protocol = QStringLiteral("ARP");
    if (len < 28 || rd16(p) != 1 || rd16(p + 2) != kEtherIPv4) { f.info = QStringLiteral("ARP"); return; }
    const quint16 op = rd16(p + 6);
    f.srcIp = ipv4ToString(p + 14);
    f.dstIp = ipv4ToString(p + 24);
    f.info  = op == 1 ? QStringLiteral("Who has %1? Tell %2").arg(f.dstIp, f.srcIp)
            : op == 2 ? QStringLiteral("%1 is at %2").arg(f.srcIp, macToString(p + 8))
                      : QStringLiteral("ARP op %1").arg(op);
}

void parseL3(PacketFields &f, quint16 etherType, const std::uint8_t *l3, std::size_t len)
{
    f.etherType = etherType;
    switch (etherType) {
    case kEtherIPv4: parseIpv4(f, l3, len); break;
    case kEtherIPv6: parseIpv6(f, l3, len); break;
    case kEtherARP:  parseArp(f, l3, len);  break;
    default:
        f.protocol = QStringLiteral("0x%1").arg(etherType, 4, 16, QLatin1Char('0'));
        f.info     = QStringLiteral("EtherType %1").arg(f.protocol);
        break;
    }
}

} // namespace

QString FrameParser::protocolName(quint8 p)
{
    switch (p) {
    case 1:   return QStringLiteral("ICMP");
    case 2:   return QStringLiteral("IGMP");
    case 6:   return QStringLiteral("TCP");
    case 17:  return QStringLiteral("UDP");
    case 47:  return QStringLiteral("GRE");
    case 50:  return QStringLiteral("ESP");
    case 58:  return QStringLiteral("ICMPv6");
    case 132: return QStringLiteral("SCTP");
    default:  return QStringLiteral("IP/%1").arg(p);
    }
}

std::optional<Packet> FrameParser::parse(const std::uint8_t *data, std::size_t len,
                                         quint64 number, const QDateTime &timestamp,
                                         LinkType link, bool keepRawBytes)
{
    if (!data || len == 0) return std::nullopt;

    PacketFields f;
    f.number    = number;
    f.timestamp = timestamp;
    f.length    = static_cast<quint32>(len);
    if (keepRawBytes)
        f.raw = QByteArray(reinterpret_cast<const char *>(data), static_cast<qsizetype>(len));

    switch (link) {
    case LinkType::Ethernet: {
        if (len < 14) return std::nullopt;
        f.dstMac = macToString(data);
        f.srcMac = macToString(data + 6);
        quint16 etherType = rd16(data + 12);
        std::size_t off = 14;
        while ((etherType == kEtherVlan || etherType == kEtherQinQ) && off + 4 <= len) {
            etherType = rd16(data + off + 2);
            off += 4;
        }
        parseL3(f, etherType, data + off, len - off);
        break;
    }
    case LinkType::Null: {
        if (len < 4) return std::nullopt;
        // Address family in host byte order: 2 = AF_INET; 24/28/30 = AF_INET6 (BSD variants).
        const quint32 af = quint32(data[0]) | quint32(data[1]) << 8 | quint32(data[2]) << 16 | quint32(data[3]) << 24;
        const quint32 afBe = quint32(data[3]) | quint32(data[2]) << 8 | quint32(data[1]) << 16 | quint32(data[0]) << 24;
        const quint32 fam = af < 256 ? af : afBe;
        parseL3(f, fam == 2 ? kEtherIPv4 : kEtherIPv6, data + 4, len - 4);
        break;
    }
    case LinkType::RawIp:
    case LinkType::RawIp101: {
        const quint8 version = data[0] >> 4;
        parseL3(f, version == 6 ? kEtherIPv6 : kEtherIPv4, data, len);
        break;
    }
    case LinkType::LinuxSll: {
        if (len < 16) return std::nullopt;
        if (rd16(data + 4) == 6) f.srcMac = macToString(data + 6);
        parseL3(f, rd16(data + 14), data + 16, len - 16);
        break;
    }
    }
    return Packet(std::move(f));
}

} // namespace wh
