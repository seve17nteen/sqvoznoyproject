#include "sleepimport.h"

#include <QFile>
#include <QStringConverter>
#include <QStringList>
#include <QThread>

void SleepImport::readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit completed({}, file.errorString());
        return;
    }

    QList<SleepRecord> records;
    int lastProgress = -1;
    int lineNumber = 0;
    const qint64 size = file.size();
    qint64 bytesRead = 0;
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    while (!file.atEnd()) {
        if (QThread::currentThread()->isInterruptionRequested())
            return;

        const auto bytes = file.readLine();
        if (bytes.isEmpty())
            break;
        bytesRead += bytes.size();
        ++lineNumber;
        QString line = decoder(bytes);
        if (decoder.hasError()) {
            emit completed({}, tr("Строка %1 содержит неверный UTF-8.").arg(lineNumber));
            return;
        }
        while (line.endsWith(u'\n') || line.endsWith(u'\r'))
            line.chop(1);
        if (line.trimmed().isEmpty())
            continue;
        const auto cells = line.split(u'\t');
        if (lineNumber == 1 && cells.value(0) == QStringLiteral("Дата"))
            continue;

        SleepRecord record{
            QDate::fromString(cells.value(0), Qt::ISODate),
            QTime::fromString(cells.value(1), "HH:mm"),
            QTime::fromString(cells.value(2), "HH:mm"),
            cells.mid(3).join(u'\t')
        };
        if (!record.date.isValid() || !record.sleepTime.isValid() || !record.wakeTime.isValid()) {
            emit completed({}, tr("Проверьте дату и время в строке %1.").arg(lineNumber));
            return;
        }
        records.append(record);

        const int percent = size > 0 ? qMin(100, int(100.0 * bytesRead / size)) : 100;
        if (percent != lastProgress) {
            emit progress(percent);
            lastProgress = percent;
        }
    }
    if (file.error() != QFileDevice::NoError) {
        emit completed({}, file.errorString());
        return;
    }
    emit completed(records, {});
}
