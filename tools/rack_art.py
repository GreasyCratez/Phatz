#!/usr/bin/env python3
"""Rack hardware, drawn from code: the materials of the Phatz face (make_skin.py).

Everything solid is shaded by one light at the top left, so the page reads as a photo of a rack unit:

  plate()   a sheet of brushed metal with a machined chamfer (raised) or the wall of a milled pocket (sign=-1);
            GOLD is the gold-plated front, ANOD the black anodised aluminium of the modules, STEEL the chassis.
  knob()    a machined aluminium knob seen from above: knurled black grip, a diamond-cut gold chamfer, a spun
            black-anodised top with the two bright lobes spun metal shows, and a paint-filled pointer line.
  screw()   a stainless button-head screw with a hex socket.
  dome()    a small gold-plated stud (the bead rings round the knobs).

No photo, texture file or third-party artwork: numbers and noise only. MIT, (c) 2026 GreasyCratez.
"""
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

LIGHT = (-0.55, -0.83)                                    # unit vector on the page that points at the light

GOLD = ((0.00, (46, 28, 4)), (0.22, (116, 80, 18)), (0.45, (178, 134, 40)), (0.62, (214, 172, 70)),
        (0.78, (242, 206, 112)), (0.90, (255, 232, 158)), (1.00, (255, 248, 220)))
ANOD = ((0.00, (6, 5, 13)), (0.25, (23, 21, 38)), (0.45, (41, 38, 62)), (0.65, (67, 64, 94)),
        (0.85, (120, 119, 150)), (1.00, (196, 197, 220)))                 # navy, the one change from the Crushz original
STEEL = ((0.00, (8, 8, 10)), (0.30, (58, 58, 64)), (0.55, (118, 118, 126)), (0.80, (190, 190, 198)), (1.00, (250, 250, 252)))


def ramp(t, stops):
    """Tone 0..1 to colour, through the material's stops. Returns float32 HxWx3."""
    xs = [s[0] for s in stops]
    t = np.clip(t, 0.0, 1.0)
    return np.stack([np.interp(t, xs, [s[1][c] for s in stops]) for c in range(3)], -1).astype(np.float32)


def rgba_of(rgb, alpha):
    out = np.zeros(rgb.shape[:2] + (4,), np.uint8)
    out[:, :, :3] = np.clip(rgb + 0.5, 0, 255)
    out[:, :, 3] = np.clip(alpha, 0, 1) * 255
    return Image.fromarray(out, "RGBA")


def sdf_rr(w, h, r):
    """Distance to the edge of a rounded rectangle, positive inside."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    qx = np.abs(x + 0.5 - w / 2) - (w / 2 - r)
    qy = np.abs(y + 0.5 - h / 2) - (h / 2 - r)
    return r - (np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0))


def inset(pts, k):
    """A convex polygon (clockwise on the screen) with every side moved inwards by k (outwards if negative)."""
    n = len(pts)
    lines = []
    for i in range(n):
        (x0, y0), (x1, y1) = pts[i], pts[(i + 1) % n]
        q = math.hypot(x1 - x0, y1 - y0)
        nx, ny = -(y1 - y0) / q, (x1 - x0) / q                             # points inside
        lines.append((nx, ny, nx * x0 + ny * y0 + k))
    out = []
    for i in range(n):
        (a, b, c), (d, e, f) = lines[i - 1], lines[i]
        det = a * e - b * d
        out.append(((c * e - b * f) / det, (a * f - c * d) / det))
    return out


def sdf_poly(w, h, pts, r):
    """Distance to the edge of a convex polygon (clockwise) with corners rounded by r, positive inside."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    x, y = x + 0.5, y + 0.5
    q = inset(pts, r)
    inner, outer = np.full((h, w), 1e9, np.float32), np.full((h, w), 1e9, np.float32)
    for i in range(len(q)):
        (x0, y0), (x1, y1) = q[i], q[(i + 1) % len(q)]
        dx, dy = x1 - x0, y1 - y0
        ln = math.hypot(dx, dy)
        inner = np.minimum(inner, (-dy * (x - x0) + dx * (y - y0)) / ln)
        t = np.clip(((x - x0) * dx + (y - y0) * dy) / (ln * ln), 0, 1)
        outer = np.minimum(outer, np.hypot(x - x0 - t * dx, y - y0 - t * dy))
    return np.where(inner >= 0, inner + r, r - outer).astype(np.float32)


