# Where libusb is on Windows, for the library here and for the program.
#
# Looked for in LIBUSB_PREFIX given to qmake (qmake ... LIBUSB_PREFIX=C:\path) or set in the
# environment, then in libs/windows of this tree, next to the other libraries the program is
# built with. What is expected there is what the archive of a libusb release has, laid out
# like the rest of libs/windows:
#   include/libusb-1.0/libusb.h
#   lib/<x64|arm64|x86>/libusb-1.0.lib   the import library, the one of the "dll" folder
#   lib/<x64|arm64|x86>/libusb-1.0.dll   copied next to the program with the other DLLs
#
# Sets LIBUSB_WIN_FOUND (empty: not found), LIBUSB_WIN_INCLUDE and LIBUSB_WIN_LIBS.

isEmpty(LIBUSB_PREFIX): LIBUSB_PREFIX = $$(LIBUSB_PREFIX)

LIBUSB_WIN_FOUND =
LIBUSB_WIN_INCLUDE =
LIBUSB_WIN_LIBS =

LIBUSB_WIN_ARCH = x86
contains(QT_ARCH, x86_64): LIBUSB_WIN_ARCH = x64
contains(QT_ARCH, arm64): LIBUSB_WIN_ARCH = arm64

isEmpty(LIBUSB_PREFIX) {
    LIBUSB_WIN_PLACES = "$$PWD/../libs/windows"
} else {
    LIBUSB_WIN_PLACES = "$$LIBUSB_PREFIX"
}

for(place, LIBUSB_WIN_PLACES) {
    isEmpty(LIBUSB_WIN_FOUND):exists("$$place/include/libusb-1.0/libusb.h"):exists("$$place/lib/$$LIBUSB_WIN_ARCH/libusb-1.0.lib") {
        LIBUSB_WIN_FOUND = "$$place"
    }
}

!isEmpty(LIBUSB_WIN_FOUND) {
    LIBUSB_WIN_INCLUDE = "$$LIBUSB_WIN_FOUND/include/libusb-1.0"
    LIBUSB_WIN_LIBS = -L$$shell_quote($$LIBUSB_WIN_FOUND/lib/$$LIBUSB_WIN_ARCH) -llibusb-1.0
}
