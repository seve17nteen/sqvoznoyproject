#ifndef SLEEPCHART_H
#define SLEEPCHART_H

#include <QWidget>
#include <QRect>

class QAbstractItemModel;
class QPaintEvent;
class QMouseEvent;
class QEvent;

// График длительности сна. Данных не хранит: каждый paintEvent() заново
// воспроизводит картину из модели представления. Q_OBJECT нужен из-за собственного
// сигнала barClicked (переопределение paintEvent/mouse* макроса не требует).
class SleepChartWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SleepChartWidget(QAbstractItemModel *model, QWidget *parent = nullptr);

    void setAntialiasing(bool on);
    bool antialiasing() const { return m_antialiasing; }

    QSize sizeHint() const override;

signals:
    // Пользователь кликнул по столбцу: номер строки модели.
    void barClicked(int row);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRect plotRect() const;          // область самого графика (без подписей)
    int visibleFirst() const;        // первая показываемая строка модели
    int visibleCount() const;        // сколько строк показываем
    int maxHours() const;            // верхняя граница оси Y в часах
    int barRowAt(const QPoint &pos) const;   // строка модели под курсором или -1

    QAbstractItemModel *m_model;
    bool m_antialiasing = true;
    int m_hoverRow = -1;             // подсвеченный столбец
};

#endif // SLEEPCHART_H