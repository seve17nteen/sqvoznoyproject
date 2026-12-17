#include "sleepxml.h"

#include <QFile>
#include <QSaveFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

bool SleepXml::save(const QString &path, const QList<SleepRecord> &records, QString &error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }

    QXmlStreamWriter writer(&file);
    writer.setAutoFormatting(true);
    writer.writeStartDocument();
    writer.writeStartElement(QStringLiteral("sleepJournal"));
    writer.writeAttribute(QStringLiteral("version"), QStringLiteral("1"));
    for (const auto &record : records) {
        writer.writeStartElement(QStringLiteral("record"));
        writer.writeAttribute(QStringLiteral("date"), record.date.toString(Qt::ISODate));
        writer.writeAttribute(QStringLiteral("sleepTime"), record.sleepTime.toString(QStringLiteral("HH:mm")));
        writer.writeAttribute(QStringLiteral("wakeTime"), record.wakeTime.toString(QStringLiteral("HH:mm")));
        writer.writeTextElement(QStringLiteral("note"), record.note);
        writer.writeEndElement();
    }
    writer.writeEndElement();
    writer.writeEndDocument();

    if (writer.hasError()) {
        error = QStringLiteral("Не удалось записать XML. Проверьте содержимое заметок и доступ к файлу.");
        return false;
    }
    if (!file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

std::optional<QList<SleepRecord>> SleepXml::load(const QString &path, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return std::nullopt;
    }

    QXmlStreamReader reader(&file);
    const auto fail = [&]() -> std::optional<QList<SleepRecord>> {
        error = QStringLiteral("Неверный XML (строка %1): %2")
                    .arg(reader.lineNumber()).arg(reader.errorString());
        return std::nullopt;
    };
    const auto isStart = [&](const char *name) {
        return reader.isStartElement() && reader.namespaceUri().isEmpty()
            && reader.name() == QLatin1String(name);
    };
    const auto readStructuralToken = [&]() {
        auto type = reader.readNext();
        while (type == QXmlStreamReader::Comment || type == QXmlStreamReader::ProcessingInstruction
               || (type == QXmlStreamReader::Characters && reader.isWhitespace()))
            type = reader.readNext();
        return type;
    };

    auto type = readStructuralToken();
    if (type == QXmlStreamReader::StartDocument)
        type = readStructuralToken();
    if (type == QXmlStreamReader::DTD) {
        reader.raiseError(QStringLiteral("Определения DTD не поддерживаются."));
        return fail();
    }
    if (!isStart("sleepJournal")
        || reader.attributes().value(QLatin1String("version")) != QLatin1String("1")) {
        if (!reader.hasError())
            reader.raiseError(QStringLiteral("Ожидается корневой элемент sleepJournal версии 1."));
        return fail();
    }

    QList<SleepRecord> records;
    while ((type = readStructuralToken()) != QXmlStreamReader::EndElement) {
        if (!isStart("record")) {
            if (!reader.hasError())
                reader.raiseError(QStringLiteral("Ожидается элемент record."));
            return fail();
        }
        const auto attributes = reader.attributes();
        SleepRecord record{
            QDate::fromString(attributes.value(QLatin1String("date")).toString(), Qt::ISODate),
            QTime::fromString(attributes.value(QLatin1String("sleepTime")).toString(), QStringLiteral("HH:mm")),
            QTime::fromString(attributes.value(QLatin1String("wakeTime")).toString(), QStringLiteral("HH:mm")),
            {}
        };
        if (!record.date.isValid() || !record.sleepTime.isValid() || !record.wakeTime.isValid()) {
            reader.raiseError(QStringLiteral("Неверные дата или время в записи №%1.").arg(records.size() + 1));
            return fail();
        }
        readStructuralToken();
        if (!isStart("note") || !reader.attributes().isEmpty()) {
            if (!reader.hasError())
                reader.raiseError(QStringLiteral("Ожидается один текстовый элемент note."));
            return fail();
        }
        record.note = reader.readElementText(QXmlStreamReader::ErrorOnUnexpectedElement);
        if (reader.hasError())
            return fail();
        if (readStructuralToken() != QXmlStreamReader::EndElement) {
            if (!reader.hasError())
                reader.raiseError(QStringLiteral("Ожидается конец элемента record."));
            return fail();
        }
        records.append(record);
    }

    if (readStructuralToken() != QXmlStreamReader::EndDocument || reader.hasError()) {
        if (!reader.hasError())
            reader.raiseError(QStringLiteral("Лишние данные после журнала."));
        return fail();
    }
    return records;
}
