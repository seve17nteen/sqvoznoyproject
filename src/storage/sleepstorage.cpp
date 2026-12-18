#include "sleepstorage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
constexpr int JOURNAL_FORMAT_VERSION = 1;
}

// Validation is shared by the file formats; readers still check their own framing and field types.
std::optional<SleepRecord> SleepStorage::parseRecord(const QString &date, const QString &sleepTime,
                                                   const QString &wakeTime, const QString &note)
{
    const SleepRecord record{QDate::fromString(date, Qt::ISODate),
                             QTime::fromString(sleepTime, QStringLiteral("HH:mm")),
                             QTime::fromString(wakeTime, QStringLiteral("HH:mm")), note};
    if (!record.date.isValid() || !record.sleepTime.isValid() || !record.wakeTime.isValid())
        return std::nullopt;
    return record;
}

QString SleepStorage::jsonPath()
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return directory.isEmpty() ? QString() : QDir(directory).filePath("sleep-log.json");
}

// Emit the versioned exchange/backup payload in the journal field format.
QByteArray SleepStorage::toJson(const QList<SleepRecord> &records)
{
    QJsonArray rows;
    for (const SleepRecord &record : records) {
        rows.append(QJsonObject{
            {"date", record.date.toString(Qt::ISODate)},
            {"sleepTime", record.sleepTime.toString("HH:mm")},
            {"wakeTime", record.wakeTime.toString("HH:mm")},
            {"note", record.note}
        });
    }
    return QJsonDocument(QJsonObject{{"version", JOURNAL_FORMAT_VERSION}, {"records", rows}}).toJson();
}

// Reject the entire snapshot if any row is malformed.
std::optional<QList<SleepRecord>> SleepStorage::fromJson(const QByteArray &bytes, QString &error)
{
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = QStringLiteral("Неверный JSON: %1").arg(parseError.errorString());
        return std::nullopt;
    }
    const auto root = document.object();
    if (!document.isObject() || root.value("version").toDouble() != JOURNAL_FORMAT_VERSION
        || !root.value("records").isArray()) {
        error = QStringLiteral("Формат журнала не поддерживается.");
        return std::nullopt;
    }

    QList<SleepRecord> records;
    const QJsonArray rows = root.value("records").toArray();
    for (const auto &row : rows) {
        const auto item = row.toObject();
        const auto record = parseRecord(item.value("date").toString(), item.value("sleepTime").toString(),
                                        item.value("wakeTime").toString(), item.value("note").toString());
        if (!row.isObject() || !record || !item.value("note").isString()) {
            error = QStringLiteral("Недопустимая запись №%1.").arg(records.size() + 1);
            return std::nullopt;
        }
        records.append(*record);
    }
    return records;
}

bool SleepStorage::save(const QString &path, const QList<SleepRecord> &records, QString &error)
{
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) {
        error = QStringLiteral("Не удалось создать каталог журнала.");
        return false;
    }
    QSaveFile file(path);
    const auto bytes = toJson(records);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

std::optional<QList<SleepRecord>> SleepStorage::load(const QString &path, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return std::nullopt;
    }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        error = file.errorString();
        return std::nullopt;
    }
    return fromJson(bytes, error);
}
