// SPDX-License-Identifier: MIT
// Hand-built frames shared by the test suites.
#pragma once

#include <QByteArray>
#include <QtEndian>

namespace wh::test {

inline void put16(QByteArray &b, int off, quint16 v) { qToBigEndian(v, b.data() + off); }

inline QByteArray ethernetIpv4(quint8 proto, int l4len, quint16 sport = 0, quint16 dport = 0,
                               quint8 tcpFlags = 0, bool vlan = false)
{
    const int eth = vlan ? 18 : 14;
    QByteArray f(eth + 20 + l4len, '\0');
    const char mac[12] = {'\x00', '\x11', '\x22', '\x33', '\x44', '\x55', '\x66', '\x77', '\x88', '\x99', '\xaa', '\xbb'};
    f.replace(0, 12, QByteArrayView(mac, 12));
    if (vlan) { put16(f, 12, 0x8100); put16(f, 14, 0x0064); put16(f, 16, 0x0800); }
    else      { put16(f, 12, 0x0800); }
    char *ip = f.data() + eth;
    ip[0] = char(0x45);
    qToBigEndian(quint16(20 + l4len), ip + 2);
    ip[9] = char(proto);
    const unsigned char src[4] = {10, 0, 0, 1}, dst[4] = {192, 168, 1, 20};
    for (int i = 0; i < 4; ++i) { ip[12 + i] = char(src[i]); ip[16 + i] = char(dst[i]); }
    char *l4 = ip + 20;
    if (l4len >= 4) { qToBigEndian(sport, l4); qToBigEndian(dport, l4 + 2); }
    if (proto == 6 && l4len >= 20) { l4[12] = char(0x50); l4[13] = char(tcpFlags); }
    return f;
}

inline QByteArray ethernetIpv6Udp(quint16 sport, quint16 dport, bool hopByHop)
{
    const int ext = hopByHop ? 8 : 0;
    QByteArray f(14 + 40 + ext + 8, '\0');
    put16(f, 12, 0x86DD);
    char *ip = f.data() + 14;
    ip[0] = char(0x60);
    ip[6] = char(hopByHop ? 0 : 17);
    ip[8] = char(0xfe); ip[9] = char(0x80); ip[23] = 1;          // fe80::1
    ip[24] = char(0x20); ip[25] = char(0x01); ip[26] = char(0x0d); ip[27] = char(0xb8); ip[39] = 2; // 2001:db8::2
    if (hopByHop) { ip[40] = 17; ip[41] = 0; }                    // next = UDP, len 8 bytes
    char *udp = ip + 40 + ext;
    qToBigEndian(sport, udp);
    qToBigEndian(dport, udp + 2);
    return f;
}

inline QByteArray arpRequest()
{
    QByteArray f(14 + 28, '\0');
    put16(f, 12, 0x0806);
    char *a = f.data() + 14;
    qToBigEndian(quint16(1), a);
    qToBigEndian(quint16(0x0800), a + 2);
    a[4] = 6; a[5] = 4;
    qToBigEndian(quint16(1), a + 6);
    const unsigned char spa[4] = {192, 168, 1, 1}, tpa[4] = {192, 168, 1, 7};
    for (int i = 0; i < 4; ++i) { a[14 + i] = char(spa[i]); a[24 + i] = char(tpa[i]); }
    return f;
}

} // namespace wh::test
