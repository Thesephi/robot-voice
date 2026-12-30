#!/usr/bin/env bash
# Build the Mac App Store artifacts into release-mas/:
#   Robot Voice.app  sandboxed app bundle, signed for Mac App Store
#   Robot Voice.pkg  product archive for upload via Transporter
#
# Unlike build.sh (Developer ID, direct distribution), this build enables the
# App Sandbox and signs with a Mac App Store distribution identity. The CLI is
# not part of the MAS bundle.
#
# Env vars:
#   MAS_SIGN_IDENTITY       codesign identity for the app (default: "Apple Distribution")
#   MAS_PKG_SIGN_IDENTITY   codesign identity for the .pkg (default:
#                           "3rd Party Mac Developer Installer"; productbuild
#                           requires an installer identity, not an app one)
#   MAS_PROVISION_PROFILE   path to a Mac App Store provisioning profile to embed
#   ROBOT_VOICE_APP_ID      bundle ID; must match the MAS App ID the profile is
#                           built for (default: co.dklab.app.robotvoice)
#   MAS_SHORT_VERSION       CFBundleShortVersionString (default: latest vX.Y.Z
#                           git tag reachable from HEAD, else 1.0)
#   MAS_BUILD_VERSION       CFBundleVersion (default: total commit count, which
#                           only grows on main, so uploads never reuse a build
#                           number; override only if you must)
#   MAS_SKIP_PKG            set to 1 to skip the .pkg step (local testing)
set -euo pipefail
cd "$(dirname "$0")"
export PATH="$HOME/.blood/bin:$PATH"

REL=release-mas
mkdir -p "$REL"

MAS_SIGN_IDENTITY="${MAS_SIGN_IDENTITY:-Apple Distribution}"
MAS_PKG_SIGN_IDENTITY="${MAS_PKG_SIGN_IDENTITY:-3rd Party Mac Developer Installer}"
MAS_PROVISION_PROFILE="${MAS_PROVISION_PROFILE:-}"
# Bundle ID must equal the MAS App ID (and the App ID in the embedded profile).
MAS_APP_ID="${ROBOT_VOICE_APP_ID:-co.dklab.app.robotvoice}"
# Display/bundle name. Keep in sync with the window title in gui.blood, which
# is compiled into the binary and cannot read this variable at runtime.
APP_NAME="${ROBOT_VOICE_APP_NAME:-Robot Voice}"
# Versioning: short version comes from the latest semver tag (cut releases with
# `git tag vX.Y.Z`); the build number is the commit count so it strictly grows
# and App Store Connect never sees a duplicate CFBundleVersion. Env vars win.
if [ -z "${MAS_SHORT_VERSION:-}" ]; then
    MAS_SHORT_VERSION="$(git describe --tags --abbrev=0 --match 'v[0-9]*' 2>/dev/null | sed 's/^v//')" || true
    MAS_SHORT_VERSION="${MAS_SHORT_VERSION:-1.0}"
fi
if [ -z "${MAS_BUILD_VERSION:-}" ]; then
    MAS_BUILD_VERSION="$(git rev-list --count HEAD 2>/dev/null)" || true
    MAS_BUILD_VERSION="${MAS_BUILD_VERSION:-1}"
fi
echo "MAS version: $MAS_SHORT_VERSION (build $MAS_BUILD_VERSION)"
MAS_SKIP_PKG="${MAS_SKIP_PKG:-0}"
ENTITLEMENTS="resources/mas.entitlements"

