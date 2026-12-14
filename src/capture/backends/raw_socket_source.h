// SPDX-License-Identifier: MIT
#pragma once

#include "reactor_capture_source.h"

namespace wh::capture {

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

}
