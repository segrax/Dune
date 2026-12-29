"""Draw the dune.exe application icon procedurally and write src/dune.ico.

The artwork is original: a sandworm arching out of a dune against a
sunset sky. Nothing is taken from the game data.

Usage: python tools/make_icon.py [--preview PATH]
Needs Pillow.
"""
import argparse
import math
import os

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ICO = os.path.join(ROOT, "src", "dune.ico")
SIZES = (16, 24, 32, 48, 64, 128, 256)

SKY_TOP = (58, 18, 52)
SKY_MID = (196, 64, 38)
SKY_LOW = (252, 170, 64)
SUN = (255, 226, 132)
DUNE_FAR = (150, 70, 34)
DUNE_NEAR = (92, 38, 22)
DUNE_LIT = (214, 120, 52)
WORM = (34, 14, 12)
WORM_RIM = (255, 196, 96)
MAW = (120, 20, 16)


def lerp(a, b, t):
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(a, b))


def sky(n):
    img = Image.new("RGBA", (n, n))
    px = img.load()
    for y in range(n):
        t = y / (n - 1)
        c = lerp(SKY_TOP, SKY_MID, t / 0.55) if t < 0.55 else lerp(SKY_MID, SKY_LOW, (t - 0.55) / 0.45)
        for x in range(n):
            px[x, y] = c + (255,)
    return img


def rounded_mask(n, radius):
    m = Image.new("L", (n, n), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, n - 1, n - 1), radius, fill=255)
    return m


def dune(d, n, base, amp, phase, freq, colour):
    pts = [(0, n)]
    for i in range(65):
        x = i / 64
        y = base - amp * math.sin(math.pi * freq * x + phase)
        pts.append((x * n, y * n))
    pts.append((n, n))
    d.polygon(pts, fill=colour)


def worm(d, n, simple):
    # The body follows an arc rising from the sand at the right and bending
    # over to the left, its head facing down-left towards the viewer.
    cx, cy, r = 0.56, 0.74, 0.30
    a0, a1 = math.radians(-30), math.radians(175)
    steps = 80
    left, right = [], []
    spine = []
    for i in range(steps + 1):
        t = i / steps
        a = a0 + (a1 - a0) * t * 0.80
        w = 0.085 + 0.04 * t
        px, py = cx + r * math.cos(a), cy - r * math.sin(a)
        nx, ny = math.cos(a), -math.sin(a)
        spine.append((px, py, nx, ny, w))
        left.append(((px + nx * w) * n, (py + ny * w) * n))
        right.append(((px - nx * w) * n, (py - ny * w) * n))
    d.polygon(left + right[::-1], fill=WORM)
    if not simple:
        # Sunlit rim along the outer edge.
        d.line(left, fill=WORM_RIM, width=max(1, n // 90))
        # Segment rings.
        for i in range(6, steps - 4, 7):
            px, py, nx, ny, w = spine[i]
            d.line([((px + nx * w * 0.95) * n, (py + ny * w * 0.95) * n),
                    ((px - nx * w * 0.95) * n, (py - ny * w * 0.95) * n)],
                   fill=lerp(WORM, WORM_RIM, 0.35), width=max(1, n // 160))
    # Open maw at the head end.
    px, py, nx, ny, w = spine[-1]
    tx, ty = -ny, nx  # tangent pointing along the body direction
    hx, hy = px + tx * 0.01, py + ty * 0.01
    rr = w * 1.05
    d.ellipse(((hx - rr) * n, (hy - rr) * n, (hx + rr) * n, (hy + rr) * n), fill=WORM)
    mr = rr * 0.68
    d.ellipse(((hx - mr) * n, (hy - mr) * n, (hx + mr) * n, (hy + mr) * n), fill=MAW)
    if not simple:
        # Ring of teeth.
        for k in range(14):
            a = 2 * math.pi * k / 14
            ix, iy = hx + math.cos(a) * mr, hy + math.sin(a) * mr
            ox, oy = hx + math.cos(a) * mr * 0.55, hy + math.sin(a) * mr * 0.55
            d.line([(ix * n, iy * n), (ox * n, oy * n)], fill=(255, 236, 200), width=max(1, n // 200))
        cr = mr * 0.35
        d.ellipse(((hx - cr) * n, (hy - cr) * n, (hx + cr) * n, (hy + cr) * n), fill=(20, 4, 4))


def draw(n, simple):
    ss = 4 if n >= 64 else 8
    big = n * ss
    img = sky(big)
    d = ImageDraw.Draw(img)
    # Sun with a soft glow.
    glow = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    g = ImageDraw.Draw(glow)
    sx, sy, sr = 0.34 * big, 0.50 * big, 0.21 * big
    g.ellipse((sx - sr * 1.5, sy - sr * 1.5, sx + sr * 1.5, sy + sr * 1.5), fill=SUN + (90,))
    glow = glow.filter(ImageFilter.GaussianBlur(big / 30))
    img.alpha_composite(glow)
    d = ImageDraw.Draw(img)
    d.ellipse((sx - sr, sy - sr, sx + sr, sy + sr), fill=SUN)
    dune(d, big, 0.70, 0.07, 0.3, 1.3, DUNE_FAR)
    worm(d, big, simple)
    dune(d, big, 0.84, 0.08, 1.4, 1.1, DUNE_NEAR)
    if not simple:
        # Sunlit crest on the near dune.
        pts = []
        for i in range(65):
            x = i / 64
            pts.append((x * big, (0.84 - 0.08 * math.sin(math.pi * 1.1 * x + 1.4)) * big))
        d.line(pts, fill=DUNE_LIT, width=max(2, big // 70))
    img.putalpha(rounded_mask(big, big // 7))
    return img.resize((n, n), Image.LANCZOS)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also write a PNG strip of every size")
    ap.add_argument("--out", default=ICO)
    args = ap.parse_args()
    images = {n: draw(n, simple=n <= 32) for n in SIZES}
    big = images[256]
    big.save(args.out, format="ICO", sizes=[(n, n) for n in SIZES],
             append_images=[images[n] for n in SIZES if n != 256])
    print("wrote", args.out)
    if args.preview:
        shown = (16, 32, 48, 256)
        pad = 16
        w = sum(shown) + pad * (len(shown) + 1) + 2 * (96 + pad)
        h = 256 + 2 * pad
        sheet = Image.new("RGBA", (w, h), (240, 240, 240, 255))
        x = pad
        for n in shown:
            sheet.alpha_composite(images[n], (x, (h - n) // 2))
            x += n + pad
        # 16 and 32 scaled up with nearest neighbour to judge the pixels.
        for n in (16, 32):
            z = images[n].resize((n * (96 // n), n * (96 // n)), Image.NEAREST)
            sheet.alpha_composite(z, (x, (h - z.height) // 2))
            x += z.width + pad
        sheet.save(args.preview)
        print("wrote", args.preview)


if __name__ == "__main__":
    main()
