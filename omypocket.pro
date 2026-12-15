QT += core gui qml quick quickcontrols2 network dbus svg
LIBS += -lcrypto

CONFIG += c++17 release
TARGET = omypocket
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/link.h \
    src/phone.h \
    src/rdp.h \
    src/system.h \
    src/appearance.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/link.cpp \
    src/phone.cpp \
    src/rdp.cpp \
    src/system.cpp \
    src/appearance.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
