// SPDX-License-Identifier: MIT
#pragma once

#include "reactor_capture_source.h"

typedef struct pcap pcap_t;

namespace wh::capture {

class PcapReactorSource final : public ReactorCaptureSource
{
    Q_OBJECT
public:
    explicit PcapReactorSource(QObject *parent = nullptr);
    ~PcapReactorSource() override;

    QString backendId() const override { return QStringLiteral("pcap"); }
    QList<InterfaceInfo> interfaces() const override;

protected:
    bool openDevice(const CaptureOptions &options, QString *error) override;
    void attach(io::Reactor &reactor) override;
    void detach(io::Reactor &reactor) override;
    void closeDevice() override;
    void refreshKernelStats() override;

private:
    pcap_t  *m_pcap = nullptr;
    int      m_fd = -1;
    LinkType m_link = LinkType::Ethernet;
};

}
