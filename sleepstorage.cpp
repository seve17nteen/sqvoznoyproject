#include "sleepstorage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

QString SleepStorage::jsonPath()
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return directory.isEmpty() ? QString() : QDir(directory).filePath("sleep-log.json");
}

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
    return QJsonDocument(QJsonObject{{"version", 1}, {"records", rows}}).toJson();
}

std::optional<QList<SleepRecord>> SleepStorage::fromJson(const QByteArray &bytes, QString &error)
{
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = QStringLiteral("Неверный JSON: %1").arg(parseError.errorString());
        return std::nullopt;
    }
    const auto root = document.object();
    if (!document.isObject() || root.value("version").toDouble() != 1
        || !root.value("records").isArray()) {
        error = QStringLiteral("Формат журнала не поддерживается.");
        return std::nullopt;
    }

    QList<SleepRecord> records;
    const QJsonArray rows = root.value("records").toArray();
    for (const auto &row : rows) {
        const auto item = row.toObject();
        SleepRecord record{
            QDate::fromString(item.value("date").toString(), Qt::ISODate),
            QTime::fromString(item.value("sleepTime").toString(), "HH:mm"),
            QTime::fromString(item.value("wakeTime").toString(), "HH:mm"),
            item.value("note").toString()
        };
        if (!row.isObject() || !record.date.isValid() || !record.sleepTime.isValid()
            || !record.wakeTime.isValid() || !item.value("note").isString()) {
            error = QStringLiteral("Недопустимая запись №%1.").arg(records.size() + 1);
            return std::nullopt;
        }
        records.append(record);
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
