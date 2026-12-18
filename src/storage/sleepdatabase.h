#pragma once

#include "sleepmodel.h"
#include <QSqlDatabase>
#include <QLockFile>
#include <optional>

// Owns one SQLite connection and lock; serializes whole-journal writes.
class SleepDatabase
{
public:
    explicit SleepDatabase(const QString &path);
    ~SleepDatabase();
    Q_DISABLE_COPY(SleepDatabase)

    static QString defaultPath();
    bool open();
    std::optional<QList<SleepRecord>> load();
    bool replace(const QList<SleepRecord> &records);
    QString error() const { return m_error; }

private:
    QSqlDatabase m_db;
    QString m_path;
    QString m_error;
    std::unique_ptr<QLockFile> m_lock;
};
