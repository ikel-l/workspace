#!/usr/bin/env bash
# Usage: bash ./scripts/generate-dmg.sh Debug|Release
set -Eeuo pipefail
trap 'printf "ERROR at line %s: %s\n" "$LINENO" "$BASH_COMMAND" >&2' ERR
fail() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

CONFIG="${1:-}"
[[ "$CONFIG" == Debug || "$CONFIG" == Release ]] || fail 'Usage: generate-dmg.sh Debug|Release'
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
# If this script is kept in the repository root instead of scripts/, use ROOT=$PWD.
[[ -f "$ROOT/gorizontvs-protocol.pro" ]] || ROOT="$(pwd -P)"
[[ -f "$ROOT/gorizontvs-protocol.pro" ]] || fail 'Run from project root or place script in scripts/'
BUILD="$ROOT/build/build-$CONFIG"
OUT="$ROOT/build/installer-$CONFIG"
VERSION="$(tr -d '\r\n' < "$ROOT/app/version.txt")"
[[ -n "$VERSION" ]] || fail 'app/version.txt is empty'
IDENTITY="${SIGNING_IDENTITY:-${SIGNING_PROVIDER_SHORTNAME:-}}"
NOTARY="${NOTARY_KEYCHAIN_PROFILE:-}"
for tool in qmake make sysctl dsymutil macdeployqt codesign create-dmg file cmp; do
  command -v "$tool" >/dev/null || fail "Missing tool: $tool"
done
if [[ -n "$NOTARY" && -z "$IDENTITY" ]]; then fail 'Notarization requires Developer ID Application signing'; fi
if [[ -n "$IDENTITY" ]]; then
  git -C "$ROOT" diff-index --quiet HEAD -- || fail 'Tracked changes present; refusing signed release'
fi

printf 'Cleaning output directories\n'
rm -rf "$BUILD" "$OUT"
mkdir -p "$BUILD" "$OUT"
printf 'Configuring project\n'
(cd "$BUILD" && qmake "$ROOT/gorizontvs-protocol.pro" QMAKE_APPLE_DEVICE_ARCHS=arm64)
printf 'Compiling %s\n' "$CONFIG"
(cd "$BUILD" && make -j"$(sysctl -n hw.logicalcpu)" "$(printf '%s' "$CONFIG" | tr '[:upper:]' '[:lower:]')")
APP="$BUILD/app/gorizontvs-protocol.app"
BIN="$APP/Contents/MacOS/gorizontvs-protocol"
[[ -f "$BIN" ]] || fail "Missing binary: $BIN"
[[ -f "$APP/Contents/Info.plist" ]] || fail 'App Info.plist is missing'
printf 'Saving dSYM\n'
ds="${BUILD}/gorizontvs-protocol-${VERSION}.dsym"
dsymutil "$BIN" -o "$ds"
cp -R "$ds" "$OUT/"
printf 'Deploying Qt\n'
args=(-appstore-compliant)
[[ "$CONFIG" != Debug ]] || args+=(-use-debug-libs)
macdeployqt "$APP" "${args[@]}"
printf 'Removing bundled dSYM\n'
find "$APP" -type d -name '*.dSYM' -prune -exec rm -rf {} +

