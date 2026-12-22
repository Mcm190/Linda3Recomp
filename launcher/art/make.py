#!/usr/bin/env python3
"""Draws the launcher's pictures and the icon (needs rsvg-convert). All of it is drawn here; nothing comes from the game."""
import math
import random
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
W, H = 2560, 1440
random.seed(3)


def save(name, w, h, body, out_w):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">{body}</svg>'
    subprocess.run(["rsvg-convert", "-w", str(out_w), "-o", HERE / name], input=svg.encode(), check=True)


# --- animals, all looking left, feet at y = 0, about 100 units long; `c` is the colour ---------------------------------------------
def path(d, c): return f'<path d="{d}" fill="{c}"/>'
def line(d, c, w): return f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'


def elephant(c):
    return (path("M-30 -72 C-14 -84 18 -86 36 -76 C50 -70 54 -54 53 -38 L52 -1 L39 -1 L38 -28 C32 -26 30 -26 27 -27 L28 -1 L15 -1 L13 -27 C2 -23 -8 -23 -15 -26 L-15 -1 L-28 -1 L-28 -30 "
                 "L-32 -30 L-33 -1 L-45 -1 L-45 -40 C-52 -42 -55 -46 -56 -50 C-61 -46 -61 -38 -62 -28 C-63 -14 -68 -6 -76 -7 C-80 -8 -80 -13 -76 -13 C-71 -13 -71 -24 -71 -36 C-71 -50 -72 -62 -65 -70 C-58 -78 -44 -80 -30 -72 Z", c)
            + line("M52 -62 C60 -54 60 -42 57 -32", c, 3) + path("M-59 -47 C-66 -44 -72 -44 -78 -50 C-72 -41 -64 -39 -57 -41 Z", c))


def ear(c): return path("M-44 -74 C-30 -78 -20 -66 -24 -50 C-27 -40 -36 -38 -41 -46 C-46 -54 -50 -68 -44 -74 Z", c)


def giraffe(c):
    return (path("M-14 -76 C-4 -80 18 -76 30 -68 C40 -62 42 -52 41 -44 L43 -1 L36 -1 L32 -36 L29 -36 L31 -1 L24 -1 L20 -42 C10 -38 0 -39 -6 -42 L-8 -1 L-15 -1 L-15 -40 L-18 -42 L-21 -1 L-28 -1 L-26 -46 "
                 "C-30 -58 -34 -78 -42 -112 C-45 -126 -47 -134 -49 -139 C-55 -137 -62 -134 -67 -134 C-71 -134 -71 -139 -67 -141 C-60 -145 -55 -150 -50 -152 L-51 -159 L-48 -159 L-46 -152 L-44 -152 L-43 -160 L-40 -160 L-41 -150 "
                 "L-34 -152 C-35 -147 -37 -145 -40 -144 C-36 -122 -26 -92 -14 -76 Z", c) + line("M39 -60 C46 -50 45 -40 43 -32", c, 2.4) + line("M43 -32 L42 -24", c, 4))


def lion(c):
    return (path("M-34 -52 C-20 -50 10 -50 30 -48 C42 -46 46 -38 46 -28 L49 -12 L48 -1 L37 -1 L39 -12 L34 -20 L28 -14 L29 -1 L19 -1 L19 -18 C8 -20 -8 -20 -16 -20 L-15 -1 L-25 -1 L-26 -18 L-30 -18 L-32 -1 L-42 -1 L-40 -24 Z", c)
            + path("M-42 -64 C-30 -66 -20 -56 -20 -42 C-20 -28 -30 -20 -40 -20 C-50 -20 -56 -28 -57 -34 C-64 -34 -67 -37 -66 -41 C-64 -45 -60 -46 -58 -50 C-56 -58 -50 -63 -42 -64 Z", c)
            + line("M45 -40 C58 -38 56 -18 66 -22", c, 3.2) + path("M62 -26 C68 -28 74 -24 72 -19 C68 -16 62 -18 62 -26 Z", c))


