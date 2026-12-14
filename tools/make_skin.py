#!/usr/bin/env python3
"""Phatz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

PANEL: on the left the box as its owners know it (briefs/Phatz-ref/), drawn as real rack hardware (tools/rack_art.py, the
family's, in navy instead of black): a gold-plated, brushed front with navy anodised plates let into it. BP FILTER with two
gold faders and the lit BANDWIDTH window, the display with the patch name and the X/Y pad, the LFO block, DISTORTION, MM
FILTER, and the four slanted plates along the bottom. The display shows VOLUME and MIX where the original has its level
meter: the MPC gives a plugin no cheap way to draw a live one. Our spin, where the real one carries its names: a polished
badge (our hand-lettered "Greasy" + Phatz) and the Greasy.wtf mark on the right plate. No brand, logo or
product name of the original anywhere.
On the right, the deck (ours): three Q-Link columns, read top to bottom.

MOD:   both LFOs, the envelope follower and a big X/Y pad.  RACK: every other knob, and the chain with its switches.
PATCH: 17 shelves of at most 32 patches.                    BENT: the circuit-bent board (tools/bent_board.py, bent_spec.py).

Pick-lists (filter type, LFO and pad targets, shapes) are drawn here, because the MPC shows its own menu overlay blank to
third-party plugins: "Open List" says which one is up, a tap on a name or beside the list closes it.

One layout table drives both the TUI.json and the preview renders, so the previews show exactly the geometry the MPC
gets (text is approximate: the MPC draws live values in Titillium Web).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402
import gc_mark     # noqa: E402  the Greasy.wtf mark
import rack_art    # noqa: E402  brushed metal, machined knobs, screws
from rack_art import GOLD as GOLD_M, ANOD, STEEL  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
MONT = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")
BLACK = os.path.join(HERE, "fonts", "ArchivoBlack-Regular.ttf")

# ---- parameters: a mirror of src/phatz_params.h (checked against build/params.json) ----------------------------------
PARAMS = ["Level", "BP On", "Low", "High", "Low Res", "High Res", "BR Mix", "Link", "Dist On", "Crush", "Mech", "Tube", "Excite",
          "MMF On", "Type", "Cutoff", "Res", "Attack", "Release", "Env", "MMF Mix", "Flanger On", "Flg Amount", "Flg Rate",
          "EQ On", "EQ Amount", "EQ Tune", "EQ Phat", "Comp On", "Amount", "Comp Release", "Comp Phat", "Master On", "Volume", "Mix",
          "LFO1 On", "LFO1 Target", "LFO1 Shape", "LFO1 Depth", "LFO1 Rate", "LFO1 Sync",
          "LFO2 On", "LFO2 Target", "LFO2 Shape", "LFO2 Depth", "LFO2 Rate", "LFO2 Sync",
          "X Target", "Y Target", "Pad X", "Pad Y", "Input", "Low Keep", "Width", "LFO View", "Open List", "Patch", "Shelf",
          "Patch Prev", "Patch Next", "Randomize", "Drunk", "Stuck", "Growl", "Regen", "Gulp", "Droop", "Chain", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
BOOLS = [n for n in PARAMS if n.endswith(" On") or n.endswith(" Phat") or n.endswith(" Sync")] + ["Link", "Patch Prev", "Patch Next", "Randomize", "Bend"]
CHOICES = {"Chain": ["Stock", "Reverse", "EQ 1st"], "LFO View": ["LFO 1", "LFO 2"]}       # the rest is filled from params.json
CHOICE_NAMES = ("Type", "LFO1 Target", "LFO1 Shape", "LFO2 Target", "LFO2 Shape", "X Target", "Y Target", "Open List", "Patch", "Shelf")
LISTS = ("Type", "LFO1 Target", "LFO1 Shape", "LFO2 Target", "LFO2 Shape", "X Target", "Y Target")    # Open List = index + 1


def H(name):
    return "Parameter %d" % P[name]


# ---- palette (the original's gold and navy, a little calmer) and geometry ---------------------------------------------------
W, HT, S = 1280, 628, 3
GOLD_HI, GOLD, GOLD_LO = (224, 184, 78), (188, 147, 46), (140, 102, 26)
BEAD = (206, 162, 52)
PTR = (240, 196, 92)
SLATE_T = (74, 72, 104)
LAV = (176, 186, 250)                                    # the lit keys and the display
PRINT = (236, 231, 216)                                  # warm white silk-screen ink
DIM = (160, 156, 160)
INK = (56, 38, 6)                                        # engraving in the gold
LCD = (8, 8, 18)
INK_LIT = (40, 48, 136)
BG = (12, 12, 16)
ONPAD = 5
BEAD_R = 40

GREASY_H = 44                                            # the lettered "Greasy" on the name plate, drips included
MARK_W = 124                                             # the whole Greasy.wtf mark on the right plate
FX, FY, FW, FH = 8, 6, 720, 616                           # the box
HEAD_L = ((20, 16), (246, 16), (238, 72), (20, 72))
HEAD_R = ((490, 16), (716, 16), (716, 72), (498, 72))
PLATES = {"BP": ((20, 84), (244, 84), (236, 300), (222, 492), (20, 492)),
          "DIST": ((492, 84), (716, 84), (716, 268), (497, 268)),
          "MM": ((498, 280), (716, 280), (716, 492), (514, 492)),
          "FLG": ((20, 504), (194, 504), (178, 612), (20, 612)),
          "EQ": ((206, 504), (364, 504), (364, 612), (190, 612)),
          "COMP": ((372, 504), (530, 504), (546, 612), (372, 612)),
          "MAST": ((542, 504), (716, 504), (716, 612), (558, 612))}
GLASS = (254, 84, 228, 220)
PAD = (262, 124, 138, 112)
BARS = (("Volume", 412, "VOL"), ("Mix", 446, "MIX"))
BAR = (126, 28, 92)                                       # y, w, h
KN, KR = 58, 20                                           # face knob film strip and cap radius
SN, SR = 50, 16
FACE = (("Low Res", 62, 362, "s", "RES"), ("High Res", 200, 362, "s", "RES"), ("BR Mix", 131, 430, "f", "BR MIX"),
        ("Crush", 560, 148, "f", "CRUSHER"), ("Mech", 654, 148, "f", "MECH"), ("Tube", 560, 219, "f", "TUBE"), ("Excite", 654, 219, "f", "EXCITE"),
        ("Attack", 546, 372, "s", "ATT"), ("Release", 612, 372, "s", "REL"), ("Env", 678, 372, "f", "ENV"),
        ("Cutoff", 550, 443, "f", "CUTOFF"), ("Res", 614, 443, "f", "RES"), ("MMF Mix", 678, 443, "f", "MIX"),
        ("Flg Amount", 60, 567, "f", "AMOUNT"), ("Flg Rate", 130, 567, "f", "RATE"),
        ("EQ Amount", 240, 567, "f", "AMOUNT"), ("EQ Tune", 318, 567, "f", "TUNE"),
        ("Amount", 418, 567, "f", "AMOUNT"), ("Comp Release", 496, 567, "f", "RELEASE"),
        ("Volume", 606, 567, "f", "VOLUME"), ("Mix", 676, 567, "f", "MIX"))
ON_KEYS = (("BP On", 46, 102), ("Dist On", 520, 102), ("MMF On", 528, 298), ("Flanger On", 46, 520), ("EQ On", 226, 520),
           ("Comp On", 511, 520), ("Master On", 690, 520), ("Link", 131, 336))
PKEYS = (("EQ Phat", 347, 520), ("Comp Phat", 390, 520))
TITLES = (("BP Filter", 78, 102), ("Distortion", 552, 102), ("MM Filter", 560, 298), ("Flanger", 74, 520), ("Magic EQ", 250, 520),
          ("Compressor", 407, 520), ("Master", 584, 520))
FADERS = (("Low", 62), ("High", 200))
FD_Y, FD_W, FD_H, FD_CAP = 122, 44, 178, 18
BW = (101, 126, 60, 170)
TYPE_ROW = (520, 316, 186, 26)
XY_ROWS = (("X Target", 247), ("Y Target", 275))
LFO_ROWS = (("Target", 344), ("Shape", 388))

DX0, DX1, DY0, DY1 = 738, 1272, 6, 622                    # the deck
COLS = (("DIRT", ("Crush", "Mech", "Tube", "Excite")), ("FILTER", ("Cutoff", "Res", "Env", "MMF Mix")),
        ("OUT", ("EQ Amount", "Amount", "Volume", "Mix")))
COL_CX = (832, 1005, 1178)
ROW_CY = (106, 240, 374, 508)
DK = 72
CELL_W, NAME_DY, VAL_DY, VAL_H = 140, 12, 25, 23
QGAP = 6

MOD_COLS = ((100, ("LFO1 Target", "LFO1 Shape", "LFO1 Depth", "LFO1 Rate")), (396, ("LFO2 Target", "LFO2 Shape", "LFO2 Depth", "LFO2 Rate")),
            (692, ("Attack", "Release", "Env", "Type")), (868, ("X Target", "Y Target", "Pad X", "Pad Y")))
MOD_BOX = ((20, 20, 284, 588), (316, 20, 284, 588), (612, 20, 160, 588), (784, 20, 476, 588))
BIGPAD = (962, 78, 284, 420)
RACK_COLS = ((104, ("Low", "High", "Low Res", "High Res")), (272, ("Flg Amount", "Flg Rate", "EQ Amount", "EQ Tune")),
             (440, ("Amount", "Comp Release", "EQ Phat", "Comp Phat")), (608, ("Input", "BR Mix", "Low Keep", "Width")))
CHAIN = (("BP On", "BP FILTER"), ("Dist On", "DISTORTION"), ("MMF On", "MM FILTER"), ("Flanger On", "FLANGER"), ("EQ On", "MAGIC EQ"), ("Comp On", "COMPRESSOR"))

GX, GY, GDX, GDY = 34, 172, 248, 53                       # the PATCH page's grid
GW, GH = 240, 47
SHX, SHY, SHDX, SHDY, SHW, SHH = 34, 78, 110.6, 45, 106, 40
PWIN = (34, 30, 420, 38)
PATCH_COL = ("Patch", "Volume", "Mix", "Level")
PCOL_CX = 1148
LW, LH = 208, 50                                          # a pick-list cell
NAMES = {"Amount": "COMP AMOUNT", "Comp Release": "COMP RELEASE"}


def font(path, size):
    return ImageFont.truetype(path, int(round(size)))


def mont(size, weight=700):
    f = ImageFont.truetype(MONT, int(round(size)))
    f.set_variation_by_axes([weight])
    return f


def rgba(c, a=255):
    return tuple(int(v) for v in c[:3]) + (a,)


def argb(c, a=255):
    return "%02x%02x%02x%02x" % (a, c[0], c[1], c[2])


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def text(d, xy, s, f, fill, track=0.0, anchor="m"):
    """Letter-spaced text, centred vertically on its capitals. anchor: l / m / r."""
    ws = [d.textlength(ch, font=f) for ch in s]
    total = sum(ws) + track * (len(s) - 1)
    x = xy[0] - (total / 2 if anchor == "m" else total if anchor == "r" else 0)
    b = f.getbbox("H")
    y = xy[1] - (b[1] + b[3]) / 2
    for ch, w in zip(s, ws):
        d.text((x, y), ch, font=f, fill=fill)
        x += w + track
    return total


def grad(w, h, top, bot, power=1.0):
    t = (np.linspace(0, 1, h, dtype=np.float32) ** power)[:, None, None]
    a = np.array(top, np.float32) + (np.array(bot, np.float32) - np.array(top, np.float32)) * t
    return Image.fromarray(np.repeat(a, w, 1).astype(np.uint8), "RGB").convert("RGBA")


def rr_mask(size, box, r):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rounded_rectangle(box, radius=r, fill=255)
    return m


def down(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


class Plate:
    """The page at 3x, with helpers that take screen pixels."""

    def __init__(self, col):
        self.im = Image.new("RGBA", (W * S, HT * S), rgba(col))

    def d(self):
        return ImageDraw.Draw(self.im, "RGBA")

    def slab(self, box, r, top, bot, power=1.0):
        x, y, w, h = [int(v * S) for v in box]
        self.im.paste(grad(w, h, top, bot, power), (x, y), rr_mask((w, h), [0, 0, w - 1, h - 1], int(r * S)))

    def bevel(self, box, r, hi, lo, width=1.5):
        """A lit upper-left edge and a shaded lower-right one, just inside the box."""
        x, y, w, h = [int(v * S) for v in box]
        ring = Image.new("L", (w, h), 0)
        ImageDraw.Draw(ring).rounded_rectangle([0, 0, w - 1, h - 1], radius=int(r * S), outline=255, width=int(width * S))
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        q = 0.5 * min(1.0, h / w)                          # wide strips are lit from above, squares from the corner
        t = q * xx / w + (1 - q) * yy / h
        col = np.zeros((h, w, 4), np.uint8)
        k = np.clip(np.abs(t - 0.5) * 2, 0, 1) ** 0.6
        for c in range(3):
            col[:, :, c] = np.where(t < 0.5, hi[c], lo[c])
        col[:, :, 3] = (np.asarray(ring, np.float32) * k).astype(np.uint8)
        self.im.alpha_composite(Image.fromarray(col, "RGBA"), (x, y))

    def comp(self, im, x, y):
        """alpha_composite that may hang over the page's edge."""
        cx, cy = max(0, -x), max(0, -y)
        if cx or cy:
            im = im.crop((cx, cy, im.width, im.height))
        self.im.alpha_composite(im, (max(0, x), max(0, y)))

    def metal(self, box, r, stops, **kw):
        """A sheet of brushed metal (rack_art.plate) at this place."""
        x, y, w, h = [int(round(v * S)) for v in box]
        kw.setdefault("seed", (x * 7919 + y * 104729 + w) % 100000)
        self.comp(rack_art.plate(w, h, r * S, stops, s=S, **kw), x, y)

    def shadow(self, box, r, blur=5.0, dx=2.0, dy=4.0, a=150):
        x, y, w, h = [int(round(v * S)) for v in box]
        pad = int(blur * S * 3)
        m = Image.new("L", (w + 2 * pad, h + 2 * pad), 0)
        ImageDraw.Draw(m).rounded_rectangle([pad, pad, pad + w - 1, pad + h - 1], radius=int(r * S), fill=a)
        sh = Image.new("RGBA", m.size, (0, 0, 0, 255))
        sh.putalpha(m.filter(ImageFilter.GaussianBlur(blur * S)))
        self.comp(sh, x - pad + int(dx * S), y - pad + int(dy * S))

    def glass(self, box, r=4, top=(3, 3, 8), bot=(15, 15, 27), bezel=3.0):
        """A display window: a pocket in the panel, black glass, and the room's light across its top left corner."""
        x, y, w, h = box
        self.metal((x - bezel, y - bezel, w + 2 * bezel, h + 2 * bezel), r + bezel, ANOD, top=0.20, bot=0.20, sheen=0,
                   grain_amt=0, chamfer=bezel, bevel=0.55, sign=-1)
        self.slab(box, r, top, bot)
        X, Y, Wd, Hh = [int(round(v * S)) for v in box]
        g = Image.new("RGBA", (Wd, Hh), (0, 0, 0, 0))
        d = ImageDraw.Draw(g)
        d.polygon([(0, 0), (Wd * 0.46, 0), (Wd * 0.46 - Hh * 0.55, Hh), (0, Hh)], fill=(255, 255, 255, 13))
        d.polygon([(0, 0), (Wd * 0.20, 0), (Wd * 0.20 - Hh * 0.55, Hh), (0, Hh)], fill=(255, 255, 255, 9))
        d.rectangle([0, 0, Wd, int(2.2 * S)], fill=(0, 0, 0, 150))                      # the bezel's shadow on the glass
        g = g.filter(ImageFilter.GaussianBlur(0.8 * S))
        g.putalpha(Image.composite(g.getchannel("A"), Image.new("L", g.size, 0), rr_mask((Wd, Hh), [0, 0, Wd - 1, Hh - 1], r * S)))
        self.comp(g, X, Y)

    def line(self, pts, col, w):
        self.d().line([(a * S, b * S) for a, b in pts], fill=col, width=max(1, int(round(w * S))), joint="curve")

    def text(self, xy, s, f, fill, track=0.0, anchor="m"):
        return text(self.d(), (xy[0] * S, xy[1] * S), s, f, fill, track * S, anchor)

    def out(self):
        return down(self.im, W, HT)


