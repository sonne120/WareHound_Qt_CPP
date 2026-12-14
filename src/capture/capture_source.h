// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QList>
#include <QLoggingCategory>
#include <QObject>
#include <QString>
#include <chrono>

Q_DECLARE_LOGGING_CATEGORY(lcCapture)

namespace wh::capture {

struct InterfaceInfo
{
    QString name;
    QString description;
};

struct CaptureOptions
{
    QString interfaceName;
    QString bpfFilter;
    int     snaplen     = 2048;
    bool    promiscuous = true;
    bool    keepRawBytes = true;
    std::chrono::milliseconds batchInterval{50};
    int     maxPending  = 100'000;
};

struct CaptureCounters
{
    quint64 received      = 0;
    quint64 kernelDropped = 0;
    quint64 queueDropped  = 0;
};

class ICaptureSource : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~ICaptureSource() override = default;

    virtual QString backendId() const = 0;
    virtual QList<InterfaceInfo> interfaces() const = 0;
    virtual bool start(const CaptureOptions &options) = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;
    virtual CaptureCounters counters() const = 0;

signals:
    void packetsReady(const QList<wh::Packet> &batch);
    void started();
    void stopped();
    void errorOccurred(const QString &message);
};

}
