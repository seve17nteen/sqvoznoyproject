#include "mainwindow.h"
#include "logger.h"
#include "sleepmodel.h"
#include "sleepxml.h"

#include <QApplication>
#include <QStandardPaths>
#include <QDir>
#include <QPixmap>
#include <QSettings>
#include <QUuid>

// Release smoke test uses a unique test profile, never a real journal.
static int smokeTest(const QString &screenshot)
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName(QStringLiteral("SleepTrackerSmoke-") + QUuid::createUuid().toString(QUuid::Id128));
    const auto dataRoot = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dataRoot.isEmpty())
        return 1;
    int result = 0;
    {
        MainWindow window;
        auto *model = window.findChild<SleepModel *>();
        if (!model || !model->addRecord({QDate(2026, 12, 8), QTime(23, 0), QTime(7, 0), QStringLiteral("Демо: через полночь")})
            || !model->addRecord({QDate(2026, 12, 9), QTime(0, 30), QTime(6, 30), QStringLiteral("Демо: утро")})
            || model->count() != 2 || model->averageMinutes() != 420) {
            result = 2;
        } else {
            window.show();
            QApplication::processEvents();
            if (!window.grab().save(screenshot))
                result = 3;
            QString error;
            const auto xmlPath = QDir(dataRoot).filePath(QStringLiteral("smoke.xml"));
            const bool saved = SleepXml::save(xmlPath, model->records(), error);
            const auto reloaded = saved ? SleepXml::load(xmlPath, error) : std::nullopt;
            if (!result && (!reloaded || reloaded->size() != 2
                || reloaded->at(0).note != model->records().at(0).note
                || SleepModel::durationMinutes(reloaded->at(0)) != 480))
                result = 5;
        }
    }
    if (!result) {
        if (QSettings().value(QStringLiteral("window/geometry")).toByteArray().isEmpty())
            result = 6;
        MainWindow reopened;
        const auto *model = reopened.findChild<SleepModel *>();
        if (!result && (!model || model->count() != 2 || model->averageMinutes() != 420))
            result = 4;
    }
    QSettings settings;
    settings.clear();
    settings.sync();
    QDir(dataRoot).removeRecursively();
    return result;
}

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName("Roman");
    QCoreApplication::setApplicationName("SleepTracker");
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Трекер сна"));
    const auto args = a.arguments();
    if (args.size() == 3 && args.at(1) == QStringLiteral("--release-smoke"))
        return smokeTest(args.at(2));
    QString error;
    const auto dataRoot = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!Logger::install(dataRoot, &error))
        qCritical().noquote() << error;
    qInfo() << "Запуск трекера сна";
    int result = 0;
    {
        MainWindow w;
        w.show();
        result = QApplication::exec();
    }
    qInfo() << "Трекер завершил работу, код" << result;
    Logger::shutdown();
    return result;
}
