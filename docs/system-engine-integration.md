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

## Licensing and permission status

The user has explicitly confirmed both permission to modify the Vn-Chan repository and permission to use the supplied AliceHub engine code. Proceed on that representation while preserving every upstream copyright/license notice and documenting the scope of the permission in the repository before distributing binaries.

The supplied AliceHub tree and the `xsystem4` and `xsystem35` COPYING files state GPL-2.0, while Vn-Chan is GPL-3.0-or-later. Audit the exact permission/exception scope and every vendored dependency; do not silently change upstream license files or imply that the user can relicense code they do not own. Keep the one-app requirement: package the runtimes into Vn-Chan, with internal adapters/activities only, not a second user-facing app.

## Current repository groundwork

- Added `nyan::system::classifyFiles()` in `core/include/nyan/system/probe.hpp` and `core/src/system/probe.cpp` to classify System 1–3, 3.5–3.9, and 4.x folders from top-level markers.
- Added synthetic marker tests to `tests/core_tests.cpp` and registered the source in `core/CMakeLists.txt`.
- This probe is deliberately not connected to `detectEngine()` or the library UI yet. It must not make a game appear playable until a matching runtime adapter exists.
- No AliceHub GPL-2.0 engine code has been copied or linked into Vn-Chan.

## Remaining implementation

1. Record the permission scope and complete the dependency/license audit.
2. Port one runtime family into Vn-Chan's Android package first, reusing its SDL2 host where practical.
3. Adapt SAF folder access, surface/lifecycle, input, audio, save paths, and packaged assets.
4. Implement detection only after the adapter can create a live session.
5. Add the remaining runtime families behind the same internal interface.
6. Build and package the full app; the user will perform real-game compatibility testing and report issues.
