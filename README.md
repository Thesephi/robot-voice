# Voice Changer

Hold a button, talk, release — and your voice comes back as a robot. It records from
your microphone, applies a ring-modulation filter, and saves a WAV. macOS only.

## Use it

**App** — open `release/Voice Changer.app`. Hold the button while you talk; release it
to save `robot_voice.wav` next to the app.

**CLI** — `release/robot-voice [SECONDS] [OUT.wav]`. It records until you press Enter
(auto-stops after 15 s), then saves.

macOS will ask for microphone permission the first time you record.

## Mac App Store

`./build-mas.sh` builds the sandboxed App Store bundle into `release-mas/`:
`Voice Changer.app` (signed with the App Sandbox and microphone entitlements
from `resources/mas.entitlements`) and `Voice Changer.pkg` (product archive
for upload). The CLI is not part of the MAS bundle.

To submit:

1. Create these certificates for your team in the
   [developer portal](https://developer.apple.com/account), and install them
   (with their private keys) in your login keychain:
   - **Apple Distribution** — signs the app bundle.
   - **3rd Party Mac Developer Installer** — signs the `.pkg` product archive
     (`productbuild` requires an installer identity, not an app one).
   - A **Mac App Store** provisioning profile, embedded into the bundle.
2. Create the app in App Store Connect with bundle id `com.voicechanger.app`.
3. Build and sign, bumping the build number for every upload:

   ```sh
   MAS_SIGN_IDENTITY="Apple Distribution: Your Name (TEAMID)" \
   MAS_PKG_SIGN_IDENTITY="3rd Party Mac Developer Installer: Your Name (TEAMID)" \
   MAS_PROVISION_PROFILE=~/Library/MobileDevice/Provisioning\ Profiles/mas.provisionprofile \
   MAS_BUILD_VERSION=2 \
   ./build-mas.sh
   ```

4. Upload `release-mas/Voice Changer.pkg` with the
   [Transporter](https://apps.apple.com/app/transporter/id1450874784) app.

The sandboxed build gets write access to recordings through the native save
panel; the Developer ID build (`./build.sh`) is unaffected.

## Hack on it

Toolchain, build (`./build.sh`), commands, project layout, and Blood language gotchas
live in [AGENTS.md](AGENTS.md).