def rhino(c):
    return path("M-26 -52 C-14 -62 -4 -58 6 -56 C20 -60 40 -58 48 -46 C54 -36 52 -24 50 -14 L51 -1 L38 -1 L37 -16 C34 -18 30 -18 26 -17 L27 -1 L15 -1 L13 -17 C2 -13 -6 -14 -12 -16 L-11 -1 L-23 -1 L-24 -18 L-28 -20 L-29 -1 L-40 -1 "
                "L-38 -26 C-46 -22 -56 -16 -66 -17 C-72 -18 -72 -24 -70 -28 C-73 -34 -76 -42 -76 -50 C-70 -46 -66 -40 -62 -36 C-61 -40 -61 -43 -60 -46 C-57 -43 -55 -40 -53 -38 C-48 -44 -42 -48 -38 -50 L-39 -58 L-33 -52 Z", c)


def ostrich(c):
    return (path("M-14 -56 C0 -68 24 -66 36 -58 C42 -54 48 -52 52 -54 C50 -44 40 -34 24 -32 C8 -30 -10 -36 -16 -46 Z", c) + line("M-12 -48 C-24 -56 -18 -82 -25 -98", c, 5) + path("M-22 -104 C-28 -106 -31 -102 -33 -99 L-43 -95 L-32 -94 C-26 -92 -20 -96 -22 -104 Z", c)
            + line("M8 -34 L2 -18 L8 -2 L0 -2", c, 3.4) + line("M18 -34 L22 -16 L16 -2 L8 -2", c, 3.4))


def zebra(c):
    return (path("M-28 -62 C-12 -58 14 -60 28 -58 C40 -56 44 -46 42 -34 L45 -18 L44 -1 L37 -1 L37 -18 L32 -28 L27 -20 L28 -1 L21 -1 L20 -26 C8 -24 -6 -24 -14 -26 L-13 -1 L-20 -1 L-22 -24 L-26 -1 L-33 -1 L-31 -34 "
                 "C-34 -44 -38 -54 -42 -62 C-48 -58 -56 -52 -62 -50 C-67 -49 -69 -54 -66 -57 C-58 -66 -52 -76 -44 -80 L-42 -88 L-38 -81 C-30 -78 -28 -70 -28 -62 Z", c) + line("M42 -50 C50 -44 49 -32 48 -22", c, 3))


ANIMALS = [elephant, giraffe, lion, rhino, zebra, ostrich]


def put(what, x, y, size, flip=False): return f'<g transform="translate({x} {y}) scale({-size if flip else size} {size})">{what}</g>'


def tree(x, y, s, c):
    crown = "".join(f'<ellipse cx="{dx}" cy="{dy}" rx="{rx}" ry="{ry}"/>' for dx, dy, rx, ry in
                    [(-62, -148, 62, 15), (8, -168, 78, 18), (72, -146, 58, 14), (-24, -156, 66, 15), (40, -156, 58, 15)])
    return put(f'<g fill="{c}">{crown}</g>' + path("M-7 0 C-3 -40 -6 -66 -12 -84 C-26 -110 -46 -126 -66 -142 L-58 -146 C-38 -132 -18 -116 -6 -98 C-6 -120 2 -140 8 -160 L16 -158 C8 -138 4 -118 4 -98 C18 -114 40 -128 66 -142 L72 -136 "
                                                    "C48 -120 20 -102 10 -78 C6 -52 8 -28 12 0 Z", c), x, y, s)


def ground(points, c, bottom=H):
    d = f"M{points[0][0]} {points[0][1]}"
    for (ax, ay), (bx, by) in zip(points, points[1:]): d += f" C{(ax + bx) / 2:.0f} {ay} {(ax + bx) / 2:.0f} {by} {bx} {by}"
    return path(d + f" L{points[-1][0]} {bottom} L{points[0][0]} {bottom} Z", c)


def grass(c, count, y, height, x0=-60, x1=W + 60):
    out = []
    for _ in range(count):
        x, h, lean = random.uniform(x0, x1), random.uniform(0.4, 1) * height, random.uniform(-0.5, 0.5) * height
        out.append(f"M{x - 3:.0f} {y} Q{x:.0f} {y - h / 2:.0f} {x + lean:.0f} {y - h:.0f} Q{x + 4:.0f} {y - h / 2:.0f} {x + 4:.0f} {y}Z")
    return path("".join(out), c)


