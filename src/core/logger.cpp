#include "logger.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>
#include <memory>

namespace {
constexpr qint64 MAX_LOG_BYTES = 1024 * 1024;
constexpr auto APPEND_MODE = QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text;

// Qt installs a single process-level callback which cannot capture an instance.
struct LogState
{
    QMutex mutex;
    std::unique_ptr<QFile> file;
    QtMessageHandler previousHandler = nullptr;
    bool installed = false;
};

LogState &logState()
{
    static LogState state;
    return state;
}

}

QString Logger::levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:    return QStringLiteral("ОТЛАДКА");
    case QtInfoMsg:     return QStringLiteral("СВЕДЕНИЕ");
    case QtWarningMsg:  return QStringLiteral("ПРЕДУПРЕЖДЕНИЕ");
    case QtCriticalMsg: return QStringLiteral("ОТКАЗ");
    case QtFatalMsg:    return QStringLiteral("АВАРИЯ");
    }
    return QStringLiteral("НЕИЗВЕСТНО");
}

QString Logger::filePath()
{
    auto &state = logState();
    const QMutexLocker lock(&state.mutex);
    return state.file ? state.file->fileName() : QString();
}

bool Logger::install(const QString &directory, QString *error)
{
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = QStringLiteral("Не удалось создать каталог журнала: %1").arg(directory);
        return false;
    }

    const auto path = QDir(directory).filePath(QStringLiteral("app.log"));
    auto candidate = std::make_unique<QFile>(path);
    if (!candidate->open(APPEND_MODE)) {
        if (error)
            *error = QStringLiteral("Не удалось открыть журнал: %1").arg(candidate->errorString());
        return false;
    }

    auto &state = logState();
    const QMutexLocker lock(&state.mutex);
    state.file = std::move(candidate);
    if (!state.installed) {
        state.previousHandler = qInstallMessageHandler(&Logger::messageHandler);
        state.installed = true;
    }
    return true;
}

void Logger::shutdown()
{
    auto &state = logState();
    const QMutexLocker lock(&state.mutex);
    if (state.installed) {
        qInstallMessageHandler(state.previousHandler);
        state.installed = false;
    }
    state.file.reset();
}

void Logger::messageHandler(QtMsgType type,
                            const QMessageLogContext &context,
                            const QString &message)
{
    const QString stamp = QDateTime::currentDateTime()
                              .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    const QString fileName = QString::fromUtf8(context.file ? context.file :
"неизвестно");
    const QString functionName = QString::fromUtf8(context.function ?
context.function : "неизвестно");

    QString line = stamp;
    line += QStringLiteral(" [") + levelName(type) + QStringLiteral("] ");
    line += message;
    line += QStringLiteral(" | ") + fileName + QLatin1Char(':') +
QString::number(context.line);
    line += QStringLiteral(" | ") + functionName;

    // Консоль: обычные сообщения - в поток вывода, проблемы - в поток ошибок.
    // Средства логирования здесь вызывать нельзя: обработчик вызовет сам себя.
    const bool isProblem = (type == QtWarningMsg || type == QtCriticalMsg || type
== QtFatalMsg);
    std::FILE *stream = isProblem ? stderr : stdout;

    // Консоль Windows разбирает вывод в системной кодировке, а не в UTF-8.
    const QByteArray consoleBytes = line.toLocal8Bit();
    std::fprintf(stream, "%s\n", consoleBytes.constData());
    std::fflush(stream);

    auto &state = logState();
    const QMutexLocker lock(&state.mutex);
    if (!state.file)
        return;

    // Rotate only if rename succeeds. A failed rotation must not truncate the active log.
    if (state.file->size() > MAX_LOG_BYTES) {
        const auto path = state.file->fileName();
        const auto archive = path + QStringLiteral(".1");
        state.file->close();
        QFile::remove(archive);
        QFile::rename(path, archive);
        if (!state.file->open(APPEND_MODE)) {
            state.file.reset();
            return;
        }
    }

    QTextStream out(state.file.get());
    out.setEncoding(QStringConverter::Utf8);
    out << line << '\n';
    out.flush(); // Preserve the last line even if Qt aborts after a fatal message.
}
