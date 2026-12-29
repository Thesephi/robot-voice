# Robot Voice

Hold a button, talk, release — and your voice comes back as a robot. It records from
your microphone, applies a ring-modulation filter, and saves a WAV. macOS only.

## Use it

**App** — open `release/Robot Voice.app`. Hold the button while you talk; release it
to save `robot_voice.wav` next to the app.

**CLI** — `release/robot-voice [SECONDS] [OUT.wav]`. It records until you press Enter
(auto-stops after 15 s), then saves.

macOS will ask for microphone permission the first time you record.

## Mac App Store

`./build-mas.sh` builds the sandboxed App Store bundle into `release-mas/`:
`Robot Voice.app` (signed with the App Sandbox and microphone entitlements
from `resources/mas.entitlements`) and `Robot Voice.pkg` (product archive
for upload). The CLI is not part of the MAS bundle.

To submit — everything runs from the CLI, no Xcode project and no Transporter
app. You need an **Apple Distribution** cert, a **3rd Party Mac Developer
Installer** cert, a **Mac App Store** provisioning profile, and an App Store
Connect API key on the machine doing the upload; the full checklist lives in
[AGENTS.md → Distribution](AGENTS.md#distribution). In short:

```sh
# Build and sign (bump MAS_BUILD_VERSION for every upload)
MAS_PROVISION_PROFILE=<path>/Robot_Voice_MAS.provisionprofile \
MAS_BUILD_VERSION=2 ./build-mas.sh

# Validate, then upload via altool
xcrun altool --upload-package "release-mas/Robot Voice.pkg" \
  --api-key <ASC-API-key-ID> --api-issuer "$ROBOT_VOICE_APPSTORECONNECT_ISSUER_ID" \
  --p8-file-path <path>/AuthKey_<KEY_ID>_….p8 --wait
```

The sandboxed build gets write access to recordings through the native save
panel; the Developer ID build (`./build.sh`) is unaffected.

## Hack on it

Toolchain, build (`./build.sh`), commands, project layout, distribution channels,
and Blood language gotchas live in [AGENTS.md](AGENTS.md).