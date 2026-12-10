#include "mainwindow.h"
#include "logger.h"

#include <QApplication>
#include <QStandardPaths>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName("Roman");
    QCoreApplication::setApplicationName("SleepTracker");
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Трекер сна"));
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
