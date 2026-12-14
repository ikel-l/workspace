# Where libvpx is on Windows: the pictures of the camera are made into VP8 with it.
#
# Looked for in VPX_PREFIX given to qmake (qmake ... VPX_PREFIX=C:\path) or set in the
# environment, then in libs/windows of this tree, next to the other libraries the program
# is built with. What is expected there, laid out like the rest of libs/windows:
#   include/vpx/vpx_encoder.h
#   lib/<x64|arm64|x86>/vpx.lib     the static library, built with the same runtime as the
#                                   program (/MD); vpxmd.lib and libvpx.lib are taken as well
# A place that has the library in lib/ itself is taken too: it is how vcpkg lays it out
# (vcpkg install libvpx:x64-windows-static-md, VPX_PREFIX=<vcpkg>\installed\x64-windows-static-md).
#
# Sets VPX_WIN_FOUND (empty: not found), VPX_WIN_INCLUDE and VPX_WIN_LIBS.

isEmpty(VPX_PREFIX): VPX_PREFIX = $$(VPX_PREFIX)

VPX_WIN_FOUND =
VPX_WIN_INCLUDE =
VPX_WIN_LIBS =

VPX_WIN_ARCH = x86
contains(QT_ARCH, x86_64): VPX_WIN_ARCH = x64
contains(QT_ARCH, arm64): VPX_WIN_ARCH = arm64

isEmpty(VPX_PREFIX) {
    VPX_WIN_PLACES = "$$PWD/../../../libs/windows"
} else {
    VPX_WIN_PLACES = "$$VPX_PREFIX"
}

for(place, VPX_WIN_PLACES) {
    exists("$$place/include/vpx/vpx_encoder.h") {
        for(folder, $$list("lib/$$VPX_WIN_ARCH" lib)) {
            for(name, $$list(vpx vpxmd libvpx)) {
                isEmpty(VPX_WIN_FOUND):exists("$$place/$$folder/$${name}.lib") {
                    VPX_WIN_FOUND = "$$place"
                    VPX_WIN_LIBS = $$shell_quote($$place/$$folder/$${name}.lib)
                }
            }
        }
    }
}

!isEmpty(VPX_WIN_FOUND) {
    VPX_WIN_INCLUDE = "$$VPX_WIN_FOUND/include"
}
