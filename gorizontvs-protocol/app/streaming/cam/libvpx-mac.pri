# Where libvpx is on macOS: the pictures of the camera are made into VP8 with it.
#
# Looked for in this order, and the first place that has include/vpx/vpx_encoder.h wins:
#   VPX_PREFIX given to qmake (qmake ... VPX_PREFIX=/path) or set in the environment;
#   libs/mac of this tree, next to the other libraries the program is built with;
#   Homebrew (brew install libvpx).
#
# The static library is taken when it is there: the program does not depend on a file of
# the computer it was built on then. The library of Homebrew is for the processor of that
# computer only: a program for both kinds of Mac needs a libvpx built for both.
#
# Sets VPX_MAC_FOUND (empty: not found), VPX_MAC_INCLUDE and VPX_MAC_LIBS.

isEmpty(VPX_PREFIX): VPX_PREFIX = $$(VPX_PREFIX)

VPX_MAC_FOUND =
VPX_MAC_INCLUDE =
VPX_MAC_LIBS =

isEmpty(VPX_PREFIX) {
    VPX_MAC_PLACES = "$$PWD/../../../libs/mac" /opt/homebrew/opt/libvpx /usr/local/opt/libvpx
} else {
    VPX_MAC_PLACES = "$$VPX_PREFIX"
}

for(place, VPX_MAC_PLACES) {
    isEmpty(VPX_MAC_FOUND):exists("$$place/include/vpx/vpx_encoder.h") {
        VPX_MAC_FOUND = "$$place"
    }
}

!isEmpty(VPX_MAC_FOUND) {
    VPX_MAC_INCLUDE = "$$VPX_MAC_FOUND/include"
    exists("$$VPX_MAC_FOUND/lib/libvpx.a") {
        VPX_MAC_LIBS = $$shell_quote($$VPX_MAC_FOUND/lib/libvpx.a)
    } else {
        VPX_MAC_LIBS = -L$$shell_quote($$VPX_MAC_FOUND/lib) -lvpx
    }
}
