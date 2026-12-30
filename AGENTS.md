# AGENTS.md

`robot_voice` — a macOS push-to-talk voice changer written in Blood. It records the
microphone, applies a robotic ring-modulation filter, and saves a WAV. Two entries:
the GUI `robot_voice.gui.main` (package default) and the CLI `robot_voice.main`.

## Setup

- `export PATH="$HOME/.blood/bin:$PATH"` — run every command from the package root
  (the directory holding `package.blood`).
- macOS only (CoreAudio capture); the app needs microphone permission.

## Commands

- `blood check` — typecheck & ownership. `blood lint` — lints (`--fix` to autofix).
  `blood test` — run tests.
- `blood build [ENTRY] [-o OUT]` — compile (default entry `robot_voice.gui.main`).
  `blood run [ENTRY] [-- ARGS]` — build and run, for development.

## Build & run

- `./build.sh` writes `release/`: `robot-voice` and `Robot Voice.app`. The display
  name defaults to `Robot Voice`; override with `ROBOT_VOICE_APP_NAME` (a repo
  variable of the same name feeds CI). Keep it in sync with the window title in
  `gui.blood`, which is compiled into the binary.
  (icon rendered from `resources/mic.svg`), signed with the identity in
  `SIGN_IDENTITY` (ad-hoc when unset). Bundle versions come from git in both
  build scripts: `CFBundleShortVersionString` from the latest `vX.Y.Z` tag,
  `CFBundleVersion` from the commit count; override with
  `ROBOT_VOICE_SHORT_VERSION`/`ROBOT_VOICE_BUILD_VERSION` (`build.sh`) or
  `MAS_SHORT_VERSION`/`MAS_BUILD_VERSION` (`build-mas.sh`).
- Run `release/Robot Voice.app` (GUI) or `release/robot-voice [SECONDS] [OUT.wav]` (CLI).

## Distribution

Everything is managed from the command line — there is no Xcode project and no
Transporter app. Xcode is present only because its command-line tools
(`codesign`, `productbuild`, `xcrun altool`, `xcrun notarytool`, `xcrun stapler`)
do the signing and uploading. Two channels:

### 1. Direct distribution (Developer ID, GitHub releases) — automated in CI

- Cut a release: `git tag v0.1.0 && git push origin v0.1.0`. CI
  (`.github/workflows/build-release.yml`) verifies, builds, signs, notarizes,
  and publishes a GitHub release with `Robot-Voice.dmg`, `robot-voice-macos.zip`,
  `robot-voice`, and `SHA256SUMS.txt`. Pushes to `main` publish a `nightly`
  prerelease instead; pull requests only verify and build ad-hoc.
- Signing identity: repo variable `SIGN_IDENTITY` (ad-hoc when unset; export it
  locally to sign for distribution). The certificate and notarization credentials
  live in repo secrets.
- The `.app` and DMG carry notarization staples; the bare CLI can't be stapled —
  Gatekeeper verifies it online on first launch.
- To reproduce a release locally: `SIGN_IDENTITY="Developer ID Application: …"
  ./build.sh`, then `xcrun notarytool submit <zip-or-dmg> --key <AuthKey.p8>
  --key-id <KEY_ID> --issuer <ISSUER_ID> --wait` and `xcrun stapler staple`.

### 2. Mac App Store — manual, CLI-only

Build the sandboxed, universal bundle. Versions come from git: cut releases with
`git tag vX.Y.Z`; `build-mas.sh` takes `CFBundleShortVersionString` from the latest
tag and `CFBundleVersion` from the commit count (monotonic, so uploads never reuse a
build number). Env vars `MAS_SHORT_VERSION` / `MAS_BUILD_VERSION` override both:

```sh
MAS_PROVISION_PROFILE=<path>/Robot_Voice_MAS.provisionprofile ./build-mas.sh
```

Validate, then upload — `altool` talks to App Store Connect directly:

```sh
ALTOOL_AUTH=(--api-key <KEY_ID> --api-issuer "$ROBOT_VOICE_APPSTORECONNECT_ISSUER_ID"
             --p8-file-path <path>/AuthKey_<KEY_ID>_….p8)
xcrun altool --validate-app   "release-mas/Robot Voice.pkg" "${ALTOOL_AUTH[@]}"
xcrun altool --upload-package "release-mas/Robot Voice.pkg" "${ALTOOL_AUTH[@]}" --wait
```

`notarytool` is *not* for MAS — it only notarizes Developer ID artifacts.

Local prerequisites for MAS uploads:

- **Apple Distribution** certificate (+ private key) in the login keychain —
  signs the app bundle.
- **3rd Party Mac Developer Installer** certificate (+ private key) — signs the
  `.pkg`; `productbuild` rejects app identities. It does not show under
  `find-identity -p codesigning` (installer identity); plain `find-identity -v`
  lists it.
- **Apple WWDR G3 intermediate** certificate in the login keychain — without it
  both identities fail chain validation (`CSSMERR_TP_NOT_TRUSTED`).
- A **Mac App Store provisioning profile** for team + App ID
  `co.dklab.app.robotvoice`, passed via `MAS_PROVISION_PROFILE`. App Sandbox is
  not a portal capability and never appears in the profile: it lives in
  `resources/mas.entitlements` and is applied at signing time.
- An **App Store Connect API key**: the `.p8` file, its key ID, and the issuer
  ID (env `ROBOT_VOICE_APPSTORECONNECT_ISSUER_ID`). The app record must exist in
  App Store Connect with the same bundle ID.

Build constraints worth knowing: Blood's macOS target floor is 15.0, so the app
requires macOS 15+ (`LSMinimumSystemVersion 15.0`); `build-mas.sh` builds
arm64 + x86_64 slices and lipos them, because App Store validation rejects
arm64-only bundles. Files copied into the bundle must not carry
`com.apple.quarantine` (ITMS-91109) — the script strips xattrs before signing.

## Layout

- Root holds code only: `*.blood`, `*.c`, `package.blood`, `package.lock`, `build.sh`.
  Key files: `gui.blood` (UI), `main.blood` (CLI entry), `robot.blood` (ring mod),
  `mic.blood` + `mic_capture.c` (capture), `save_location.blood` +
  `save_location_desktop.blood` (save-location picker: platform-neutral service and
  its desktop layer over `ui.desktop`).
- `resources/mic.svg` — icon source. `release/` — generated artifacts. `*.wav` —
  recording output; leave them alone.

## Blood gotchas

- `on_input { … }` must immediately follow the node it targets — it attaches to the
  last closed node.
- `Stack` ignores `align`/`justify` (it overlays children top-left). Use `Col` to
  center; a `.Fill` child of a `Stack` fills it.
- There is no `let mut` (Blood ≠ Rust). Mutable bindings take a `mut` prefix
  (`mut v`, `mut s`) — copy the pattern from the existing files.
- Input handler signature: `|move e: ui.InputEvent| -> ui.Reply<Msg>`.

## WAV save location

The GUI saves each take where the user chose. On the first take the worker signals
`loc_req` and blocks on `loc_ch`; the `ui.app.run` closure serves the request via
`ask_location`, which shows the native save panel (`ui.desktop.save_file` — it may
only run on the UI thread) and remembers the choice in
`~/Library/Application Support/Robot Voice/save_location.txt`. Later takes write
silently to the remembered path (still one overwritten `robot_voice.wav`-style file).
`robot_voice.SaveLocation` is the platform seam: desktop builds provide
`SaveLocation.Desktop`; an iOS/Android build would provide its own layer. The CLI
writes to the `[OUT.wav]` argument, defaulting to `robot_voice.wav` in the working
directory (no picker).