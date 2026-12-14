QT += core gui network svg widgets
CONFIG += c++11
win32: CONFIG += console

TARGET = gorizontvs-protocol

include(../globaldefs.pri)

TEMPLATE = app

# The following define makes your compiler emit warnings if you use
# any feature of Qt which has been marked as deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# You can also make your code fail to compile if you use deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

win32 {
    contains(QT_ARCH, i386) {
        LIBS += -L$$PWD/../libs/windows/lib/x86
        INCLUDEPATH += $$PWD/../libs/windows/include/x86
    }
    contains(QT_ARCH, x86_64) {
        LIBS += -L$$PWD/../libs/windows/lib/x64
        INCLUDEPATH += $$PWD/../libs/windows/include/x64
    }
    contains(QT_ARCH, arm64) {
        LIBS += -L$$PWD/../libs/windows/lib/arm64
        INCLUDEPATH += $$PWD/../libs/windows/include/arm64
    }

    INCLUDEPATH += $$PWD/../libs/windows/include
    LIBS += ws2_32.lib winmm.lib dxva2.lib ole32.lib gdi32.lib user32.lib d3d9.lib dwmapi.lib dbghelp.lib

    # Work around a conflict with math.h inclusion between SDL and Qt 6
    DEFINES += _USE_MATH_DEFINES
}
macx:!disable-prebuilts {
    INCLUDEPATH += $$PWD/../libs/mac/include
    INCLUDEPATH += $$PWD/../libs/mac/Frameworks/SDL2.framework/Versions/A/Headers
    INCLUDEPATH += $$PWD/../libs/mac/Frameworks/SDL2_ttf.framework/Versions/A/Headers
    LIBS += -L$$PWD/../libs/mac/lib -F$$PWD/../libs/mac/Frameworks

    # QMake doesn't handle framework-style includes correctly on its own
    QMAKE_CFLAGS += -F$$PWD/../libs/mac/Frameworks
    QMAKE_CXXFLAGS += -F$$PWD/../libs/mac/Frameworks
    QMAKE_OBJECTIVE_CFLAGS += -F$$PWD/../libs/mac/Frameworks
}