_TILES = {}


def tile(kind, r, *a):
    k = (kind, r) + a
    if k not in _TILES:
        _TILES[k] = getattr(rack_art, kind)(r, S, *a)
    return _TILES[k]


def stamp(p, im, cx, cy):
    p.comp(im, int(round(cx * S - im.width / 2)), int(round(cy * S - im.height / 2)))


def screw(p, cx, cy, r=9, rot=0.4):
    """A stainless hex-socket screw in a shallow counterbore."""
    d = p.d()
    x, y, R = cx * S, cy * S, (r + 2.2) * S
    d.ellipse([x - R, y - R, x + R, y + R], fill=(52, 34, 6, 255))                       # the counterbore's wall
    d.ellipse([x - R + S * 0.9, y - R + S * 1.3, x + R + S * 0.3, y + R + S * 0.5], fill=(246, 214, 128, 255))
    d.ellipse([x - R + S * 1.1, y - R + S * 1.1, x + R - S * 1.1, y + R - S * 1.1], fill=(22, 15, 4, 255))
    stamp(p, tile("screw", r, rot), cx, cy)


def module(p, box, r=9, seam=True):
    """A black anodised plate set into a pocket milled in the gold: the pocket's wall, a dark gap, the plate."""
    x, y, w, h = box
    if seam:
        p.metal((x - 3.5, y - 3.5, w + 7, h + 7), r + 3.5, GOLD_M, top=0.60, bot=0.50, sheen=0, grain_amt=0.008,
                chamfer=3.5, bevel=0.50, sign=-1)
    p.slab((x - 1, y - 1, w + 2, h + 2), r + 1, (7, 6, 5), (7, 6, 5))
    p.metal(box, r, ANOD, top=0.50, bot=0.30, sheen=0.05, grain_amt=0.020, chamfer=1.5, bevel=0.30, ao=0.07, streak=90)


def beads(p, cx, cy, n=13, rad=BEAD_R, r0=2.2, r1=5.0):
    """The ring of gold-plated studs, small at zero and large at full."""
    d = p.d()
    for k in range(n):
        a = math.radians(-150 + 300 * k / (n - 1) - 90)
        bx, by = cx + math.cos(a) * rad, cy + math.sin(a) * rad
        r = r0 + (r1 - r0) * k / (n - 1)
        x, y, q = bx * S, by * S, r * S
        if r < 2.0:                                                   # the deck's scale: gold-filled engraved dots
            d.ellipse([x - q, y - q, x + q, y + q], fill=rgba(mix(BEAD, (255, 240, 190), 0.25)))
            continue
        d.ellipse([x - q + S * 0.4, y - q + S * 0.8, x + q + S * 1.2, y + q + S * 1.6], fill=(0, 0, 0, 150))
        stamp(p, tile("dome", round(r, 2)), bx, by)


def knob_strip(size, r, frames=127):
    """The knob: machined aluminium, knurled black grip, diamond-cut gold chamfer, spun top, ivory pointer (rack_art)."""
    return rack_art.knob(size, r, frames, teeth=44 if r > 28.5 else 40)

# ---- keys ------------------------------------------------------------------------------------------------------------
LIT, UNLIT = ((226, 232, 255), (138, 154, 244)), ((56, 56, 64), (24, 24, 29))
KEY_EDGE = (6, 6, 9)


