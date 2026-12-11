QT += core gui qml quick quickcontrols2 dbus

CONFIG += c++17 release
TARGET = rack
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/filepicker.h \
    src/hyprland.h \
    src/portalfilepicker.h \
    src/rackhub.h \
    src/rackprotocol.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/hyprland.cpp \
    src/portalfilepicker.cpp \
    src/rackhub.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
