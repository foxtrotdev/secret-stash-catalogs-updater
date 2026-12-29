#!/usr/bin/env python3
"""Prepare the 512x512 SSCU PS4 icon (24-bit RGB PNG) from the source artwork."""
from pathlib import Path
from PIL import Image

HERE = Path(__file__).parent
BASE = HERE / "icon0-base.png"
OUT = HERE / "icon0.png"


def make_icon():
    img = Image.open(BASE).convert("RGB").resize((512, 512), Image.LANCZOS)
    img.save(OUT, "PNG", optimize=True)
    print("wrote", OUT, img.size, img.mode, OUT.stat().st_size)


if __name__ == "__main__":
    make_icon()
