#include "digitfilter.h"

#include <QApplication>
#include <QClipboard>
#include <QDebug>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QKeySequence>

DigitFilter::DigitFilter(QObject *parent, const QString &separators)
    : QObject(parent), m_separators(separators)
{
}

bool DigitFilter::allows(const QString &text) const
{
    for (QChar ch : text) {
        if ((ch < u'0' || ch > u'9') && !m_separators.contains(ch))
            return false;
    }
    return true;
}

bool DigitFilter::eventFilter(QObject *, QEvent *event)
{
    QString reason;
    switch (event->type()) {
    case QEvent::ContextMenu:
        reason = tr("контекстное меню");
        break;
    case QEvent::DragEnter:
    case QEvent::Drop:
        event->ignore();
        reason = tr("перетаскивание");
        break;
    case QEvent::MouseButtonPress:
        qInfo() << "[MOUSE] Нажатие в защищённом поле";
        return false;
    case QEvent::InputMethod:
        if (!allows(static_cast<QInputMethodEvent *>(event)->commitString()))
            reason = tr("ввод через IME");
        break;
    case QEvent::KeyPress: {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->matches(QKeySequence::Paste) ||
            (key->key() == Qt::Key_Insert && key->modifiers() == Qt::ShiftModifier)) {
            if (!allows(QApplication::clipboard()->text()))
                reason = tr("вставка из буфера содержит недопустимые символы");
            break;
        }
        if (key->matches(QKeySequence::Copy) || key->matches(QKeySequence::Cut) ||
            key->matches(QKeySequence::SelectAll) || key->matches(QKeySequence::Undo) ||
            key->matches(QKeySequence::Redo))
            return false;

        switch (key->key()) {
        case Qt::Key_Backspace: case Qt::Key_Delete:
        case Qt::Key_Left: case Qt::Key_Right:
        case Qt::Key_Home: case Qt::Key_End:
        case Qt::Key_Tab: case Qt::Key_Backtab:
        case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Escape:
            return false;
        default:
            if (!allows(key->text()))
                reason = tr("символ «%1»").arg(key->text());
        }
        break;
    }
    default:
        return false;
    }

    if (reason.isEmpty())
        return false;
    emit inputBlocked(reason);
    return true;
}

bool FindShortcut::eventFilter(QObject *, QEvent *event)
{
    if (event->type() != QEvent::KeyPress || QApplication::activeModalWidget())
        return false;
    const auto *key = static_cast<QKeyEvent *>(event);
    if (!key->matches(QKeySequence::Find))
        return false;
    if (!key->isAutoRepeat())
        emit requested();
    return true;
}
