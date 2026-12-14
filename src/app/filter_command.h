// SPDX-License-Identifier: MIT
#pragma once

#include <QUndoCommand>
#include <functional>

namespace wh {

// Command pattern (Ezust 10.5): every applied display filter is an undoable
// command, so Edit -> Undo walks back through filter history. Consecutive
// edits within one typing session merge into a single step (mergeWith).
class SetFilterCommand : public QUndoCommand
{
public:
    using Apply = std::function<void(const QString &)>;

    SetFilterCommand(QString before, QString after, Apply apply)
        : m_before(std::move(before)), m_after(std::move(after)), m_apply(std::move(apply))
    {
        setText(m_after.isEmpty() ? QObject::tr("Clear filter") : QObject::tr("Filter \"%1\"").arg(m_after));
    }

    void redo() override { m_apply(m_after); }
    void undo() override { m_apply(m_before); }
    int id() const override { return 0x5746; }
    bool mergeWith(const QUndoCommand *other) override
    {
        const auto *o = static_cast<const SetFilterCommand *>(other);
        if (!o->m_after.startsWith(m_after) && !m_after.startsWith(o->m_after)) return false;  // new thought, new step
        m_after = o->m_after;
        setText(o->text());
        return true;
    }

private:
    QString m_before, m_after;
    Apply   m_apply;
};

} // namespace wh
