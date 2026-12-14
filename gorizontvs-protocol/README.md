# gorizontvs-protocol

`gorizontvs-protocol` is a command-line streaming client based on Moonlight Qt.
The Qt/QML launcher interface has been removed. The SDL streaming window remains
because it renders the remote desktop and receives keyboard, mouse, and touch
input.

On desktop platforms, `stream` shows a connection window until the SDL stream
window opens. Click Cancel, press Esc, or close the connection window to stop
startup.

## Commands

```bash
gorizontvs-protocol pair HOST [--pin PIN]
gorizontvs-protocol list HOST
gorizontvs-protocol stream HOST APP [OPTIONS]
gorizontvs-protocol quit HOST
```

Examples:

```bash
gorizontvs-protocol pair 10.4.171.9
gorizontvs-protocol list 10.4.171.9
gorizontvs-protocol stream 10.4.171.9 Desktop \
  --resolution 1920x1080 --fps 60 --bitrate 20000
```

`pair` succeeds without doing anything if the host is already paired, so it can
be run before every `stream`.

### Isolated profiles

By default the client keeps paired hosts, its client certificate and preferences
in the per-user settings. Set `GORIZONTVS_PROFILE_DIR` to keep all of this state
in a separate directory instead (`<dir>/GorizontVS/gorizontvs-protocol.ini`,
cache in `<dir>/cache`):

```bash
export GORIZONTVS_PROFILE_DIR="$(mktemp -d)"
gorizontvs-protocol pair 127.0.0.1 --pin 1234
gorizontvs-protocol stream 127.0.0.1 Desktop
rm -rf "$GORIZONTVS_PROFILE_DIR"
```

The GorizontVS launcher script uses a fresh profile for every connection: every
virtual machine is reached as `127.0.0.1` through the tunnel and the broker
revokes previous pairings, so state left by earlier connections must not be
reused.

### Focus of the stream window

If `GORIZONTVS_FOCUS_CHANNEL=<port>:<token>` is set, the client tells the program
that started it whether the stream window has the keyboard focus. It connects to
`127.0.0.1:<port>`, sends the line `GVSFOCUS1 <token>` and then a line `1` or `0`
for the state at the start of the stream and for every change. The GorizontVS
launcher uses this to pass what the user copies to the remote desktop only while
the user works in the stream window. Nothing is ever read from that connection,
and the stream never waits for it: it is served by a thread of its own
(`app/streaming/focusreporter.cpp`). Without the variable nothing is started.

### USB devices

If `GORIZONTVS_USB` is set, USB devices of this computer are given to the virtual
machine for the time of the stream. The variable holds JSON:

```json
{"ports": [41001, 41002],
 "rules": [{"class": 3, "allow": false}, {"class": 8, "allow": true}],
 "default": false, "existing": false, "new": true}
```

- `ports` — TCP ports on `127.0.0.1`, one for each device redirected at the same
  time (1 to 16). Each is the local end of a tunnel to a USB redirection slot of
  the virtual machine, a `redirdev` of QEMU that listens on TCP.
- `rules` — checked in this order, the first one that applies decides. `class` is
  a USB class; `vendor`, `product` and `version` may narrow a rule down.
- `default` — what to do with a device no rule applies to.
- `existing` — redirect the allowed devices that are plugged in when the stream
  starts.
- `new` — redirect an allowed device that is plugged in while the stream window
  has the keyboard focus.

The program speaks usbredir to the slot itself (`app/streaming/usb`, the bundled
`usbredir`), so nothing of SPICE is needed. A hub is never redirected, and neither
is a drive with a mounted file system. A device comes back when the stream ends,
when it is unplugged, or when the virtual machine or the connection is gone. What
happens is told in the log, in lines that start with `USB:`.

The variable is read once and removed from the environment. Linux, macOS and
Windows; what the build needs on each is told in `usbredir/README.md`. In a build
without libusb the variable is ignored with a warning.

On macOS a device the system works with, and on macOS and Windows a drive, is
redirected only when the user asks for it in the panel; a drive is unmounted
first. On Windows the devices that have a driver of their own are taken with
UsbDk, which is installed separately; without it the panel says so.

To open a device, the user needs write access to its node in `/dev/bus/usb`. When
there is none, the program asks the helper of the GorizontVS SPICE client
(`gorizont-spice-client-glib-usb-acl-helper`, or the one of spice-gtk) for it, as
that client does; the system may ask the user to confirm.

The user picks the devices in a panel at the top of the stream window. A short
bar in the middle of the top edge shows that there is one; under the pointer it
grows into a tab with the number of devices in the virtual machine, and a click
opens the panel. `Ctrl+Alt+Shift+U` opens and closes it from the keyboard.

