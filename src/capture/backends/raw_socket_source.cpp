// SPDX-License-Identifier: MIT
#include "raw_socket_source.h"

#if defined(__linux__)
#  include <arpa/inet.h>
#  include <linux/filter.h>
#  include <linux/if_packet.h>
#  include <net/ethernet.h>
#  include <net/if.h>
#  include <pcap/pcap.h>
#  include <sys/socket.h>
#  include <cerrno>
#  include <cstring>
#endif

namespace wh::capture {

RawSocketSource::RawSocketSource(QObject *parent) : ReactorCaptureSource(parent) {}
RawSocketSource::~RawSocketSource() { stop(); }

bool RawSocketSource::isSupported()
{
#if defined(__linux__)
    return true;
#else
    return false;
#endif
}

QList<InterfaceInfo> RawSocketSource::interfaces() const
{
    QList<InterfaceInfo> out;
#if defined(__linux__)
    if (struct if_nameindex *list = ::if_nameindex()) {
        for (struct if_nameindex *i = list; i->if_index != 0; ++i) {
            const QString name = QString::fromLocal8Bit(i->if_name);
            out.append({name, QStringLiteral("%1 (ifindex %2)").arg(name).arg(i->if_index)});
        }
        ::if_freenameindex(list);
    }
#endif
    return out;
}

bool RawSocketSource::openDevice(const CaptureOptions &o, QString *error)
{
#if defined(__linux__)
    auto fail = [&](const QString &what) {
        *error = QStringLiteral("%1: %2").arg(what, QString::fromLocal8Bit(std::strerror(errno)));
        m_sock.reset();
        return false;
    };

    m_sock.reset(::socket(AF_PACKET, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, htons(ETH_P_ALL)));
    if (!m_sock.valid())
        return fail(errno == EPERM ? tr("AF_PACKET socket (needs CAP_NET_RAW, run with sudo)")
                                   : tr("AF_PACKET socket"));

    const unsigned ifindex = ::if_nametoindex(o.interfaceName.toLocal8Bit().constData());
    if (ifindex == 0) return fail(tr("Unknown interface %1").arg(o.interfaceName));

    sockaddr_ll sll{};
    sll.sll_family   = AF_PACKET;
    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_ifindex  = int(ifindex);
    if (::bind(m_sock.get(), reinterpret_cast<sockaddr *>(&sll), sizeof sll) < 0) return fail(tr("bind"));

    if (o.promiscuous) {
        packet_mreq mr{};
        mr.mr_ifindex = int(ifindex);
        mr.mr_type    = PACKET_MR_PROMISC;
        if (::setsockopt(m_sock.get(), SOL_PACKET, PACKET_ADD_MEMBERSHIP, &mr, sizeof mr) < 0)
            return fail(tr("PACKET_ADD_MEMBERSHIP"));
    }

    const int rcvbuf = 8 * 1024 * 1024;               // absorb bursts while the thread is busy
    ::setsockopt(m_sock.get(), SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof rcvbuf);
    const int on = 1;
    ::setsockopt(m_sock.get(), SOL_SOCKET, SO_TIMESTAMPNS, &on, sizeof on);

    if (!o.bpfFilter.trimmed().isEmpty()) {
        // Reuse libpcap's BPF compiler, then attach the program to our own socket.
        pcap_t *dead = ::pcap_open_dead(DLT_EN10MB, o.snaplen);
        bpf_program prog{};
        const QByteArray expr = o.bpfFilter.toLocal8Bit();
        if (::pcap_compile(dead, &prog, expr.constData(), 1, PCAP_NETMASK_UNKNOWN) < 0) {
            *error = tr("BPF filter: %1").arg(QString::fromLocal8Bit(::pcap_geterr(dead)));
            ::pcap_close(dead);
            m_sock.reset();
            return false;
        }
        sock_fprog fprog{static_cast<unsigned short>(prog.bf_len), reinterpret_cast<sock_filter *>(prog.bf_insns)};
        const int rc = ::setsockopt(m_sock.get(), SOL_SOCKET, SO_ATTACH_FILTER, &fprog, sizeof fprog);
        ::pcap_freecode(&prog);
        ::pcap_close(dead);
        if (rc < 0) return fail(tr("SO_ATTACH_FILTER"));
    }
    m_dropsTotal = 0;
    return true;
#else
    Q_UNUSED(o);
    *error = tr("Raw AF_PACKET sockets are only available on Linux");
    return false;
#endif
}

void RawSocketSource::attach(io::Reactor &reactor)
{
    reactor.add(m_sock.get(), io::Event::Readable, [this](std::uint32_t ev) {
        if (ev & (io::Event::Error | io::Event::Hangup)) throw std::runtime_error("raw socket error");
        onReadable();
    });
}

void RawSocketSource::detach(io::Reactor &reactor) { reactor.remove(m_sock.get()); }

void RawSocketSource::closeDevice() { m_sock.reset(); }

void RawSocketSource::onReadable()
{
#if defined(__linux__)
    std::uint8_t frame[65536];
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(timespec))];

    // Level-triggered: drain a bounded number of frames, then yield so that
    // stop() and stats stay responsive; epoll will report us again.
    for (int i = 0; i < 1024; ++i) {
        iovec iov{frame, sizeof frame};
        sockaddr_ll from{};
        msghdr msg{};
        msg.msg_name       = &from;
        msg.msg_namelen    = sizeof from;
        msg.msg_iov        = &iov;
        msg.msg_iovlen     = 1;
        msg.msg_control    = control;
        msg.msg_controllen = sizeof control;

        const ssize_t n = ::recvmsg(m_sock.get(), &msg, MSG_DONTWAIT | MSG_TRUNC);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return;
            throw std::runtime_error(std::string("recvmsg: ") + std::strerror(errno));
        }

        QDateTime ts;
        for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_TIMESTAMPNS) {
                timespec t{};
                std::memcpy(&t, CMSG_DATA(c), sizeof t);
                ts = QDateTime::fromMSecsSinceEpoch(qint64(t.tv_sec) * 1000 + t.tv_nsec / 1000000);
            }
        }
        if (!ts.isValid()) ts = QDateTime::currentDateTime();

        const std::size_t captured = std::min<std::size_t>(std::size_t(n), std::size_t(options().snaplen));
        deliver(frame, std::min(captured, sizeof frame), ts, LinkType::Ethernet);
    }
#endif
}

void RawSocketSource::refreshKernelStats()
{
#if defined(__linux__)
    tpacket_stats st{};
    socklen_t len = sizeof st;
    // Reading PACKET_STATISTICS resets the kernel counters, so accumulate.
    if (::getsockopt(m_sock.get(), SOL_PACKET, PACKET_STATISTICS, &st, &len) == 0) {
        m_dropsTotal += st.tp_drops;
        addKernelDrops(m_dropsTotal);
    }
#endif
}

} // namespace wh::capture
