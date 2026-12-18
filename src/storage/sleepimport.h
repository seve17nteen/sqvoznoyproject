#pragma once

#include "sleepmodel.h"

// Worker that validates an entire TSV file before emitting a result.
class SleepImport : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    // Runs in the worker thread and stops quietly when interruption is requested.
    void readFile(const QString &path);

signals:
    void progress(int percent);
    void completed(const QList<SleepRecord> &records, const QString &error);
};
