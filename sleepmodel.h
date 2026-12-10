#ifndef SLEEPMODEL_H
#define SLEEPMODEL_H

#include <QAbstractTableModel>
#include <QDate>
#include <QTime>
#include <QString>
#include <QVector>

// Одна запись сна.
struct SleepRecord
{
    QDate date;
    QTime sleepTime;
    QTime wakeTime;
    QString note;
};

// Модель данных трекера сна. Единственный источник истины:
// таблица (view) только показывает то, что лежит здесь.
// Q_OBJECT не нужен: собственных сигналов и слотов нет, используем
// унаследованные (dataChanged, rowsInserted и т.д.).
class SleepModel : public QAbstractTableModel
{
public:
    enum Column { DateCol = 0, SleepCol, WakeCol, DurationCol, NoteCol, ColumnCount };
    enum Role { DurationRole = Qt::UserRole + 1 };   // длительность в минутах

    explicit SleepModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value,
                 int role = Qt::EditRole) override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    // CRUD
    void addRecord(const SleepRecord &rec);
    void addRecords(const QList<SleepRecord> &records);
    void replaceRecords(const QList<SleepRecord> &records);
    const QList<SleepRecord> &records() const { return m_records; }
    bool removeRecord(int row);
    void clear();

    // Статистика
    int count() const { return int(m_records.size()); }
    int averageMinutes() const;                       // 0, если записей нет
    static int durationMinutes(const SleepRecord &rec);
    static QString formatDuration(int minutes);       // "7 ч 30 мин"

private:
    QList<SleepRecord> m_records;
};

Q_DECLARE_METATYPE(SleepRecord)

#endif // SLEEPMODEL_H
