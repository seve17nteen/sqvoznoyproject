#ifndef SLEEPDELEGATE_H
#define SLEEPDELEGATE_H

#include <QStyledItemDelegate>

// Делегат ячеек таблицы записей сна.
// Q_OBJECT НЕ нужен: только переопределение виртуальных методов,
// своих сигналов, слотов и свойств нет.
class SleepDelegate : public QStyledItemDelegate
{
public:
    explicit SleepDelegate(QObject *parent = nullptr);

    QWidget *createEditor(QWidget *parent,
                          const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override;

    void setEditorData(QWidget *editor,
                       const QModelIndex &index) const override;

    void setModelData(QWidget *editor,
                      QAbstractItemModel *model,
                      const QModelIndex &index) const override;

    void updateEditorGeometry(QWidget *editor,
                              const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override;

    void paint(QPainter *painter,
               const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
};

#endif // SLEEPDELEGATE_H