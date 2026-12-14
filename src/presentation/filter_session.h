// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUndoStack>

namespace wh {

class CaptureController;

struct FilterState
{
    enum class Kind { Empty, Valid, Invalid };
    Kind    kind = Kind::Empty;
    QString hint;          // short text next to the field
    QString detail;        // canonical expression or error position
    int     errorPosition = -1;

    bool operator==(const FilterState &) const = default;
};

// Display-filter editing shared by the MVP presenter and the MVVM view-model:
// validate on every keystroke, apply after a debounce, record applications on an undo stack.
class FilterSession : public QObject
{
    Q_OBJECT
public:
    static constexpr int kDebounceMs = 250;

    explicit FilterSession(CaptureController *controller, QObject *parent = nullptr);

    void edit(const QString &text);
    void submit();
    void restore(const QString &text);      // from saved settings, no undo entry
    void undo() { m_undo.undo(); }
    void redo() { m_undo.redo(); }

    QString text() const { return m_text; }
    QString appliedText() const { return m_applied; }
    FilterState state() const { return m_state; }
    QUndoStack *undoStack() { return &m_undo; }
    const QUndoStack *undoStack() const { return &m_undo; }

signals:
    void stateChanged(const wh::FilterState &state);
    void textReplaced(const QString &text);  // undo/redo/restore changed the text under the user
    void applied(const QString &text);

private:
    void validate();
    void applyNow();
    void setApplied(const QString &text);

    CaptureController *m_ctl;
    QUndoStack m_undo;
    QTimer     m_debounce;
    QString    m_text;
    QString    m_applied;
    FilterState m_state;
};

}
