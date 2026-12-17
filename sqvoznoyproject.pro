QT += widgets sql network svg
linux {
    QT += dbus
    DEFINES += USE_DBUS_NOTIFICATIONS
}
RESOURCES += resources.qrc

CONFIG += c++17 console
DEFINES += QT_MESSAGELOGCONTEXT

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    adaptivefield.cpp \
    digitfilter.cpp \
    logger.cpp \
    platformservices.cpp \
    main.cpp \
    mainwindow.cpp \
    sleepchart.cpp \
    sleepcsv.cpp \
    sleepdatabase.cpp \
    sleepdelegate.cpp \
    sleepimport.cpp \
    sleepmodel.cpp \
    sleepshare.cpp \
    sleepxml.cpp \
    sleepstorage.cpp \
    weatherclient.cpp \
    weatherdata.cpp

HEADERS += \
    adaptivefield.h \
    digitfilter.h \
    logger.h \
    platformservices.h \
    mainwindow.h \
    sleepchart.h \
    sleepcsv.h \
    sleepdatabase.h \
    sleepdelegate.h \
    sleepimport.h \
    sleepmodel.h \
    sleepshare.h \
    sleepxml.h \
    sleepstorage.h \
    weatherclient.h \
    weatherdata.h \
    widgets.h \
    widgets.h

FORMS += \
    mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
