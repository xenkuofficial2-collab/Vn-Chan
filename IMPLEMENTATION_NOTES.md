# Vn-Chan implementation notes (2026-12-02)

## Included in this source update

- Replaced `android/branding/Nyanroid.png` with the user-provided crowned portrait.
- Regenerated Android legacy and adaptive launcher icon resources at all five densities.
- Added a dedicated monochrome adaptive-icon layer and warm blush background.
- Updated `tools/gen/app_icon.py` to reproduce the icon assets, including alpha-preserving palette PNG output.
- Updated `tools/android/yuris-kernel-android.patch`:
  - CP932 half-width characters now use their actual `SX / 2` advance in wrap decisions, matching the advance used while drawing.
  - Outline dilation now uses a separable exact squared Euclidean distance transform over the padded glyph mask.
  - Differential Rust unit tests compare the optimized result byte-for-byte with the previous algorithm across synthetic masks, dimensions, and radii.
- Updated `docs/yuris-integration.md` with the layout fix and remaining outline-pass performance work.
- Added `docs/system-engine-integration.md` with the three AliceHub runtime families, Vn-Chan adapter requirements, and the licensing gate.

## GitHub tracking

- Issue #1: Yuri's Engine dialogue layout / glyph spacing.
- Issue #2: Yuri's Engine outline and shadow performance.
- Issue #3: AliceSoft System 1–4 integration and launcher icon work.

## Important status

The text wrapping fix and exact distance-transform outline optimization are staged in the maintained upstream patch. At the pinned source revision, `compose_glyph()` paints shadow → outline → fill; the former nine-offset composition description was not supported by that source and has been removed. The optimized patch is under CI validation and is not yet merged.

AliceHub is an SDL2 Android application, not a `render::Session` implementation. Its System 1–3, 3.5–3.9, and 4.x runtime families still need a host adapter for storage, rendering, input, audio, saves, and Android lifecycle. The supplied AliceHub tree states GPL-2.0, while Vn-Chan is GPL-3.0-or-later; do not combine GPL-2.0-only code into the same linked program without a compatible permission route. See `docs/system-engine-integration.md`.

## Validation performed

- The launcher icon generator completed successfully.
- The generated launcher image was inspected for composition and transparency.
- `git apply --stat` successfully parsed the maintained YU-RIS patch.
- No Android APK build or commercial-game test was run. The user will perform in-game testing and report compatibility issues.
