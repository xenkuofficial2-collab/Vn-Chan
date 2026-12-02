# YU-RIS integration plan

Status: **first code slice added; no YU-RIS game is runnable yet.**

## Current code status

- Added `nyan::yuris::isGameFolderCandidate()` in `core/src/yuris/probe.cpp`.
  It checks root-level and `pac/` YPF files for the `YPF\\0` signature and
  basic header/index bounds. A `.ypf` suffix alone is not accepted.
- Added synthetic tests in `tests/yuris_tests.cpp` for root and `pac/`
  packages, legacy/new header variants, bad magic, truncated headers, and
  impossible index bounds. The focused test executable passed locally.
- This is a preliminary probe only: it does not parse a full YPF index, detect
  loose-data layouts, register a new `Engine` enum value, or launch a game.
  It is deliberately not wired into `detectEngine()` until a working runtime
  session exists, so the library cannot offer a launch path that will fail.

The Android host API in the selected runtime takes a real `data_root` path,
whereas Nyanroid's current SAF adapter exposes per-file descriptors and does
not expose a filesystem path. The first bridge will stage the selected tree
into app-private storage; passing a SAF URI as if it were a filesystem path
is invalid.

A pinned native-build helper now exists at
`tools/android/build-yuris-runtime.sh`. It checks out upstream commit
`70adf3a455c95bcc6cbc566621e1cef37bb75d04`, invokes the upstream
`tools/android/build.sh` in so-only mode, and stages
`libyu_host_android.so` plus `libc++_shared.so` under Nyanroid's
`android/app/src/main/jniLibs/<abi>/`. It defaults to `arm64-v8a`; pass
`arm64-v8a x86_64` to build both. Prerequisites include Git, Android SDK/NDK,
JDK 17+, Rust Android targets, and the upstream FFmpeg static libraries for
each requested ABI. The helper has been committed but not executed in this
environment, so no native binary or successful cross-build is claimed.

A GitHub Actions workflow now builds the native dependencies on `ubuntu-24.04`:
`.github/workflows/yuris-android-runtime.yml`. It installs the pinned NDK and
Rust Android targets, builds the FFmpeg 7.1.1 static libraries for both
`arm64-v8a` and `x86_64`, runs the pinned YU-RIS host build, and uploads the
four resulting shared libraries as the `yuris-android-native-libs` artifact.
It runs on manual dispatch, relevant pull-request changes, and relevant pushes
to `feature/yuris-runtime-integration`. Generated binaries are workflow
artifacts, not committed into the source branch. The first run still needs to
complete successfully before the workflow can be considered verified.

The pinned upstream JNI declaration class is now included at
`android/app/src/main/java/org/yuris/kernel/NativeHost.java`. It preserves the
upstream package and native method names, including JSON initialization,
thread-affine ticking/input, surface/frame output, lifecycle, and dialog APIs.
It is only a binding layer: no Nyanroid activity calls it yet, no SAF folder is
staged into a YU-RIS session, and engine detection/launch routing is unchanged.

The GitHub Actions workflow also runs `assembleDebug` after producing the
native libraries and uploads a `nyanroid-yuris-debug-apk` artifact. This lets
CI catch Java/Kotlin/Gradle integration issues and packages the JNI library
with the app; the first completed run is still needed to verify it end-to-end.

A first staging primitive now exists as `SafFolder.copyTreeTo(destination)`.
It recursively copies the selected SAF tree, rejects path-like and
case-insensitive duplicate names, refuses to overwrite a non-empty destination,
syncs copied files, and checks thread interruption between chunks. The caller
must run it off the UI thread, stage into a fresh temporary directory, clean up
on failure/cancellation, and publish the directory only after the copy
completes. This primitive is not yet connected to game launch, has no
cache-validation policy or progress UI, and has not yet been built/tested
through Gradle. A virtual-file-provider port remains a possible later
optimization for very large games.

## Goal

Add YU-RIS as another selectable engine in Nyanroid without changing the
CatSystem2, WA2, or Diesel paths. The first milestone is Android playback;
desktop support can follow after the host boundary is stable.

## Implementation choice

Do not reimplement the YU-RIS VM or guess at archive layouts in Nyanroid.
The uploaded *YU-RIS to Android* porting guide recommends starting from an
existing compatible runtime, especially `yuris-kernel`, and verifying it
against a legally obtained SDK/demo project.

The upstream runtime currently provides:

- YPF package mounting and loose `data/` layouts;
- YBN table/script parsing and a script VM;
- image, sound, movie, save, and text subsystems;
- Android host support with a documented native host API;
- software and GPU rendering backends.

Reference repository: https://github.com/NotFaceGUI/yuris-kernel

Pinned research baseline: `70adf3a455c95bcc6cbc566621e1cef37bb75d04` (upstream `master`, checked 2026-11-30). Recheck upstream and update this pin before integrating; do not silently track a moving branch.

The upstream project is GPL-3.0-or-later, as is this repository, so the
licenses are compatible in principle. Preserve its license and notices if
its code is vendored or linked. This plan does not copy upstream source.

## Why the first milestone is Android-only

Nyanroid's current engine contract is a C++ `render::Session` that owns
frame stepping, rendering, input, dialogs, save state, and lifecycle. The
upstream YU-RIS project already has a separate Android host/runtime boundary
and renderer. Forcing it into the existing OpenGL session immediately would
duplicate or prematurely rewrite that host layer.

The lower-risk first integration is to route a detected YU-RIS folder to the
upstream Android host while leaving the three existing C++ engines on their
current path. The Android UI must continue to use Nyanroid's game-library
selection and controls, but YU-RIS frame/input/dialog/lifecycle calls must
go through the upstream host API. This boundary should be isolated so a
future desktop adapter can be added without changing the VM.

## Detection rules

Treat a folder as a YU-RIS candidate only when it has a structurally valid
YU-RIS data entry point, not merely because a filename ends in `.ypf`:

- a root-level `.ypf` whose first four bytes are `YPF\\0`;
- or `pac/*.ypf` with the same magic;
- or a loose-data layout containing `ysbin/` and the expected project data
  directories/files.

Do not classify arbitrary media files renamed to `.ypf` as games. The
upstream host's `nativeProbeGameRoot` / `Project::discover` should remain
the authoritative probe where possible, rather than maintaining a second,
drifting copy of its detection logic.

## Milestones

1. **Host bridge:** pin an upstream revision; build its Android host library
   for the ABIs Nyanroid ships; finish and test SAF-to-private-storage staging;
   then define a narrow adapter for probe, start, tick/frame, input, dialogs,
   suspend/resume, and shutdown.
2. **Android routing:** make the library/game launch flow select the YU-RIS
   host only after the authoritative probe succeeds. Keep existing engine
   routing unchanged.
3. **Synthetic tests:** test bad magic, truncated YPF headers, empty folders,
   loose-data detection, and multiple package/update layouts without using
   commercial game assets.
4. **First neutral sample:** boot a non-explicit SDK/demo project and verify
   first frame, text, input, audio, save/load, suspend/resume, and orientation.
5. **Compatibility expansion:** add version-specific fixtures and regression
   tests; do not claim broad compatibility from one successful title.
6. **Desktop:** only after the host adapter is stable, expose the same runtime
   through a desktop host or implement a proper `render::Session` adapter.

## Compatibility notes

YU-RIS builds differ. The uploaded guide identifies `.ypf` as packed
resources, `.ybn` as compiled scripts/data, `.yst` as source scripts, and
CP932 as a common text encoding. Those are discovery clues, not a complete
format specification. The upstream runtime documents distinct YPF layouts
and YBN table/script families across engine versions; version number alone
must not be treated as proof of a particular binary layout.

## Non-goals for this integration

- Do not bundle copyrighted game data, executables, scripts, or assets.
- Do not patch or modify commercial game files.
- Do not remove or replace existing Nyanroid engine implementations.
- Do not advertise a game/version as supported until it passes the test
  matrix above.


## Dialogue layout and text-effect performance follow-up

The maintained Android patch targets the pinned `yuris-kernel` revision above. The supplied crowned-character portrait is packaged as the Android adaptive launcher icon in the same Vn-Chan APK; it does not introduce a companion app.

- **Wrapping:** add word-aware wrapping for ASCII runs in dialogue. When a complete English word fits the text window but not the remaining line width, move the word to the next line rather than leaving fragments such as `classr / oom`. The original legacy CP932 cell-width rules and CJK line-breaking behaviour remain unchanged; words wider than the whole text window may still wrap character-by-character.
- **Font fallback:** Android continues to use the installed Japanese-capable font source and per-glyph fallback. This does not guarantee the exact metrics of MS Gothic; proportional-font differences remain a separate compatibility issue to evaluate from user screenshots.
- **Outline/shadow performance:** the nearest-first cached-offset optimization in `crates/yu-font/src/render.rs::dilate` is byte-identical to the exhaustive reference in deterministic Rust tests, but the user reports only about +1 FPS and severe lag remains when outline or shadow is enabled. It is therefore **not considered fixed**. Follow-up profiling and compositor/allocation work are tracked in [Issue #14](https://github.com/xenkuofficial2-collab/Vn-Chan/issues/14), with the umbrella issue [#2](https://github.com/xenkuofficial2-collab/Vn-Chan/issues/2) kept open. The next optimization must be based on measured hot paths and preserve output.
- **Build verification:** `tools/android/build-yuris-runtime.sh` runs `cargo test --locked -p yu-font --lib` after applying the maintained patch and before the Android cross-build. Set `YURIS_RUN_FONT_TESTS=0` only when deliberately skipping the host regression suite.

The existing focused Rust regression test for ASCII word wrapping remains in the same patch. CI validates patch application, runs the glyph regression suite, and builds the Android runtime/APK; it does not run real-game compatibility tests. The user confirmed the dialogue layout fix, so [Issue #13](https://github.com/xenkuofficial2-collab/Vn-Chan/issues/13) is closed; outline/shadow performance remains open until the user confirms it is smooth in-game.
