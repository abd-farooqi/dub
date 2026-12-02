QT += core gui qml quick quickcontrols2 multimedia dbus

CONFIG += c++17 release
TARGET = dub
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/filepicker.h \
    src/library.h \
    src/portalfilepicker.h \
    src/recipes.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/library.cpp \
    src/portalfilepicker.cpp \
    src/recipes.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
