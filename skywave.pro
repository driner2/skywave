QT += core gui qml quick quickcontrols2 network multimedia concurrent

CONFIG += c++17 release
TARGET = skywave
TEMPLATE = app

HEADERS += \
    src/earthtiles.h \
    src/globemath.h \
    src/globeview.h \
    src/player.h \
    src/station.h \
    src/stationstore.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/earthtiles.cpp \
    src/globeview.cpp \
    src/player.cpp \
    src/stationstore.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
