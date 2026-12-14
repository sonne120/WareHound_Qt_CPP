// SPDX-License-Identifier: MIT
#pragma once

#include "capture_source.h"

#include <QList>
#include <QString>
#include <functional>
#include <memory>

namespace wh::capture {

struct BackendInfo
{
    QString id;
    QString displayName;
    QString description;
};

class CaptureBackendFactory
{
public:
    static QList<BackendInfo> available();
    static std::unique_ptr<ICaptureSource> create(const QString &id, QObject *parent = nullptr);
    static QString defaultBackend();
};

}
