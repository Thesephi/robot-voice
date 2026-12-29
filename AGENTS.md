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

- `./build.sh` writes `release/`: `robot-voice` and `Voice Changer.app`
  (icon rendered from `resources/mic.svg`), signed with the identity in
  `SIGN_IDENTITY` (ad-hoc when unset).
- Run `release/Voice Changer.app` (GUI) or `release/robot-voice [SECONDS] [OUT.wav]` (CLI).

## Release

- Cut a release: `git tag v0.1.0 && git push origin v0.1.0`. CI
  (`.github/workflows/build-release.yml`) verifies, builds, signs, notarizes,
  and publishes a GitHub release with `Voice-Changer.dmg`, `robot-voice-macos.zip`,
  `robot-voice`, and `SHA256SUMS.txt`. Pushes to `main` publish a `nightly`
  prerelease instead; pull requests only verify and build ad-hoc.
- Signing identity: repo variable `SIGN_IDENTITY` (ad-hoc when unset; export it
  locally to sign for distribution). The certificate and notarization credentials
  live in repo secrets. The `.app` and DMG carry notarization staples; the bare
  CLI can't be stapled — Gatekeeper verifies it online on first launch.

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
`~/Library/Application Support/Voice Changer/save_location.txt`. Later takes write
silently to the remembered path (still one overwritten `robot_voice.wav`-style file).
`robot_voice.SaveLocation` is the platform seam: desktop builds provide
`SaveLocation.Desktop`; an iOS/Android build would provide its own layer. The CLI
writes to the `[OUT.wav]` argument, defaulting to `robot_voice.wav` in the working
directory (no picker).