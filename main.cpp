#include "mainwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName("Roman");
    QCoreApplication::setApplicationName("SleepTracker");
    MainWindow w;
    w.show();
    return QApplication::exec();
}
