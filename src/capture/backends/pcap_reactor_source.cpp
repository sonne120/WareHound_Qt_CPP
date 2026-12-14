// SPDX-License-Identifier: MIT
#include "pcap_reactor_source.h"

#include <pcap/pcap.h>

namespace wh::capture {

PcapReactorSource::PcapReactorSource(QObject *parent) : ReactorCaptureSource(parent) {}
PcapReactorSource::~PcapReactorSource() { stop(); }

QList<InterfaceInfo> PcapReactorSource::interfaces() const
{
    QList<InterfaceInfo> out;
    char err[PCAP_ERRBUF_SIZE] = {};
    pcap_if_t *all = nullptr;
    if (::pcap_findalldevs(&all, err) != 0) {
        qCWarning(lcCapture) << "pcap_findalldevs:" << err;
        return out;
    }
    for (pcap_if_t *d = all; d; d = d->next) {
        const QString name = QString::fromLocal8Bit(d->name);
        QString label = name;
        if (d->description) label += QStringLiteral(" — ") + QString::fromLocal8Bit(d->description);
        if (d->flags & PCAP_IF_LOOPBACK) label += QStringLiteral(" (loopback)");
        out.append({name, label});
    }
    ::pcap_freealldevs(all);
    return out;
}

bool PcapReactorSource::openDevice(const CaptureOptions &o, QString *error)
{
    char err[PCAP_ERRBUF_SIZE] = {};
    m_pcap = ::pcap_create(o.interfaceName.toLocal8Bit().constData(), err);
    if (!m_pcap) { *error = QString::fromLocal8Bit(err); return false; }

    ::pcap_set_snaplen(m_pcap, o.snaplen);
    ::pcap_set_promisc(m_pcap, o.promiscuous ? 1 : 0);
    ::pcap_set_timeout(m_pcap, 100);
    ::pcap_set_immediate_mode(m_pcap, 1);        // deliver frames now, not when the buffer fills
    ::pcap_set_buffer_size(m_pcap, 8 * 1024 * 1024);

    const int rc = ::pcap_activate(m_pcap);
    if (rc < 0) {
        *error = rc == PCAP_ERROR_PERM_DENIED
                     ? tr("Permission denied opening %1 (run with sudo)").arg(o.interfaceName)
                     : QString::fromLocal8Bit(::pcap_geterr(m_pcap));
        closeDevice();
        return false;
    }
    if (rc > 0) qCWarning(lcCapture) << "pcap_activate warning:" << ::pcap_geterr(m_pcap);

    if (!o.bpfFilter.trimmed().isEmpty()) {
        bpf_program prog{};
        if (::pcap_compile(m_pcap, &prog, o.bpfFilter.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0
            || ::pcap_setfilter(m_pcap, &prog) < 0) {
            *error = tr("BPF filter: %1").arg(QString::fromLocal8Bit(::pcap_geterr(m_pcap)));
            ::pcap_freecode(&prog);
            closeDevice();
            return false;
        }
        ::pcap_freecode(&prog);
    }

    if (::pcap_setnonblock(m_pcap, 1, err) < 0) { *error = QString::fromLocal8Bit(err); closeDevice(); return false; }
    m_fd = ::pcap_get_selectable_fd(m_pcap);
    if (m_fd < 0) { *error = tr("This platform has no selectable pcap fd"); closeDevice(); return false; }

    switch (::pcap_datalink(m_pcap)) {
    case DLT_NULL:   m_link = LinkType::Null;     break;
    case DLT_RAW:    m_link = LinkType::RawIp;    break;
#ifdef DLT_LINUX_SLL
    case DLT_LINUX_SLL: m_link = LinkType::LinuxSll; break;
#endif
    default:         m_link = LinkType::Ethernet; break;
    }
    return true;
}

void PcapReactorSource::attach(io::Reactor &reactor)
{
    reactor.add(m_fd, io::Event::Readable, [this](std::uint32_t) {
        // pcap_dispatch on a non-blocking handle returns immediately with
        // what is buffered (at most 512 frames per wake-up, then yield).
        const int n = ::pcap_dispatch(m_pcap, 512,
            [](u_char *user, const pcap_pkthdr *h, const u_char *bytes) {
                auto *self = reinterpret_cast<PcapReactorSource *>(user);
                const QDateTime ts = QDateTime::fromMSecsSinceEpoch(qint64(h->ts.tv_sec) * 1000 + h->ts.tv_usec / 1000);
                self->deliver(bytes, h->caplen, ts, self->m_link);
            },
            reinterpret_cast<u_char *>(this));
        if (n == PCAP_ERROR) throw std::runtime_error(::pcap_geterr(m_pcap));
    });
}

void PcapReactorSource::detach(io::Reactor &reactor) { reactor.remove(m_fd); }

void PcapReactorSource::closeDevice()
{
    if (m_pcap) ::pcap_close(m_pcap);
    m_pcap = nullptr;
    m_fd = -1;
}

void PcapReactorSource::refreshKernelStats()
{
    pcap_stat st{};
    if (::pcap_stats(m_pcap, &st) == 0) addKernelDrops(st.ps_drop + st.ps_ifdrop);
}

} // namespace wh::capture