# Some SDL distributions ship copied directory trees instead of framework symlinks.
# Repair only a well-known A-version framework layout, and refuse mismatched binaries.
repair_framework() {
  local fw="$1" name="$2" item
  [[ -d "$fw" ]] || return 0
  [[ -d "$fw/Versions/A" ]] || fail "Missing Versions/A: $fw"
  [[ -f "$fw/Versions/A/$name" ]] || fail "Missing framework binary: $fw/Versions/A/$name"
  if [[ -e "$fw/Versions/Current" && ! -L "$fw/Versions/Current" ]]; then
    [[ -f "$fw/Versions/Current/$name" ]] || fail "Invalid Versions/Current: $fw"
    cmp -s "$fw/Versions/Current/$name" "$fw/Versions/A/$name" || fail "Different framework versions; refusing to delete: $fw"
    rm -rf "$fw/Versions/Current"
  fi
  [[ -e "$fw/Versions/Current" || -L "$fw/Versions/Current" ]] || ln -s A "$fw/Versions/Current"
  for item in "$name" Headers Resources; do
    [[ -e "$fw/Versions/A/$item" || -L "$fw/Versions/A/$item" ]] || continue
    if [[ -e "$fw/$item" && ! -L "$fw/$item" ]]; then
      if [[ "$item" == "$name" ]]; then
        cmp -s "$fw/$item" "$fw/Versions/A/$item" || fail "Different root framework binary: $fw"
      fi
      rm -rf "$fw/$item"
    fi
    [[ -e "$fw/$item" || -L "$fw/$item" ]] || ln -s "Versions/Current/$item" "$fw/$item"
  done
  [[ -L "$fw/Versions/Current" ]] || fail "Framework Current is not symlink: $fw"
}

printf 'Repairing SDL framework layouts\n'
for name in SDL2 SDL2_ttf; do
  repair_framework "$APP/Contents/Frameworks/$name.framework" "$name"
done

SIGN_ID="${IDENTITY:--}"
sign_args=(--force --sign "$SIGN_ID")
if [[ -n "$IDENTITY" ]]; then sign_args+=(--options runtime --timestamp); fi

# Sign individual Mach-O files first, then their containing framework bundles.
# Never sign the main executable separately: the outer .app is signed last.
printf 'Signing nested Mach-O files\n'
while IFS= read -r -d '' path; do
  [[ "$path" != "$BIN" ]] || continue
  [[ "$path" != *'.framework/'* ]] || continue
  if file -b "$path" | grep -q 'Mach-O'; then
    printf 'Signing: %s\n' "$path"
    codesign "${sign_args[@]}" "$path"
  fi
done < <(find "$APP/Contents" -type f -print0)

printf 'Signing nested frameworks\n'
while IFS= read -r -d '' fw; do
  printf 'Signing framework: %s\n' "$fw"
  codesign "${sign_args[@]}" "$fw"
done < <(find "$APP/Contents" -depth -type d -name '*.framework' -print0)

printf 'Signing nested application bundles\n'
while IFS= read -r -d '' nested; do
  codesign "${sign_args[@]}" "$nested"
done < <(find "$APP/Contents" -depth -type d \( -name '*.app' -o -name '*.xpc' -o -name '*.appex' \) -print0)

printf 'Signing main app\n'
codesign "${sign_args[@]}" "$APP"
printf 'Verifying app bundle\n'
codesign --verify --deep --strict --verbose=4 "$APP"
printf 'Verifying embedded Mach-O signatures\n'
while IFS= read -r -d '' path; do
  if file -b "$path" | grep -q 'Mach-O'; then
    codesign --verify --strict "$path" || fail "Invalid Mach-O signature: $path"
  fi
done < <(find "$APP/Contents" -type f -print0)

printf 'Creating DMG\n'
if [[ -n "$IDENTITY" ]]; then
  create-dmg "$APP" "$OUT" "--identity=$IDENTITY"
else
  # create-dmg sometimes returns 2 for an unsigned image; require a real output file.
  status=0
  create-dmg "$APP" "$OUT" || status=$?
  [[ "$status" == 0 || "$status" == 2 ]] || fail "create-dmg exited with $status"
fi
DMG="$OUT/gorizontvs-protocol $VERSION.dmg"
[[ -s "$DMG" ]] || fail "DMG not found: $DMG"
if [[ -n "$NOTARY" ]]; then
  command -v xcrun >/dev/null || fail 'xcrun not found'
  printf 'Notarizing DMG\n'
  xcrun notarytool submit --keychain-profile "$NOTARY" --wait "$DMG"
  xcrun stapler staple -v "$DMG"
  xcrun stapler validate "$DMG"
fi
FINAL="$OUT/gorizontvs-protocol-$VERSION.dmg"
mv "$DMG" "$FINAL"
printf 'Build successful: %s\n' "$FINAL"
