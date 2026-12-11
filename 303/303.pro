QT += core gui qml quick quickcontrols2 multimedia dbus
LIBS += -lpulse

CONFIG += c++17 release
TARGET = 303
TEMPLATE = app

HEADERS += \
    src/audiobus.h \
    src/backend.h \
    src/cli.h \
    src/filepicker.h \
    src/portalfilepicker.h \
    src/pulseoutput.h \
    src/rackclient.h \
    src/rackprotocol.h \
    src/synth303.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/audiobus.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/portalfilepicker.cpp \
    src/pulseoutput.cpp \
    src/rackclient.cpp \
    src/synth303.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
