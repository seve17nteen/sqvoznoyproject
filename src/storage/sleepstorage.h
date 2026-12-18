#pragma once

#include "sleepmodel.h"
#include <QByteArray>
#include <optional>

namespace SleepStorage {
// Shared date/time contract for JSON, XML, CSV and TSV journal records.
std::optional<SleepRecord> parseRecord(const QString &date, const QString &sleepTime,
                                       const QString &wakeTime, const QString &note);
QString jsonPath();
QByteArray toJson(const QList<SleepRecord> &records);
std::optional<QList<SleepRecord>> fromJson(const QByteArray &bytes, QString &error);
bool save(const QString &path, const QList<SleepRecord> &records, QString &error);
std::optional<QList<SleepRecord>> load(const QString &path, QString &error);
}
