// SPDX-License-Identifier: MIT
#pragma once

#include "reactor_capture_source.h"

namespace wh::capture {

// Linux only: AF_PACKET raw socket + epoll. No libpcap involved.
//   socket(AF_PACKET, SOCK_RAW|SOCK_NONBLOCK) -> bind(ifindex)
//   PACKET_ADD_MEMBERSHIP (promiscuous), SO_ATTACH_FILTER (BPF compiled by
//   libpcap's compiler), SO_TIMESTAMPNS (kernel receive time via recvmsg cmsg),
//   PACKET_STATISTICS (kernel drop counter).
// Needs CAP_NET_RAW (root or `setcap cap_net_raw+ep`).
class RawSocketSource final : public ReactorCaptureSource
{
    Q_OBJECT
public:
    explicit RawSocketSource(QObject *parent = nullptr);
    ~RawSocketSource() override;

    static bool isSupported();
    QString backendId() const override { return QStringLiteral("rawsocket"); }
    QList<InterfaceInfo> interfaces() const override;

protected:
    bool openDevice(const CaptureOptions &options, QString *error) override;
    void attach(io::Reactor &reactor) override;
    void detach(io::Reactor &reactor) override;
    void closeDevice() override;
    void refreshKernelStats() override;

private:
    void onReadable();

    io::Fd  m_sock;
    quint64 m_dropsTotal = 0;
};

} // namespace wh::capture
