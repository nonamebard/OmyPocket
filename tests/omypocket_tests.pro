QT += core gui qml quick quickcontrols2 network dbus testlib
CONFIG += c++17 testcase
TARGET = omypocket_tests
TEMPLATE = app
LIBS += -lcrypto

INCLUDEPATH += ../src

HEADERS += ../src/appearance.h ../src/backend.h ../src/link.h ../src/phone.h ../src/rdp.h ../src/secret.h ../src/system.h ../src/theme.h ../src/translator.h ../src/vnc.h
SOURCES += omypocket_tests.cpp ../src/appearance.cpp ../src/backend.cpp ../src/link.cpp ../src/phone.cpp ../src/rdp.cpp ../src/secret.cpp ../src/system.cpp ../src/theme.cpp ../src/translator.cpp ../src/vnc.cpp
