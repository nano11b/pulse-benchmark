"""Regenerate the optional source artwork with Pillow. Release builds use assets/Pulse.ico."""
from pathlib import Path
import struct
import io

from PIL import Image, ImageDraw

PATH = ((9, 34), (19, 34), (26, 15), (36, 49), (43, 29), (47, 34), (55, 34))


def render(size):
    # Draw in a grid of 64 design units. Thicken the pulse at taskbar sizes.
    scale = max(8, size // 16)
    n = 64 * scale
    tile = Image.new("RGBA", (n, n))
    draw = ImageDraw.Draw(tile)
    draw.rounded_rectangle((scale, scale, n-scale-1, n-scale-1), 15*scale,
                           fill="#101722", outline="#415469", width=scale)
    width = (6 if size < 32 else 5) * scale
    path = [(x * scale, y * scale) for x, y in PATH]
    mask = Image.new("L", tile.size)
    draw = ImageDraw.Draw(mask)
    draw.line(path, fill=255, width=width)
    r = width // 2
    for x, y in path:
        draw.ellipse((x-r, y-r, x+r-1, y+r-1), fill=255)
    stroke = Image.new("RGB", (2, 1))
    stroke.putdata([(76, 232, 253), (48, 158, 255)])
    tile.paste(stroke.resize(tile.size, Image.Resampling.BILINEAR), mask=mask)
    return tile.resize((size, size), Image.Resampling.LANCZOS)


def generate():
    sizes = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)
    index = bytearray(struct.pack("<HHH", 0, 1, len(sizes)))
    icons = bytearray()
    for size in sizes:
        buf = io.BytesIO()
        render(size).save(buf, "PNG")
        b = buf.getvalue()
        index += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32,
                             len(b), 6 + 16*len(sizes) + len(icons))
        icons += b
    (Path(__file__).resolve().parents[1] / "assets/Pulse.ico").write_bytes(index + icons)


if __name__ == "__main__":
    generate()