# --- the sky, with the meteor "Death" that will hit the planet ---------------------------------------------------------------------
def sky():
    stars = "".join(f'<circle cx="{random.uniform(0, W):.0f}" cy="{random.uniform(0, 760) ** 1.0:.0f}" r="{random.choice([1, 1.2, 1.6, 2.4])}" fill="#fff" opacity="{random.uniform(.2, .9):.2f}"/>' for _ in range(260))
    mx, my, r = 1850, 470, 250
    craters = "".join(f'<ellipse cx="{mx + dx * r}" cy="{my + dy * r}" rx="{s * r}" ry="{s * r * .86}" fill="#3a1420" opacity=".55"/><ellipse cx="{mx + dx * r - s * 14}" cy="{my + dy * r + s * 24}" rx="{s * r * .86}" ry="{s * r * .7}" fill="#7a2c2a" opacity=".6"/>'
                      for dx, dy, s in [(-.34, .3, .19), (.2, .46, .13), (.05, -.05, .24), (-.55, -.18, .1), (.5, .05, .12), (-.1, .72, .09), (.36, -.42, .15), (-.24, -.55, .12), (.68, .38, .07)])
    tail = "".join(path(f"M{mx - r * .72 * k:.0f} {my - r * .7 * k:.0f} L{mx + 1100 * f:.0f} {my - 900 * f:.0f} L{mx + r * .72 * k:.0f} {my + r * .7 * k:.0f} Z", "url(#tail)").replace("/>", f' opacity="{o}"/>') for k, f, o in [(1.02, 1.1, .35), (.8, .95, .4), (.5, .8, .5)])
    return f'''<defs>
<linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0c0a1f"/><stop offset=".34" stop-color="#2b1540"/><stop offset=".58" stop-color="#7c2a4a"/><stop offset=".76" stop-color="#d9603b"/><stop offset=".9" stop-color="#ffb45e"/></linearGradient>
<radialGradient id="glow"><stop offset="0" stop-color="#ffb070" stop-opacity=".85"/><stop offset=".45" stop-color="#ff6a3c" stop-opacity=".35"/><stop offset="1" stop-color="#ff4a30" stop-opacity="0"/></radialGradient>
<linearGradient id="rock" x1=".1" y1=".95" x2=".85" y2=".1"><stop offset="0" stop-color="#ffb36b"/><stop offset=".22" stop-color="#d1553a"/><stop offset=".6" stop-color="#6b2430"/><stop offset="1" stop-color="#2a1022"/></linearGradient>
<linearGradient id="tail" gradientUnits="userSpaceOnUse" x1="{mx}" y1="{my}" x2="{mx + 900}" y2="{my - 740}"><stop offset="0" stop-color="#ff9a58" stop-opacity=".9"/><stop offset=".5" stop-color="#e2503c" stop-opacity=".35"/><stop offset="1" stop-color="#b02c50" stop-opacity="0"/></linearGradient>
<clipPath id="disc"><circle cx="{mx}" cy="{my}" r="{r}"/></clipPath>
<linearGradient id="haze" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffcf88" stop-opacity="0"/><stop offset="1" stop-color="#ffd694" stop-opacity=".8"/></linearGradient></defs>
<rect width="{W}" height="{H}" fill="url(#sky)"/>{stars}
<circle cx="{mx}" cy="{my}" r="{r * 2.5}" fill="url(#glow)"/>{tail}
<circle cx="{mx}" cy="{my}" r="{r}" fill="url(#rock)"/><g clip-path="url(#disc)">{craters}</g>
<rect y="800" width="{W}" height="360" fill="url(#haze)"/>'''


