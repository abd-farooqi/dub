QT += core gui quick quickcontrols2 testlib dbus
CONFIG += c++17 testcase
TARGET = dub_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/cli.h \
    ../src/filepicker.h \
    ../src/library.h \
    ../src/recipes.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    dub_tests.cpp \
    ../src/backend.cpp \
    ../src/cli.cpp \
    ../src/library.cpp \
    ../src/recipes.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

RESOURCES += ../src/resources.qrc
