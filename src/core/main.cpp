#include "mainwindow.h"
#include "logger.h"
#include "release_smoke.h"

#include <QApplication>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThreadPool>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName("Roman");
    QCoreApplication::setApplicationName("SleepTracker");
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.1"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Трекер сна"));
    const auto args = a.arguments();
    if (args.size() == 3 && args.at(1) == QStringLiteral("--release-smoke"))
        return runReleaseSmoke(args.at(2));
    if (args.size() == 3 && args.at(1) == QStringLiteral("--demo-profile")) {
        static const QRegularExpression safeName(QStringLiteral("^[a-zA-Z0-9_-]{1,24}$"));
        if (!safeName.match(args.at(2)).hasMatch())
            return 7;
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("SleepTrackerDemo-") + args.at(2));
        QGuiApplication::setApplicationDisplayName(QStringLiteral("Трекер сна (демо)"));
    } else if (args.size() > 1) {
        return 7;
    }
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
    QThreadPool::globalInstance()->waitForDone();
    Logger::shutdown();
    return result;
}
