#include "sleepchart.h"
#include "sleepmodel.h"

#include <QBrush>
#include <QColor>
#include <QDebug>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPalette>
#include <QPen>
#include <QToolTip>

namespace {
// На графике показываем не больше стольких последних записей.
constexpr int kMaxBars = 30;

// Тот же принцип цвета, что и у индикатора в делегате таблицы.
QColor qualityColor(int minutes)
{
    if (minutes >= 7 * 60 && minutes <= 9 * 60)
        return QColor("#2ecc71");   // норма
    if (minutes >= 6 * 60)
        return QColor("#f39c12");   // чуть меньше нормы или пересып
    return QColor("#e74c3c");       // мало сна
}
}

SleepChartWidget::SleepChartWidget(QAbstractItemModel *model, QWidget *parent)
    : QWidget(parent)
    , m_model(model)
{
    setMinimumHeight(170);
    setMouseTracking(true);   // move приходит и без зажатой кнопки (нужно для подсказки)
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    QPalette pal = palette();
    pal.setColor(QPalette::Window, Qt::white);
    setPalette(pal);
    setAutoFillBackground(true);

    // Любое изменение модели -> просим перерисовку (ровно update(), без repaint()).
    auto refresh = [this]() {
        m_hoverRow = -1;
        update();
    };
    connect(m_model, &QAbstractItemModel::rowsInserted, this, refresh);
    connect(m_model, &QAbstractItemModel::rowsRemoved,  this, refresh);
    connect(m_model, &QAbstractItemModel::dataChanged,  this, refresh);
    connect(m_model, &QAbstractItemModel::modelReset,   this, refresh);
    connect(m_model, &QAbstractItemModel::layoutChanged, this, refresh);

    qDebug() << "[CREATE] SleepChartWidget";
}

QSize SleepChartWidget::sizeHint() const
{
    return QSize(600, 220);
}

void SleepChartWidget::setAntialiasing(bool on)
{
    m_antialiasing = on;
    update();   // эффект виден только после перерисовки
    qDebug() << "[AA] график: сглаживание" << on;
}

QRect SleepChartWidget::plotRect() const
{
    // Слева место под подписи оси Y, снизу под даты.
    return rect().adjusted(50, 16, -16, -34);
}

int SleepChartWidget::visibleFirst() const
{
    return qMax(0, m_model->rowCount() - kMaxBars);
}

int SleepChartWidget::visibleCount() const
{
    return m_model->rowCount() - visibleFirst();
}

int SleepChartWidget::maxHours() const
{
    int maxMin = 0;
    for (int r = 0; r < m_model->rowCount(); ++r) {
        maxMin = qMax(maxMin,
                      m_model->index(r, SleepModel::DurationCol)
                          .data(SleepModel::DurationRole).toInt());
    }
    int h = qMax(10, (maxMin + 59) / 60 + 1);
    if (h % 2)
        ++h;   // шаг сетки 2 часа
    return h;
}

int SleepChartWidget::barRowAt(const QPoint &pos) const
{
    const QRect plot = plotRect();
    const int cnt = visibleCount();
    if (cnt == 0 || !plot.contains(pos))
        return -1;

    const double slotW = double(plot.width()) / cnt;
    int j = int((pos.x() - plot.left()) / slotW);
    j = qBound(0, j, cnt - 1);
    return visibleFirst() + j;
}

