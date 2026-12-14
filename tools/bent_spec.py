"""bent_spec.py - Phatz's BENT page: the big box's board after a circuit bender got to it (drawn by tools/bent_board.py,
the family's shared board; this file only says what is on Phatz's board).

The board: the clock that runs the LFOs (Y1, U1), the crusher's converter (U2), the filter (U3), the flanger's bucket
brigade (U4), the compressor (U5), the supply (C9) and the jumpers between the modules. The bends:
  DRUNK   a wet finger on the clock crystal (Y1)                  -> the LFOs stumble, the cutoff wanders along
  STUCK   two data lines of the converter soldered high (U2)     -> a hard digital buzz that rides on the sound
  GROWL   the filter's output wired to its own volume (U3)        -> it chews on itself
  REGEN   the flanger's feedback trimmer past its stop (VR1, U4)  -> a ringing pipe, flanger on or off
  GULP    the compressor listens to its own past (U5)             -> it swallows, lets go, swallows again
  DROOP   a supply capacitor that has given up (C9)               -> every loud moment pulls the rails down
  CHAIN   jumpers between the modules (JP1)                       -> Stock / Reverse / EQ 1st
  BEND    the toggle that switches all of it in (down = the stock box)
Heather solder mask, a hippo in the copper, REV GC-73.

Q-Links in COLUMNS (the house direction): left column (bank 1) Drunk, Stuck, Growl, Regen; right column (bank 2)
Gulp, Droop, Chain, BEND. The layout, the mask and the hippo are registered here at import, so bent_board.py stays
identical to MoodRing's master.
"""

import bent_board as bb

bb.MASKS.setdefault("heather", dict(sub=(52, 44, 58), pour=(112, 98, 122), hi=(130, 115, 141), hi2=(158, 141, 170),
                                    hatch=(142, 126, 153), panel=(25, 21, 29), line=(242, 236, 244),
                                    dim=(220, 210, 226), edge=(37, 31, 43), bevel=(136, 120, 148)))

_mascot_mask = bb.mascot_mask


def _hippo_mask(kind, x, y, s=1.0):
    """A well-fed hippo in profile, carrying a crate of records, in the copper pour."""
    if kind != "hippo":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        a, b = T(cx - rx, cy - ry), T(cx + rx, cy + ry)
        d.ellipse([bb.P(a[0]), bb.P(a[1]), bb.P(b[0]), bb.P(b[1])], fill=fill)

    def box(x0, y0, x1, y1, r, fill=255):
        a, b = T(x0, y0), T(x1, y1)
        d.rounded_rectangle([bb.P(a[0]), bb.P(a[1]), bb.P(b[0]), bb.P(b[1])], radius=bb.P(r * s), fill=fill)

    ell(176, 118, 104, 62)                                              # the body
    ell(84, 100, 50, 44)                                                # the neck and the head
    box(4, 92, 92, 144, 24)                                             # the muzzle
    for lx in (104, 142, 206, 244):                                     # four short legs
        box(lx, 150, lx + 32, 206, 9)
        box(lx + 3, 199, lx + 29, 202, 1, 0)
    ell(88, 58, 12, 13)                                                 # ears
    ell(88, 60, 5, 6, 0)
    ell(66, 60, 9, 11)
    ell(68, 88, 5.5, 5.5, 0)                                            # the eye, the nostril
    ell(22, 104, 5, 3.5, 0)
    box(138, 22, 222, 62, 3)                                            # the crate on its back
    for yy in (33, 45):
        box(143, yy, 217, yy + 4, 1, 0)
    for k, (lean, up) in enumerate(((-4, 18), (0, 24), (5, 20))):
        bx = 146 + k * 25
        d.polygon(bb.pts([T(bx, 20), T(bx + lean, 20 - up), T(bx + 20 + lean, 21 - up), T(bx + 20, 20)]), fill=255)
    extras.append((bb.bezier(T(278, 100), T(296, 96), T(300, 112), T(292, 122), 10), 4.0))      # the tail
    dots.append((T(292, 124)[0], T(292, 124)[1], 4.5 * s))
    return m, extras, dots


bb.mascot_mask = _hippo_mask

# ---- the two-column layout (registered into the shared board at import) --------------------------------------
COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
Y1 = (446, 66)           # clock crystal
U1 = (600, 76)           # LFO clock divider
U2 = (478, 214)          # the crusher's converter
U3 = (484, 366)          # filter
U4 = (470, 508)          # bucket brigade
VR1 = (598, 520)         # feedback trimmer
U5 = (812, 92)           # compressor
C9 = (846, 246)          # supply capacitor
JMP = (760, 400)         # CHAIN jumpers