def key(w, h, r, top, bot, edge, draw=None, glow=None, pad=0):
    """A small moulded key on a clear tile; `pad` leaves room for its halo."""
    SS = 4
    im = Image.new("RGBA", ((w + 2 * pad) * SS, (h + 2 * pad) * SS), (0, 0, 0, 0))
    box = [pad * SS + SS, pad * SS + SS, (pad + w) * SS - SS, (pad + h) * SS - SS]
    if glow:
        g = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(g).rounded_rectangle(box, radius=r * SS, fill=rgba(glow, 190))
        im.alpha_composite(g.filter(ImageFilter.GaussianBlur(pad * SS * 0.42)))
    ImageDraw.Draw(im).rounded_rectangle(box, radius=r * SS, fill=rgba(edge))
    bw = 2 * SS
    ib = (box[0] + bw, box[1] + bw, box[2] - bw, box[3] - bw)
    iw, ih = int(ib[2] - ib[0]), int(ib[3] - ib[1])
    im.paste(grad(iw, ih, top, bot), (int(ib[0]), int(ib[1])), rr_mask((iw, ih), [0, 0, iw - 1, ih - 1], (r - 2) * SS))
    cap = rr_mask(im.size, list(ib), (r - 2) * SS)
    fx = Image.new("RGBA", im.size, (0, 0, 0, 0))                        # the moulded cap: lit core, gloss above, shade below
    fd = ImageDraw.Draw(fx)
    if glow:
        fd.ellipse([ib[0] + iw * 0.12, ib[1] + ih * 0.10, ib[2] - iw * 0.12, ib[3] - ih * 0.10], fill=(255, 255, 255, 96))
    fd.rectangle([ib[0], ib[1] + ih * 0.80, ib[2], ib[3]], fill=(0, 0, 0, 80 if glow else 110))
    fx = fx.filter(ImageFilter.GaussianBlur(min(iw, ih) * 0.16))
    fd = ImageDraw.Draw(fx)
    fd.rounded_rectangle([ib[0] + 1.5 * SS, ib[1] + 1.5 * SS, ib[2] - 1.5 * SS, ib[1] + ih * 0.46], radius=max(1, (r - 3)) * SS,
                         fill=(255, 255, 255, 30 if glow else 16))
    fx.putalpha(Image.composite(fx.getchannel("A"), Image.new("L", im.size, 0), cap))
    im.alpha_composite(fx)
    d = ImageDraw.Draw(im, "RGBA")
    d.line([(ib[0] + r * SS, ib[1] + SS), (ib[2] - r * SS, ib[1] + SS)], fill=rgba(mix(top, (255, 255, 255), 0.55), 170), width=SS)
    if draw:
        draw(d, SS, (ib[0] + ib[2]) / 2, (ib[1] + ib[3]) / 2)
    return down(im, w + 2 * pad, h + 2 * pad)


def lamp_key(w, h, r, label, size, lit, pad=ONPAD):
    def f(d, k, cx, cy):
        text(d, (cx, cy), label, mont(size * k, 800), rgba(INK_LIT if lit else (150, 150, 160)), 1.0 * k)
    return key(w, h, r, *(LIT if lit else UNLIT), KEY_EDGE, f, LAV if lit else None, pad)


def gold_key(w, h, label, size, on=False, arrow=0):
    """A gold-plated metal key with an engraved legend; it brightens while it is held."""
    SS = 4
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    ImageDraw.Draw(im).rounded_rectangle([SS, SS, w * SS - SS, h * SS - SS], radius=6 * SS, fill=(8, 6, 3, 255))
    cap = rack_art.plate((w - 5) * SS, (h - 5) * SS, 4.5 * SS, GOLD_M, seed=w * 31 + h, s=SS, top=0.86 if on else 0.72,
                         bot=0.66 if on else 0.48, sheen=0.05, grain_amt=0.022, chamfer=1.6, bevel=0.32, streak=40)
    im.alpha_composite(cap, (int(2.5 * SS), int(2.5 * SS)))
    d = ImageDraw.Draw(im, "RGBA")
    cx, cy, k = w * SS / 2, h * SS / 2, SS
    ink = (52, 36, 6)
    if arrow:
        a = 8 * k * arrow
        d.polygon([(cx + a, cy + k), (cx - a * 0.8, cy - 8 * k), (cx - a * 0.8, cy + 10 * k)], fill=(255, 240, 190, 130))
        d.polygon([(cx + a, cy), (cx - a * 0.8, cy - 9 * k), (cx - a * 0.8, cy + 9 * k)], fill=rgba(ink))
    else:
        text(d, (cx, cy + k), label, mont(size * k, 800), (255, 240, 190, 140), 1.2 * k)
        text(d, (cx, cy), label, mont(size * k, 800), rgba(ink), 1.2 * k)
    return down(im, w, h)

# ---- the maker's mark ---------------------------------------------------------------------------------------------------
def gold_badge(p, m, px, py, drop=2, edge=1.0):
    """A mask as polished gold metal: soft and hard shadow, lit top edge, a darker belly, light coming back from below."""
    dark = Image.new("RGBA", m.size, (3, 2, 2, 255))
    dark.putalpha(m)
    soft = dark.copy()
    soft.putalpha(m.point(lambda v: v * 0.55))
    pad = 8 * S
    big = Image.new("RGBA", (m.width + 2 * pad, m.height + 2 * pad), (0, 0, 0, 0))
    big.alpha_composite(soft, (pad, pad))
    p.comp(big.filter(ImageFilter.GaussianBlur(2.2 * S)), px - pad + int(2 * S), py - pad + int(3.5 * S))
    p.im.alpha_composite(dark, (px + int(drop * S), py + int(drop * S)))
    t = np.linspace(0, 1, m.height, dtype=np.float32)[:, None]
    tone = np.interp(t, [0, 0.10, 0.46, 0.56, 0.80, 1.0], [0.97, 0.86, 0.66, 0.50, 0.62, 0.80]) + np.zeros((1, m.width), np.float32)
    tone = tone + rack_art.grain(m.height, m.width, 5, 200) * 0.012
    g = rack_art.rgba_of(rack_art.ramp(tone, GOLD_M), np.ones(tone.shape, np.float32))
    g.putalpha(m)
    p.im.alpha_composite(g, (px, py))
    from PIL import ImageChops
    e = max(1, int(edge * S))
    hi = ImageChops.subtract(m, ImageChops.offset(m, e, e))            # the edge that faces the light
    lo = ImageChops.subtract(m, ImageChops.offset(m, -e, -e))
    for msk, col, a in ((hi, (255, 250, 226), 0.85), (lo, (60, 38, 6), 0.75)):
        lay = Image.new("RGBA", m.size, col + (255,))
        lay.putalpha(msk.point(lambda v, a=a: v * a))
        p.im.alpha_composite(lay, (px, py))


def stretched(p, x, cy, s, f, sx, fill, drop=2, metal=False):
    """Letters stretched sideways with a hard drop shadow. metal: a polished gold badge (lit top edge, a darker belly,
    light coming back up from below). Returns the right edge."""
    b = f.getbbox(s)
    m = Image.new("L", (b[2] + 8, b[3] + 12), 0)
    ImageDraw.Draw(m).text((2, 2), s, font=f, fill=255)
    m = m.crop(m.getbbox())
    m = m.resize((int(m.width * sx), m.height), Image.LANCZOS)
    px, py = int(x * S), int(cy * S - m.height / 2)
    if metal:
        gold_badge(p, m, px, py, drop)
    else:
        dark = Image.new("RGBA", m.size, (3, 2, 2, 255))
        dark.putalpha(m)
        p.im.alpha_composite(dark, (px + int(drop * S), py + int(drop * S)))
        g = grad(m.width, m.height, *fill)
        g.putalpha(m)
        p.im.alpha_composite(g, (px, py))
    return x + m.width / S


def backdrop(p):
    """Behind the unit: the dark of the rack, a little lighter at the top."""
    p.slab((0, 0, W, HT), 0, (26, 26, 29), (7, 7, 9))

def poly_metal(p, pts, r, stops, **kw):
    """A polygonal sheet of brushed metal (screen px, clockwise)."""
    x0, y0 = math.floor(min(a for a, _ in pts)) - 1, math.floor(min(b for _, b in pts)) - 1
    w, h = int(math.ceil(max(a for a, _ in pts)) + 1 - x0) * S, int(math.ceil(max(b for _, b in pts)) + 1 - y0) * S
    d = rack_art.sdf_poly(w, h, [((a - x0) * S, (b - y0) * S) for a, b in pts], r * S)
    kw.setdefault("seed", int(x0 * 7919 + y0 * 104729 + w) % 100000)
    p.comp(rack_art.plate(w, h, 0, stops, s=S, d=d, **kw), x0 * S, y0 * S)


def poly_module(p, pts, r=8):
    """A navy plate let into a pocket in the gold."""
    poly_metal(p, rack_art.inset(pts, -3.5), r + 3.5, GOLD_M, top=0.60, bot=0.50, sheen=0, grain_amt=0.008, chamfer=3.5, bevel=0.50, sign=-1)
    poly_metal(p, rack_art.inset(pts, -1), r + 1, ((0, (6, 5, 8)), (1, (6, 5, 8))), grain_amt=0, chamfer=0, sheen=0)
    poly_metal(p, pts, r, ANOD, top=0.50, bot=0.28, sheen=0.05, grain_amt=0.020, chamfer=1.5, bevel=0.30, ao=0.07, streak=90)


def engraved(p, xy, s, size, weight=700, track=0.8, anchor="m"):
    """Letters cut into the gold: dark, with the far edge catching the light."""
    p.text((xy[0] + 0.7, xy[1] + 1.0), s, mont(size * S, weight), (255, 240, 190, 170), track, anchor)
    p.text(xy, s, mont(size * S, weight), rgba(INK), track, anchor)


def text_w(s, f):
    return ImageDraw.Draw(Image.new("L", (4, 4))).textlength(s, font=f)


def small_key(label, lit, w=40, h=24, size=12.5):
    return lamp_key(w, h, 7, label, size, lit, ONPAD)