# --- App icon, rendered from resources/mic.svg (same pipeline as build.sh) --
ICONSET="$REL/AppIcon.iconset"
rm -rf "$ICONSET"
mkdir -p "$ICONSET"
magick -background none resources/mic.svg -resize 1024x1024 "$ICONSET/base.png"
magick "$ICONSET/base.png" -resize 16x16   "$ICONSET/icon_16x16.png"
magick "$ICONSET/base.png" -resize 32x32   "$ICONSET/icon_16x16@2x.png"
magick "$ICONSET/base.png" -resize 32x32   "$ICONSET/icon_32x32.png"
magick "$ICONSET/base.png" -resize 64x64   "$ICONSET/icon_32x32@2x.png"
magick "$ICONSET/base.png" -resize 128x128 "$ICONSET/icon_128x128.png"
magick "$ICONSET/base.png" -resize 256x256 "$ICONSET/icon_128x128@2x.png"
magick "$ICONSET/base.png" -resize 256x256 "$ICONSET/icon_256x256.png"
magick "$ICONSET/base.png" -resize 512x512 "$ICONSET/icon_256x256@2x.png"
magick "$ICONSET/base.png" -resize 512x512 "$ICONSET/icon_512x512.png"
cp "$ICONSET/base.png" "$ICONSET/icon_512x512@2x.png"
iconutil -c icns "$ICONSET" -o "$REL/AppIcon.icns"
rm -rf "$ICONSET"

# --- .app bundle -----------------------------------------------------------
APP="$REL/$APP_NAME.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
# Universal binary: App Store validation rejects arm64-only bundles unless the
# deployment target is >= 12.0; Blood's own floor is 15.0 anyway, so build both
# slices explicitly (host-independent) and lipo them together.
SLICES="$REL/.slices"
rm -rf "$SLICES"; mkdir -p "$SLICES"
blood build --target macos-arm64 -o "$SLICES/VoiceChanger-arm64"
blood build --target macos-x64   -o "$SLICES/VoiceChanger-x86_64"
lipo -create "$SLICES/VoiceChanger-arm64" "$SLICES/VoiceChanger-x86_64" \
    -output "$APP/Contents/MacOS/VoiceChanger"
rm -rf "$SLICES"
chmod +x "$APP/Contents/MacOS/VoiceChanger"
cp "$REL/AppIcon.icns" "$APP/Contents/Resources/AppIcon.icns"
printf 'APPL????' > "$APP/Contents/PkgInfo"

# Embed the Mac App Store provisioning profile when one is provided; App
# Store validation expects the bundle to carry it.
if [ -n "$MAS_PROVISION_PROFILE" ]; then
    cp "$MAS_PROVISION_PROFILE" "$APP/Contents/embedded.provisionprofile"
else
    echo "warning: MAS_PROVISION_PROFILE not set; the bundle will ship without an embedded profile" >&2
fi

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key>
    <string>$APP_NAME</string>
    <key>CFBundleDisplayName</key>
    <string>$APP_NAME</string>
    <key>CFBundleExecutable</key>
    <string>VoiceChanger</string>
    <key>CFBundleIdentifier</key>
    <string>$MAS_APP_ID</string>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>$MAS_SHORT_VERSION</string>
    <key>CFBundleVersion</key>
    <string>$MAS_BUILD_VERSION</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>LSMinimumSystemVersion</key>
    <string>15.0</string>
    <key>LSApplicationCategoryType</key>
    <string>public.app-category.utilities</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSMicrophoneUsageDescription</key>
    <string>$APP_NAME records from your microphone to apply a robot voice effect.</string>
</dict>
</plist>
PLIST

# App Store processing rejects any file carrying com.apple.quarantine
# (ITMS-91109); files copied in from Downloads/Desktop inherit it.
xattr -cr "$APP"

# --- Sign with the MAS identity + sandbox entitlements ---------------------
codesign --force --options runtime --timestamp \
    --entitlements "$ENTITLEMENTS" \
    --sign "$MAS_SIGN_IDENTITY" "$APP"
codesign --verify --strict --verbose=1 "$APP"

# --- Product archive (.pkg) for Transporter --------------------------------
# productbuild requires an installer signing identity ("3rd Party Mac Developer
# Installer"), which is distinct from the app-signing identity.
if [ "$MAS_SKIP_PKG" = "1" ]; then
    echo "MAS_SKIP_PKG=1: skipping the product archive"
else
    productbuild --component "$APP" /Applications \
        --sign "$MAS_PKG_SIGN_IDENTITY" \
        "$REL/$APP_NAME.pkg"
fi

rm -f "$REL/AppIcon.icns"

echo "MAS artifacts in $REL/:"
ls -la "$REL"