def grain(h, w, seed, length=180):
    """Brushing: long horizontal streaks, a line value per row and a little dust."""
    rng = np.random.default_rng(seed)
    lo = rng.normal(0, 1, (h, max(3, w // max(8, int(length)) + 3))).astype(np.float32)
    xi = np.linspace(0, lo.shape[1] - 1.001, w)
    i0 = xi.astype(np.int32)
    f = (xi - i0).astype(np.float32)
    f = f * f * (3 - 2 * f)
    streak = lo[:, i0] * (1 - f) + lo[:, i0 + 1] * f
    rows = rng.normal(0, 1, (h, 1)).astype(np.float32)
    return 0.55 * rows + 0.80 * streak + 0.30 * rng.normal(0, 1, (h, w)).astype(np.float32)


def plate(w, h, r, stops, seed=1, s=3, top=0.62, bot=0.44, sheen=0.07, grain_amt=0.028, chamfer=2.0, bevel=0.30,
          sign=1, ao=0.0, streak=60, d=None):
    """A brushed metal sheet, w x h pixels (already scaled by s). chamfer is in screen pixels.
    sign=+1: a raised plate with a machined edge.  sign=-1: the wall of a pocket (lit from the far side)."""
    w, h = int(w), int(h)
    d = sdf_rr(w, h, r) if d is None else d
    yy = np.linspace(0, 1, h, dtype=np.float32)[:, None]
    xx = np.linspace(0, 1, w, dtype=np.float32)[None, :]
    t = top + (bot - top) * yy
    t = t + sheen * np.exp(-((yy - 0.16) / 0.15) ** 2) + 0.45 * sheen * np.exp(-((yy - 0.92) / 0.07) ** 2)
    t = t + 0.04 * (0.5 - xx)
    if grain_amt:
        t = t + grain(h, w, seed, streak * s) * grain_amt
    if chamfer > 0:
        gy, gx = np.gradient(d)
        lit = -(gx * LIGHT[0] + gy * LIGHT[1]) * sign
        k = np.clip(chamfer * s - d, 0, 1)
        t = t + k * (bevel * lit + (0.03 if sign > 0 else -0.08))
    if ao:
        t = t - ao * np.exp(-np.maximum(d, 0) / (5.0 * s))
    return rgba_of(ramp(t, stops), d + 0.5)


def _polar(big, c, R):
    yy, xx = np.mgrid[0:big, 0:big].astype(np.float32)
    u, v = (xx + 0.5 - c) / R, (yy + 0.5 - c) / R
    return u, v, np.hypot(u, v), np.arctan2(v, u)


def _step(x, edge, width):
    return np.clip((x - edge) / width + 0.5, 0, 1)


def knob(size, r, frames=127, teeth=40, pointer=(250, 238, 204), seed=7, SS=4):
    """Film strip of the knob, `size` px square per frame, cap radius r. -150 to +150 degrees."""
    big = size * SS
    c, R = big / 2, r * SS
    u, v, rr, th = _polar(big, c, R)
    aa = 1.6 / R                                                   # one screen pixel, in radii
    thl = math.atan2(LIGHT[1], LIGHT[0])
    cosl = np.cos(th - thl)                                         # +1 where the surface faces the light
    FACE, CHAM = 0.67, 0.78                                         # radii: spun top | gold chamfer | knurled grip
    # --- the spun top: two lobes, fine angular streaks, a hint of the lathe's rings --------------------------------
    rng = np.random.default_rng(seed)
    an = rng.normal(0, 1, 1440).astype(np.float32)
    an = np.convolve(np.concatenate([an, an[:8]]), np.ones(5) / 5, "same")[:1440]
    streak = an[((th + math.pi) / (2 * math.pi) * 1439).astype(np.int32)]
    toward = np.maximum(cosl, 0) ** 10
    away = np.maximum(-cosl, 0) ** 10
    face_t = (0.30 + 0.48 * toward + 0.30 * away + 0.045 * streak * (0.45 + toward + away)
              + 0.012 * np.sin(rr * R / SS * 2.6) - 0.05 * rr * rr)
    face_t = face_t * (0.55 + 0.45 * np.clip(rr / 0.10, 0, 1))        # the lathe's centre dimple
    # --- the diamond-cut chamfer: gold, bright towards the light, a hard glint on the axis -------------------------
    cham_t = 0.58 + 0.30 * cosl + 0.22 * np.abs(cosl) ** 14 + 0.04 * streak
    # --- the grip's light and dark side (the teeth are added per frame) --------------------------------------------
    grip_base = 0.47 + 0.30 * np.maximum(cosl, 0) ** 1.4 - 0.17 * np.maximum(-cosl, 0)
    grip_base = grip_base - 0.20 * _step(rr, 0.955, 0.07) + 0.10 * np.exp(-((rr - 0.80) / 0.03) ** 2)   # rim and shoulder
    w_face = 1 - _step(rr, FACE, aa)
    w_grip = _step(rr, CHAM, aa)
    w_cham = 1 - w_face - w_grip
    groove = np.exp(-((rr - FACE) / (0.9 * aa)) ** 2) + 0.8 * np.exp(-((rr - CHAM) / (0.9 * aa)) ** 2)
    alpha = np.clip((1.0 - rr) * R / 1.4 + 0.5, 0, 1)
    static = ramp(face_t, ANOD) * w_face[:, :, None] + ramp(cham_t, GOLD) * w_cham[:, :, None]
    # --- the shadow it throws on the panel --------------------------------------------------------------------------
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([c - R * 0.94, c - R * 0.86, c + R * 1.18, c + R * 1.30], fill=(0, 0, 0, 200))
    sh = sh.filter(ImageFilter.GaussianBlur(R * 0.11))
    tight = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(tight).ellipse([c - R * 1.03, c - R * 1.02, c + R * 1.06, c + R * 1.08], fill=(0, 0, 0, 230))
    sh.alpha_composite(tight.filter(ImageFilter.GaussianBlur(R * 0.035)))
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for fi in range(frames):
        a = math.radians(-150 + 300 * fi / (frames - 1) - 90)
        tooth = 0.5 + 0.5 * np.cos(teeth * (th - a))
        grip_t = grip_base * (0.42 + 0.95 * tooth ** 1.6) + 0.07 * tooth * np.maximum(cosl, 0)
        rgb = static + ramp(grip_t, ANOD) * w_grip[:, :, None]
        rgb = rgb * (1 - 0.72 * np.clip(groove, 0, 1))[:, :, None]
        im = sh.copy()
        im.alpha_composite(rgba_of(rgb, alpha))
        d = ImageDraw.Draw(im)
        ux, uy = math.cos(a), math.sin(a)
        p0, p1 = (c + ux * R * 0.20, c + uy * R * 0.20), (c + ux * R * 0.76, c + uy * R * 0.76)
        wd = max(SS * 2.6, R * 0.115)
        for q0, q1, col, k in (((p0[0] - SS * 0.5, p0[1] - SS * 0.5), (p1[0] - SS * 0.5, p1[1] - SS * 0.5), (0, 0, 0, 255), 1.55),
                               (p0, p1, pointer + (255,), 1.0)):
            d.line([q0, q1], fill=col, width=int(wd * k))
            for q in (q0, q1):
                d.ellipse([q[0] - wd * k / 2, q[1] - wd * k / 2, q[0] + wd * k / 2, q[1] + wd * k / 2], fill=col)
        strip.paste(im.resize((size, size), Image.LANCZOS), (0, fi * size))
    return strip


def screw(r, s=3, rot=0.4):
    """A stainless button-head screw with a hex socket, radius r screen px. Returns an RGBA tile at scale s."""
    big = int(r * 2 * s) + 4
    c, R = big / 2, r * s
    u, v, rr, th = _polar(big, c, R)
    lit = u * LIGHT[0] + v * LIGHT[1]
    t = 0.50 + 0.36 * lit + 0.30 * np.exp(-(((u + 0.26) / 0.34) ** 2 + ((v + 0.38) / 0.26) ** 2))
    t = t - 0.30 * _step(rr, 0.90, 0.14) + 0.02 * np.sin(rr * R / s * 3.0)
    x, y = u * math.cos(rot) + v * math.sin(rot), -u * math.sin(rot) + v * math.cos(rot)
    hd = np.maximum(np.abs(x), np.maximum(np.abs(0.5 * x + 0.866 * y), np.abs(0.5 * x - 0.866 * y)))
    inside = 1 - _step(hd, 0.44, 2.0 / R)
    hole = 0.03 + 0.26 * np.clip(-lit / 0.44, 0, 1) ** 1.5              # the far wall of the socket catches the light
    lip = np.exp(-((hd - 0.47) / (1.6 / R)) ** 2) * 0.22
    t = t * (1 - inside) + hole * inside + lip * (lit < 0)
    return rgba_of(ramp(t, STEEL), (1.0 - rr) * R / 1.4 + 0.5)


def dome(r, s=3, stops=GOLD):
    """A small polished stud, radius r screen px."""
    big = int(r * 2 * s) + 4
    c, R = big / 2, r * s
    u, v, rr, th = _polar(big, c, R)
    lit = u * LIGHT[0] + v * LIGHT[1]
    t = 0.52 + 0.34 * lit + 0.42 * np.exp(-(((u + 0.26) / 0.36) ** 2 + ((v + 0.36) / 0.30) ** 2)) - 0.22 * _step(rr, 0.86, 0.2)
    return rgba_of(ramp(t, stops), (1.0 - rr) * R / 1.4 + 0.5)
