"""Generates Resources/icon.png (1024x1024), the RiffForge app icon.
Design: dark rounded square, amber guitar pick, with a light waveform running through it.
Run: python3 tools/make_icon.py"""
import math, os
from PIL import Image, ImageDraw, ImageFilter

S = 4                      # supersampling factor
N = 1024 * S
img = Image.new("RGBA", (N, N), (0, 0, 0, 0))

# --- background tile (macOS-style: content inset ~10% with soft shadow)
inset, radius = int(100 * S), int(185 * S)
shadow = Image.new("RGBA", (N, N), (0, 0, 0, 0))
ImageDraw.Draw(shadow).rounded_rectangle([inset, inset + 18 * S, N - inset, N - inset + 18 * S], radius, fill=(0, 0, 0, 150))
img = Image.alpha_composite(img, shadow.filter(ImageFilter.GaussianBlur(28 * S)))

tile = Image.new("RGBA", (N, N), (0, 0, 0, 0))
grad = Image.new("RGBA", (N, N))
gd = ImageDraw.Draw(grad)
top, bot = (44, 46, 56), (14, 15, 19)
for y in range(N):
    t = y / N
    gd.line([(0, y), (N, y)], fill=tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)) + (255,))
mask = Image.new("L", (N, N), 0)
ImageDraw.Draw(mask).rounded_rectangle([inset, inset, N - inset, N - inset], radius, fill=255)
tile.paste(grad, (0, 0), mask)
ImageDraw.Draw(tile).rounded_rectangle([inset, inset, N - inset, N - inset], radius, outline=(255, 255, 255, 38), width=4 * S)
img = Image.alpha_composite(img, tile)

# --- guitar pick: convex hull of three rounded corners (wide top, softer point at the bottom)
cx, cy = N / 2, N / 2 + 8 * S
w, h = 560 * S, 600 * S
def _hull(points):
    pts = sorted(set(points))
    def cross(o, a, b): return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0: lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0: upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]
def pick_points(scale=1.0):
    corners = [(-0.36, -0.30, 0.30), (0.36, -0.30, 0.30), (0.0, 0.42, 0.09)]   # (x, y, radius) in tile units
    pts = []
    for (px, py, r) in corners:
        for i in range(180):
            a = 2 * math.pi * i / 180
            pts.append((round(cx + (px + r * math.cos(a)) * 1024 * S * 0.47 * scale, 2),
                        round(cy + (py + r * math.sin(a)) * 1024 * S * 0.47 * scale + 6 * S, 2)))
    return _hull(pts)
pick_shadow = Image.new("RGBA", (N, N), (0, 0, 0, 0))
ImageDraw.Draw(pick_shadow).polygon([(x + 10 * S, y + 22 * S) for x, y in pick_points()], fill=(0, 0, 0, 140))
img = Image.alpha_composite(img, pick_shadow.filter(ImageFilter.GaussianBlur(20 * S)))

pick_mask = Image.new("L", (N, N), 0)
ImageDraw.Draw(pick_mask).polygon(pick_points(), fill=255)
amber = Image.new("RGBA", (N, N))
ad = ImageDraw.Draw(amber)
hi, lo = (255, 214, 102), (232, 128, 10)
for y in range(N):
    t = min(1.0, max(0.0, (y - N * 0.18) / (N * 0.66)))
    ad.line([(0, y), (N, y)], fill=tuple(int(hi[i] + (lo[i] - hi[i]) * t) for i in range(3)) + (255,))
pick = Image.new("RGBA", (N, N), (0, 0, 0, 0))
pick.paste(amber, (0, 0), pick_mask)
# glossy highlight on the upper-left
gloss = Image.new("L", (N, N), 0)
ImageDraw.Draw(gloss).ellipse([cx - w * 0.55, cy - h * 0.72, cx + w * 0.10, cy - h * 0.12], fill=60)
gloss = Image.composite(gloss, Image.new("L", (N, N), 0), pick_mask).filter(ImageFilter.GaussianBlur(30 * S))
pick = Image.alpha_composite(pick, Image.merge("RGBA", [Image.new("L", (N, N), 255)] * 3 + [gloss]))
img = Image.alpha_composite(img, pick)
ImageDraw.Draw(img).polygon(pick_points(), outline=(120, 60, 0, 120))

# --- waveform through the pick, stamped as round dots for a perfectly smooth stroke
wave = Image.new("RGBA", (N, N), (0, 0, 0, 0))
wd = ImageDraw.Draw(wave)
x0, x1 = cx - 185 * S, cx + 185 * S
rad = 14 * S
for i in range(4000):
    t = i / 3999
    x = x0 + (x1 - x0) * t
    env = math.sin(math.pi * t) ** 0.9
    y = cy - 62 * S - math.sin(t * math.pi * 6) * 80 * S * env * (1.0 - 0.3 * t)
    wd.ellipse([x - rad, y - rad, x + rad, y + rad], fill=(24, 24, 30, 255))
img = Image.alpha_composite(img, wave)

out = img.resize((1024, 1024), Image.LANCZOS)
os.makedirs(os.path.join(os.path.dirname(__file__), "..", "Resources"), exist_ok=True)
out.save(os.path.join(os.path.dirname(__file__), "..", "Resources", "icon.png"))
print("wrote Resources/icon.png")
