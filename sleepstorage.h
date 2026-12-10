#pragma once

#include "sleepmodel.h"
#include <QByteArray>
#include <optional>

namespace SleepStorage {
QString jsonPath();
QByteArray toJson(const QList<SleepRecord> &records);
std::optional<QList<SleepRecord>> fromJson(const QByteArray &bytes, QString &error);
bool save(const QString &path, const QList<SleepRecord> &records, QString &error);
std::optional<QList<SleepRecord>> load(const QString &path, QString &error);
}