- `Up`, `Down`, `Tab`, `Home` and `End` choose a device, the wheel scrolls the
  list; `Enter`, `Space` or a click on the row gives the device to the virtual
  machine or takes it back.
- `Esc`, the cross, a click outside or the shortcut closes the panel.
- While the panel is open, the keys and the pointer do not reach the virtual
  machine, and a captured pointer is released; the other `Ctrl+Alt+Shift`
  shortcuts keep working.
- A device the rules do not allow is shown with a lock. Under each device the
  panel says where it is and, when it could not be redirected, why.
- The words are Russian when the system language is Russian (`LANG`, `LC_ALL`),
  and English otherwise.

The panel is drawn the way the statistics overlay (`Ctrl+Alt+Shift+S`) is, by the
video renderer, and is refreshed with the next frame of the video. Where that
overlay is not shown (the DRM renderer, VAAPI without subpictures), the panel is
not shown either, and devices are redirected by `existing` and `new` only. With
relative mouse mode the tab cannot be clicked; the shortcut opens the panel.

Run `gorizontvs-protocol stream --help` to see all streaming options. Running
the executable without an action does not open a graphical launcher.

## Linux build

Install Qt Core/Gui/Network/SVG/Widgets development packages together with SDL2,
SDL2_ttf, OpenSSL, Opus, FFmpeg, and the desired hardware decoding libraries.
Qt Declarative, Qt Quick, Quick Controls, and QML runtime modules are no longer
required.

USB redirection is built in when the development package of libusb 1.0 is
installed (`libusb1-devel` or `libusbx-devel`, `libusb-1.0-0-dev`); qmake then prints
`USB redirection enabled`. `CONFIG+=disable-usbredir` leaves it out.

```bash
qmake6 gorizontvs-protocol.pro CONFIG+=release
make -j"$(nproc)"
```

For Qt 5, use `qmake` instead of `qmake6`.

## Architecture

- `app/cli` — command parsing and CLI actions
- `app/backend` — discovery, pairing, host state, and HTTP protocol
- `app/streaming` — SDL streaming session, input, audio, and video
- `app/streaming/usb` — USB devices of this computer for the virtual machine
- `moonlight-common-c` — upstream GameStream protocol core
- `qmdnsengine` — mDNS discovery
- `usbredir` — upstream usbredir parser and host libraries

The upstream `moonlight-common-c` API and third-party dependency names are kept
unchanged to preserve compatibility and simplify security updates.

## Licensing and attribution

This project is derived from Moonlight Qt and remains subject to the licenses in
`LICENSE` and the bundled third-party license files. Product-facing names and
build artifacts are branded as `gorizontvs-protocol`; upstream protocol and
dependency identifiers are intentionally retained where they are part of an API
or network compatibility contract.

## macOS Apple Silicon (M1/M2/M3/M4)

The `macOS Apple Silicon` GitHub Actions workflow builds on `macos-15`
with Qt 6.8.3 and `QMAKE_APPLE_DEVICE_ARCHS=arm64`. It uses the universal
SDL2, FFmpeg, OpenSSL and Opus dependencies already checked into `libs/mac`.
The executable is arm64-only; bundled dependencies may remain universal.
The resulting package targets macOS 12 or newer.

The workflow runs on pushes and pull requests. To run it manually, open
**Actions → macOS Apple Silicon → Run workflow** (the workflow must first
be present on the default branch). Download the
`gorizontvs-protocol-macos-arm64` artifact from the completed run and extract
the application ZIP inside it. Keep the entire `.app` bundle together.
Run the CLI from Terminal, for example:

```bash
./gorizontvs-protocol.app/Contents/MacOS/gorizontvs-protocol --help
./gorizontvs-protocol.app/Contents/MacOS/gorizontvs-protocol pair 10.4.171.9
```

The bundle includes Qt and its runtime plugins; Homebrew and Qt are not
required on the destination Mac. The workflow checks architecture and code
signatures, rejects external absolute library paths, and runs `--help`
from a relocated bundle. Streaming itself requires a real streaming host
and is not tested in CI.

This is an ad-hoc signed development build, without Apple notarization.
Gatekeeper may require approving the downloaded application in
**System Settings → Privacy & Security**. A public notarized release needs
separate Developer ID signing and notarization setup.

To build locally on an Apple Silicon Mac, install the Xcode command-line
tools and Qt 6.8.3 with Qt SVG, add Qt's `bin` directory to `PATH`, then run:

```bash
bash scripts/build-macos-arm64.sh
```

Output: `build/macos-arm64/dist/gorizontvs-protocol-macos-arm64.zip`.
Use this script for the new CI build; `generate-dmg.sh` remains the legacy
upstream Moonlight packaging script.
