QT += core gui qml quick quickcontrols2 multimedia testlib dbus
LIBS += -lpulse
CONFIG += c++17 testcase
TARGET = 808_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/audiobus.h \
    ../src/backend.h \
    ../src/cli.h \
    ../src/filepicker.h \
    ../src/portalfilepicker.h \
    ../src/pulseoutput.h \
    ../src/rackclient.h \
    ../src/rackprotocol.h \
    ../src/synth.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    808_tests.cpp \
    ../src/audiobus.cpp \
    ../src/backend.cpp \
    ../src/cli.cpp \
    ../src/portalfilepicker.cpp \
    ../src/pulseoutput.cpp \
    ../src/rackclient.cpp \
    ../src/synth.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

RESOURCES += ../src/resources.qrc
