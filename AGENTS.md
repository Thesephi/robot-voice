# AGENTS.md

`robot_voice` — a macOS push-to-talk voice changer written in Blood. It records the
microphone, applies a robotic ring-modulation filter, and saves a WAV. Two entries:
the GUI `robot_voice.gui.main` (package default) and the CLI `robot_voice.main`.

## Spec-driven development

`SPEC.md` at the repo root is the source of truth for what the app does. Change
behavior spec-first: edit `SPEC.md`, then make the implementation and tests
conform to it. This file covers tooling and workflow only; `README.md` stays
user-facing. Neither may contradict the spec.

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
  `SIGN_IDENTITY` (ad-hoc when unset). Bundle versions come from git:
  `CFBundleShortVersionString` from the latest `vX.Y.Z` tag, `CFBundleVersion`
  from the commit count; override with `ROBOT_VOICE_SHORT_VERSION` /
  `ROBOT_VOICE_BUILD_VERSION`.
- Run `release/Robot Voice.app` (GUI) or `release/robot-voice [SECONDS] [OUT.wav]` (CLI).

## Distribution

Everything is managed from the command line — there is no Xcode project and no
Transporter app. Xcode is present only because its command-line tools
(`codesign`, `xcrun notarytool`, `xcrun stapler`) do the signing and uploading.
Distribution is Developer ID + GitHub releases, automated in CI; there is no
Mac App Store channel.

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
- Bundle ID (CFBundleIdentifier): repo variable `ROBOT_VOICE_APP_ID`, falling
  back to `co.dklab.app.robotvoicelite`. This repo's App ID is distinct from
  robot-voice-pro's (`co.dklab.app.robotvoice`).
- Note: Blood's macOS target floor is 15.0, so built apps require macOS 15+.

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

The GUI shows the native save panel on **every** take — nothing is remembered
between takes (see `SPEC.md` FR-S1). The worker signals `loc_req` and blocks on
`loc_ch`; the `ui.app.run` closure serves the request via `ask_location`, which
shows the panel (`ui.desktop.save_file` — it may only run on the UI thread) with
a timestamped suggested name. `robot_voice.SaveLocation` is the platform seam:
desktop builds provide `SaveLocation.Desktop`; an iOS/Android build would provide
its own layer. The CLI writes to the `[OUT.wav]` argument, defaulting to
`robot_voice.wav` in the working directory (no picker).