#include "sleepdelegate.h"
#include "sleepmodel.h"

#include <QColor>
#include <QDateEdit>
#include <QDebug>
#include <QLineEdit>
#include <QPainter>
#include <QTimeEdit>

namespace {
// Цвет индикатора по длительности сна.
QColor qualityColor(int minutes)
{
    if (minutes >= 7 * 60 && minutes <= 9 * 60)
        return QColor("#2ecc71");   // норма
    if (minutes >= 6 * 60 && minutes < 7 * 60)
        return QColor("#f39c12");   // чуть меньше нормы
    if (minutes > 9 * 60)
        return QColor("#f39c12");   // пересып
    return QColor("#e74c3c");       // мало сна
}
}

SleepDelegate::SleepDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
    qDebug() << "[DELEGATE] создан SleepDelegate";
}

QWidget *SleepDelegate::createEditor(QWidget *parent,
                                     const QStyleOptionViewItem & /*option*/,
                                     const QModelIndex &index) const
{
    // Для каждой колонки свой редактор. View возьмёт владение виджетом.
    switch (index.column()) {
    case SleepModel::DateCol: {
        auto *e = new QDateEdit(parent);
        e->setDisplayFormat("dd.MM.yyyy");
        e->setCalendarPopup(true);
        qDebug() << "[EDITOR] createEditor: QDateEdit";
        return e;
    }
    case SleepModel::SleepCol:
    case SleepModel::WakeCol: {
        auto *e = new QTimeEdit(parent);
        e->setDisplayFormat("HH:mm");
        qDebug() << "[EDITOR] createEditor: QTimeEdit";
        return e;
    }
    case SleepModel::NoteCol:
        qDebug() << "[EDITOR] createEditor: QLineEdit";
        return new QLineEdit(parent);
    default:
        return nullptr;   // длительность не редактируется
    }
}

void SleepDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    // Из модели В редактор: без этого редактор открылся бы с пустым значением.
    const QVariant v = index.data(Qt::EditRole);
    if (auto *d = qobject_cast<QDateEdit*>(editor)) {
        d->setDate(v.toDate());
    } else if (auto *t = qobject_cast<QTimeEdit*>(editor)) {
        t->setTime(v.toTime());
    } else if (auto *le = qobject_cast<QLineEdit*>(editor)) {
        le->setText(v.toString());
    }
    qDebug() << "[EDITOR] подготовлен редактор колонки" << index.column();
}

void SleepDelegate::setModelData(QWidget *editor, QAbstractItemModel *model,
                                 const QModelIndex &index) const
{
    // Из редактора В МОДЕЛЬ (не во view): view перерисуется по dataChanged.
    if (auto *d = qobject_cast<QDateEdit*>(editor)) {
        model->setData(index, d->date(), Qt::EditRole);
    } else if (auto *t = qobject_cast<QTimeEdit*>(editor)) {
        model->setData(index, t->time(), Qt::EditRole);
    } else if (auto *le = qobject_cast<QLineEdit*>(editor)) {
        model->setData(index, le->text(), Qt::EditRole);
    }
    qDebug() << "[EDITOR] setModelData: строка" << index.row()
             << "колонка" << index.column();
}

void SleepDelegate::updateEditorGeometry(QWidget *editor,
                                         const QStyleOptionViewItem &option,
                                         const QModelIndex & /*index*/) const
{
    // Без этого редактор появится в углу окна.
    editor->setGeometry(option.rect);
}

void SleepDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const
{
    // 1. Базовая отрисовка (текст, выделение).
    QStyledItemDelegate::paint(painter, option, index);

    // 2. Оверлей только для колонки "Длительность".
    if (index.column() != SleepModel::DurationCol)
        return;

    const int minutes = index.data(SleepModel::DurationRole).toInt();
    const double ratio = qMin(minutes, 12 * 60) / (12.0 * 60.0);   // 12 ч = полная полоса
    const QRect r = option.rect;
    const int barH = 4;

    // Все изменения painter заключены в save()/restore(), чтобы перо/кисть
    // не "утекли" на соседние ячейки (view использует один QPainter).
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(qualityColor(minutes));
    painter->drawRect(r.left() + 2, r.bottom() - barH - 1,
                      int((r.width() - 4) * ratio), barH);
    painter->restore();
}
