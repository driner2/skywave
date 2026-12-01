QT += core gui quick quickcontrols2 testlib network multimedia concurrent
CONFIG += c++17 testcase
TARGET = skywave_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/globemath.h ../src/player.h ../src/station.h ../src/stationstore.h ../src/theme.h ../src/translator.h
SOURCES += skywave_tests.cpp ../src/player.cpp ../src/stationstore.cpp ../src/theme.cpp ../src/translator.cpp
DEFINES += SRCDIR=\\\"$$PWD\\\"
