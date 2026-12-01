QT += core gui quick quickcontrols2 testlib network multimedia concurrent
CONFIG += c++17 testcase
TARGET = skywave_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/earthtiles.h ../src/globemath.h ../src/globeview.h ../src/player.h ../src/station.h ../src/stationstore.h ../src/theme.h ../src/translator.h
SOURCES += skywave_tests.cpp ../src/earthtiles.cpp ../src/globeview.cpp ../src/player.cpp ../src/stationstore.cpp ../src/theme.cpp ../src/translator.cpp
DEFINES += SRCDIR=\\\"$$PWD\\\"
