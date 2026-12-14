QT       -= core gui

TARGET = usbredir
TEMPLATE = lib

# Build a static library
CONFIG += staticlib

# Disable warnings
CONFIG += warn_off

# Include global qmake defs
include(../globaldefs.pri)

*-g++ {
    QMAKE_CFLAGS += -std=gnu99
}

unix:!macx {
    CONFIG += link_pkgconfig
    PKGCONFIG += libusb-1.0
}
macx {
    include(libusb-mac.pri)
    INCLUDEPATH += $$LIBUSB_MAC_INCLUDE
}
win32 {
    include(libusb-win.pri)
    INCLUDEPATH += $$LIBUSB_WIN_INCLUDE
}
win32-msvc* {
    # unistd.h, which usbredirhost.c asks for
    INCLUDEPATH += $$PWD/msvc
}

SRC_DIR = $$PWD/usbredir

SOURCES += \
    $$SRC_DIR/usbredirparser/strtok_r.c         \
    $$SRC_DIR/usbredirparser/usbredirfilter.c   \
    $$SRC_DIR/usbredirparser/usbredirparser.c   \
    $$SRC_DIR/usbredirhost/usbredirhost.c

HEADERS += \
    $$PWD/config.h                                  \
    $$SRC_DIR/usbredirparser/strtok_r.h             \
    $$SRC_DIR/usbredirparser/usbredirfilter.h       \
    $$SRC_DIR/usbredirparser/usbredirparser.h       \
    $$SRC_DIR/usbredirparser/usbredirproto-compat.h \
    $$SRC_DIR/usbredirparser/usbredirproto.h        \
    $$SRC_DIR/usbredirhost/usbredirhost.h
win32-msvc* {
    HEADERS += $$PWD/msvc/unistd.h
}

INCLUDEPATH += $$PWD $$SRC_DIR/usbredirparser $$SRC_DIR/usbredirhost
