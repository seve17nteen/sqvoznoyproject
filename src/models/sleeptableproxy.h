#pragma once

#include "sleepmodel.h"
#include <QSortFilterProxyModel>

// Adapts the model to the visible table and chart without changing stored rows.
class SleepTableProxy final : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    void setDurationFilter(int filter)
    {
        if (m_filter == filter)
            return;
        m_filter = filter;
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override
    {
        const int minutes = sourceModel()->index(row, SleepModel::DurationCol, parent)
                                .data(SleepModel::DurationRole).toInt();
        static constexpr int LOWER_SLEEP_MINUTES = 7 * 60;
        static constexpr int UPPER_SLEEP_MINUTES = 9 * 60;
        switch (m_filter) {
        case 1: return minutes < LOWER_SLEEP_MINUTES;
        case 2: return minutes >= LOWER_SLEEP_MINUTES && minutes <= UPPER_SLEEP_MINUTES;
        case 3: return minutes > UPPER_SLEEP_MINUTES;
        default: return true;
        }
    }

private:
    int m_filter = 0;
};
