#!/bin/bash
# Builds and runs the tests of the USB redirection (tests/usb). The devices and the virtual
# machine are made up there: no device of this computer is touched and nothing is asked
# from the network. Needs what the program is built with on Linux: Qt, SDL2, SDL2_ttf and
# the headers of libusb-1.0.
#
#   scripts/run-usb-tests.sh [names of the tests to run, all of them when none is given]

fail()
{
	echo "$1" 1>&2
	exit 1
}

SOURCE_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_FOLDER="${USB_TESTS_BUILD:-$SOURCE_ROOT/build/tests-usb}"

if [ -z "$QMAKE" ]; then
	for name in qmake6 qmake; do
		if command -v $name >/dev/null 2>&1; then
			QMAKE=$name
			break
		fi
	done
fi
[ -n "$QMAKE" ] || fail "Unable to find 'qmake' in your PATH!"
pkg-config --exists libusb-1.0 || fail "The headers of libusb-1.0 are not found (libusb-1.0-0-dev, libusbx-devel)"

mkdir -p "$BUILD_FOLDER" || fail "Unable to create $BUILD_FOLDER"
cd "$BUILD_FOLDER" || fail "Unable to enter $BUILD_FOLDER"

echo Building the USB tests in $BUILD_FOLDER
"$QMAKE" "$SOURCE_ROOT/tests/usb/usbtests.pro" || fail "Qmake failed!"
make -j$(nproc) || fail "Make failed!"

echo Running the USB tests
# Neither a screen nor a sound card is needed
QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-dummy}" ./usbtests "$@" || fail "The USB tests failed!"

echo USB tests passed