void SleepChartWidget::paintEvent(QPaintEvent * /*event*/)
{
    // QPainter создаётся ЛОКАЛЬНО и только здесь.
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, m_antialiasing);   // до примитивов

    const int n = m_model->rowCount();
    if (n == 0) {
        p.setPen(QColor("#888888"));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Нет данных для графика"));
        return;
    }

    const QRect plot = plotRect();
    const int first = visibleFirst();
    const int cnt = visibleCount();
    const int maxH = maxHours();
    const double slotW = double(plot.width()) / cnt;
    const double barW = qMin(slotW * 0.6, 48.0);

    auto yFor = [&](double minutes) {
        return plot.bottom() - minutes / (maxH * 60.0) * plot.height();
    };

    // 1. Зона нормы 7-9 ч: полупрозрачная заливка (QBrush + alpha), без контура.
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(QColor(46, 204, 113, 40)));
    p.drawRect(QRectF(plot.left(), yFor(9 * 60), plot.width(),
                      yFor(7 * 60) - yFor(9 * 60)));
    p.setPen(QColor("#27ae60"));
    p.drawText(QRectF(plot.left() + 4, yFor(9 * 60), 120, 14),
               Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("норма 7-9 ч"));

    // 2. Сетка и подписи оси Y.
    for (int h = 0; h <= maxH; h += 2) {
        const double y = yFor(h * 60);
        p.setPen(QPen(QColor(0, 0, 0, 30), 1));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(QColor("#555555"));
        p.drawText(QRectF(0, y - 9, plot.left() - 6, 18),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("%1 ч").arg(h));
    }

    // 3. Столбцы: перо и кисть выставляются перед каждым примитивом.
    for (int j = 0; j < cnt; ++j) {
        const int row = first + j;
        const int minutes = m_model->index(row, SleepModel::DurationCol)
                                .data(SleepModel::DurationRole).toInt();
        const double x = plot.left() + j * slotW + (slotW - barW) / 2.0;
        const double y = yFor(minutes);
        const QRectF bar(x, y, barW, plot.bottom() - y);

        const QColor c = qualityColor(minutes);
        if (row == m_hoverRow) {
            p.setBrush(c.lighter(120));
            p.setPen(QPen(c.darker(150), 2));
        } else {
            p.setBrush(c);
            p.setPen(Qt::NoPen);
        }
        p.drawRect(bar);

        // Значение над столбцом и дата под ним, если хватает места.
        p.setBrush(Qt::NoBrush);
        if (slotW >= 30) {
            p.setPen(QColor("#333333"));
            p.drawText(QRectF(x - 10, y - 18, barW + 20, 16), Qt::AlignCenter,
                       QString::number(minutes / 60.0, 'f', 1));
        }
        if (slotW >= 38) {
            const QString date = m_model->index(row, SleepModel::DateCol)
            .data(Qt::EditRole).toDate().toString("dd.MM");
            p.setPen(QColor("#555555"));
            p.drawText(QRectF(plot.left() + j * slotW, plot.bottom() + 4, slotW, 16),
                       Qt::AlignCenter, date);
        }
    }

    // 4. Оси.
    p.setPen(QPen(QColor("#555555"), 1));
    p.drawLine(plot.bottomLeft(), plot.bottomRight());
    p.drawLine(plot.topLeft(), plot.bottomLeft());

    // 5. Линия среднего значения: пунктир, изменения пера изолированы save/restore.
    qint64 totalMinutes = 0;
    for (int row = 0; row < n; ++row)
        totalMinutes += m_model->index(row, SleepModel::DurationCol).data(SleepModel::DurationRole).toInt();
    const int avg = int(totalMinutes / n);
    const double ay = yFor(avg);
    p.save();
    p.setPen(QPen(QColor("#8e44ad"), 1.5, Qt::DashLine));
    p.drawLine(QPointF(plot.left(), ay), QPointF(plot.right(), ay));
    p.restore();

    p.setPen(QColor("#8e44ad"));
    p.drawText(QRectF(plot.left(), ay - 18, plot.width() - 4, 16),
               Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("Среднее: %1").arg(SleepModel::formatDuration(avg)));
}

void SleepChartWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const int row = barRowAt(event->position().toPoint());   // Qt 6: pos() устарел
    if (row >= 0) {
        qDebug() << "[CHART] клик по столбцу, строка" << row;
        emit barClicked(row);
    }
}

void SleepChartWidget::mouseMoveEvent(QMouseEvent *event)
{
    const int row = barRowAt(event->position().toPoint());
    if (row != m_hoverRow) {
        m_hoverRow = row;
        update();
    }

    if (row >= 0) {
        const QString text = QStringLiteral("%1\nЗасыпание: %2, пробуждение: %3\nДлительность: %4")
                                 .arg(m_model->index(row, SleepModel::DateCol).data().toString(),
                                      m_model->index(row, SleepModel::SleepCol).data().toString(),
                                      m_model->index(row, SleepModel::WakeCol).data().toString(),
                                      m_model->index(row, SleepModel::DurationCol).data().toString());
        QToolTip::showText(event->globalPosition().toPoint(), text, this);
    } else {
        QToolTip::hideText();
    }
    // Лог здесь не пишем: move приходит десятки раз в секунду.
}

void SleepChartWidget::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (m_hoverRow != -1) {
        m_hoverRow = -1;
        update();
    }
}