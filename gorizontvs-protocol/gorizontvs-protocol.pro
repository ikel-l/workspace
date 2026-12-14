TEMPLATE = subdirs
SUBDIRS = \
    moonlight-common-c \
    qmdnsengine \
    app \
    h264bitstream

# Build the dependencies in parallel before the final app
app.depends = qmdnsengine moonlight-common-c h264bitstream
win32:!winrt {
    SUBDIRS += AntiHooking
    app.depends += AntiHooking
}
!winrt:win32|macx {
    SUBDIRS += soundio
    app.depends += soundio
}

# USB redirection needs libusb. Without it the program is built as before
unix:!macx:!disable-usbredir {
    CONFIG += link_pkgconfig
    packagesExist(libusb-1.0) {
        SUBDIRS += usbredir
        app.depends += usbredir
    }
}
macx:!disable-usbredir {
    include(usbredir/libusb-mac.pri)
    !isEmpty(LIBUSB_MAC_FOUND) {
        SUBDIRS += usbredir
        app.depends += usbredir
    }
}
win32:!winrt:!disable-usbredir {
    include(usbredir/libusb-win.pri)
    !isEmpty(LIBUSB_WIN_FOUND) {
        SUBDIRS += usbredir
        app.depends += usbredir
    }
}

# A build that must have USB redirection says so and does not go on without it:
# GORIZONTVS_REQUIRE_USB=1 in the environment or CONFIG+=require-usbredir
USB_REQUIRED = $$(GORIZONTVS_REQUIRE_USB)
equals(USB_REQUIRED, 0): USB_REQUIRED =
require-usbredir: USB_REQUIRED = 1
!isEmpty(USB_REQUIRED):!contains(SUBDIRS, usbredir) {
    error(USB redirection is required by GORIZONTVS_REQUIRE_USB or CONFIG+=require-usbredir and cannot be built: libusb is not found. See usbredir/README.md)
}

# Support debug and release builds from command line for CI
CONFIG += debug_and_release

# Run our compile tests
load(configure)
qtCompileTest(SL)
qtCompileTest(EGL)
