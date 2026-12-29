#!/usr/bin/env python3
"""Builds the HOME Menu's banner as a .glb for pycgfx (to_cgfx.py), and its jingle. Everything is drawn or sounded here: nothing
is taken from the game.

Three layers that always face the viewer, with the 3D slider's depth between them:
  back   a blood moon behind the skyline of a city
  middle an ankh, slowly rising and sinking
  front  the name

usage: make_scene.py <out.glb> <out.wav> [preview_dark.png] [preview_light.png]
       PYCGFX=<github.com/skyfloogle/pycgfx> to_cgfx.py <out.glb> <out.cgfx>
       bannertool makebanner -ci <out.cgfx> -a <out.wav> -o banner.bnr
"""
import io, json, math, random, struct, sys, wave
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

OUT, WAV = sys.argv[1], sys.argv[2]
FONT = "/usr/share/fonts/gsfonts/P052-Bold.otf"
CAM_Z, CAM_Y, TAN = 44.786, 1.0, math.tan(math.radians(15))

def half_h(z): return (CAM_Z - z) * TAN


def pow2(n):
    p = 8
    while p < n:
        p *= 2
    return p


def bleed_rgb(im, passes=4):
    """Copy RGB of opaque pixels into adjacent alpha==0 pixels so bilinear
    filtering never pulls dark black fringes from transparent texels."""
    im = im.copy()
    w, h = im.size
    px = im.load()
    for _ in range(passes):
        updates = []
        for y in range(h):
            for x in range(w):
                if px[x, y][3] != 0:
                    continue
                r = g_ = b = n = 0
                for dy in (-1, 0, 1):
                    ny = y + dy
                    if ny < 0 or ny >= h:
                        continue
                    for dx in (-1, 0, 1):
                        if dx == 0 and dy == 0:
                            continue
                        nx = x + dx
                        if 0 <= nx < w:
                            pr, pg, pb, pa = px[nx, ny]
                            if pa > 0:
                                r += pr; g_ += pg; b += pb; n += 1
                if n:
                    updates.append((x, y, (r // n, g_ // n, b // n, 0)))
        if not updates:
            break
        for x, y, c in updates:
            px[x, y] = c
    return im


def pad_canvas(im, max_w=256, max_h=256, margin=2, hard_alpha=True):
    """Fit image inside a power-of-two canvas with a transparent safety margin.
    Returns (canvas, u0, v0, u1, v1) covering the cropped art region."""
    W = min(max_w, pow2(im.width + margin * 2))
    H = min(max_h, pow2(im.height + margin * 2))
    avail_w, avail_h = W - margin * 2, H - margin * 2
    if im.width > avail_w or im.height > avail_h:
        s = min(avail_w / im.width, avail_h / im.height)
        nw = max(1, round(im.width * s))
        nh = max(1, round(im.height * s))
        im = bleed_rgb(im, passes=3)
        im = im.resize((nw, nh), Image.LANCZOS)
        if hard_alpha:
            im.putalpha(im.getchannel("A").point(lambda a: 255 if a >= 128 else 0))
    c = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    c.paste(im, (margin, margin))
    c = bleed_rgb(c, passes=3)
    # Re-clamp alpha to exact 0/255 if hard_alpha, preserving bled RGB in transparent pixels
    if hard_alpha:
        a = c.getchannel("A").point(lambda v: 255 if v >= 128 else 0)
        c.putalpha(a)
    u0 = margin / W
    v0 = margin / H
    u1 = (margin + im.width) / W
    v1 = (margin + im.height) / H
    return c, u0, v0, u1, v1


# ---------------------------------------------------------------- the layers

K = 4   # drawn this many times as large

def moon_art():
    W, H, R = 244, 150, 70
    rnd = random.Random(7)
    im = Image.new("RGBA", (W * K, H * K), (0, 0, 0, 0))
    cx, cy = W // 2, 74
    disc = Image.new("L", im.size, 0)
    ImageDraw.Draw(disc).ellipse([(cx - R) * K, (cy - R) * K, (cx + R) * K, (cy + R) * K], fill=255)
    face = Image.new("RGB", im.size, (176, 26, 22))
    d = ImageDraw.Draw(face)
    for _ in range(46):     # its seas
        a, r, s = rnd.random() * 6.283, R * rnd.random() ** 0.5, rnd.uniform(4, 17)
        x, y, c = cx + r * math.cos(a), cy + r * math.sin(a), rnd.choice(((128, 14, 16), (146, 18, 18), (206, 48, 34)))
        d.ellipse([(x - s) * K, (y - s * 0.8) * K, (x + s) * K, (y + s * 0.8) * K], fill=c)
    face = face.filter(ImageFilter.GaussianBlur(3.2 * K))
    edge = Image.new("L", im.size, 255)
    ImageDraw.Draw(edge).ellipse([(cx - R + 7) * K, (cy - R + 5) * K, (cx + R - 3) * K, (cy + R - 5) * K], fill=0)
    face = Image.composite(Image.new("RGB", im.size, (70, 4, 10)), face, edge.filter(ImageFilter.GaussianBlur(6 * K)))
    im.paste(face, (0, 0), disc)
    d = ImageDraw.Draw(im)
    x = 6                   # the city, higher towards the middle
    while x < W - 8:
        w = rnd.randint(8, 17)
        near = 1 - abs(x + w / 2 - cx) / (W / 2)
        top = 140 - int((12 + 48 * near ** 1.3) * rnd.uniform(0.6, 1.0))
        w = min(w, W - 6 - x)
        d.rectangle([x * K, top * K, (x + w) * K, 146 * K], fill=(18, 12, 20, 255))
        if rnd.random() < 0.3:
            d.rectangle([(x + w / 2 - 0.7) * K, (top - 9) * K, (x + w / 2 + 0.7) * K, top * K], fill=(18, 12, 20, 255))
        for wy in range(top + 4, 138, 6):
            for wx in range(x + 2, x + w - 2, 4):
                if rnd.random() < 0.28:
                    d.rectangle([wx * K, wy * K, (wx + 1.6) * K, (wy + 2.4) * K], fill=(232, 170, 84, 255))
        x += w
    im = im.resize((W, H), Image.LANCZOS)
    im.putalpha(im.getchannel("A").point(lambda a: 255 if a >= 128 else 0))
    return im.crop(im.getbbox())

def ankh_mask(size, grow=0.0):
    """The sign: a drop for a loop, arms and a stem that widen towards their ends."""
    W, H = size
    m = Image.new("L", (W * K, H * K), 0)
    d = ImageDraw.Draw(m)
    cx, joint = W / 2, H * 0.47
    def drop(rx, top, bottom):
        pts = []
        for i in range(121):
            t = -math.pi + 2 * math.pi * i / 120        # 0 at the top, both ends at the joint
            y = (1 - math.cos(t)) / 2
            pts.append(((cx + rx * math.sin(t) * (1 - 0.42 * y ** 3)) * K, (top + (bottom - top) * y) * K))
        d.polygon(pts, fill=255 if fill else 0)
    fill = True
    drop(W * 0.285 + grow, H * 0.03 - grow, joint + 6 + grow)
    fill = False
    drop(W * 0.155 - grow, H * 0.125 + grow, joint - 6 - grow)
    def flare(x0, y0, x1, y1, a, b):
        n = math.hypot(x1 - x0, y1 - y0)
        ux, uy = (x1 - x0) / n, (y1 - y0) / n
        x1, y1, a, b = x1 + ux * grow, y1 + uy * grow, a + grow, b + grow
        d.polygon([((x + s * -uy * w) * K, (y + s * ux * w) * K) for x, y, w, s in
                   ((x0, y0, a, 1), (x1, y1, b, 1), (x1 + ux * 3, y1 + uy * 3, 0, 1), (x1, y1, b, -1), (x0, y0, a, -1))], fill=255)
    flare(cx, joint + 3, W * 0.06, joint + 3, 6.0, 12.5)
    flare(cx, joint + 3, W * 0.94, joint + 3, 6.0, 12.5)
    flare(cx, joint, cx, H * 0.955, 6.0, 13.0)
    return m

def ankh_art():
    size = W, H = 122, 176
    inner = ankh_mask(size)
    body = Image.new("RGB", inner.size)
    for y in range(H * K):      # bone at the top, blood at the foot
        t = y / (H * K)
        a, b = ((240, 230, 208), (200, 176, 150)) if t < 0.5 else ((200, 176, 150), (150, 30, 28))
        s = (t % 0.5) * 2
        ImageDraw.Draw(body).line([(0, y), (W * K, y)], fill=tuple(round(p + (q - p) * s) for p, q in zip(a, b)))
    soft = inner.filter(ImageFilter.GaussianBlur(2.6 * K))      # a bevel, lit from the upper left
    off = round(1.8 * K)
    light = ImageChops.subtract(soft, ImageChops.offset(soft, off, off))
    dark = ImageChops.subtract(ImageChops.offset(soft, off, off), soft)
    shade = ImageChops.subtract(soft, ImageChops.offset(soft, -off, -off))
    body = Image.composite(Image.new("RGB", inner.size, (255, 252, 240)), body, light.point(lambda v: min(255, v * 2)))
    body = Image.composite(Image.new("RGB", inner.size, (48, 10, 16)), body, shade.point(lambda v: min(230, v * 2)))
    im = Image.new("RGBA", inner.size, (0, 0, 0, 0))
    im.paste((26, 4, 10, 255), (0, 0), ankh_mask(size, 3.0))
    im.paste(body, (0, 0), inner)
    im = im.resize(size, Image.LANCZOS)
    im.putalpha(im.getchannel("A").point(lambda a: 255 if a >= 128 else 0))
    return im.crop(im.getbbox())

def name_art():
    W, H = 250, 58
    im = Image.new("RGBA", (W * K, H * K), (0, 0, 0, 0))
    big, small = ImageFont.truetype(FONT, 36 * K), ImageFont.truetype(FONT, 27 * K)
    glyphs, x = [], 0       # the first letter of each word is larger
    for i, c in enumerate("OPEN ELYSIUM"):
        f = big if i in (0, 5) else small
        glyphs.append((c, f, x))
        x += f.getlength(c) * (0.72 if c == " " else 1) + 0.6 * K
    left, base = (W * K - x) / 2, 40 * K
    assert left > 4 * K     # its outline too
    def write(d, dx, dy, fill, stroke=0):
        for c, f, gx in glyphs:
            d.text((left + gx + dx, base + dy), c, font=f, anchor="ls", fill=fill, stroke_width=stroke, stroke_fill=fill)
    d = ImageDraw.Draw(im)
    write(d, 0, 1.6 * K, (24, 4, 8, 255), 3 * K)
    write(d, 0, 0, (124, 12, 18, 255), round(1.7 * K))
    mask = Image.new("L", im.size, 0)
    write(ImageDraw.Draw(mask), 0, 0, 255)
    face = Image.new("RGB", im.size)
    for y in range(H * K):
        t = min(1, max(0, (y / K - 10) / 32))
        ImageDraw.Draw(face).line([(0, y), (W * K, y)], fill=tuple(round(p + (q - p) * t) for p, q in zip((255, 250, 236), (214, 188, 160))))
    im.paste(face, (0, 0), mask)
    im = im.resize((W, H), Image.LANCZOS)
    im.putalpha(im.getchannel("A").point(lambda a: 255 if a >= 128 else 0))
    return im.crop(im.getbbox())


# ---------------------------------------------------------------- glTF builder

class Glb:
    def __init__(s):
        s.bin = bytearray()
        s.j = {
            "asset": {"version": "2.0"},
            "scene": 0,
            "scenes": [{"nodes": []}],
            "nodes": [],
            "meshes": [],
            "materials": [],
            "textures": [],
            "images": [],
            # Bilinear filtering (9729 = LINEAR), CLAMP_TO_EDGE (33071)
            "samplers": [{"magFilter": 9729, "minFilter": 9729, "wrapS": 33071, "wrapT": 33071}],
            "accessors": [],
            "bufferViews": [],
            "buffers": [],
            "animations": [],
        }

    def view(s, data, target=None):
        while len(s.bin) % 4:
            s.bin.append(0)
        bv = {"buffer": 0, "byteOffset": len(s.bin), "byteLength": len(data)}
        if target:
            bv["target"] = target
        s.bin += data
        s.j["bufferViews"].append(bv)
        return len(s.j["bufferViews"]) - 1

    def acc(s, vals, typ, comp=5126, target=None):
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[typ]
        flat = [v for t in vals for v in (t if n > 1 else (t,))]
        fmt = {5126: "f", 5123: "H"}[comp]
        a = {
            "bufferView": s.view(struct.pack(f"<{len(flat)}{fmt}", *flat), target),
            "componentType": comp,
            "count": len(vals),
            "type": typ,
        }
        if typ == "VEC3" or (typ == "SCALAR" and comp == 5126):
            cols = list(zip(*vals)) if n > 1 else [vals]
            a["min"] = [min(c) for c in cols]
            a["max"] = [max(c) for c in cols]
        s.j["accessors"].append(a)
        return len(s.j["accessors"]) - 1

    def image(s, im, name):
        b = io.BytesIO()
        im.save(b, "PNG")
        s.j["images"].append({"name": name, "mimeType": "image/png", "bufferView": s.view(b.getvalue())})
        s.j["textures"].append({"source": len(s.j["images"]) - 1, "sampler": 0})
        return len(s.j["textures"]) - 1

    def material(s, name, tex, alpha_mode="MASK"):
        m = {
            "name": name,
            "doubleSided": False,
            "pbrMetallicRoughness": {
                "baseColorTexture": {"index": tex},
                "metallicFactor": 0,
                "roughnessFactor": 1.0,
            },
        }
        if alpha_mode == "MASK":
            m["alphaMode"] = "MASK"
            m["alphaCutoff"] = 0.5
        elif alpha_mode == "BLEND":
            m["alphaMode"] = "BLEND"
        s.j["materials"].append(m)
        return len(s.j["materials"]) - 1

    def mesh(s, pos, nrm, uv, idx, mat, name=None, col=None):
        cols = col if col is not None else [(1.0, 1.0, 1.0, 1.0)] * len(pos)
        attrs = {
            "POSITION": s.acc(pos, "VEC3", 5126, 34962),
            "NORMAL": s.acc(nrm, "VEC3", 5126, 34962),
            "TEXCOORD_0": s.acc(uv, "VEC2", 5126, 34962),
            "COLOR_0": s.acc(cols, "VEC4", 5126, 34962),
        }
        s.j["meshes"].append({
            "primitives": [{
                "attributes": attrs,
                "indices": s.acc(idx, "SCALAR", 5123, 34963),
                "material": mat,
            }],
            "name": name or s.j["materials"][mat]["name"],
        })
        return len(s.j["meshes"]) - 1

    def node(s, name, mesh=None, t=(0, 0, 0)):
        n = {"name": name, "translation": list(t)}
        if mesh is not None:
            n["mesh"] = mesh
        s.j["nodes"].append(n)
        i = len(s.j["nodes"]) - 1
        s.j["scenes"][0]["nodes"].append(i)
        return i

    def anim_translation(s, name, node_idx, times, positions):
        in_acc = s.acc(times, "SCALAR", 5126, None)
        out_acc = s.acc(positions, "VEC3", 5126, None)
        s.j["animations"].append({
            "name": name,
            "samplers": [{"input": in_acc, "output": out_acc, "interpolation": "LINEAR"}],
            "channels": [{"sampler": 0, "target": {"node": node_idx, "path": "translation"}}],
        })

    def save(s, path):
        while len(s.bin) % 4:
            s.bin.append(0)
        s.j["buffers"] = [{"byteLength": len(s.bin)}]
        for k in [k for k, v in s.j.items() if v == []]:
            del s.j[k]
        js = json.dumps(s.j).encode()
        while len(js) % 4:
            js += b" "
        body = (
            struct.pack("<II", len(js), 0x4E4F534A)
            + js
            + struct.pack("<II", len(s.bin), 0x004E4942)
            + bytes(s.bin)
        )
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, 12 + len(body)) + body)


g = Glb()
previews = []


def sprite_plane(name, im, cx, cy, z, height, alpha_mode="MASK", max_h=256):
    """Single clean front-facing quad in scene space (pivot at origin)."""
    hard = alpha_mode == "MASK"
    tex_im, u0, v0, u1, v1 = pad_canvas(im, max_w=256, max_h=max_h, margin=2, hard_alpha=hard)
    mat = g.material(name, g.image(tex_im, name), alpha_mode=alpha_mode)
    w = height * im.width / im.height
    hw, hh = w / 2.0, height / 2.0
    pos = [
        (cx - hw, cy - hh, z),
        (cx + hw, cy - hh, z),
        (cx + hw, cy + hh, z),
        (cx - hw, cy + hh, z),
    ]
    nrm = [(0.0, 0.0, 1.0)] * 4
    uv = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
    idx = [0, 1, 2, 0, 2, 3]
    m = g.mesh(pos, nrm, uv, idx, mat, name=name)
    previews.append((z, im, cx - hw, cy + hh, w, height))
    return g.node(name, m)


sprite_plane("moon", moon_art(), 0.0, CAM_Y + 2.0, -2.4, 12.6)
ankh = sprite_plane("ankh", ankh_art(), 0.0, CAM_Y + 2.2, 0.4, 12.6)
sprite_plane("name", name_art(), 0.0, CAM_Y - 4.7, 3.2, 3.7)
FRAMES = 24     # four seconds
g.anim_translation("COMMON", ankh, [4.0 * i / FRAMES for i in range(FRAMES + 1)],
                   [(0.0, 0.32 * math.sin(2 * math.pi * i / FRAMES), 0.0) for i in range(FRAMES + 1)])
g.save(OUT)


# ---------------------------------------------------------------- the jingle: a low bell twice over a fifth that swells

def jingle(path, rate=32000, seconds=2.9):    # stereo and under 3 s: a mono one of 3 s stayed silent on a console
    n = int(rate * seconds)
    out = []
    bells = ((0.05, 146.83, 1.0), (0.05, 293.66, 0.35), (1.0, 110.0, 0.9), (1.0, 220.0, 0.3))
    partials = ((0.5, 0.5, 1.2), (1.0, 1.0, 1.6), (1.19, 0.55, 2.4), (1.5, 0.35, 3.0), (2.0, 0.45, 3.4), (2.74, 0.22, 5.0), (3.76, 0.1, 7.0))
    for i in range(n):
        t = i / rate
        s = 0.0
        for start, f, loud in bells:
            u = t - start
            if u > 0:
                s += loud * min(1, u * 200) * sum(a * math.exp(-k * u) * math.sin(2 * math.pi * f * p * u) for p, a, k in partials)
        swell = 0.55 * math.sin(math.pi * t / seconds) ** 2
        s += swell * sum(a * math.sin(2 * math.pi * f * t) for f, a in ((73.42, 0.8), (73.9, 0.6), (110.0, 0.5), (174.61, 0.16)))
        out.append(s * min(1, (seconds - t) / 0.6))
    top = max(abs(v) for v in out)
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(struct.pack(f"<{2 * n}h", *(int(v / top * 24000) for v in out for side in "LR")))

jingle(WAV)


def shown(x, y):
    """Whether the HOME Menu shows that point of the upper screen: it cuts a banner outside of an ellipse (measured on a
    New 2DS XL: 211 x 113 pixels around the middle; a margin is kept)."""
    return (x / 200) ** 2 + (y / 106) ** 2 < 1

def write_preview(path, color):
    W, H = 400, 240
    pv = Image.new("RGBA", (W, H), color)
    for z, im, x0, y0, w, h in sorted(previews, key=lambda p: p[0]):
        s = H / (half_h(z) * 2)
        at = round(W / 2 + x0 * s), round(H / 2 - (y0 - CAM_Y) * s)
        im = im.resize((round(w * s), round(h * s)), Image.LANCZOS)
        cut = [(x, y) for y in range(im.height) for x in range(im.width)
               if im.getpixel((x, y))[3] > 8 and not shown(at[0] + x - W / 2, at[1] + y - H / 2)]
        assert not cut, f"the HOME Menu would cut {len(cut)} pixels of a layer, such as {cut[0]}"
        pv.alpha_composite(im, at)
    pv.save(path)

for path, color in zip(sys.argv[3:5], ((24, 28, 44, 255), (236, 238, 242, 255))):
    write_preview(path, color)