def deck_switch(title, lit, yes, no):
    """A lit switch the size of a knob cell, name and state drawn in, so it sits inside the Q-Link frame."""
    im = Image.new("RGBA", (CELL_W, DK + VAL_DY + VAL_H), (0, 0, 0, 0))
    im.alpha_composite(lamp_key(96, 48, 12, "P", 24, lit, 8), (14, 4))
    d = ImageDraw.Draw(im)
    text(d, (CELL_W / 2, DK + NAME_DY), title, font(SEMI, 18), rgba(PRINT), 1.1)
    text(d, (CELL_W / 2, DK + VAL_DY + VAL_H / 2), yes if lit else no, font(SEMI, 18), rgba(LAV if lit else DIM), 0.6)
    return im


def chain_key(title, lit, w=240, h=58):
    def f(d, k, cx, cy):
        text(d, (cx - (w / 2 - 18) * k, cy), title, font(SEMI, 21 * k), rgba((28, 34, 108) if lit else PRINT), 0.8 * k, "l")
        text(d, (cx + (w / 2 - 18) * k, cy), "ON" if lit else "OFF", mont(17 * k, 800), rgba(INK_LIT if lit else DIM), 1 * k, "r")
    return key(w, h, 10, *(LIT if lit else UNLIT), KEY_EDGE, f, LAV if lit else None, 5)


def legend_key(w, h, label, size, lit, r=8):
    def f(d, k, cx, cy):
        sz = size
        while text_w(label, mont(sz * k, 700)) > (w - 12) * k:
            sz -= 0.5
        text(d, (cx, cy), label, mont(sz * k, 700), rgba(INK_LIT if lit else PRINT), 0.2 * k)
    return key(w, h, r, *(LIT if lit else UNLIT), KEY_EDGE, f)


def caret(d, x, y, r, col):
    d.polygon([(x - r, y - r * 0.6), (x + r, y - r * 0.6), (x, y + r * 0.8)], fill=col)