unix:if(!macx|disable-prebuilts) {
    CONFIG += link_pkgconfig
    PKGCONFIG += openssl sdl2 SDL2_ttf opus

    !disable-ffmpeg {
        packagesExist(libavcodec) {
            PKGCONFIG += libavcodec libavutil libswscale
            CONFIG += ffmpeg

            !disable-libva {
                packagesExist(libva) {
                    !disable-x11 {
                        packagesExist(libva-x11) {
                            CONFIG += libva-x11
                        }
                    }
                    !disable-wayland {
                        packagesExist(libva-wayland) {
                            CONFIG += libva-wayland
                        }
                    }
                    !disable-libdrm {
                        packagesExist(libva-drm) {
                            CONFIG += libva-drm
                        }
                    }
                    CONFIG += libva
                }
            }

            !disable-libvdpau {
                packagesExist(vdpau) {
                    CONFIG += libvdpau
                }
            }

            !disable-mmal {
                packagesExist(mmal) {
                    PKGCONFIG += mmal
                    CONFIG += mmal
                }
            }

            !disable-libdrm {
                packagesExist(libdrm) {
                    PKGCONFIG += libdrm
                    CONFIG += libdrm
                }
            }

            !disable-cuda {
                packagesExist(ffnvcodec) {
                    PKGCONFIG += ffnvcodec
                    CONFIG += cuda
                }
            }

            !disable-libplacebo {
                packagesExist(libplacebo) {
                    PKGCONFIG += libplacebo
                    CONFIG += libplacebo
                }
            }
        }

        !disable-wayland {
            packagesExist(wayland-client) {
                CONFIG += wayland
                PKGCONFIG += wayland-client
            }
        }

        !disable-x11 {
            packagesExist(x11) {
                DEFINES += HAS_X11
                PKGCONFIG += x11
            }
        }
    }
}
unix:!macx:!disable-usbredir {
    packagesExist(libusb-1.0) {
        CONFIG += usbredir
        PKGCONFIG += libusb-1.0
    } else {
        message(USB redirection disabled: libusb-1.0 is not found)
    }
}
# The camera of this computer in the remote desktop. The pictures are made into VP8 with
# libvpx; they are taken from Video4Linux2, Media Foundation or AVFoundation
linux:!disable-camera {
    packagesExist(vpx) {
        CONFIG += camera
        PKGCONFIG += vpx
    } else {
        message(The camera is disabled: libvpx is not found)
    }
}
macx:!disable-camera {
    include(streaming/cam/libvpx-mac.pri)
    !isEmpty(VPX_MAC_FOUND) {
        CONFIG += camera
        INCLUDEPATH += $$VPX_MAC_INCLUDE
        LIBS += $$VPX_MAC_LIBS -framework AVFoundation -framework CoreMedia -framework CoreVideo
    } else {
        message(The camera is disabled: libvpx is not found. Install it with brew install libvpx or set VPX_PREFIX)
    }
}
win32:!winrt:!disable-camera {
    include(streaming/cam/libvpx-win.pri)
    !isEmpty(VPX_WIN_FOUND) {
        CONFIG += camera
        INCLUDEPATH += $$VPX_WIN_INCLUDE
        LIBS += $$VPX_WIN_LIBS -lmfplat -lmf -lmfreadwrite -lmfuuid -lole32
    } else {
        message(The camera is disabled: libvpx is not found. Put it into libs/windows or set VPX_PREFIX, see streaming/cam/libvpx-win.pri)
    }
}
macx:!disable-usbredir {
    include(../usbredir/libusb-mac.pri)
    !isEmpty(LIBUSB_MAC_FOUND) {
        CONFIG += usbredir
        INCLUDEPATH += $$LIBUSB_MAC_INCLUDE
    } else {
        message(USB redirection disabled: libusb is not found. Install it with brew install libusb or set LIBUSB_PREFIX)
    }
}
win32:!winrt:!disable-usbredir {
    include(../usbredir/libusb-win.pri)
    !isEmpty(LIBUSB_WIN_FOUND) {
        CONFIG += usbredir
        INCLUDEPATH += $$LIBUSB_WIN_INCLUDE
    } else {
        message(USB redirection disabled: libusb is not found. Put it into libs/windows or set LIBUSB_PREFIX, see usbredir/README.md)
    }
}
win32 {
    LIBS += -llibssl -llibcrypto -lSDL2 -lSDL2_ttf -lavcodec -lavutil -lswscale -lopus -ldxgi -ld3d11 -llibplacebo
    CONFIG += ffmpeg libplacebo
}
win32:!winrt {
    CONFIG += soundio
}
macx {
    !disable-prebuilts {
        LIBS += -lssl.3 -lcrypto.3 -lavcodec.61 -lavutil.59 -lswscale.8 -lopus -framework SDL2 -framework SDL2_ttf
    }

    LIBS += -lobjc -framework VideoToolbox -framework AVFoundation -framework CoreVideo -framework CoreGraphics -framework CoreMedia -framework AppKit -framework Metal -framework QuartzCore

    # For libsoundio
    LIBS += -framework CoreAudio -framework AudioUnit

    CONFIG += ffmpeg soundio
}

SOURCES += \
    backend/nvaddress.cpp \
    backend/nvapp.cpp \
    cli/pair.cpp \
    cli/connectionwindow.cpp \
    main.cpp \
    backend/computerseeker.cpp \
    backend/identitymanager.cpp \
    backend/nvcomputer.cpp \
    backend/nvhttp.cpp \
    backend/nvpairingmanager.cpp \
    backend/computermanager.cpp \
    cli/commandlineparser.cpp \
    cli/listapps.cpp \
    cli/quitstream.cpp \
    cli/startstream.cpp \
    settings/streamingpreferences.cpp \
    streaming/input/abstouch.cpp \
    streaming/input/input.cpp \
    streaming/input/keyboard.cpp \
    streaming/input/mouse.cpp \
    streaming/input/reltouch.cpp \
    streaming/session.cpp \
    streaming/audio/audio.cpp \
    streaming/audio/renderers/sdlaud.cpp \
    streaming/streamutils.cpp \
    streaming/focusreporter.cpp \
    streaming/statustext.cpp \
    streaming/mic/micencoder.cpp \
    streaming/mic/microphone.cpp \
    streaming/cam/camera.cpp \
    streaming/usb/usbredirection.cpp \
    path.cpp \
    streaming/video/overlaymanager.cpp \
    wm.cpp

