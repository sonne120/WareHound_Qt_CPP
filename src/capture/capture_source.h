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
    QString name;          // what the OS calls it: "en0", "eth0"
    QString description;   // human label for the combo box
};

struct CaptureOptions
{
    QString interfaceName;
    QString bpfFilter;                                  // kernel-side filter, e.g. "tcp port 443"
    int     snaplen     = 2048;
    bool    promiscuous = true;
    bool    keepRawBytes = true;                        // needed for the hex dump
    std::chrono::milliseconds batchInterval{50};        // how often the GUI gets a batch
    int     maxPending  = 100'000;                      // backpressure limit before dropping
};

struct CaptureCounters
{
    quint64 received      = 0;   // frames seen by the backend
    quint64 kernelDropped = 0;   // dropped by kernel / capture ring
    quint64 queueDropped  = 0;   // dropped because the GUI could not keep up
};

// Abstract product of the capture Abstract Factory (CaptureBackendFactory).
// All backends deliver parsed packets in batches on the object's thread
// (the GUI thread), never one signal per packet.
class ICaptureSource : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~ICaptureSource() override = default;

    virtual QString backendId() const = 0;
    virtual QList<InterfaceInfo> interfaces() const = 0;
    virtual bool start(const CaptureOptions &options) = 0;   // false + errorOccurred on failure
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;
    virtual CaptureCounters counters() const = 0;

signals:
    void packetsReady(const QList<wh::Packet> &batch);
    void started();
    void stopped();
    void errorOccurred(const QString &message);
};

} // namespace wh::capture
