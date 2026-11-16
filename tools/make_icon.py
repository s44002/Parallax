"""Render the Parallax mark (two offset eye-planes + glowing core) into a multi-size .ico and a .png."""
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

S = 1024
OUT = Path(__file__).resolve().parents[1] / "parallax" / "webui" / "assets"
CYAN, MAGENTA = np.array([79, 227, 255]) / 255, np.array([255, 79, 216]) / 255


def plane(color: np.ndarray, flip: bool, dx: int, dy: int, angle: float) -> np.ndarray:
    """Premultiplied RGBA float layer: rounded square with a diagonal fade, rotated and offset."""
    size = int(S * 0.70)
    yy, xx = np.mgrid[0:size, 0:size]
    t = (xx + yy) / (2 * size)
    alpha = 1 - 0.68 * (1 - t if flip else t)
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size - 1, size - 1), radius=int(size * 0.30), fill=255)
    a = Image.fromarray((alpha * np.asarray(mask) ).astype(np.uint8))
    a = a.rotate(angle, resample=Image.BICUBIC, expand=True)
    canvas = Image.new("L", (S, S), 0)
    canvas.paste(a, ((S - a.width) // 2 + dx, (S - a.height) // 2 + dy))
    alpha = np.asarray(canvas, dtype=np.float64) / 255
    return np.dstack([color[None, None, :] * alpha[..., None], alpha])


def screen(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    return a + b - a * b


def disc(radius: float, blur: float, strength: float) -> np.ndarray:
    img = Image.new("L", (S, S), 0)
    r = int(S * radius)
    ImageDraw.Draw(img).ellipse((S // 2 - r, S // 2 - r, S // 2 + r, S // 2 + r), fill=int(255 * strength))
    if blur:
        img = img.filter(ImageFilter.GaussianBlur(S * blur))
    a = np.asarray(img, dtype=np.float64) / 255
    return np.dstack([a, a, a, a])


def over(top: np.ndarray, bottom: np.ndarray) -> np.ndarray:
    return top + bottom * (1 - top[..., 3:4])


def render() -> Image.Image:
    left = plane(CYAN, False, -48, 30, 6)
    right = plane(MAGENTA, True, 48, -30, -6)
    img = screen(left, right)
    img = over(disc(0.19, 0.05, 0.8), img)
    img = over(disc(0.135, 0, 0.96), img)
    alpha = img[..., 3:4]
    rgb = np.where(alpha > 0, img[..., :3] / np.maximum(alpha, 1e-6), 0)
    out = np.dstack([np.clip(rgb, 0, 1), alpha])
    return Image.fromarray((out * 255).round().astype(np.uint8), "RGBA")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    icon = render()
    icon.save(OUT / "parallax.png")
    icon.save(OUT / "parallax.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    print("wrote", OUT / "parallax.ico")
