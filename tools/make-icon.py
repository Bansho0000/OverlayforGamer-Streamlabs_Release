# Draws data/app.ico: a W-A-S-D key cluster with one key lit. Needs Pillow.
#   python tools/make-icon.py
from pathlib import Path

from PIL import Image, ImageDraw

UNIT = 1024
BACKGROUND = (24, 28, 44, 255)
KEY = (92, 104, 140, 255)
LIT = (64, 224, 208, 255)


def draw() -> Image.Image:
    image = Image.new("RGBA", (UNIT, UNIT), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    d.rounded_rectangle((16, 16, UNIT - 16, UNIT - 16), radius=220, fill=BACKGROUND)
    size, gap = 248, 40
    left = (UNIT - 3 * size - 2 * gap) // 2
    top = (UNIT - 2 * size - gap) // 2
    for column, row, color in ((1, 0, LIT), (0, 1, KEY), (1, 1, KEY), (2, 1, KEY)):
        x = left + column * (size + gap)
        y = top + row * (size + gap)
        d.rounded_rectangle((x, y, x + size, y + size), radius=60, fill=color)
    return image


sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
master = draw()
images = [master.resize((s, s), Image.LANCZOS) for s in sizes]
target = Path(__file__).resolve().parent.parent / "data" / "app.ico"
images[-1].save(target, sizes=[(s, s) for s in sizes], append_images=images[:-1])
print(target)