def fader_strip(frames=91):
    """A gold fader cap on a clear strip: frame 0 at the bottom."""
    k = 4
    cap = rack_art.plate(38 * k, FD_CAP * k, 3 * k, GOLD_M, seed=9, s=k, top=0.80, bot=0.52, sheen=0.06, grain_amt=0.02, chamfer=1.6, bevel=0.34, streak=40)
    d = ImageDraw.Draw(cap)
    d.rectangle([3 * k, 8 * k, 35 * k, 9.4 * k], fill=(40, 24, 2, 255))
    d.rectangle([3 * k, 9.5 * k, 35 * k, 10.2 * k], fill=(255, 244, 200, 255))
    t = Image.new("RGBA", (FD_W * k, (FD_CAP + 16) * k), (0, 0, 0, 0))
    sh = Image.new("RGBA", t.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([4 * k, 10 * k, 42 * k, (FD_CAP + 11) * k], radius=4 * k, fill=(0, 0, 0, 170))
    t.alpha_composite(sh.filter(ImageFilter.GaussianBlur(2 * k)))
    t.alpha_composite(cap, (3 * k, 8 * k))
    cap = down(t, FD_W, FD_CAP + 16)
    strip = Image.new("RGBA", (FD_W, FD_H * frames), (0, 0, 0, 0))
    for i in range(frames):
        y = round((1 - i / (frames - 1)) * (FD_H - FD_CAP)) - 8
        one = Image.new("RGBA", (FD_W, FD_H), (0, 0, 0, 0))
        part = cap.crop((0, max(0, -y), FD_W, min(cap.height, FD_H - y)))
        one.alpha_composite(part, (0, max(0, y)))
        strip.paste(one, (0, i * FD_H))
    return strip


def window_bars(lit):
    w, h = BW[2], BW[3]
    im = Image.new("RGBA", (w * 3, h * 3), rgba((6, 5, 14)))
    d = ImageDraw.Draw(im)
    for k in range(34):
        y = k * 5
        c = mix((138, 151, 238), (196, 206, 255), 0.5 + 0.5 * math.sin(k * 0.25)) if lit else (30, 24, 50)
        d.rectangle([4 * 3, y * 3 + 3, (w - 4) * 3, (y + 4) * 3], fill=rgba(c))
    return down(im, w, h)


def cover_strip(high, frames=33):
    """The dark half of the BANDWIDTH window: from the top down to HIGH, or from the bottom up to LOW."""
    w, h = BW[2], BW[3]
    off = window_bars(False)
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for i in range(frames):
        y = round((1 - i / (frames - 1)) * h)
        if high and y > 0:
            strip.paste(off.crop((0, 0, w, y)), (0, i * h))
        elif not high and y < h:
            strip.paste(off.crop((0, y, w, h)), (0, i * h + y))
    return strip


def bar_strip(frames=26):
    _, w, h = BAR
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for i in range(frames):
        im = Image.new("RGBA", (w * 3, h * 3), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for k in range(23):
            on = k < i * 23 / (frames - 1)
            y = h - 4 * (k + 1)
            d.rectangle([0, y * 3, w * 3, (y + 3) * 3 - 1], fill=rgba(mix((132, 146, 240), (214, 220, 255), k / 22) if on else (28, 24, 48)))
        strip.paste(down(im, w, h), (0, i * h))
    return strip


def shape_value(s, x):
    t = x - math.floor(x)

    def dice(n):
        return (math.sin(n * 12.9898 + 4.1) * 43758.5453) % 1
    n = math.floor(2 * x)
    g = 0.5 - 0.5 * math.cos(math.pi * (2 * x - n))
    return (0.5 + 0.5 * math.sin(2 * math.pi * t), 1 - abs(2 * t - 1), float(t < 0.5), 1 - t, t, dice(n), dice(n) + g * (dice(n + 1) - dice(n)),
            0.5 - 0.5 * math.sin(2 * math.pi * t), abs(2 * t - 1), float(t >= 0.5))[s]


SHAPE_W, SHAPE_H = 108, 96


def shape_strip():
    w, h, k = SHAPE_W, SHAPE_H, 3
    strip = Image.new("RGBA", (w, h * 10), (0, 0, 0, 0))
    for s in range(10):
        im = Image.new("RGB", (w * k, h * k), LCD)                       # RGB: only then does drawing blend
        d = ImageDraw.Draw(im, "RGBA")
        for t in (0.25, 0.5, 0.75):
            d.line([(w * k * t, 0), (w * k * t, h * k)], fill=(42, 42, 66, 255), width=k)
        d.line([(0, h * k / 2), (w * k, h * k / 2)], fill=(42, 42, 66, 255), width=k)
        pts = [(6 * k + (w - 12) * k * i / 400, (h - 16) * k - shape_value(s, i / 200 * 0.9999) * (h - 32) * k) for i in range(401)]
        d.line(pts, fill=rgba(LAV, 70), width=7 * k, joint="curve")
        d.line(pts, fill=rgba(mix(LAV, (255, 255, 255), 0.35)), width=int(2.6 * k), joint="curve")
        d.polygon([(0, 0), (w * k * 0.5, 0), (w * k * 0.2, h * k), (0, h * k)], fill=(255, 255, 255, 10))
        strip.paste(down(im.convert("RGBA"), w, h), (0, s * h))
    return strip


def puck(size=44):
    k = 4
    im = Image.new("RGBA", (size * k, size * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = size * k / 2
    d.ellipse([c - 14 * k, c - 14 * k, c + 14 * k, c + 14 * k], fill=rgba(LAV, 150))
    im = im.filter(ImageFilter.GaussianBlur(4 * k))
    d = ImageDraw.Draw(im)
    d.ellipse([c - 9 * k, c - 9 * k, c + 9 * k, c + 9 * k], outline=(236, 240, 255, 255), width=int(2.2 * k))
    d.ellipse([c - 3 * k, c - 3 * k, c + 3 * k, c + 3 * k], fill=(255, 255, 255, 255))
    return down(im, size, size)


def grid_lines(p, box, n=6):
    x, y, w, h = box
    for i in range(1, n):
        p.line([(x + w * i / n, y + 2), (x + w * i / n, y + h - 2)], (58, 56, 92, 255), 0.8)
        p.line([(x + 2, y + h * i / n), (x + w - 2, y + h * i / n)], (58, 56, 92, 255), 0.8)
    p.line([(x, y + h), (x + w, y)], (46, 44, 74, 255), 0.8)
    p.line([(x, y), (x + w, y + h)], (46, 44, 74, 255), 0.8)


# ---- the pages ------------------------------------------------------------------------------------------------------------------
WIDE = ("Patch", "Type", "LFO1 Target", "LFO2 Target", "LFO1 Shape", "LFO2 Shape", "X Target", "Y Target")


def cell_print(p, param, cx, cy):
    p.text((cx, cy + DK / 2 + NAME_DY), NAMES.get(param, param.upper()), font(SEMI, 18 * S), rgba(PRINT), 1.0)
    y = cy + DK / 2 + VAL_DY
    bw = 140 if param in WIDE else 116
    p.glass((cx - bw / 2, y, bw, VAL_H), 4, bezel=1.6)
    beads(p, cx, cy, rad=34.0, r0=0.9, r1=1.7)


def draw_panel():
    p = Plate(BG)
    backdrop(p)
    p.shadow((FX, FY, FW, FH), 12, 6, 0, 3, 200)
    p.metal((FX, FY, FW, FH), 12, ANOD, top=0.46, bot=0.24, sheen=0.04, grain_amt=0.012, chamfer=2.0, bevel=0.36)
    body = (FX + 4, FY + 4, FW - 8, FH - 8)
    p.metal(body, 9, GOLD_M, seed=73, top=0.70, bot=0.50, sheen=0.085, grain_amt=0.034, chamfer=2.6, bevel=0.34, streak=110)
    # the raised gold waist between the side plates, as on the original
    poly_metal(p, ((252, 311), (484, 311), (494, 400), (504, 497), (232, 497), (242, 400)), 10, GOLD_M, seed=8, top=0.76, bot=0.58, sheen=0.07,
               grain_amt=0.030, chamfer=2.2, bevel=0.26, streak=110)
    for pts in (HEAD_L, HEAD_R):
        poly_module(p, pts, 7)
    for pts in PLATES.values():
        poly_module(p, pts)
    # --- the badge, the crest ------------------------------------------------------------------------------------------------
    g = gc_mark.greasy(GREASY_H * S)                                        # our hand-lettered "Greasy" (tools/gc_mark.py)
    pf = font(BLACK, 37 * S)
    pb = pf.getbbox("Phatz")
    hx0, hy0, hx1, hy1 = HEAD_L[0][0], HEAD_L[0][1], HEAD_L[1][0], HEAD_L[2][1]
    gx = hx0 + ((hx1 - hx0) - (g.width / S + 8 + (pb[2] - pb[0]) * 0.98 / S)) / 2            # the pair, centred on the plate
    gold_badge(p, g, int(gx * S), int((hy0 + (hy1 - hy0) / 2 - 2) * S - g.height / 2), drop=1.2, edge=0.6)
    e = stretched(p, gx + g.width / S + 8, 37, "Phatz", pf, 0.98, None, metal=True)
    p.text((e, 63), "REV GC-73", mont(11 * S, 600), rgba(PRINT, 220), 0.6, "r")
    m = gc_mark.mask(MARK_W * S)                                            # the Greasy.wtf mark, whole, on the right plate
    gold_badge(p, m, int((HEAD_R[0][0] + (HEAD_R[1][0] - HEAD_R[0][0] - MARK_W) / 2 + 4) * S), int((44 - m.height / S / 2) * S), drop=1.2, edge=0.6)
    # --- BP FILTER -------------------------------------------------------------------------------------------------------------
    for par, cx in FADERS:
        p.metal((cx - 4, FD_Y + 2, 8, FD_H - 4), 4, ANOD, top=0.14, bot=0.14, sheen=0, grain_amt=0, chamfer=2, bevel=0.5, sign=-1)
        for side in (-1, 1):
            for k in range(12):
                stamp(p, tile("dome", 2.6 if k % 3 else 3.6), cx + side * 25, FD_Y + FD_CAP / 2 + k * (FD_H - FD_CAP) / 11)
        p.text((cx, 313), par.upper(), mont(13 * S, 600), rgba(PRINT), 0.6)
    p.glass(BW, 3, bezel=3)
    p.im.paste(window_bars(True).resize((BW[2] * S, BW[3] * S), Image.LANCZOS), (BW[0] * S, BW[1] * S))
    p.text((131, 313), "BANDWIDTH", mont(11 * S, 600), rgba(PRINT), 0.0)
    p.text((131, 362), "LINK", mont(13 * S, 600), rgba(PRINT), 0.6)
    # --- the display -----------------------------------------------------------------------------------------------------------
    p.glass(GLASS, 5, bezel=5)
    x, y, w, h = PAD
    p.d().rectangle([(x - 1) * S, (y - 1) * S, (x + w + 1) * S, (y + h + 1) * S], fill=(44, 42, 78, 255))
    p.d().rectangle([x * S, y * S, (x + w) * S, (y + h) * S], fill=(11, 10, 24, 255))
    grid_lines(p, PAD)
    p.line([(260, 117), (476, 117)], rgba(LAV, 90), 0.8)
    for _, bx, cap in BARS:
        p.text((bx + 14, 229), cap, font(SEMI, 14 * S), rgba(LAV), 0.6)
    for (_, ry), ax in zip(XY_ROWS, "XY"):
        p.d().rounded_rectangle([260 * S, ry * S, 476 * S, (ry + 24) * S], radius=3 * S, fill=(26, 24, 48, 255))
        p.text((272, ry + 12), ax, mont(13 * S, 800), rgba(PTR), 0)
        caret(p.d(), 464 * S, (ry + 12) * S, 6 * S, rgba(LAV))
    # --- the LFO -----------------------------------------------------------------------------------------------------------------
    engraved(p, (314, 327), "LFO", 17, 800, 1.2, "l")
    for cap, ry in LFO_ROWS:
        p.glass((262, ry, 214, 26), 3, bezel=2.4)
        caret(p.d(), 463 * S, (ry + 13) * S, 6 * S, rgba(LAV))
        engraved(p, (369, ry + 34), cap.upper(), 11, 700, 0.8)
    for cx, cap in ((292, "DEPTH"), (444, "RATE")):
        beads(p, cx, 452, rad=26, r0=1.2, r1=3.0)
        engraved(p, (cx, 488), cap, 12.5)
    engraved(p, (368, 476), "SYNC", 12.5)
    # --- titles, knobs -------------------------------------------------------------------------------------------------------------
    for s, x, cy in TITLES:
        stretched(p, x, cy, s, mont((14 if cy > 500 else 16) * S, 900), 0.87 if s == "Compressor" else 0.95 if s == "Magic EQ" else 1.10, (PTR, GOLD), 1)
    for _, cx, cy, sz, cap in FACE:
        beads(p, cx, cy, rad=28 if sz == "f" else 23, r0=1.3, r1=3.3 if sz == "f" else 2.8)
        p.text((cx, cy + (35 if sz == "f" else 33)), cap, mont(12.5 * S, 600), rgba(PRINT), 0.3)
    p.glass(TYPE_ROW, 3, bezel=2.4)
    caret(p.d(), 693 * S, 329 * S, 6 * S, rgba(LAV))
    draw_deck(p)
    return p.out()


def draw_deck(p):
    box = (DX0, DY0, DX1 - DX0, DY1 - DY0)
    p.shadow(box, 12, 6, 0, 3, 200)
    p.metal(box, 12, GOLD_M, seed=74, top=0.72, bot=0.50, sheen=0.08, grain_amt=0.030, chamfer=2.0, bevel=0.34, streak=110)
    module(p, (DX0 + 10, DY0 + 10, DX1 - DX0 - 20, DY1 - DY0 - 20), 7)
    for (title, params), cx in zip(COLS, COL_CX):
        p.text((cx, 38), title, mont(17 * S, 800), rgba(PTR), 2.0)
        for par, cy in zip(params, ROW_CY):
            cell_print(p, par, cx, cy)


def sheet(seed):
    p = Plate(BG)
    backdrop(p)
    box = (6, 6, W - 12, HT - 12)
    p.shadow(box, 12, 6, 0, 3, 200)
    p.metal(box, 12, GOLD_M, seed=seed, top=0.72, bot=0.50, sheen=0.08, grain_amt=0.034, chamfer=2.4, bevel=0.34, streak=110)
    return p


def columns_print(p, cols):
    for cx, params in cols:
        for par, cy in zip(params, ROW_CY):
            if not par.endswith(" Phat"):
                cell_print(p, par, cx, cy)


def draw_mod():
    p = sheet(75)
    for b in MOD_BOX:
        module(p, b, 9)
    for cx, s in ((34, "LFO 1"), (330, "LFO 2")):
        p.text((cx, 42), s, mont(19 * S, 800), rgba(PTR), 1.4, "l")
    p.text((692, 42), "ENVELOPE", mont(17 * S, 800), rgba(PTR), 1.0)
    p.text((798, 42), "X/Y PAD", mont(19 * S, 800), rgba(PTR), 1.4, "l")
    columns_print(p, MOD_COLS)
    for x in (183, 479):
        p.glass((x, 136, SHAPE_W, SHAPE_H), 4)
    p.glass(BIGPAD, 5, bezel=4)
    grid_lines(p, BIGPAD, 8)
    p.text((BIGPAD[0] + BIGPAD[2] / 2, 588), "EACH AXIS TURNS THE KNOB IT POINTS AT", font(MED, 15 * S), rgba(DIM), 0.5)
    return p.out()


def draw_rack():
    p = sheet(76)
    module(p, (20, 20, 672, 588), 9)
    module(p, (704, 20, 556, 588), 9)
    for (cx, _), s in zip(RACK_COLS, ("BP FILTER", "FLANGER + EQ", "COMP + PHAT", "OURS")):
        p.text((cx, 42), s, mont(15 * S, 800), rgba(PTR if s != "OURS" else LAV), 0.8)
    columns_print(p, RACK_COLS)
    p.text((728, 42), "THE CHAIN", mont(17 * S, 800), rgba(PTR), 1.4, "l")
    x = 750
    p.line([(x, 78), (x, 540)], rgba(GOLD), 3)
    for k in range(6):
        y = 100 + k * 72
        stamp(p, tile("dome", 7.0), x, y)
        p.line([(x, y), (788, y)], rgba(GOLD), 3)
    caret(p.d(), x * S, 544 * S, 11 * S, rgba(GOLD_HI))
    p.text((x, 566), "OUT", font(SEMI, 17 * S), rgba(PRINT), 1.0)
    for y, a, b in ((100, "WHAT IT CUTS CAN COME", "BACK WITH BR MIX"), (172, "TUBE, MECH, CRUSH, EXCITE:", "IN THAT ORDER"),
                    (244, "33 TYPES, AN ENVELOPE,", "A DRY / WET MIX"), (316, "SLOW AND WIDE,", "OR A FAST WOBBLE"),
                    (388, "ONE TUNED LOW BAND", "AND A BIT OF AIR"), (460, "LIMITS GENTLY;", "PHAT: FASTER, FATTER")):
        p.text((1054, y - 9), a, font(MED, 16 * S), rgba(DIM), 0.3, "l")
        p.text((1054, y + 11), b, font(MED, 16 * S), rgba(DIM), 0.3, "l")
    return p.out()


def draw_patch():
    p = sheet(77)
    module(p, (20, 20, 1012, 588), 9)
    module(p, (1044, 20, 208, 588), 9)
    p.glass(PWIN)
    for c in range(4):
        for r in range(8):
            x, y = GX + c * GDX, GY + r * GDY
            p.metal((x, y, GW, GH), 7, ANOD, top=0.22, bot=0.18, sheen=0, grain_amt=0.008, chamfer=1.5, bevel=0.30, sign=-1)
    for par, cy in zip(PATCH_COL, ROW_CY):
        cell_print(p, par, PCOL_CX, cy)
    return p.out()


# ---- widgets: one table for the TUI and the previews ----------------------------------------------------------------------
def btn(param, x, y, w, h, img, idx=1, n=1, **kw):
    return dict(kind="button", param=param, x=int(round(x)), y=int(round(y)), w=w, h=h, img=img, idx=idx, n=n, **kw)


def small_btn(param, cx, cy, img, w=40, h=24, **kw):
    return btn(param, cx - w / 2 - ONPAD, cy - h / 2 - ONPAD, w + 2 * ONPAD, h + 2 * ONPAD, img, **kw)


def open_btn(which, x, y, w, h, img, **kw):
    """A key (clear, over a value window, or drawn) that opens a pick-list."""
    return btn("Open List", x, y, w, h, img, LISTS.index(which) + 1, len(LISTS) + 1, **kw)


def val(param, x, y, w, h, size, **kw):
    return dict(kind="value", param=param, x=x, y=y, w=w, h=h, size=size, **kw)


def cell(param, cx, cy, col):
    return dict(kind="knob", param=param, x=cx - CELL_W // 2, y=cy - DK // 2, w=CELL_W, h=DK + VAL_DY + VAL_H, col=col)


def face(param, cx, cy, sz="f", **kw):
    n = KN if sz == "f" else SN
    return dict(kind="face", param=param, x=cx - n // 2, y=cy - n // 2, w=n, h=n, strip="knob_face.png" if sz == "f" else "knob_small.png", frames=127, **kw)


def image(param, x, y, w, h, strip, frames):
    return dict(kind="image", param=param, x=x, y=y, w=w, h=h, strip=strip, frames=frames)


def lists():
    return [dict(kind="list", param="Open List", idx=k + 1, x=0, y=0, w=W, h=HT, vis=("Open List", k + 1)) for k in range(len(LISTS))]


def panel_widgets():
    wg = [image("High", *BW, "cover_high.png", 33), image("Low", *BW, "cover_low.png", 33)]
    wg += [small_btn(n, x, y, "key_on") for n, x, y in ON_KEYS] + [small_btn(n, x, y, "key_p", 26) for n, x, y in PKEYS]
    wg += [face(par, cx, cy, sz) for par, cx, cy, sz, _ in FACE]
    wg += [dict(kind="fader", param=par, x=cx - FD_W // 2, y=FD_Y, w=FD_W, h=FD_H, strip="fader.png", frames=91) for par, cx in FADERS]
    wg += [image(par, x, *BAR, "bar.png", 26) for par, x, _ in BARS]
    wg.append(val("Patch", 258, 88, 220, 27, 21))
    wg.append(dict(kind="xypad", param="Pad X", x=PAD[0], y=PAD[1], w=PAD[2], h=PAD[3]))
    for par, y in XY_ROWS:
        wg += [val(par, 284, y, 168, 24, 18), open_btn(par, 260, y, 216, 24, "clear_lcd")]
    wg += [btn("Patch Prev", 252, 20, 38, 46, "key_prev"), btn("Randomize", 293, 20, 150, 46, "key_rand"), btn("Patch Next", 446, 20, 38, 46, "key_next")]
    wg += [small_btn("LFO View", 415, 327, "view_1", 32, idx=0, n=2), small_btn("LFO View", 459, 327, "view_2", 32, idx=1, n=2)]
    for k in (0, 1):
        v, lfo = dict(vis=("LFO View", k)), "LFO%d " % (k + 1)
        wg.append(small_btn(lfo + "On", 282, 327, "key_on", **v))
        for s, y in LFO_ROWS:
            wg += [val(lfo + s, 270, y, 180, 26, 19, **v), open_btn(lfo + s, 262, y, 214, 26, "clear_lfo", **v)]
        wg += [face(lfo + "Depth", 292, 452, **v), face(lfo + "Rate", 444, 452, **v), small_btn(lfo + "Sync", 368, 452, "key_on", **v)]
    x, y, w, h = TYPE_ROW
    wg += [val("Type", x + 8, y, w - 34, h, 19), open_btn("Type", x, y, w, h, "clear_type")]
    for c, ((_, params), cx) in enumerate(zip(COLS, COL_CX)):
        wg += [cell(par, cx, cy, c) for par, cy in zip(params, ROW_CY)]
    return wg + lists()


def mod_widgets():
    wg = []
    for c, (cx, params) in enumerate(MOD_COLS):
        wg += [cell(par, cx, cy, c) for par, cy in zip(params, ROW_CY)]
    for x, lfo in ((183, "LFO1 "), (479, "LFO2 ")):
        wg += [btn(lfo + "On", x, 70, SHAPE_W, 54, "mod_on"), image(lfo + "Shape", x, 136, SHAPE_W, SHAPE_H, "shape.png", 10),
               open_btn(lfo + "Target", x, 252, SHAPE_W, 60, "pick_target"), open_btn(lfo + "Shape", x, 324, SHAPE_W, 60, "pick_shape"),
               btn(lfo + "Sync", x, 486, SHAPE_W, 60, "mod_sync")]
    x, y, w, h = BIGPAD
    wg.append(dict(kind="xypad", param="Pad X", x=x, y=y, w=w, h=h))
    wg += [open_btn("X Target", x, 514, 138, 54, "pick_x"), open_btn("Y Target", x + 146, 514, 138, 54, "pick_y")]
    wg.append(open_btn("Type", 1094, 26, 152, 38, "pick_type"))
    return wg + lists()


def rack_widgets():
    wg = []
    for c, (cx, params) in enumerate(RACK_COLS):
        for par, cy in zip(params, ROW_CY):
            w = cell(par, cx, cy, c)
            if par.endswith(" Phat"):
                w = btn(par, w["x"], w["y"], w["w"], w["h"], "deck_eq" if par[0] == "E" else "deck_comp", col=c)
            wg.append(w)
    for k, (par, _) in enumerate(CHAIN):
        wg.append(btn(par, 788, 100 + k * 72 - 34, 250, 68, "chain_%d" % k))
    wg += [btn("Link", 1054, 534, 184, 60, "rack_link"), btn("Master On", 788, 530, 250, 68, "chain_master")]
    return wg


def patch_widgets():
    wg = [dict(kind="shelf", param="Patch", idx=k, x=GX, y=GY, w=GDX * 4, h=GDY * 8, vis=("Shelf", k)) for k in range(len(CHOICES["Shelf"]))]
    for k in range(len(CHOICES["Shelf"])):
        wg.append(btn("Shelf", SHX + (k % 9) * SHDX, SHY + (k // 9) * SHDY, SHW, SHH, "shelf_%02d" % k, k, len(CHOICES["Shelf"])))
    x, y, w, h = PWIN
    wg.append(val("Patch", x + 6, y, w - 12, h, 26))
    wg += [btn("Patch Prev", x + w + 14, y, 74, h, "key_prev_l"), btn("Patch Next", x + w + 94, y, 74, h, "key_next_l"), btn("Randomize", x + w + 182, y, 240, h, "key_rand_l")]
    return wg + [cell(par, PCOL_CX, cy, 0) for par, cy in zip(PATCH_COL, ROW_CY)]


def qrects(widgets):
    out = []
    for c in sorted({w["col"] for w in widgets if "col" in w}):
        b = [w for w in widgets if w.get("col") == c]
        l, t = min(w["x"] for w in b) - QGAP, min(w["y"] for w in b) - QGAP
        r, m = max(w["x"] + w["w"] for w in b) + QGAP, max(w["y"] + w["h"] for w in b) + QGAP
        out.append("%d %d %d %d" % (l, t, r - l, m - t))
    return out


def check_touch(tab, widgets):
    """Every touch target on a tab must stand alone: of two that overlap, the later one swallows the earlier one's touches.
    Pictures, values and the pick-lists (meant to cover everything) are left out, so are two that never show together."""
    boxes = [w for w in widgets if w["kind"] not in ("image", "value", "list")]
    bad = []
    for i, a in enumerate(boxes):
        for b in boxes[i + 1:]:
            if "vis" in a and "vis" in b and a["vis"][0] == b["vis"][0] and a["vis"][1] != b["vis"][1]:
                continue
            if min(a["x"] + a["w"], b["x"] + b["w"]) > max(a["x"], b["x"]) and min(a["y"] + a["h"], b["y"] + b["h"]) > max(a["y"], b["y"]):
                bad.append("%s / %s" % (a["param"], b["param"]))
        if a["x"] < 0 or a["y"] < 0 or a["x"] + a["w"] > W or a["y"] + a["h"] > HT:
            bad.append("%s off the screen" % a["param"])
    if bad:
        sys.exit("make_skin: touch areas overlap on %s: %s" % (tab, "; ".join(bad)))


# ---- pick-lists and shelves ------------------------------------------------------------------------------------------------------
def list_cells(which):
    """Geometry of a pick-list: the panel's box and one box per choice. The 33 filter types go by family."""
    n = len(CHOICES[which])
    if which == "Type":
        cols = [list(range(a, a + 8)) for a in (0, 8, 16)] + [list(range(24, n))]
    else:
        tall = 7 if n > 10 else 5
        cols = [list(range(a, min(a + tall, n))) for a in range(0, n, tall)]
    rows = max(len(c) for c in cols)
    pw, ph = len(cols) * (LW + 8) + 24, rows * (LH + 5) + 62
    x0, y0 = (W - pw) // 2, (HT - ph) // 2
    cells = [None] * n
    for c, col in enumerate(cols):
        for r, i in enumerate(col):
            cells[i] = (x0 + 16 + c * (LW + 8), y0 + 50 + r * (LH + 5), LW, LH)
    return (x0, y0, pw, ph), cells


LIST_IMG = {"Type": "list_type", "LFO1 Target": "list_target", "LFO2 Target": "list_target", "LFO1 Shape": "list_shape", "LFO2 Shape": "list_shape",
            "X Target": "list_pad", "Y Target": "list_pad"}
LIST_TITLE = {"list_type": "MM FILTER TYPE", "list_target": "LFO TARGET", "list_shape": "LFO SHAPE", "list_pad": "X/Y PAD TARGET"}


def draw_list(which):
    (x0, y0, pw, ph), cells = list_cells(which)
    p = Plate((0, 0, 0))
    p.im = Image.new("RGBA", (pw * S, ph * S), (0, 0, 0, 0))
    p.metal((0, 0, pw, ph), 12, GOLD_M, seed=79, top=0.72, bot=0.52, sheen=0.08, grain_amt=0.03, chamfer=2.2, bevel=0.34, streak=110)
    p.metal((6, 6, pw - 12, ph - 12), 8, ANOD, top=0.44, bot=0.26, sheen=0.04, grain_amt=0.016, chamfer=1.5, bevel=0.3)
    p.text((24, 30), LIST_TITLE[LIST_IMG[which]], mont(18 * S, 800), rgba(PTR), 1.2, "l")
    p.text((pw - 24, 30), "TAP OUTSIDE TO CLOSE", font(MED, 14 * S), rgba(DIM), 0.6, "r")
    for (x, y, w, h), s in zip(cells, CHOICES[which]):
        x, y = x - x0, y - y0
        p.metal((x, y, w, h), 7, ANOD, top=0.60, bot=0.40, sheen=0.04, grain_amt=0.012, chamfer=1.5, bevel=0.30)
        p.text((x + w / 2, y + h / 2), s, font(SEMI, 22 * S), rgba(PRINT), 0.4)
    return down(p.im, pw, ph)


SHELF_OF = []


def shelf_items(k):
    """(patch index, x, y) inside the grid, column by column."""
    ids = [i for i, s in enumerate(SHELF_OF) if s == k]
    return [(i, (n // 8) * GDX, (n % 8) * GDY) for n, i in enumerate(ids)]


def cell_light(w, h):
    k = 3
    im = Image.new("RGBA", (w * k, h * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([k, k, w * k - k, h * k - k], radius=7 * k, fill=rgba((120, 136, 240), 92), outline=rgba((214, 222, 255)), width=int(2.2 * k))
    return down(im, w, h)


# ---- TUI.json / Q-Links.json -------------------------------------------------------------------------------------------------
def style(colour, height, just="horizontallyCentred verticallyCentred"):
    return obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(height)))),
               ("colour", argb(colour)), ("justification", just), ("case", "Original"))


def live(colour, height):
    return Obj([("version", 1), ("textStyle", style(colour, height)), ("type", "Value"), ("handleName", "Data")])


def fixed(s, colour, height):
    return Obj([("version", 1), ("textStyle", style(colour, height, "left verticallyCentred")), ("type", "Text"), ("handleName", "Data"), ("text", s)])


def focus(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", argb(LAV)),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)), "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


ACTS = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
        action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]


def rect(x, y, w, h):
    return "%d %d %d %d" % (x, y, w, h)


def def_name(w):
    k = w["kind"]
    if k == "knob":
        return "wide knob" if w["param"] in WIDE else "deck knob"
    if k == "face":
        return "face knob" if w["w"] == KN else "small knob"
    if k == "value":
        return "value %d %d %d" % (w["w"], w["h"], w["size"])
    return k if k == "fader" else "%s %d" % (k, w["idx"])


def definitions(widgets):
    ch = DK + VAL_DY + VAL_H

    def deck(width, size):
        return component_definition(ACTS, [focus(CELL_W, ch),
            entry("knob", "Knob", knob_filmstrip_data("knob_deck.png", 127), rect((CELL_W - DK) // 2, 0, DK, DK), "No", "Show", "Always"),
            entry("value", "Label", live(LAV, size), rect((CELL_W - width) // 2, DK + VAL_DY - 1, width, VAL_H), "No", "Show", "Always")], "00000000")
    defs = {"deck knob": deck(116, 19.0), "wide knob": deck(140, 17.0)}
    for w in widgets:
        k = def_name(w)
        if k in defs:
            continue
        b = rect(0, 0, w["w"], w["h"])
        if w["kind"] in ("face", "fader"):
            defs[k] = component_definition(ACTS, [focus(w["w"], w["h"]), entry("knob", "Knob",
                knob_filmstrip_data(w["strip"], w["frames"], "Vertical" if w["kind"] == "fader" else None), b, "No", "Show", "Always")], "00000000")
        elif w["kind"] == "value":
            defs[k] = component_definition(ACTS[:1], [entry("value", "Label", live(LAV, w["size"]), b, "No", "Show", "Always")], "00000000")
        elif w["kind"] == "list":
            which = LISTS[w["idx"] - 1]
            (x0, y0, pw, ph), cells = list_cells(which)
            n, close, img = len(cells), [("Data", H("Open List"))], LIST_IMG[which] + ".png"
            kids = [entry("close", "Button", button_data("dim.png", "dim.png", 0, len(LISTS) + 1), b, "No", "Show", "Always", remap=close),
                    entry("panel", "Button", button_data(img, img, 0, len(LISTS) + 1), rect(x0, y0, pw, ph), "No", "Show", "Always", remap=close)]
            kids += [entry(CHOICES[which][i], "Button", button_data("pick_on.png", "pick_off.png", i, n), rect(*c), "No", "Show", "Always",
                           remap=[("Data", H(which))]) for i, c in enumerate(cells)]
            defs[k] = component_definition([], kids, "00000000")
        elif w["kind"] == "shelf":
            kids = []
            for i, x, y in shelf_items(w["idx"]):
                kids += [entry("name %d" % i, "Label", fixed(CHOICES["Patch"][i], PRINT, 21.0), rect(x + 12, y, GW - 18, GH), "No", "Show", "Always"),
                         entry("patch %d" % i, "Button", button_data("cell_on.png", "cell_off.png", i, len(SHELF_OF)), rect(x, y, GW, GH), "No", "Show", "Always")]
            defs[k] = component_definition([], kids, "00000000")
    return defs


def children(widgets):
    out = []
    for w in widgets:
        p, k = w["param"], w["kind"]
        b = rect(w["x"], w["y"], w["w"], w["h"])
        remap = [("Data", H(p))]
        ref = obj(("version", 1), ("handleName", "Data"))
        inv = None
        if "vis" in w:
            q, i = w["vis"]
            inv = ["IndexedEnabling/%d/%d/%s" % (i, len(CHOICES[q]), H(q))]
        if k in ("knob", "face", "fader"):
            out.append(entry(p if k == "knob" else p + " face", def_name(w), ref, b, "Yes", "Hide", "Always", remap=remap, invalidating=inv))
        elif k in ("value", "list", "shelf"):
            out.append(entry("%s %s" % (p, def_name(w)), def_name(w), ref, b, "No", "Hide", "Always", remap=remap if k != "list" else [], invalidating=inv))
        elif k == "button":
            out.append(entry("%s %s %d" % (p, w["img"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                             b, "No", "Hide", "Always", remap=remap, invalidating=inv))
        elif k == "image":
            out.append(entry(p + " picture", "Image", obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", w["strip"]),
                                                          ("numFrames", w["frames"]), ("handleName", "Data")), b, "No", "Hide", "Always", remap=remap))
        elif k == "xypad":
            out.append(entry("XY pad", "XYPad", obj(("version", 1), ("xPositionHandle", H("Pad X")), ("yPositionHandle", H("Pad Y")), ("image", "puck.png")),
                             b, "No", "Hide", "Always"))
    return out


def pages():
    return (("PANEL", panel_widgets(), "bg_panel.png"), ("MOD", mod_widgets(), "bg_mod.png"), ("RACK", rack_widgets(), "bg_rack.png"),
            ("PATCH", patch_widgets(), "bg_patch.png"))


def build_tui():
    allw = [w for _, wg, _ in pages() for w in wg]
    defs = list(definitions([w for w in allw if w["kind"] in ("face", "fader", "value", "list", "shelf", "knob")]).items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), "ff141218")))
    bdefs, bch, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs = []
    for k, (name, ch, bg, rects) in enumerate([(n, children(wg), bg, qrects(wg)) for n, wg, bg in pages()] + [("BENT", bch, "bg_bent.png", brects)]):
        tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", k), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], ch, "ff141218", bg_image=bg)), ("qlinkBoundsData", rects)))
    rep = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    rep += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    return obj(("pageData", obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", rep), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))


def build_qlinks():
    def qmap(groups):
        m = {13 + c - 4 * r: P[p] for c, g in enumerate(groups) for r, p in enumerate(g)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))
    panel = [c[1] for c in COLS]
    groups = (panel, [c[1] for c in MOD_COLS], [c[1] for c in RACK_COLS], [PATCH_COL], bent_spec.qlink_columns(bent_spec.SPEC))
    maps = [obj(("Tab", k + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(g))) for k, g in enumerate(groups)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", maps))),
               ("Program Mode Q-Links", qmap(panel + [["LFO1 Depth", "LFO1 Rate", "Pad X", "Pad Y"]])))


# ---- previews ---------------------------------------------------------------------------------------------------------------------
DEMO = {"Level": (0.5, "+0.0 dB"), "Low": (0.35, "224 Hz"), "High": (0.86, "7.6 kHz"), "Low Res": (0.45, "45 %"), "High Res": (0.6, "60 %"),
        "BR Mix": (0.12, "12 %"), "Crush": (0.2, "13.4 bit"), "Mech": (0.28, "28 %"), "Tube": (0.62, "62 %"), "Excite": (0.35, "35 %"),
        "Type": (1, "LP Fat"), "Cutoff": (0.6, "1.3 kHz"), "Res": (0.45, "45 %"), "Attack": (0.3, "6.5 ms"), "Release": (0.5, "141 ms"),
        "Env": (0.4, "40 %"), "MMF Mix": (0.9, "90 %"), "Flg Amount": (0.5, "50 %"), "Flg Rate": (0.3, "0.41 Hz"), "EQ Amount": (0.55, "55 %"),
        "EQ Tune": (0.5, "90 Hz"), "Amount": (0.62, "62 %"), "Comp Release": (0.1, "250 ms"), "Volume": (0.7, "-4.6 dB"), "Mix": (1.0, "100 %"),
        "LFO1 Target": (13, "Cutoff"), "LFO1 Shape": (0, "Sine"), "LFO1 Depth": (0.45, "45 %"), "LFO1 Rate": (0.6875, "1/4"),
        "LFO2 Target": (22, "Volume"), "LFO2 Shape": (5, "Random"), "LFO2 Depth": (0.3, "30 %"), "LFO2 Rate": (0.78, "1/8"),
        "X Target": (13, "Cutoff"), "Y Target": (14, "Res"), "Pad X": (0.6, "60 %"), "Pad Y": (0.45, "45 %"), "Input": (0.5, "+0.0 dB"),
        "Low Keep": (0.0, "0 %"), "Width": (0.5, "100 %"), "LFO View": (0, ""), "Open List": (0, ""), "Shelf": (3, ""), "Patch": (0, ""),
        "BP On": (1, ""), "Dist On": (1, ""), "MMF On": (1, ""), "EQ On": (1, ""), "Comp On": (1, ""), "Master On": (1, ""), "Comp Phat": (1, ""),
        "LFO1 On": (1, ""), "LFO1 Sync": (1, ""), "LFO2 Sync": (1, "")}


def preview(bg, widgets, assets, frames, demo):
    im = bg.copy()
    d = ImageDraw.Draw(im)

    def put_text(x, y, w, h, t, size, col=LAV, left=False):
        while text_w(t, font(SEMI, size)) > w - 4:
            size -= 1
        text(d, (x if left else x + w / 2, y + h / 2), t, font(SEMI, size), rgba(col), 0, "l" if left else "m")

    def put_strip(w, name, n, v, dx=0):
        s = assets[name]
        h = s.height // n
        k = int(round(v * (n - 1)))
        im.alpha_composite(s.crop((0, k * h, s.width, (k + 1) * h)), (w["x"] + dx, w["y"]))

    def put_button(x, y, img, param, idx, n):
        v = demo.get(param, (0, ""))[0]
        on = int(v) == idx if n > 1 else v >= 0.5
        im.alpha_composite(assets[img + ("_on.png" if on else "_off.png")], (int(x), int(y)))
    for w in widgets:
        if "vis" in w and int(demo.get(w["vis"][0], (0, ""))[0]) != w["vis"][1]:
            continue
        p, k = w["param"], w["kind"]
        v, t = demo.get(p, (0, ""))
        if p in CHOICES:
            v = v / max(1, len(CHOICES[p]) - 1)
        if k == "knob":
            put_strip(w, "knob_deck.png", 127, v, (CELL_W - DK) // 2)
            put_text(w["x"] + 6, w["y"] + DK + VAL_DY, CELL_W - 12, VAL_H, t, 18)
        elif k in ("face", "fader", "image"):
            put_strip(w, w["strip"], w["frames"], v)
        elif k == "value":
            put_text(w["x"], w["y"], w["w"], w["h"], t, w["size"])
        elif k == "xypad":
            x, y = w["x"] + demo["Pad X"][0] * w["w"], w["y"] + (1 - demo["Pad Y"][0]) * w["h"]
            im.alpha_composite(assets["puck.png"], (int(x) - 22, int(y) - 22))
        elif k == "button":
            put_button(w["x"], w["y"], w["img"], p, w["idx"], w["n"])
        elif k == "shelf":
            for i, x, y in shelf_items(w["idx"]):
                put_text(w["x"] + x + 12, w["y"] + y, GW - 18, GH, CHOICES["Patch"][i], 20, PRINT, True)
                put_button(w["x"] + x, w["y"] + y, "cell", "Patch", i, len(SHELF_OF))
        elif k == "list":
            which = LISTS[w["idx"] - 1]
            (x0, y0, _, _), cells = list_cells(which)
            im.alpha_composite(assets["dim.png"])
            im.alpha_composite(assets[LIST_IMG[which] + ".png"], (x0, y0))
            for i, c in enumerate(cells):
                put_button(c[0], c[1], "pick", which, i, len(cells))
    if frames:
        for q in qrects(widgets):
            x, y, w, h = map(int, q.split())
            d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(path):
    with open(path, encoding="utf-8") as f:
        dump = json.load(f)
    params = dump["params"]
    names = [q["name"] for q in params]
    if names != PARAMS:
        for i, (a, b) in enumerate(zip(names, PARAMS)):
            if a != b:
                sys.exit('make_skin: parameter %d is "%s", the skin expects "%s"' % (i, a, b))
        sys.exit("make_skin: the plugin has %d parameters, the skin expects %d" % (len(names), len(PARAMS)))
    for q in params:
        if q["name"] in CHOICE_NAMES:
            CHOICES[q["name"]] = q["choices"]
        elif q["name"] in CHOICES and q["choices"] != CHOICES[q["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (q["name"], q["choices"]))
    CHOICES["Patch"] = dump["programs"]                             # the dump cannot list a choice this long
    # which shelf each patch sits on: our own first, then the generated table
    with open(os.path.join(HERE, "..", "src", "phatz_factory.h"), encoding="utf-8") as f:
        rows = [ln.split('", ')[1].split(",")[0] for ln in f if ln.startswith('    { "')]
    SHELF_OF[:] = [0] * (len(CHOICES["Patch"]) - len(rows)) + [int(r) for r in rows]
    if CHOICES["Open List"][1:] != list(LISTS) or max(SHELF_OF.count(k) for k in range(len(CHOICES["Shelf"]))) > 32:
        sys.exit("make_skin: pick-lists or shelves do not match the plugin")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    check_params(a.params)
    for name, wg, _ in pages():
        check_touch(name, wg)
    shutil.rmtree(a.out, ignore_errors=True)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    save("knob_face.png", knob_strip(KN, KR))
    save("knob_small.png", knob_strip(SN, SR))
    save("knob_deck.png", knob_strip(DK, 28))
    save("fader.png", fader_strip())
    save("cover_high.png", cover_strip(True))
    save("cover_low.png", cover_strip(False))
    save("bar.png", bar_strip())
    save("shape.png", shape_strip())
    save("puck.png", puck())
    save("dim.png", Image.new("RGBA", (W, HT), (4, 3, 10, 176)))
    for which in ("Type", "LFO1 Target", "LFO1 Shape", "X Target"):
        save(LIST_IMG[which] + ".png", draw_list(which))
    by_img = {w["img"]: w for _, wg, _ in pages() for w in wg if w["kind"] == "button"}

    def size(n):
        return by_img[n]["w"], by_img[n]["h"]
    for on in (False, True):
        e = "_on.png" if on else "_off.png"
        save("key_on" + e, small_key("ON", on))
        save("key_p" + e, small_key("P", on, 26, size=14))
        save("view_1" + e, small_key("1", on, 32, size=14))
        save("view_2" + e, small_key("2", on, 32, size=14))
        save("deck_eq" + e, deck_switch("EQ PHAT", on, "LOW BOOST", "PLAIN"))
        save("deck_comp" + e, deck_switch("COMP PHAT", on, "FAST + FAT", "SMOOTH"))
        for img in ("clear_lcd", "clear_lfo", "clear_type"):
            save(img + e, Image.new("RGBA", size(img), (0, 0, 0, 0)))
        save("mod_on" + e, legend_key(*size("mod_on"), "LFO ON" if on else "LFO OFF", 18, on))
        save("mod_sync" + e, legend_key(*size("mod_sync"), "SYNC" if on else "FREE", 18, on))
        for img, s in (("pick_target", "TARGET"), ("pick_shape", "SHAPE"), ("pick_x", "X TARGET"), ("pick_y", "Y TARGET"), ("pick_type", "FILTER TYPE")):
            save(img + e, gold_key(*size(img), s, 15, on))
        for k, (_, s) in enumerate(CHAIN):
            save("chain_%d%s" % (k, e), chain_key(s, on))
        save("chain_master" + e, chain_key("MASTER", on))
        save("rack_link" + e, legend_key(*size("rack_link"), "BP LINK ON" if on else "BP LINK OFF", 17, on))
        for k, s in enumerate(CHOICES["Shelf"]):
            save("shelf_%02d%s" % (k, e), legend_key(SHW, SHH, s, 16, on))
        for img, label, arrow in (("key_prev", "", -1), ("key_next", "", 1), ("key_prev_l", "", -1), ("key_next_l", "", 1),
                                  ("key_rand", "RANDOMIZE", 0), ("key_rand_l", "RANDOMIZE", 0)):
            save(img + e, gold_key(*size(img), label, 15 if img == "key_rand" else 18, on, arrow))
    save("pick_on.png", cell_light(LW, LH))
    save("pick_off.png", Image.new("RGBA", (LW, LH), (0, 0, 0, 0)))
    save("cell_on.png", cell_light(GW, GH))
    save("cell_off.png", Image.new("RGBA", (GW, GH), (0, 0, 0, 0)))
    bgs = {"bg_panel.png": draw_panel(), "bg_mod.png": draw_mod(), "bg_rack.png": draw_rack(), "bg_patch.png": draw_patch(),
           "bg_bent.png": bent_board.render_page(bent_spec.SPEC)}
    for n, im in bgs.items():
        im.convert("RGB").save(os.path.join(a.out, n), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    for n, o in (("TUI.json", build_tui()), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, n), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(o) + "\n")
    if a.preview:
        shutil.rmtree(a.preview, ignore_errors=True)
        os.makedirs(a.preview)
        bad = CHOICES["Patch"].index("BigBadBeat")
        demo = dict(DEMO, Patch=(bad, "BigBadBeat"), Shelf=(SHELF_OF[bad], ""))
        for name, wg, bg in pages():
            for fr, sfx in ((True, ""), (False, " (clean)")):
                preview(bgs[bg], wg, assets, fr, demo).convert("RGB").save(os.path.join(a.preview, "Phatz - %s%s.png" % (name, sfx)))
        for k in (1, 2, 3, 6):
            preview(bgs["bg_panel.png"], panel_widgets(), assets, False, dict(demo, **{"Open List": (k, "")})).convert("RGB").save(
                os.path.join(a.preview, "Phatz - list %s.png" % LISTS[k - 1]))
        bent_board.page_with_widgets(bgs["bg_bent.png"].convert("RGBA"), bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Phatz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out)) / 1024
    print("make_skin: %d files, %.1f KB, %.0f MB of pictures decoded" % (
        len(os.listdir(a.out)), total, sum(i.width * i.height * 4 for i in list(assets.values()) + list(bgs.values())) / 1e6))


if __name__ == "__main__":
    main()
