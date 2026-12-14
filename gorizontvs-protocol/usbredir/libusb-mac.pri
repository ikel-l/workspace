# Where libusb is on macOS, for the library here and for the program.
#
# Looked for in this order, and the first place that has include/libusb-1.0/libusb.h wins:
#   LIBUSB_PREFIX given to qmake (qmake ... LIBUSB_PREFIX=/path) or set in the environment;
#   libs/mac of this tree, next to the other libraries the program is built with;
#   Homebrew (brew install libusb) and MacPorts.
#
# The static library is taken when it is there: the program does not depend on a file
# of the computer it was built on then. What it is linked with is what libusb needs itself.
#
# Sets LIBUSB_MAC_FOUND (empty: not found), LIBUSB_MAC_INCLUDE and LIBUSB_MAC_LIBS.

isEmpty(LIBUSB_PREFIX): LIBUSB_PREFIX = $$(LIBUSB_PREFIX)

LIBUSB_MAC_FOUND =
LIBUSB_MAC_INCLUDE =
LIBUSB_MAC_LIBS =

isEmpty(LIBUSB_PREFIX) {
    LIBUSB_MAC_PLACES = "$$PWD/../libs/mac" /opt/homebrew/opt/libusb /usr/local/opt/libusb /opt/local
} else {
    LIBUSB_MAC_PLACES = "$$LIBUSB_PREFIX"
}

for(place, LIBUSB_MAC_PLACES) {
    isEmpty(LIBUSB_MAC_FOUND):exists("$$place/include/libusb-1.0/libusb.h") {
        LIBUSB_MAC_FOUND = "$$place"
    }
}

!isEmpty(LIBUSB_MAC_FOUND) {
    LIBUSB_MAC_INCLUDE = "$$LIBUSB_MAC_FOUND/include/libusb-1.0"
    exists("$$LIBUSB_MAC_FOUND/lib/libusb-1.0.a") {
        LIBUSB_MAC_LIBS = $$shell_quote($$LIBUSB_MAC_FOUND/lib/libusb-1.0.a)
    } else {
        LIBUSB_MAC_LIBS = -L$$shell_quote($$LIBUSB_MAC_FOUND/lib) -lusb-1.0
    }
    LIBUSB_MAC_LIBS += -lobjc -framework IOKit -framework CoreFoundation -framework Security
}
