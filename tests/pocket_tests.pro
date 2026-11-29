QT += core gui qml quick quickcontrols2 network dbus testlib
CONFIG += c++17 testcase
TARGET = pocket_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/phone.h ../src/system.h ../src/theme.h ../src/translator.h
SOURCES += pocket_tests.cpp ../src/backend.cpp ../src/phone.cpp ../src/system.cpp ../src/theme.cpp ../src/translator.cpp
