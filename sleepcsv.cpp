#include "sleepcsv.h"

#include <QFile>
#include <QSaveFile>
#include <QStringConverter>
#include <QStringList>

namespace {
const QStringList header{"date", "sleepTime", "wakeTime", "note"};

QString escape(QString field)
{
    field.replace(u'"', QStringLiteral("\"\""));
    return u'"' + field + u'"';
}

std::optional<QList<QStringList>> readRows(const QString &text)
{
    QList<QStringList> rows;
    QStringList row;
    QString field;
    bool quoted = false;
    bool closed = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (quoted) {
            if (ch != u'"') {
                field += ch;
            } else if (i + 1 < text.size() && text.at(i + 1) == u'"') {
                field += u'"';
                ++i;
            } else {
                quoted = false;
                closed = true;
            }
        } else if (ch == u',' || ch == u'\n' || ch == u'\r') {
            row.append(field);
            field.clear();
            closed = false;
            if (ch != u',') {
                rows.append(row);
                row.clear();
                if (ch == u'\r' && i + 1 < text.size() && text.at(i + 1) == u'\n')
                    ++i;
            }
        } else if (ch == u'"' && !closed && field.isEmpty()) {
            quoted = true;
        } else if (closed || ch == u'"') {
            return std::nullopt;
        } else {
            field += ch;
        }
    }
    if (quoted)
        return std::nullopt;
    if (!row.isEmpty() || !field.isEmpty() || closed) {
        row.append(field);
        rows.append(row);
    }
    return rows;
}
}

bool SleepCsv::save(const QString &path, const QList<SleepRecord> &records, QString &error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    const auto heading = (header.join(u',') + QStringLiteral("\r\n")).toUtf8();
    if (file.write(heading) != heading.size()) {
        error = file.errorString();
        return false;
    }
    for (const SleepRecord &record : records) {
        const QStringList cells{record.date.toString(Qt::ISODate),
                                record.sleepTime.toString("HH:mm"),
                                record.wakeTime.toString("HH:mm"), escape(record.note)};
        const auto bytes = (cells.join(u',') + QStringLiteral("\r\n")).toUtf8();
        if (file.write(bytes) != bytes.size()) {
            error = file.errorString();
            return false;
        }
    }
    if (!file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

std::optional<QList<SleepRecord>> SleepCsv::load(const QString &path, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return std::nullopt;
    }
    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder(file.readAll());
    if (file.error() != QFileDevice::NoError || decoder.hasError()) {
        error = QStringLiteral("Не удалось прочитать CSV в кодировке UTF-8.");
        return std::nullopt;
    }
    const auto rows = readRows(text);
    if (!rows || rows->isEmpty() || rows->first() != header) {
        error = QStringLiteral("Неверный заголовок или формат CSV.");
        return std::nullopt;
    }
    QList<SleepRecord> records;
    for (qsizetype i = 1; i < rows->size(); ++i) {
        const auto &row = rows->at(i);
        SleepRecord record{QDate::fromString(row.value(0), Qt::ISODate),
                           QTime::fromString(row.value(1), "HH:mm"),
                           QTime::fromString(row.value(2), "HH:mm"), row.value(3)};
        if (row.size() != header.size() || !record.date.isValid() || !record.sleepTime.isValid()
            || !record.wakeTime.isValid()) {
            error = QStringLiteral("Неполная или неверная запись CSV №%1.").arg(i);
            return std::nullopt;
        }
        records.append(record);
    }
    return records;
}
