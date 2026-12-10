#include "sleepdatabase.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

SleepDatabase::SleepDatabase(const QString &path) : m_path(path)
{
}

SleepDatabase::~SleepDatabase()
{
    if (m_db.isValid()) {
        const auto connection = m_db.connectionName();
        m_db.close();
        m_db = {};
        QSqlDatabase::removeDatabase(connection);
    }
}

QString SleepDatabase::defaultPath()
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return directory.isEmpty() ? QString() : QDir(directory).filePath("sleep-log.sqlite");
}

bool SleepDatabase::open()
{
    if (m_path.isEmpty() || (m_path != ":memory:" && !QDir().mkpath(QFileInfo(m_path).absolutePath()))) {
        m_error = QStringLiteral("Не удалось создать каталог базы данных.");
        return false;
    }
    if (!QSqlDatabase::isDriverAvailable("QSQLITE")) {
        m_error = QStringLiteral("Драйвер QSQLITE недоступен.");
        return false;
    }
    if (m_path != ":memory:") {
        m_lock = std::make_unique<QLockFile>(m_path + ".lock");
        m_lock->setStaleLockTime(0);
        if (!m_lock->tryLock()) {
            m_error = QStringLiteral("База данных занята другим экземпляром трекера.");
            return false;
        }
    }
    m_db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    m_db.setDatabaseName(m_path);
    if (!m_db.open()) {
        m_error = m_db.lastError().text();
        return false;
    }
    QSqlQuery query(m_db);
    if (!query.exec("CREATE TABLE IF NOT EXISTS sleep_records (id INTEGER PRIMARY KEY, "
                    "date TEXT NOT NULL, sleep_time TEXT NOT NULL, wake_time TEXT NOT NULL, note TEXT NOT NULL)")) {
        m_error = query.lastError().text();
        return false;
    }
    return true;
}

std::optional<QList<SleepRecord>> SleepDatabase::load()
{
    QSqlQuery query(m_db);
    if (!query.exec("SELECT date, sleep_time, wake_time, note FROM sleep_records ORDER BY id")) {
        m_error = query.lastError().text();
        return std::nullopt;
    }
    QList<SleepRecord> records;
    while (query.next()) {
        const SleepRecord record{
            QDate::fromString(query.value(0).toString(), Qt::ISODate),
            QTime::fromString(query.value(1).toString(), "HH:mm"),
            QTime::fromString(query.value(2).toString(), "HH:mm"),
            query.value(3).toString()
        };
        if (!record.date.isValid() || !record.sleepTime.isValid() || !record.wakeTime.isValid()) {
            m_error = QStringLiteral("В базе найдена запись с неверной датой или временем.");
            return std::nullopt;
        }
        records.append(record);
    }
    return records;
}

bool SleepDatabase::replace(const QList<SleepRecord> &records)
{
    if (!m_db.transaction()) {
        m_error = m_db.lastError().text();
        return false;
    }
    QSqlQuery query(m_db);
    auto rollback = [this, &query] {
        m_error = query.lastError().isValid() ? query.lastError().text() : m_db.lastError().text();
        query.finish();
        m_db.rollback();
        return false;
    };
    if (!query.exec("DELETE FROM sleep_records")
        || !query.prepare("INSERT INTO sleep_records(date, sleep_time, wake_time, note) VALUES (?, ?, ?, ?)"))
        return rollback();
    for (const SleepRecord &record : records) {
        query.bindValue(0, record.date.toString(Qt::ISODate));
        query.bindValue(1, record.sleepTime.toString("HH:mm"));
        query.bindValue(2, record.wakeTime.toString("HH:mm"));
        query.bindValue(3, record.note.isNull() ? QStringLiteral("") : record.note);
        if (!query.exec())
            return rollback();
    }
    if (!m_db.commit())
        return rollback();
    return true;
}
