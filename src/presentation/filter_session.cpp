// SPDX-License-Identifier: MIT
#include "filter_session.h"

#include "capture_controller.h"
#include "filter_command.h"

namespace wh {

FilterSession::FilterSession(CaptureController *controller, QObject *parent)
    : QObject(parent), m_ctl(controller)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(kDebounceMs);
    connect(&m_debounce, &QTimer::timeout, this, &FilterSession::applyNow);
}

void FilterSession::edit(const QString &text)
{
    m_text = text;
    validate();
    if (m_state.kind == FilterState::Kind::Invalid) m_debounce.stop();
    else m_debounce.start();
}

void FilterSession::submit()
{
    m_debounce.stop();
    applyNow();
}

void FilterSession::restore(const QString &text)
{
    m_text = text;
    validate();
    if (m_state.kind == FilterState::Kind::Invalid || !m_ctl->applyFilter(text.trimmed())) return;
    m_applied = text.trimmed();
    emit textReplaced(m_text);
    emit applied(m_applied);
}

void FilterSession::validate()
{
    FilterState s;
    const filter::ParseResult r = m_ctl->validateFilter(m_text);
    if (!r) {
        s.kind = FilterState::Kind::Invalid;
        s.hint = tr("⚠ %1").arg(r.error->message);
        s.errorPosition = r.error->position;
        s.detail = tr("at character %1").arg(r.error->position + 1);
    } else if (r.expression->isEmpty()) {
        s.kind = FilterState::Kind::Empty;
    } else {
        s.kind = FilterState::Kind::Valid;
        s.hint = tr("✓ valid");
        s.detail = r.expression->toString();
    }
    if (s == m_state) return;
    m_state = s;
    emit stateChanged(m_state);
}

void FilterSession::applyNow()
{
    const QString text = m_text.trimmed();
    if (text == m_applied || m_state.kind == FilterState::Kind::Invalid) return;
    m_undo.push(new SetFilterCommand(m_applied, text, [this](const QString &t) { setApplied(t); }));
}

void FilterSession::setApplied(const QString &text)
{
    m_applied = text;
    m_ctl->applyFilter(text);
    if (m_text.trimmed() != text) {           // undo / redo: the field must follow
        m_text = text;
        validate();
        emit textReplaced(text);
    }
    emit applied(text);
}

}
