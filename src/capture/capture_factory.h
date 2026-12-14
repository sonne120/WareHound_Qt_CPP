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
    QString id;            // stable key, stored in QSettings
    QString displayName;   // for the combo box
    QString description;   // tooltip
};

// Abstract Factory (Ezust 16.1): the rest of the app only ever sees
// ICaptureSource; which concrete family is built is a runtime choice.
class CaptureBackendFactory
{
public:
    static QList<BackendInfo> available();
    static std::unique_ptr<ICaptureSource> create(const QString &id, QObject *parent = nullptr);
    static QString defaultBackend();
};

} // namespace wh::capture
