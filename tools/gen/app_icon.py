#!/usr/bin/env python3
"""Generate transparent launcher icons from the supplied crowned portrait.

The source artwork is RGBA with transparent corners. Preserve that alpha in
both adaptive foreground and legacy launcher PNGs; never paint a solid tile.
"""
import pathlib
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[2]
RES = ROOT / "android/app/src/main/res"
LOGO = Image.open(RES / "drawable-nodpi/maria.webp").convert("RGBA")
DENSITIES = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}


def fit(image, box):
    scale = box / max(image.size)
    return image.resize(
        (max(1, round(image.width * scale)), max(1, round(image.height * scale))),
        Image.Resampling.LANCZOS,
    )


for name, scale in DENSITIES.items():
    directory = RES / f"mipmap-{name}"
    directory.mkdir(parents=True, exist_ok=True)

    canvas_size = round(108 * scale)
    foreground = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    portrait = fit(LOGO, round(64 * scale))
    foreground.alpha_composite(
        portrait,
        ((canvas_size - portrait.width) // 2, (canvas_size - portrait.height) // 2),
    )
    foreground.save(directory / "ic_launcher_foreground.png", optimize=True)

    # Legacy launcher icons also retain alpha instead of receiving a grey tile.
    size = round(48 * scale)
    square = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    portrait = fit(LOGO, round(42 * scale))
    square.alpha_composite(
        portrait,
        ((size - portrait.width) // 2, (size - portrait.height) // 2),
    )
    square.save(directory / "ic_launcher.png", optimize=True)

(RES / "mipmap-anydpi-v26/ic_launcher.xml").write_text(
    '<?xml version="1.0" encoding="utf-8"?>\\n'
    '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\\n'
    '    <background android:drawable="@color/ic_launcher_background" />\\n'
    '    <foreground android:drawable="@mipmap/ic_launcher_foreground" />\\n'
    '</adaptive-icon>\\n',
    encoding="utf-8",
)
(RES / "values/ic_launcher_colors.xml").write_text(
    '<?xml version="1.0" encoding="utf-8"?>\\n'
    '<resources>\\n'
    '    <color name="ic_launcher_background">#00000000</color>\\n'
    '</resources>\\n',
    encoding="utf-8",
)
print("transparent crowned portrait launcher icons generated")
