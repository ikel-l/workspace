# usbredir

The parser and the host libraries of [usbredir](https://gitlab.freedesktop.org/spice/usbredir),
release 0.15.0 (commit 41c7958), built into GorizontVS Protocol as a static library. The files in
`usbredir/` are the ones of that release, unchanged; `config.h` and `usbredir.pro` replace what
its Meson build generates.

License: LGPL-2.1-or-later, see `usbredir/COPYING.LIB`.

The only dependency is libusb 1.0. On Linux the library is built, and USB redirection is
enabled in the program, when `pkg-config` finds `libusb-1.0`.

On macOS libusb is looked for by `libusb-mac.pri`, in this order: `LIBUSB_PREFIX` given to
qmake or set in the environment, `libs/mac` of this tree, Homebrew (`brew install libusb`),
MacPorts. The static `lib/libusb-1.0.a` is preferred, so the program does not depend on a
file of the computer it was built on. libusb 1.0.30 or newer is needed there: with an older
one the build stops with an error (`app/streaming/usb/macstorage.h`).

On Windows libusb is looked for by `libusb-win.pri`: in `LIBUSB_PREFIX`, or in `libs/windows`
of this tree, next to the other libraries the program is built with. From the archive of a
libusb release (`libusb-1.0.30.7z`) take:

| From the archive                              | To                                          |
|-----------------------------------------------|---------------------------------------------|
| `include/libusb.h`                            | `libs/windows/include/libusb-1.0/libusb.h`  |
| `VS2022/MS64/dll/libusb-1.0.{lib,dll,pdb}`    | `libs/windows/lib/x64/`                     |
| `VS2025/ARM64/dll/libusb-1.0.{lib,dll,pdb}`   | `libs/windows/lib/arm64/`                   |

Not the folders with `hotplug` in the name: that build of libusb lists the devices in a way
UsbDk does not know, and the program does not use UsbDk with it. `scripts/build-arch.bat`
copies the DLL next to the program with the other DLLs of `libs/windows`.

Windows gives a device to a program only when the device has no driver of its own (it has
WinUSB). Drives, tokens, scanners and cameras have one, and are taken from it by
[UsbDk](https://github.com/daynix/UsbDk/releases), a driver that is installed once, by an
administrator (`UsbDk_1.0.22_x64.msi`). The program finds UsbDk by itself when it starts a
stream; without it the panel says that UsbDk is to be installed. There is no UsbDk for
Windows on ARM: only the devices that have WinUSB are redirected there.

`CONFIG+=disable-usbredir` builds the program without USB redirection on every system.