HEADERS += \
    cli/connectionwindow.h \
    backend/nvaddress.h \
    backend/nvapp.h \
    cli/pair.h \
    utils.h \
    backend/computerseeker.h \
    backend/identitymanager.h \
    launchdiag.h \
    backend/nvcomputer.h \
    backend/nvhttp.h \
    backend/nvpairingmanager.h \
    backend/computermanager.h \
    cli/commandlineparser.h \
    cli/listapps.h \
    cli/quitstream.h \
    cli/startstream.h \
    settings/streamingpreferences.h \
    streaming/input/input.h \
    streaming/session.h \
    streaming/audio/renderers/renderer.h \
    streaming/audio/renderers/sdl.h \
    streaming/video/decoder.h \
    streaming/streamutils.h \
    streaming/focusreporter.h \
    streaming/statustext.h \
    streaming/mic/micencoder.h \
    streaming/mic/microphone.h \
    streaming/cam/camera.h \
    streaming/cam/camframe.h \
    streaming/usb/usbredirection.h \
    path.h \
    streaming/video/overlaymanager.h

camera {
    message(Camera enabled)

    DEFINES += HAVE_CAMERA
    SOURCES += \
        streaming/cam/camconvert.cpp \
        streaming/cam/camencoder.cpp \
        streaming/cam/campacket.cpp \
        streaming/cam/camvp8.cpp

    HEADERS += \
        streaming/cam/camconvert.h \
        streaming/cam/camencoder.h \
        streaming/cam/campacket.h \
        streaming/cam/camsource.h \
        streaming/cam/camvp8.h

    linux {
        SOURCES += \
            streaming/cam/camjpeg.cpp \
            streaming/cam/camv4l2.cpp
        HEADERS += \
            streaming/cam/camjpeg.h \
            streaming/cam/camv4l2.h
    }
    win32|macx {
        SOURCES += \
            streaming/cam/camfeed.cpp \
            streaming/cam/cammode.cpp
        HEADERS += \
            streaming/cam/camfeed.h \
            streaming/cam/cammailbox.h \
            streaming/cam/cammode.h
    }
    win32 {
        SOURCES += streaming/cam/camwinmf.cpp
        HEADERS += streaming/cam/camwinmf.h
    }
    macx {
        SOURCES += streaming/cam/camavf.mm
        HEADERS += streaming/cam/camavf.h
    }
}

# Platform-specific renderers and decoders
ffmpeg {
    message(FFmpeg decoder selected)

    DEFINES += HAVE_FFMPEG
    SOURCES += \
        streaming/video/ffmpeg.cpp \
        streaming/video/ffmpeg-renderers/genhwaccel.cpp \
        streaming/video/ffmpeg-renderers/sdlvid.cpp \
        streaming/video/ffmpeg-renderers/swframemapper.cpp \
        streaming/video/ffmpeg-renderers/pacer/pacer.cpp

    HEADERS += \
        streaming/video/ffmpeg.h \
        streaming/video/ffmpeg-renderers/renderer.h \
        streaming/video/ffmpeg-renderers/genhwaccel.h \
        streaming/video/ffmpeg-renderers/sdlvid.h \
        streaming/video/ffmpeg-renderers/swframemapper.h \
        streaming/video/ffmpeg-renderers/pacer/pacer.h
}
libva {
    message(VAAPI renderer selected)

    PKGCONFIG += libva
    DEFINES += HAVE_LIBVA
    SOURCES += streaming/video/ffmpeg-renderers/vaapi.cpp
    HEADERS += streaming/video/ffmpeg-renderers/vaapi.h
}
libva-x11 {
    message(VAAPI X11 support enabled)

    PKGCONFIG += libva-x11
    DEFINES += HAVE_LIBVA_X11
}
libva-wayland {
    message(VAAPI Wayland support enabled)

    PKGCONFIG += libva-wayland
    DEFINES += HAVE_LIBVA_WAYLAND
}
libva-drm {
    message(VAAPI DRM support enabled)

    PKGCONFIG += libva-drm
    DEFINES += HAVE_LIBVA_DRM
}
libvdpau {
    message(VDPAU renderer selected)

    DEFINES += HAVE_LIBVDPAU
    SOURCES += streaming/video/ffmpeg-renderers/vdpau.cpp
    HEADERS += streaming/video/ffmpeg-renderers/vdpau.h
}
mmal {
    message(MMAL renderer selected)

    DEFINES += HAVE_MMAL
    SOURCES += streaming/video/ffmpeg-renderers/mmal.cpp
    HEADERS += streaming/video/ffmpeg-renderers/mmal.h

    # We suppress EGL usage when MMAL is available because MMAL has
    # significantly better performance than EGL on the Pi. Setting
    # this option allows EGL usage even if built with MMAL support.
    #
    # It is highly recommended to also build with 'gpuslow' to avoid
    # EGL being preferred if direct DRM rendering is available.
    allow-egl-with-mmal {
        message(Allowing EGL usage with MMAL enabled)

        DEFINES += ALLOW_EGL_WITH_MMAL
    }
}
libdrm {
    message(DRM renderer selected)

    DEFINES += HAVE_DRM
    SOURCES += streaming/video/ffmpeg-renderers/drm.cpp
    HEADERS += streaming/video/ffmpeg-renderers/drm.h

    linux {
        message(Master hooks enabled)
        SOURCES += masterhook.c masterhook_internal.c
        LIBS += -ldl
    }
}
cuda {
    message(CUDA support enabled)

    DEFINES += HAVE_CUDA
    SOURCES += streaming/video/ffmpeg-renderers/cuda.cpp
    HEADERS += streaming/video/ffmpeg-renderers/cuda.h

    # ffnvcodec uses libdl in cuda_load_functions()/cuda_free_functions()
    LIBS += -ldl
}
libplacebo {
    message(Vulkan support enabled via libplacebo)

    DEFINES += HAVE_LIBPLACEBO_VULKAN
    SOURCES += \
        streaming/video/ffmpeg-renderers/plvk.cpp \
        streaming/video/ffmpeg-renderers/plvk_c.c
    HEADERS += \
        streaming/video/ffmpeg-renderers/plvk.h
}
config_EGL {
    message(EGL renderer selected)

    CONFIG += egl
    DEFINES += HAVE_EGL
    SOURCES += \
        streaming/video/ffmpeg-renderers/eglvid.cpp \
        streaming/video/ffmpeg-renderers/egl_extensions.cpp \
        streaming/video/ffmpeg-renderers/eglimagefactory.cpp
    HEADERS += \
        streaming/video/ffmpeg-renderers/eglvid.h \
        streaming/video/ffmpeg-renderers/eglimagefactory.h
}
config_SL {
    message(Steam Link build configuration selected)

    DEFINES += EMBEDDED_BUILD STEAM_LINK HAVE_SLVIDEO HAVE_SLAUDIO
    LIBS += -lSLVideo -lSLAudio

    SOURCES += \
        streaming/video/slvid.cpp \
        streaming/audio/renderers/slaud.cpp
    HEADERS += \
        streaming/video/slvid.h \
        streaming/audio/renderers/slaud.h
}
win32 {
    HEADERS += streaming/video/ffmpeg-renderers/dxutil.h
}
win32:!winrt {
    message(DXVA2 and D3D11VA renderers selected)

    SOURCES += \
        streaming/video/ffmpeg-renderers/dxva2.cpp \
        streaming/video/ffmpeg-renderers/d3d11va.cpp \
        streaming/video/ffmpeg-renderers/pacer/dxvsyncsource.cpp

    HEADERS += \
        streaming/video/ffmpeg-renderers/dxva2.h \
        streaming/video/ffmpeg-renderers/d3d11va.h \
        streaming/video/ffmpeg-renderers/pacer/dxvsyncsource.h
}
macx {
    message(VideoToolbox renderer selected)

    SOURCES += \
        streaming/video/ffmpeg-renderers/vt_base.mm \
        streaming/video/ffmpeg-renderers/vt_avsamplelayer.mm \
        streaming/video/ffmpeg-renderers/vt_metal.mm

    HEADERS += \
        streaming/video/ffmpeg-renderers/vt.h
}
soundio {
    message(libsoundio audio renderer selected)

    DEFINES += HAVE_SOUNDIO SOUNDIO_STATIC_LIBRARY
    SOURCES += streaming/audio/renderers/soundioaudiorenderer.cpp
    HEADERS += streaming/audio/renderers/soundioaudiorenderer.h
}
embedded {
    message(Embedded build)

    DEFINES += EMBEDDED_BUILD
}
glslow {
    message(GL slow build)

    DEFINES += GL_IS_SLOW
}
vkslow {
    message(Vulkan slow build)

    DEFINES += VULKAN_IS_SLOW
}
gpuslow {
    message(GPU slow build)

    DEFINES += GL_IS_SLOW VULKAN_IS_SLOW
}
wayland {
    message(Wayland extensions enabled)

    DEFINES += HAS_WAYLAND
    SOURCES += streaming/video/ffmpeg-renderers/pacer/waylandvsyncsource.cpp
    HEADERS += streaming/video/ffmpeg-renderers/pacer/waylandvsyncsource.h
}

usbredir {
    message(USB redirection enabled)

    DEFINES += HAVE_USBREDIR
    SOURCES += \
        streaming/usb/usbaccess.cpp \
        streaming/usb/usblist.cpp \
        streaming/usb/usbmanager.cpp \
        streaming/usb/usboverlay.cpp \
        streaming/usb/usbpanel.cpp \
        streaming/usb/usbredirector.cpp \
        streaming/usb/usbsettings.cpp
    HEADERS += \
        streaming/usb/usbaccess.h \
        streaming/usb/usbdevice.h \
        streaming/usb/usblist.h \
        streaming/usb/usbmanager.h \
        streaming/usb/usboverlay.h \
        streaming/usb/usbpanel.h \
        streaming/usb/usbredirector.h \
        streaming/usb/usbsettings.h

    win32:CONFIG(release, debug|release): LIBS += -L$$OUT_PWD/../usbredir/release/ -lusbredir
    else:win32:CONFIG(debug, debug|release): LIBS += -L$$OUT_PWD/../usbredir/debug/ -lusbredir
    else: LIBS += -L$$OUT_PWD/../usbredir/ -lusbredir
    macx: LIBS += $$LIBUSB_MAC_LIBS -framework DiskArbitration
    win32 {
        SOURCES += streaming/usb/usbwindows.cpp
        HEADERS += streaming/usb/usbwindows.h
        LIBS += $$LIBUSB_WIN_LIBS cfgmgr32.lib
    }

    INCLUDEPATH += $$PWD/../usbredir/usbredir/usbredirparser $$PWD/../usbredir/usbredir/usbredirhost
    DEPENDPATH += $$PWD/../usbredir/usbredir/usbredirparser $$PWD/../usbredir/usbredir/usbredirhost
}

RESOURCES += \
    resources.qrc

win32:CONFIG(release, debug|release): LIBS += -L$$OUT_PWD/../moonlight-common-c/release/ -lmoonlight-common-c
else:win32:CONFIG(debug, debug|release): LIBS += -L$$OUT_PWD/../moonlight-common-c/debug/ -lmoonlight-common-c
else:unix: LIBS += -L$$OUT_PWD/../moonlight-common-c/ -lmoonlight-common-c

INCLUDEPATH += $$PWD/../moonlight-common-c/moonlight-common-c/src
DEPENDPATH += $$PWD/../moonlight-common-c/moonlight-common-c/src

win32:CONFIG(release, debug|release): LIBS += -L$$OUT_PWD/../qmdnsengine/release/ -lqmdnsengine
else:win32:CONFIG(debug, debug|release): LIBS += -L$$OUT_PWD/../qmdnsengine/debug/ -lqmdnsengine
else:unix: LIBS += -L$$OUT_PWD/../qmdnsengine/ -lqmdnsengine

