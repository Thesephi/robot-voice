#!/usr/bin/env bash
# Build the Robot Voice release artifacts into release/:
#   robot-voice        CLI (record until Enter, robotize, save)
#   Robot Voice.app  macOS bundle with the mic icon (push-to-talk GUI)
set -euo pipefail
cd "$(dirname "$0")"
export PATH="$HOME/.blood/bin:$PATH"

REL=release
mkdir -p "$REL"

# Code signing identity. CI takes it from the SIGN_IDENTITY repository
# variable; export SIGN_IDENTITY locally to sign with your Developer ID.
# Unset means ad-hoc ('-') — fine to run, not to distribute.
SIGN_IDENTITY="${SIGN_IDENTITY:--}"

# Bundle ID (CFBundleIdentifier). Sourced from ROBOT_VOICE_APP_ID so the
# Developer ID and MAS builds share one identity; defaults to the MAS App ID.
APP_BUNDLE_ID="${ROBOT_VOICE_APP_ID:-co.dklab.app.robotvoice}"

# Display/bundle name. Keep in sync with the window title in gui.blood, which
# is compiled into the binary and cannot read this variable at runtime.
APP_NAME="${ROBOT_VOICE_APP_NAME:-Robot Voice}"

# Hardened runtime and a timestamp are required for notarization and only
# make sense with a real identity. An ad-hoc signature has no stable identity
# for TCC to pin, and with the hardened runtime enabled macOS mutes the
# microphone instead of erroring — takes come out as silence. So ad-hoc
# (local) builds sign plain.
if [ "$SIGN_IDENTITY" = "-" ]; then
    SIGN_FLAGS=(--force --sign -)
else
    # With hardened runtime, TCC silently denies microphone access (no prompt,
    # silent audio) unless the app declares the audio-input entitlement.
    SIGN_FLAGS=(--force --options runtime --timestamp --entitlements resources/developer.entitlements --sign "$SIGN_IDENTITY")
fi

# --- CLI executable --------------------------------------------------------
blood build robot_voice.main -o "$REL/robot-voice"

# --- Sign the standalone CLI ------------------------------------------------
codesign "${SIGN_FLAGS[@]}" "$REL/robot-voice"

# --- App icon, rendered from resources/mic.svg -----------------------------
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
blood build -o "$APP/Contents/MacOS/VoiceChanger"
chmod +x "$APP/Contents/MacOS/VoiceChanger"
cp "$REL/AppIcon.icns" "$APP/Contents/Resources/AppIcon.icns"
printf 'APPL????' > "$APP/Contents/PkgInfo"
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
    <string>$APP_BUNDLE_ID</string>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>LSMinimumSystemVersion</key>
    <string>10.13</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSMicrophoneUsageDescription</key>
    <string>$APP_NAME records from your microphone to apply a robot voice effect.</string>
</dict>
</plist>
PLIST
codesign "${SIGN_FLAGS[@]}" "$APP"
rm -f "$REL/AppIcon.icns"

echo "Release artifacts in $REL/:"
ls -la "$REL"