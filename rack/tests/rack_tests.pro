QT += core gui quick quickcontrols2 testlib dbus
CONFIG += c++17 testcase
TARGET = rack_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/cli.h \
    ../src/filepicker.h \
    ../src/hyprland.h \
    ../src/portalfilepicker.h \
    ../src/rackhub.h \
    ../src/rackprotocol.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    rack_tests.cpp \
    ../src/backend.cpp \
    ../src/cli.cpp \
    ../src/hyprland.cpp \
    ../src/portalfilepicker.cpp \
    ../src/rackhub.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp
