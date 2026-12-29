#!/usr/bin/env bash
# Build the Voice Changer release artifacts into release/:
#   robot-voice        CLI (record until Enter, robotize, save)
#   Voice Changer.app  macOS bundle with the mic icon (push-to-talk GUI)
set -euo pipefail
cd "$(dirname "$0")"
export PATH="$HOME/.blood/bin:$PATH"

REL=release
mkdir -p "$REL"

# Code signing identity. CI takes it from the SIGN_IDENTITY repository
# variable; export SIGN_IDENTITY locally to sign with your Developer ID.
# Unset means ad-hoc ('-') — fine to run, not to distribute.
SIGN_IDENTITY="${SIGN_IDENTITY:--}"

# --- CLI executable --------------------------------------------------------
blood build robot_voice.main -o "$REL/robot-voice"

# --- Sign the standalone CLI (Developer ID + hardened runtime + timestamp) -
codesign --force --options runtime --timestamp --sign "$SIGN_IDENTITY" "$REL/robot-voice"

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
APP="$REL/Voice Changer.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
blood build -o "$APP/Contents/MacOS/VoiceChanger"
chmod +x "$APP/Contents/MacOS/VoiceChanger"
cp "$REL/AppIcon.icns" "$APP/Contents/Resources/AppIcon.icns"
printf 'APPL????' > "$APP/Contents/PkgInfo"
cat > "$APP/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key>
    <string>Voice Changer</string>
    <key>CFBundleDisplayName</key>
    <string>Voice Changer</string>
    <key>CFBundleExecutable</key>
    <string>VoiceChanger</string>
    <key>CFBundleIdentifier</key>
    <string>com.voicechanger.app</string>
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
    <string>Voice Changer records from your microphone to apply a robot voice effect.</string>
</dict>
</plist>
PLIST
codesign --force --options runtime --timestamp --sign "$SIGN_IDENTITY" "$APP"
rm -f "$REL/AppIcon.icns"

echo "Release artifacts in $REL/:"
ls -la "$REL"