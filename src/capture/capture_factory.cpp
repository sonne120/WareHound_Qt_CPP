// SPDX-License-Identifier: MIT
#include "capture_factory.h"

#include "backends/pcap_reactor_source.h"
#include "backends/raw_socket_source.h"
#include "backends/synthetic_source.h"
#include "io/reactor.h"
#if WAREHOUND_WITH_LIBSNIFFER
#  include "backends/libsniffer_source.h"
#endif

namespace wh::capture {

QList<BackendInfo> CaptureBackendFactory::available()
{
    const QString reactor = QString::fromLatin1(io::Reactor::name(io::Reactor::availableBackends().front()));
    QList<BackendInfo> out;
    if (RawSocketSource::isSupported())
        out.append({QStringLiteral("rawsocket"), QStringLiteral("Raw socket + %1").arg(reactor),
                    QStringLiteral("AF_PACKET socket, kernel BPF, SO_TIMESTAMPNS, driven by %1").arg(reactor)});
    out.append({QStringLiteral("pcap"), QStringLiteral("libpcap + %1").arg(reactor),
                QStringLiteral("Non-blocking libpcap; its selectable fd is watched by %1").arg(reactor)});
#if WAREHOUND_WITH_LIBSNIFFER
    out.append({QStringLiteral("libsniffer"), QStringLiteral("libsniffer pipeline"),
                QStringLiteral("Lock-free mapper/shuffler/reducer pipeline (sonne120/libsniffer)")});
#endif
    out.append({QStringLiteral("synthetic"), QStringLiteral("Synthetic traffic"),
                QStringLiteral("Generated frames, no privileges needed")});
    return out;
}

std::unique_ptr<ICaptureSource> CaptureBackendFactory::create(const QString &id, QObject *parent)
{
    if (id == u"rawsocket" && RawSocketSource::isSupported()) return std::make_unique<RawSocketSource>(parent);
    if (id == u"pcap")                                        return std::make_unique<PcapReactorSource>(parent);
#if WAREHOUND_WITH_LIBSNIFFER
    if (id == u"libsniffer")                                  return std::make_unique<LibsnifferSource>(parent);
#endif
    if (id == u"synthetic")                                   return std::make_unique<SyntheticSource>(parent);
    return nullptr;
}

QString CaptureBackendFactory::defaultBackend()
{
    return available().front().id;
}

} // namespace wh::capture
