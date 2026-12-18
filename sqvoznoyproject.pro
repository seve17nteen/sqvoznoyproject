QT += widgets sql network svg
linux {
    QT += dbus
    DEFINES += USE_DBUS_NOTIFICATIONS
}
INCLUDEPATH += tests src/core src/models src/widgets src/windows src/storage src/network src/api
RESOURCES += resources/resources.qrc

CONFIG += c++17 console
DEFINES += QT_MESSAGELOGCONTEXT

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    tests/release_smoke.cpp \
    src/widgets/adaptivefield.cpp \
    src/widgets/digitfilter.cpp \
    src/core/logger.cpp \
    src/core/platformservices.cpp \
    src/core/main.cpp \
    src/windows/mainwindow.cpp \
    src/widgets/sleepchart.cpp \
    src/storage/sleepcsv.cpp \
    src/storage/sleepdatabase.cpp \
    src/widgets/sleepdelegate.cpp \
    src/storage/sleepimport.cpp \
    src/models/sleepmodel.cpp \
    src/network/sleepshare.cpp \
    src/storage/sleepxml.cpp \
    src/storage/sleepstorage.cpp \
    src/api/weatherclient.cpp \
    src/api/weatherdata.cpp

HEADERS += \
    tests/release_smoke.h \
    src/widgets/adaptivefield.h \
    src/widgets/digitfilter.h \
    src/core/logger.h \
    src/core/platformservices.h \
    src/windows/mainwindow.h \
    src/widgets/sleepchart.h \
    src/storage/sleepcsv.h \
    src/storage/sleepdatabase.h \
    src/widgets/sleepdelegate.h \
    src/storage/sleepimport.h \
    src/models/sleepmodel.h \
    src/models/sleeptableproxy.h \
    src/network/sleepshare.h \
    src/storage/sleepxml.h \
    src/storage/sleepstorage.h \
    src/api/weatherclient.h \
    src/api/weatherdata.h \
    src/widgets/widgets.h

FORMS += \
    src/windows/mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
