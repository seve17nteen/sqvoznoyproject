#pragma once

#include "sleepmodel.h"

class SleepImport : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    void readFile(const QString &path);

signals:
    void progress(int percent);
    void completed(const QList<SleepRecord> &records, const QString &error);
};