def parts(d, lyr):
    _ = lyr
    bb.electrolytic(d, Y1[0], Y1[1], 19, "")
    bb.silk_text(d, (Y1[0] + 24, Y1[1] - 36), "Y1 CLK", 13)
    bb.dip(d, U1[0], U1[1], 14, 128, 46, ["LFO", "DIVIDER"], print_size=14)
    bb.silk_text(d, (U1[0] + 74, U1[1] - 38), "U1", 14)
    bb.dip(d, U2[0], U2[1], 16, 140, 46, ["BIT CRUSHER", "DAC"], print_size=14)
    bb.silk_text(d, (U2[0] - 100, U2[1] - 40), "U2", 14)
    bb.dip(d, U3[0], U3[1], 14, 128, 46, ["MM FILTER", "33 WAYS"], print_size=14)
    bb.silk_text(d, (U3[0] - 96, U3[1] - 40), "U3", 14)
    bb.dip(d, U4[0], U4[1], 8, 104, 42, ["BBD", "FLANGER"], print_size=14)
    bb.silk_text(d, (U4[0] - 84, U4[1] - 38), "U4", 14)
    bb.trimpot(d, VR1[0], VR1[1], 34, 40)
    bb.silk_text(d, (VR1[0] - 24, VR1[1] - 40), "VR1 FB", 13)
    bb.dip(d, U5[0], U5[1], 8, 104, 42, ["VCA", "COMP"], print_size=14)
    bb.silk_text(d, (U5[0] + 66, U5[1] - 38), "U5", 14)
    bb.electrolytic(d, C9[0], C9[1], 30, "")
    bb.silk_text(d, (C9[0] - 22, C9[1] - 54), "C9 1000u", 13)
    for k in range(6):
        bb.silk_rect(d, (JMP[0] - 85 + k * 34 - 12, JMP[1] - 10, JMP[0] - 85 + k * 34 + 12, JMP[1] + 10), r=3)
    bb.silk_text(d, (JMP[0] - 96, JMP[1] - 32), "JP1", 13)
    bb.glass_diode(d, 716, 62, (214, 190, 140), (20, 20, 20))
    bb.silk_text(d, (704, 34), "D1", 13)


SPEC = dict(
    mask="heather",
    title="PHATZ",
    rev="REV GC-73",
    mascot=("hippo", 582, 160, 0.72),
    seed=73,
    top=[
        dict(kind="knob", param="Drunk", name="Drunk", pad_dx=LPAD, to=(Y1[0], Y1[1] + 22), path=bb.route_hv(lpad(0), (Y1[0], Y1[1] + 22))),
        dict(kind="knob", param="Stuck", name="Stuck", pad_dx=LPAD, to=(U2[0] - 40, U2[1] + 36), path=bb.route_hv(lpad(1), (U2[0] - 40, U2[1] + 36))),
        dict(kind="knob", param="Growl", name="Growl", pad_dx=LPAD, to=(U3[0] - 40, U3[1] + 36), path=bb.route_hv(lpad(2), (U3[0] - 40, U3[1] + 36))),
        dict(kind="knob", param="Regen", name="Regen", pad_dx=LPAD, to=(U4[0] - 30, U4[1] + 34), path=bb.route_hv(lpad(3), (U4[0] - 30, U4[1] + 34))),
    ],
    bottom=[
        dict(kind="knob", param="Gulp", name="Gulp", pad_dx=RPAD, to=(U5[0] + 30, U5[1] - 34), path=bb.route_hv(rpad(0), (U5[0] + 30, U5[1] - 34))),
        dict(kind="knob", param="Droop", name="Droop", pad_dx=RPAD, to=(C9[0] + 32, C9[1]), path=bb.route_hv(rpad(1), (C9[0] + 32, C9[1]))),
        dict(kind="seg", param="Chain", name="Chain", options=["Stock", "Reverse", "EQ 1st"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(Y1[0] + 22, Y1[1]), (U1[0] - 70, U1[1])],
        [(U1[0] + 70, U1[1]), (U5[0] - 56, U5[1])],
        [(U2[0] + 10, U2[1] + 36), (U2[0] + 10, U3[1] - 36)],
        [(U3[0] + 10, U3[1] + 36), (U3[0] + 10, U4[1] - 34)],
        [(U4[0] + 56, U4[1]), (VR1[0] - 24, VR1[1])],
        [(U5[0] + 10, U5[1] + 34), (U5[0] + 10, C9[1] - 20)],
        [(U3[0] + 70, U3[1] + 10), (JMP[0] - 98, JMP[1])],
        [(C9[0], C9[1] + 32), (C9[0], JMP[1] - 12)],
    ],
    parts=parts,
    tape=[],
    wires=[
        ((U3[0] + 48, U3[1] - 34), (600, 312), (380, 306), (U3[0] - 48, U3[1] - 34), (226, 60, 60)),       # GROWL: out to its own volume
        ((U2[0] + 44, U2[1] - 34), (560, 150), (500, 150), (U2[0] + 20, U2[1] - 34), (240, 200, 40)),      # STUCK: data line to supply
        ((U5[0] - 30, U5[1] + 34), (760, 190), (700, 170), (U5[0] - 46, U5[1] - 30), (60, 160, 236)),     # GULP: output to the detector
    ],
    leads=[],
    glue=[(C9[0], C9[1], 44, 34)],
    kapton=[(U4[0] + 4, U4[1] + 30, 70, 14, 6, 73)],
    sticker=(676, 470),
    notes=[
        (360, 30, "lick it", 20, -4),
        (352, 262, "soldered high", 20, -3),
        (576, 336, "eats itself", 20, 3),
        (640, 532, "past the stop", 20, -3),
        (650, 130, "late ears", 20, 4),
        (872, 290, "dead cap", 20, -4),
        (706, 424, "swap the boxes", 20, -2),
    ],
    arrows=[],
    skulls=[(900, 330, 10)],
    stars=[(352, 64), (880, 520)],
    tag=(352, 118),
    legend=(552, 564),
)

PRODUCT = "Phatz"
TABS = ["PANEL", "MOD", "RACK", "PATCH", "BENT"]
ACTIVE = 4
DEMO = {"Drunk": (0.4, "40 %"), "Stuck": (0.25, "25 %"), "Growl": (0.0, "Off"), "Regen": (0.35, "35 %"),
        "Gulp": (0.5, "50 %"), "Droop": (0.15, "15 %"), "Chain": (1, ""), "Bend": (1, "")}