INCLUDEPATH += $$PWD/../qmdnsengine/qmdnsengine/src/include $$PWD/../qmdnsengine
DEPENDPATH += $$PWD/../qmdnsengine/qmdnsengine/src/include $$PWD/../qmdnsengine

soundio {
    win32:CONFIG(release, debug|release): LIBS += -L$$OUT_PWD/../soundio/release/ -lsoundio
    else:win32:CONFIG(debug, debug|release): LIBS += -L$$OUT_PWD/../soundio/debug/ -lsoundio
    else:unix: LIBS += -L$$OUT_PWD/../soundio/ -lsoundio

    INCLUDEPATH += $$PWD/../soundio/libsoundio
    DEPENDPATH += $$PWD/../soundio/libsoundio
}

win32:CONFIG(release, debug|release): LIBS += -L$$OUT_PWD/../h264bitstream/release/ -lh264bitstream
else:win32:CONFIG(debug, debug|release): LIBS += -L$$OUT_PWD/../h264bitstream/debug/ -lh264bitstream
else:unix: LIBS += -L$$OUT_PWD/../h264bitstream/ -lh264bitstream

INCLUDEPATH += $$PWD/../h264bitstream/h264bitstream
DEPENDPATH += $$PWD/../h264bitstream/h264bitstream

!winrt {
    win32:CONFIG(release, debug|release): LIBS += -L$$OUT_PWD/../AntiHooking/release/ -lAntiHooking
    else:win32:CONFIG(debug, debug|release): LIBS += -L$$OUT_PWD/../AntiHooking/debug/ -lAntiHooking

    INCLUDEPATH += $$PWD/../AntiHooking
    DEPENDPATH += $$PWD/../AntiHooking
}

unix:!macx: {
    isEmpty(PREFIX) {
        PREFIX = /usr/local
    }
    isEmpty(BINDIR) {
        BINDIR = bin
    }
    isEmpty(DATADIR) {
        DATADIR = share
    }

    target.path = $$PREFIX/$$BINDIR/

    icons.files = res/gorizontvs-protocol.svg
    icons.path = $$PREFIX/$$DATADIR/icons/hicolor/scalable/apps/

    INSTALLS += target icons
}
win32 {
    RC_ICONS = gorizontvs-protocol.ico
    QMAKE_TARGET_COMPANY = GorizontVS
    QMAKE_TARGET_DESCRIPTION = GorizontVS Protocol CLI Streaming Client
    QMAKE_TARGET_PRODUCT = gorizontvs-protocol

    CONFIG -= embed_manifest_exe
    QMAKE_LFLAGS += /MANIFEST:embed /MANIFESTINPUT:$${PWD}/gorizontvs-protocol.exe.manifest
}
macx {
    # Create Info.plist in object dir with the correct version string
    system(cp $$PWD/Info.plist $$OUT_PWD/Info.plist)
    system(sed -i -e 's/VERSION/$$cat(version.txt)/g' $$OUT_PWD/Info.plist)

    QMAKE_INFO_PLIST = $$OUT_PWD/Info.plist

    APP_BUNDLE_RESOURCES.files = gorizontvs-protocol.icns
    APP_BUNDLE_RESOURCES.path = Contents/Resources

    APP_BUNDLE_PLIST.files = $$OUT_PWD/Info.plist
    APP_BUNDLE_PLIST.path = Contents

    QMAKE_BUNDLE_DATA += APP_BUNDLE_RESOURCES APP_BUNDLE_PLIST

    !disable-prebuilts {
        APP_BUNDLE_FRAMEWORKS.files = $$files($$PWD/../libs/mac/Frameworks/*.framework) $$files($$PWD/../libs/mac/lib/*.dylib)
        APP_BUNDLE_FRAMEWORKS.path = Contents/Frameworks

        QMAKE_BUNDLE_DATA += APP_BUNDLE_FRAMEWORKS

        QMAKE_RPATHDIR += @executable_path/../Frameworks
    }
}

VERSION = "$$cat(version.txt)"
DEFINES += VERSION_STR=\\\"$$cat(version.txt)\\\"
