#include "sleepmodel.h"
#include "sleepdatabase.h"
#include "sleepstorage.h"
#include <QDebug>
#include <QFile>

SleepModel::SleepModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    qDebug() << "[MODEL] создана SleepModel";
}

SleepModel::~SleepModel() = default;

QString SleepModel::openStorage()
{
    const QString path = SleepDatabase::defaultPath();
    auto database = std::make_unique<SleepDatabase>(path);
    const bool migrate = !QFile::exists(path) && QFile::exists(SleepStorage::jsonPath());
    QString error;
    const auto backup = migrate ? SleepStorage::load(SleepStorage::jsonPath(), error)
                                : std::optional<QList<SleepRecord>>{};
    if (migrate && !backup)
        return error;
    if (!database->open() || (backup && !database->replace(*backup)))
        return database->error();
    const auto records = database->load();
    if (!records)
        return database->error();
    if (!replaceRecords(*records))
        return QStringLiteral("В базе есть записи с недопустимой датой или временем.");
    m_database = std::move(database);
    return {};
}

bool SleepModel::persist(const QList<SleepRecord> &records)
{
    if (!m_database || m_database->replace(records))
        return true;
    emit storageError(m_database->error());
    return false;
}

int SleepModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_records.size());
}

int SleepModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(ColumnCount);
}

QVariant SleepModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_records.size())
        return QVariant();

    const SleepRecord &r = m_records.at(index.row());

    if (role == DurationRole)
        return durationMinutes(r);

    if (role == SortRole)
        return index.column() == DurationCol ? QVariant(durationMinutes(r)) : data(index, Qt::EditRole);

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case DateCol:     return r.date.toString("dd.MM.yyyy");
        case SleepCol:    return r.sleepTime.toString("HH:mm");
        case WakeCol:     return r.wakeTime.toString("HH:mm");
        case DurationCol: return formatDuration(durationMinutes(r));
        case NoteCol:     return r.note;
        }
    } else if (role == Qt::EditRole) {
        // Для редакторов отдаём "родные" типы, а не строки.
        switch (index.column()) {
        case DateCol:  return r.date;
        case SleepCol: return r.sleepTime;
        case WakeCol:  return r.wakeTime;
        case NoteCol:  return r.note;
        }
    } else if (role == Qt::TextAlignmentRole) {
        if (index.column() != NoteCol)
            return int(Qt::AlignCenter);
    }
    return QVariant();
}

bool SleepModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || role != Qt::EditRole
        || index.row() < 0 || index.row() >= m_records.size())
        return false;

    auto updated = m_records;
    SleepRecord &r = updated[index.row()];

    switch (index.column()) {
    case DateCol: {
        const QDate d = value.toDate();
        if (!d.isValid()) return false;
        r.date = d;
        break;
    }
    case SleepCol: {
        const QTime t = value.toTime();
        if (!t.isValid()) return false;
        r.sleepTime = t;
        break;
    }
    case WakeCol: {
        const QTime t = value.toTime();
        if (!t.isValid()) return false;
        r.wakeTime = t;
        break;
    }
    case NoteCol:
        r.note = value.toString();
        break;
    default:
        return false;
    }

    if (!persist(updated))
        return false;
    m_records = updated;

    // Время засыпания/пробуждения меняет и длительность (колонки идут подряд).
    if (index.column() == SleepCol || index.column() == WakeCol)
        emit dataChanged(this->index(index.row(), SleepCol),
                         this->index(index.row(), DurationCol));
    else
        emit dataChanged(index, index);

    qInfo() << "[MODEL] обновлена строка" << index.row() << "колонка" << index.column();
    return true;
}

QVariant SleepModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return QVariant();

    if (orientation == Qt::Horizontal) {
        switch (section) {
        case DateCol:     return QStringLiteral("Дата");
        case SleepCol:    return QStringLiteral("Засыпание");
        case WakeCol:     return QStringLiteral("Пробуждение");
        case DurationCol: return QStringLiteral("Длительность");
        case NoteCol:     return QStringLiteral("Заметка");
        }
        return QVariant();
    }
    return section + 1;
}

Qt::ItemFlags SleepModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags f = QAbstractTableModel::flags(index);
    // Длительность вычисляется, редактировать её нельзя.
    if (index.isValid() && index.column() != DurationCol)
        f |= Qt::ItemIsEditable;
    return f;
}

bool SleepModel::addRecord(const SleepRecord &rec)
{
    return addRecords({rec});
}

bool SleepModel::removeRecord(int row)
{
    if (row < 0 || row >= m_records.size())
        return false;
    auto updated = m_records;
    updated.removeAt(row);
    if (!persist(updated))
        return false;
    beginRemoveRows(QModelIndex(), row, row);
    m_records = updated;
    endRemoveRows();
    qDebug() << "[MODEL] removeRecord: удалена строка" << row
             << ", осталось" << m_records.size();
    return true;
}

bool SleepModel::addRecords(const QList<SleepRecord> &records)
{
    if (records.isEmpty())
        return true;
    for (const SleepRecord &record : records) {
        if (!record.date.isValid() || !record.sleepTime.isValid() || !record.wakeTime.isValid()) {
            emit storageError(QStringLiteral("Дата, время засыпания и пробуждения обязательны."));
            return false;
        }
    }
    const int first = rowCount();
    auto updated = m_records;
    updated.append(records);
    if (!persist(updated))
        return false;
    beginInsertRows({}, first, first + int(records.size()) - 1);
    m_records = updated;
    endInsertRows();
    return true;
}

bool SleepModel::clear()
{
    return replaceRecords({});
}

bool SleepModel::replaceRecords(const QList<SleepRecord> &records)
{
    for (const SleepRecord &record : records) {
        if (!record.date.isValid() || !record.sleepTime.isValid() || !record.wakeTime.isValid()) {
            emit storageError(QStringLiteral("Дата, время засыпания и пробуждения обязательны."));
            return false;
        }
    }
    if (!persist(records))
        return false;
    beginResetModel();
    m_records = records;
    endResetModel();
    return true;
}

int SleepModel::durationMinutes(const SleepRecord &rec)
{
    int mins = rec.sleepTime.secsTo(rec.wakeTime) / 60;
    if (mins < 0)
        mins += 24 * 60;    // уснул до полуночи, проснулся после
    return mins;
}

int SleepModel::averageMinutes() const
{
    if (m_records.isEmpty())
        return 0;
    qint64 sum = 0;
    for (const SleepRecord &r : m_records)
        sum += durationMinutes(r);
    return int(sum / m_records.size());
}

QString SleepModel::formatDuration(int minutes)
{
    return QStringLiteral("%1 ч %2 мин").arg(minutes / 60).arg(minutes % 60);
}
