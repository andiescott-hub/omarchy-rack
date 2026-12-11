QT += core gui qml quick quickcontrols2 multimedia dbus
LIBS += -lpulse

CONFIG += c++17 release
TARGET = rack
TEMPLATE = app

HEADERS += \
    src/audiobus.h \
    src/backend.h \
    src/cli.h \
    src/filepicker.h \
    src/fxdsp.h \
    src/hyprland.h \
    src/portalfilepicker.h \
    src/pulseoutput.h \
    src/rackhub.h \
    src/rackprotocol.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/audiobus.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/fxdsp.cpp \
    src/hyprland.cpp \
    src/portalfilepicker.cpp \
    src/pulseoutput.cpp \
    src/rackhub.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
