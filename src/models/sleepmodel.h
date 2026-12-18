#ifndef SLEEPMODEL_H
#define SLEEPMODEL_H

#include <QAbstractTableModel>
#include <QDate>
#include <QTime>
#include <QString>
#include <memory>

class SleepDatabase;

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
class SleepModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { DateCol = 0, SleepCol, WakeCol, DurationCol, NoteCol, ColumnCount };
    enum Role { DurationRole = Qt::UserRole + 1, SortRole };   // длительность в минутах

    explicit SleepModel(QObject *parent = nullptr);
    ~SleepModel() override;
    QString openStorage();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value,
                 int role = Qt::EditRole) override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    // CRUD
    bool addRecord(const SleepRecord &rec);
    bool addRecords(const QList<SleepRecord> &records);
    bool replaceRecords(const QList<SleepRecord> &records);
    const QList<SleepRecord> &records() const { return m_records; }
    bool removeRecord(int row);
    bool clear();

    // Статистика
    int count() const { return int(m_records.size()); }
    int averageMinutes() const;                       // 0, если записей нет
    static int durationMinutes(const SleepRecord &rec);
    static QString formatDuration(int minutes);       // "7 ч 30 мин"

signals:
    void storageError(const QString &description);

private:
    bool persist(const QList<SleepRecord> &records);
    std::unique_ptr<SleepDatabase> m_database;
    QList<SleepRecord> m_records;
};

Q_DECLARE_METATYPE(SleepRecord)

#endif // SLEEPMODEL_H
