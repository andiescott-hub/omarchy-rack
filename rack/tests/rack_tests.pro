QT += core gui quick quickcontrols2 multimedia testlib dbus
LIBS += -lpulse
CONFIG += c++17 testcase
TARGET = rack_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/audiobus.h \
    ../src/backend.h \
    ../src/cli.h \
    ../src/filepicker.h \
    ../src/fxdsp.h \
    ../src/hyprland.h \
    ../src/portalfilepicker.h \
    ../src/pulseoutput.h \
    ../src/rackhub.h \
    ../src/rackprotocol.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    rack_tests.cpp \
    ../src/audiobus.cpp \
    ../src/backend.cpp \
    ../src/cli.cpp \
    ../src/fxdsp.cpp \
    ../src/hyprland.cpp \
    ../src/portalfilepicker.cpp \
    ../src/pulseoutput.cpp \
    ../src/rackhub.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp
