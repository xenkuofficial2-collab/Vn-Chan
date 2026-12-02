# AliceSoft System 1–4 integration

## Target

Add AliceSoft System 1–4 support to Vn-Chan without replacing the existing CatSystem2, WA2, Diesel, or YU-RIS engines.

The supplied AliceHub source contains three runtime families:

| Runtime | Target formats |
|---|---|
| `system3-sdl2` | Early System 1–3 |
| `xsystem35` | System 3.5–3.9 |
| `xsystem4` | System 4.x |

AliceHub is an Android SDL2 application, not a standalone library that already implements Vn-Chan's `nyan::render::Session` interface. Its Android activities, game catalog, native libraries, asset setup, input, audio, and save handling are coupled to its own app framework. Copying only its `.so` files would not create a working Vn-Chan engine.

## Integration boundary

Vn-Chan discovers games through `nyan::detectEngine()`, then constructs a `render::Session` through `render::createSession()`. A correct port must preserve that contract or provide an explicit, isolated Android host adapter.

The eventual adapter must cover:

- Game-folder access through Vn-Chan's SAF abstraction (or a safe staged copy when the upstream runtime requires filesystem paths).
- Runtime selection for System 1–3, 3.5–3.9, and 4.x without ambiguous probes.
- Android lifecycle, surface recreation, suspend/resume, and process shutdown.
- Touch, mouse, keyboard, and gamepad input.
- Audio routing and focus changes.
- Per-game save/configuration directories, separate from the source game.
- Required native assets, shaders, fonts, and all packaged ABIs.
- Error reporting and unsupported-version diagnostics.

Do not add a positive `detectEngine()` result until the corresponding runtime can actually be launched. Otherwise Vn-Chan would advertise games as supported and then fail at `createSession()`.

## Licensing gate

Vn-Chan is GPL-3.0-or-later. The supplied AliceHub tree and the `xsystem4` and `xsystem35` COPYING files state GPL-2.0. GPL-2.0-only code cannot simply be combined into the same linked program with GPL-3.0-or-later code.

The repository owner's permission to modify Vn-Chan does not grant additional copyright permissions for AliceHub or its upstream engine authors. Before copying or linking those components, choose one of these routes:

1. Obtain an explicit compatible licensing exception/permission from the relevant copyright holders.
2. Use a GPL-3.0-compatible implementation of the required runtime.
3. Keep the GPL-2.0 runtime as a genuinely separate program/process with a narrow IPC boundary, after checking the exact distribution and linking arrangement with qualified licensing advice.

Preserve each upstream copyright and license notice. Audit subprojects and vendored dependencies individually; do not assume the top-level license covers every dependency.

## Current repository groundwork

- Added `nyan::system::classifyFiles()` in `core/include/nyan/system/probe.hpp` and `core/src/system/probe.cpp` to classify System 1–3, 3.5–3.9, and 4.x folders from top-level markers.
- Added synthetic marker tests to `tests/core_tests.cpp` and registered the source in `core/CMakeLists.txt`.
- This probe is deliberately not connected to `detectEngine()` or the library UI yet. It must not make a game appear playable until a matching runtime adapter exists.
- No AliceHub GPL-2.0 engine code has been copied or linked into Vn-Chan.

## Remaining implementation

1. Resolve the licensing route.
2. Build a small runtime adapter for one family first, with a neutral sample project and no commercial game data.
3. Implement detection only after the adapter can create a live session.
4. Add the remaining runtime families behind the same interface.
5. Verify build packaging and lifecycle behaviour, then let the user test their own game folders and report compatibility issues.
