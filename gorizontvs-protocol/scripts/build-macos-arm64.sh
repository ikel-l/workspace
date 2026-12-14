#!/bin/bash
set -euo pipefail

SOURCE_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$SOURCE_ROOT/build/macos-arm64"
APP_NAME=gorizontvs-protocol
APP="$BUILD_DIR/app/$APP_NAME.app"

if [[ "$(uname -s)" != Darwin || "$(uname -m)" != arm64 ]]; then
    echo 'Run this script on an Apple Silicon Mac using a native arm64 shell.' >&2
    exit 1
fi
for tool in qmake macdeployqt; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done

# Fail early if a checked-in dependency loses Apple Silicon support.
for binary in "$SOURCE_ROOT"/libs/mac/lib/*.dylib \
              "$SOURCE_ROOT/libs/mac/lib/libopus.a" \
              "$SOURCE_ROOT/libs/mac/Frameworks/SDL2.framework/Versions/A/SDL2" \
              "$SOURCE_ROOT/libs/mac/Frameworks/SDL2_ttf.framework/Versions/A/SDL2_ttf"; do
    lipo "$binary" -verify_arch arm64
done

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
qmake "$SOURCE_ROOT/gorizontvs-protocol.pro" \
    CONFIG+=release QMAKE_APPLE_DEVICE_ARCHS=arm64 QMAKE_MACOSX_DEPLOYMENT_TARGET=12.0
make -j"$(sysctl -n hw.logicalcpu)" release

# The repository stores duplicated directories instead of framework symlinks.
# Restore the standard framework layout in the OUTPUT bundle for codesign.
for name in SDL2 SDL2_ttf; do
    framework="$APP/Contents/Frameworks/$name.framework"
    test -f "$framework/Versions/A/$name"
    rm -rf "$framework/Versions/Current" "$framework/Headers" \
        "$framework/Resources" "$framework/$name"
    ln -s A "$framework/Versions/Current"
    ln -s Versions/Current/Headers "$framework/Headers"
    ln -s Versions/Current/Resources "$framework/Resources"
    ln -s "Versions/Current/$name" "$framework/$name"
done

# No QML launcher remains in this CLI project.
macdeployqt "$APP" -appstore-compliant
/usr/libexec/PlistBuddy -c 'Set :LSMinimumSystemVersion 12.0' "$APP/Contents/Info.plist"

# Verify all shipped Mach-O files, reject build-machine absolute dependencies,
# then ad-hoc sign from the inside out. No Apple account/secrets are needed.
while IFS= read -r -d '' binary; do
    if file -b "$binary" | grep -q 'Mach-O'; then
        lipo "$binary" -verify_arch arm64
        # Universal binaries can produce multiple unindented file/architecture
        # headers. Only indented lines are library entries, not those headers.
        # Capture first so an otool failure propagates through set -e/pipefail.
        dependencies="$(otool -arch arm64 -L "$binary" | awk '/^[[:space:]]/ {print $1}')"
        while IFS= read -r dependency; do
            [[ -n "$dependency" ]] || continue
            case "$dependency" in
                /System/Library/*|/usr/lib/*|@*) ;;
                *) echo "Non-portable dependency in $binary: $dependency" >&2; exit 1 ;;
            esac
        done <<< "$dependencies"
        # Signing the main executable also seals the outer app bundle.
        # Defer it until all nested code has been signed below.
        if [[ "$binary" != "$APP/Contents/MacOS/$APP_NAME" ]]; then
            codesign --force --sign - "$binary"
        fi
    fi
done < <(find "$APP" -type f -print0)
while IFS= read -r -d '' framework; do
    codesign --force --sign - "$framework"
done < <(find "$APP" -depth -type d -name '*.framework' -print0)
codesign --force --sign - "$APP"
codesign --verify --deep --strict --verbose=2 "$APP"
test "$(lipo -archs "$APP/Contents/MacOS/$APP_NAME")" = arm64

# Test a relocated bundle with Qt's development environment removed.
SMOKE_DIR="$(mktemp -d)"
trap 'rm -rf "$SMOKE_DIR"' EXIT
ditto "$APP" "$SMOKE_DIR/$APP_NAME.app"
env -u QT_PLUGIN_PATH -u QT_QPA_PLATFORM_PLUGIN_PATH -u QML2_IMPORT_PATH \
    -u DYLD_LIBRARY_PATH -u DYLD_FRAMEWORK_PATH \
    "$SMOKE_DIR/$APP_NAME.app/Contents/MacOS/$APP_NAME" --help

mkdir -p "$BUILD_DIR/dist"
rm -f "$BUILD_DIR/dist/$APP_NAME-macos-arm64.zip"
ditto -c -k --sequesterRsrc --keepParent "$APP" \
    "$BUILD_DIR/dist/$APP_NAME-macos-arm64.zip"
echo "Created $BUILD_DIR/dist/$APP_NAME-macos-arm64.zip"
