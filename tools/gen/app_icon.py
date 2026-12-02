#!/usr/bin/env python3
"""Regenerate launcher icons from the supplied crowned character portrait.

The transparent portrait is the adaptive foreground and is also used for legacy
square icons. Keep the full character artwork; do not crop it to the old cat logo.
"""
import pathlib
from PIL import Image

root = pathlib.Path(__file__).resolve().parents[2]
res = root / "android/app/src/main/res"
logo = Image.open(res / "drawable-nodpi/maria.webp").convert("RGBA")
BG = (200, 204, 208, 255)
DENSITIES = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}


def fit(img, box):
    scale = box / max(img.size)
    return img.resize((max(1, round(img.width * scale)), max(1, round(img.height * scale))), Image.Resampling.LANCZOS)


for name, scale in DENSITIES.items():
    directory = res / f"mipmap-{name}"
    directory.mkdir(parents=True, exist_ok=True)
    canvas_size = round(108 * scale)
    foreground = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    portrait = fit(logo, round(64 * scale))
    foreground.alpha_composite(portrait, ((canvas_size - portrait.width) // 2, (canvas_size - portrait.height) // 2))
    foreground.save(directory / "ic_launcher_foreground.png", optimize=True)

    size = round(48 * scale)
    square = Image.new("RGBA", (size, size), BG)
    portrait = fit(logo, round(42 * scale))
    square.alpha_composite(portrait, ((size - portrait.width) // 2, (size - portrait.height) // 2))
    square.save(directory / "ic_launcher.png", optimize=True)

adaptive = res / "mipmap-anydpi-v26/ic_launcher.xml"
adaptive.write_text(
    '<?xml version="1.0" encoding="utf-8"?>\\n'
    '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\\n'
    '    <background android:drawable="@color/ic_launcher_background" />\\n'
    '    <foreground android:drawable="@mipmap/ic_launcher_foreground" />\\n'
    '</adaptive-icon>\\n'
)
(res / "values/ic_launcher_colors.xml").write_text(
    '<?xml version="1.0" encoding="utf-8"?>\\n<resources>\\n'
    '    <color name="ic_launcher_background">#C8CCD0</color>\\n</resources>\\n'
)
print("crowned portrait launcher icons generated")
