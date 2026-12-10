#pragma once

#include "sleepmodel.h"
#include <optional>

namespace SleepCsv {
bool save(const QString &path, const QList<SleepRecord> &records, QString &error);
std::optional<QList<SleepRecord>> load(const QString &path, QString &error);
}