def far():
    c, d = "#8d3843", "#6a2740"
    return (ground([(-60, 1060), (300, 1000), (640, 1040), (980, 960), (1300, 1036), (1700, 1010), (2050, 940), (2350, 1010), (2640, 980)], c)
            + ground([(-60, 1130), (420, 1085), (900, 1120), (1400, 1080), (1900, 1110), (2300, 1070), (2640, 1100)], d)
            + tree(1120, 1106, .62, d) + tree(2360, 1084, .8, d) + tree(1500, 1096, .42, d)
            + "".join(put(f(d), x, y, s) for f, x, y, s in [(zebra, 1660, 1104, .62), (zebra, 1730, 1106, .58), (ostrich, 1300, 1092, .6), (ostrich, 1352, 1092, .52), (rhino, 2180, 1090, .8), (rhino, 2282, 1088, .72)]))


def near():
    c = "#1b0d22"
    return (ground([(-60, 1240), (500, 1210), (1000, 1236), (1500, 1190), (2000, 1206), (2640, 1170)], c) + grass(c, 520, 1236, 58)
            + put(giraffe(c), 1390, 1214, 2.5) + put(giraffe(c), 1560, 1206, 2.1) + put(elephant(c) + ear("#2b1730"), 1950, 1212, 2.7) + put(elephant(c) + ear("#2b1730"), 2230, 1204, 1.9)
            + tree(2480, 1190, 2.9, c))


def herd(c="#ffffff"):
    """Pairs of animals, two by two, for the progress bar."""
    x, out = 70, ""
    for f, size, step in [(elephant, .92, 128), (giraffe, .62, 82), (rhino, .92, 122), (zebra, .86, 100), (lion, .9, 118), (ostrich, .82, 84)]:
        for i in range(2):
            out += put(f(c), x, 118, size if i == 0 else size * .9, True)
            x += step
        x += 14
    return out, x - 40


def icon():
    # Linda cubed: a cube with a paw print on each side that is seen.
    a = 118
    cx, cy, dx, dy = 128, 128, a * math.cos(math.pi / 6), a / 2
    top = f"M{cx} {cy - a} L{cx + dx} {cy - dy} L{cx} {cy} L{cx - dx} {cy - dy} Z"
    left = f"M{cx - dx} {cy - dy} L{cx} {cy} L{cx} {cy + a} L{cx - dx} {cy + dy} Z"
    right = f"M{cx + dx} {cy - dy} L{cx} {cy} L{cx} {cy + a} L{cx + dx} {cy + dy} Z"
    paw = '<path d="M50 48 C62 48 76 64 76 76 C76 86 66 88 50 84 C34 88 24 86 24 76 C24 64 38 48 50 48 Z"/><ellipse cx="22" cy="48" rx="8.5" ry="11.5" transform="rotate(-24 22 48)"/><ellipse cx="39" cy="30" rx="9" ry="13" transform="rotate(-8 39 30)"/><ellipse cx="61" cy="30" rx="9" ry="13" transform="rotate(8 61 30)"/><ellipse cx="78" cy="48" rx="8.5" ry="11.5" transform="rotate(24 78 48)"/>'
    face = lambda ox, oy, ux, uy, vx, vy, c: f'<g transform="matrix({ux / 100} {uy / 100} {vx / 100} {vy / 100} {ox} {oy})" fill="{c}">{paw}</g>'
    return (f'<g stroke-linejoin="round" stroke-width="10">{path(top, "#ffb45e").replace("/>", chr(32) + chr(115) + "troke=" + chr(34) + "#ffb45e" + chr(34) + "/>")}'
            f'{path(left, "#e2603b").replace("/>", " stroke=" + chr(34) + "#e2603b" + chr(34) + "/>")}{path(right, "#8b2c4c").replace("/>", " stroke=" + chr(34) + "#8b2c4c" + chr(34) + "/>")}</g>'
            + face(cx, cy - a, dx, dy, -dx, dy, "#7c2a4a") + face(cx - dx, cy - dy, dx, dy, 0, a, "#ffe3b8") + face(cx, cy, dx, -dy, 0, a, "#ffcf88"))


if __name__ == "__main__":
    save("sky.png", W, H, sky(), 2560)
    save("far.png", W, H, far(), 2560)
    save("near.png", W, H, near(), 2560)
    body, width = herd()
    save("herd.png", width, 130, body, round(width * 1.5))
    save("icon.png", 256, 256, icon(), 256)
