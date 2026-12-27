#!/usr/bin/env python3
"""Drawing and geometry of one effect: wheel, ring, dimple, SETTINGS screen, readout, card, and the two generated fonts.
Makes the art of the single plugins.

The unit file tools/units/<id>.json: file name = name in the code; id = host ID, never change it; title (on the panel), shortTitle, product (name in the DAW), palette (halo = ring and
hold glow; line = frame and card; softKey = the four keys under the LCD; key / keyInk = the right-hand column of the keypad), knobShown (the start
value, for the previews), readout ("widest" sets the width of its box, "shown" = the start value), rows / soft (LCD text of the previews),
extraKey (bottom left key: "+/-" for rows with a sign, "." for rows with a decimal; "greyed": true = drawn dark and without function),
card (type of effect, two lines about the sound). Checked against the module by tests/unit_test.cpp.
The version on the cards comes from project (... VERSION ...) in CMakeLists.txt.

Writes, for the unit file <name>.json:
  Resources/<name>/layout.json          geometry and interaction data the panel reads (wheel, halo, dimple, hotspots, LCD, keys, card)
  Resources/<name>/art/panel@2x.png     main panel: frame + title, halo track, wheel without the dimple
  Resources/<name>/art/dimple@2x.png    dimple sprite (lit from above: one sprite for every knob position)
  Resources/<name>/art/settings@2x.png  SETTINGS screen: frame + title, LCD with unlit cells, soft keys, keypad
  Resources/<name>/art/credits@2x.png   the card, with a margin for its shadow
  Source/rack/LcdFont.h, ReadoutFont.h   the two generated fonts, shared by all
  docs/build/<name>_*.png               full compositions to compare with the headless editor renders (not in the repository)
Drawn by the editor: lit halo, dimple, centre hover, hold glow, knob readout, LCD characters and highlighted row, pressed keys.
Usage: python3 tools/unit_art.py [name ...]   (default: all; needs cairocffi, numpy; fonts TeX Gyre Adventor and Montserrat)
"""
import glob, json, math, os, re, sys
import cairocffi as cairo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import painter as pt
from painter import PAL, W, H, hexc, FONT_ADV, FONT_LAB

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
UNITS = os.path.join(ROOT, "tools", "units")
KNOB = pt.WHEEL
R = 118
CX, CY = W / 2, 30 + (H - 30 - 16) / 2 + 4
LCD_COLS, LCD_ROWS, LCD_DOT = 20, 5, 1.4
KEYPAD = [list(row) for row in pt.KEYPAD]   # [["1","2","3","+1"], ..., ["+/-","0","DEL","ENT"]]; use_unit sets the last row's first key
KP_H = len(KEYPAD) * 38 - 12              # keypad height (keys 26, pitch 38)
# The editor reads these from layout.json.
INTERACTION = dict(holdMs=200, hotspotScreenPx=26, dragThreshold=3, dragPxFull=250, wheelStep=0.1, hoverAlpha=0.07, settingsFadeMs=120,
                   keyRepeat=dict(delayMs=400, intervalMs=65),   # +1 / -1 held in SETTINGS
                   holdGlow=dict(rScreenPx=30, layers=[[12, .10], [8, .16], [4, .35]]))
# knob readout: the text is centred in the box.
READOUT = dict(y=343, h=27, pad=10, radius=6, line=1.1, size=19, fill="#0c0c0d", ink="#f4f4f0", lingerMs=1000, fadeMs=150)
READOUT_CHARS = " %-0123456789<>ABDEFLNOPRSUVd"   # readout, and the button labels of Juice Factory
EXIT_MARGIN = 10                          # SETTINGS closes on a click outside the controls blocks + this margin
U = {}                                    # the unit being generated (tools/units/<id>.json)
ART = ""


def save(p, name):
    p.s.write_to_png(os.path.join(ART, name))

def blank(w=W, h=H):
    p = pt.Painter(w, h)
    p.x.set_operator(cairo.OPERATOR_CLEAR); p.x.paint(); p.x.set_operator(cairo.OPERATOR_OVER)
    return p

def use_unit(unit):
    """Make `unit` (a unit file) the one being drawn: its colours go into the painter's table."""
    global U
    U = unit
    pal = U["palette"]
    PAL.update(line=pal["line"], soft_key=pal["softKey"], halo=pal["halo"])
    KEYPAD[3][0] = U["extraKey"]["label"]

def keypad(p, x0, y0):
    pal, ink = U["palette"], p.c["keyink"]
    for r, row in enumerate(KEYPAD):
        for k, lab in enumerate(row):
            grey = (r, k) == (3, 0) and U["extraKey"].get("greyed")
            face, col = ("#55554f", "#77776f") if grey else ("#e9e7df", ink) if k < 3 else (pal["key"], pal["keyInk"])
            p.key(x0 + k * 68, y0 + r * 38, 54, 26, face, lab, col, 13 if len(lab) == 1 else 9, FONT_ADV, depth=4)

def panel(with_moving=False):
    value = U["knobShown"]
    p = pt.Painter(W, H); p.panel()
    p.titled(16, 30, W - 32, H - 46, U["title"])
    p.ring(CX, CY, R)
    if with_moving: p.ring(CX, CY, R, value)
    p.wheel(CX, CY, R)
    if with_moving:
        a = math.radians(-135 + 270 * value)
        cap_dimple(p, CX + R * KNOB["pos"] * math.sin(a), CY - R * KNOB["pos"] * math.cos(a), R * KNOB["size"])
    return p

def cap_dimple(p, fx, fy, fr):
    """Indicator cup (face 127 units): soft shadow, dark ring, diagonal-lit rim (same light as the
    wheel bevel), face lit from the lower left, soft sheen. No curved edge highlight."""
    c = p.x; k = fr / 127.0
    g = cairo.RadialGradient(fx, fy + 8 * k, fr * .6, fx, fy + 8 * k, fr * 1.35)
    g.add_color_stop_rgba(0, 0, 0, 0, .75); g.add_color_stop_rgba(1, 0, 0, 0, 0)
    c.arc(fx, fy + 8 * k, fr * 1.35, 0, 2 * math.pi); c.set_source(g); c.fill()
    c.arc(fx, fy, 145 * k, 0, 2 * math.pi); c.set_source_rgb(.02, .02, .02); c.fill_preserve()
    c.set_source_rgb(.47, .47, .47); c.set_line_width(3 * k); c.stroke()
    g = cairo.LinearGradient(fx - 137 * k, fy - 137 * k, fx + 137 * k, fy + 137 * k)
    for o, v in ((0, .67), (.2, .16), (.7, .02), (1, .47)): g.add_color_stop_rgb(o, v, v, v)
    c.arc(fx, fy, 137 * k, 0, 2 * math.pi); c.set_source(g); c.fill_preserve()
    c.set_source_rgb(.067, .067, .067); c.set_line_width(5 * k); c.stroke()
    g = cairo.RadialGradient(fx - .28 * fr, fy + .4 * fr, 0, fx - .28 * fr, fy + .4 * fr, 1.5 * fr)
    for o, v in ((0, .33), (.25, .16), (.72, .067), (1, .02)): g.add_color_stop_rgb(o, v, v, v)
    c.arc(fx, fy, fr, 0, 2 * math.pi); c.set_source(g); c.fill_preserve()
    c.set_source_rgba(.47, .47, .47, .5); c.set_line_width(2 * k); c.stroke()
    c.save(); c.translate(fx - 35 * k, fy + 48 * k); c.scale(55 * k, 34 * k)
    g = cairo.RadialGradient(0, 0, 0, 0, 0, 1.4); g.add_color_stop_rgba(0, .67, .67, .67, .17); g.add_color_stop_rgba(1, .67, .67, .67, 0)
    c.arc(0, 0, 1.4, 0, 2 * math.pi); c.set_source(g); c.fill(); c.restore()
    c.arc(fx, fy, 140 * k, 0, 2 * math.pi); c.set_source_rgba(.82, .82, .82, .12); c.set_line_width(2 * k); c.stroke()

def dimple_sprite():
    fr = R * KNOB["size"]; half = math.ceil(fr * 1.35 + 8 * fr / 127 + 2); n = 2 * half
    p = blank(n, n)
    cap_dimple(p, half, half, fr)
    return p, half

def lcd_geometry(y):
    cw = 6 * LCD_DOT * 1.18
    lcd_w = LCD_COLS * cw + 14
    return (W - lcd_w) / 2, y, lcd_w

def settings_screen(lines=None, invert=None, p=None):          # p: draw the controls only, onto this painter (Juice Factory)
    if p is None:
        p = pt.Painter(W, H); p.panel()
        p.titled(16, 26, W - 32, H - 42, "SETTINGS")
    lh = LCD_ROWS * 9 * LCD_DOT * 1.18 + 12
    y = 26 + (H - 42 - (lh + 16 + 34 + 26 + 146)) / 2
    lx, ly, lw = lcd_geometry(y)
    p.lcd(lx, ly, LCD_COLS, LCD_ROWS, lines or [""] * LCD_ROWS, dot=LCD_DOT, invert_row=invert, ink_centre=True)
    cw = 6 * LCD_DOT * 1.18; f = LCD_COLS // len(U["soft"]); kw, kh = 34, 28; ky = y + lh + 16
    soft = []
    for i, lab in enumerate(U["soft"]):
        kx = lx + 7 + (i + .5) * f * cw - kw / 2
        p.pushkey(kx, ky, kw, kh, PAL["soft_key"]); soft.append(dict(id=lab, x=kx, y=ky, w=kw, h=kh))
    x0, y0 = (W - pt.KP_W) / 2, y + lh + 76
    keypad(p, x0, y0)
    keys = [dict(id=lab, x=x0 + k * 68, y=y0 + r * 38, w=54, h=26) for r, row in enumerate(KEYPAD) for k, lab in enumerate(row)
            if not ((r, k) == (3, 0) and U["extraKey"].get("greyed"))]
    # controls area (stepped): LCD; soft keys joined to LCD and keypad; keypad; each with the margin
    m = EXIT_MARGIN; lcd_b = ly + lh + m; pad_t = y0 - m
    s_l, s_r = soft[0]["x"], soft[-1]["x"] + soft[-1]["w"]
    blocks = [dict(x=lx - m, y=ly - m, w=lw + 2 * m, h=lh + 2 * m),
              dict(x=s_l - m, y=lcd_b - 1, w=s_r - s_l + 2 * m, h=pad_t - lcd_b + 2),
              dict(x=x0 - m, y=pad_t, w=pt.KP_W + 2 * m, h=KP_H + 2 * m)]
    geo = dict(lcd=dict(x=lx, y=ly, cols=LCD_COLS, rows=LCD_ROWS, dot=LCD_DOT, w=lw, h=lh, inkOffset=LCD_DOT * 1.18 - LCD_DOT / 2),
               softkeys=soft, keypad=keys, titleHotspot=dict(x=W / 2 - 60, y=14, w=120, h=26),
               settingsControls=dict(margin=m, blocks=blocks))
    return p, geo

# ---------------------------------------------------------------- the card: after a click on the name
CARD = dict(w=304, h=238, margin=24, dim=.45)               # margin: room for the glow and the shadow; dim: how much darker what lies behind gets
CARD_SINGLE = dict(CARD, h=320)                             # the single plugins have the maker, the version and the licence on it
INK, SOFT = "#f4f4f0", "#b9b9bd"
HELP = ["Click the centre: on / off", "Hold the centre: settings"]
YEAR = 2026

def version():
    v = re.search(r"project\s*\([^)]*VERSION\s+([0-9.]+)", open(os.path.join(ROOT, "CMakeLists.txt")).read()).group(1).split(".")
    return ".".join(v[:2] if len(v) == 3 and v[2] == "0" else v)

DESIGNED, BUILT = "Designed by Rutger @ Nucleon FX", "Built with Claude Opus 5.6"
LEGAL, LINK = "Free software (AGPLv3), no warranty", "Source code and licence"
PAGE = "https://github.com/rutgerockhorst/JuicePacks"          # opens with a click on LINK
def notice(): return f"Version {version()}  \u00b7  \u00a9 {YEAR} Rutger Ockhorst"

def card(title, lines, soft, colour, line=None, border=None, foot=(), size=CARD, down=0, after=38):
    """title: a text, or a function (painter, middle, baseline) that draws it. line: colour of the outline, or border: a function that draws it.
    foot: small lines at the bottom, the last of them the link. down: how much lower the text starts. after: from the title to the lines"""
    w, h, m = size["w"], size["h"], size["margin"]; p = blank(w + 2 * m, h + 2 * m); c = p.x
    for k in range(16, 0, -2): p.rr(m - k, m - k + 6, w + 2 * k, h + 2 * k, 14 + k); c.set_source_rgba(0, 0, 0, .10); c.fill()
    p.rr(m, m, w, h, 14); c.set_source_rgb(*hexc("#0d0d0e")[:3]); c.fill()
    if line: p.rr(m, m, w, h, 14); c.set_source_rgb(*hexc(line)[:3]); c.set_line_width(2.6); c.stroke()
    else: border(p, m, m, w, h)
    x = m + w / 2; y = m + 48 + down
    if callable(title): title(p, x, y)
    else: p.text(title, x, y, 25, colour, "c", FONT_ADV, True, True, 1.0)
    y += after
    for t in lines: p.text(t, x, y, 18, INK, "c", FONT_LAB, False); y += 24
    c.move_to(x - 40, y - 3); c.line_to(x + 40, y - 3); c.set_source_rgba(1, 1, 1, .22); c.set_line_width(1); c.stroke(); y += 27
    for t in soft: p.text(t, x, y, 18, SOFT, "c", FONT_LAB, False); y += 26
    y = foot_top(size, len(foot))
    for t in foot:
        maker = t in (DESIGNED, BUILT); p.text(t, x, y, 15.4 if maker else 13.6, INK if maker else SOFT, "c", FONT_LAB, False)
        if t == LINK: c.move_to(x - LINK_W / 2, y + 3.5); c.line_to(x + LINK_W / 2, y + 3.5); c.set_source_rgb(*hexc(SOFT)[:3]); c.set_line_width(1); c.stroke()
        y += FOOT
    return p.s

FOOT, LINK_W = 20.5, 168                                       # from one small line to the next; how wide the link is
def foot_top(size, n): return size["margin"] + size["h"] - 20 - FOOT * (n - 1)
def link_of(size, page):
    """for the layout: where the link is on the card (margin included), and what it opens"""
    return dict(x=size["margin"] + size["w"] / 2 - LINK_W / 2 - 8, y=foot_top(size, 1) - 15, w=LINK_W + 16, h=22, url=page)

def single_card():
    line = U["palette"]["line"]; q = U["card"]
    return card(q["top"], q["lines"], HELP, line, line, foot=[DESIGNED, BUILT, notice(), LEGAL, LINK], size=CARD_SINGLE, down=-7, after=34)
def font_header():
    chars = sorted(pt.F.keys())
    out = ["// LcdFont.h - GENERATED by tools/unit_art.py from the 5x7 table in tools/painter.py. Do not edit.",
           "#pragma once", "#include <cstdint>", "", "namespace rack", "{",
           "// rows top to bottom, bit 4 = leftmost dot", "struct LcdGlyph { char ch; std::uint8_t rows[7]; };",
           "inline const LcdGlyph* lcdGlyph (char ch)", "{", "    static const LcdGlyph t[] = {"]
    for ch in chars:
        rows = [int(r.replace('X', '1').replace('.', '0'), 2) for r in pt.F[ch]]
        lit = repr(ch) if ch not in ("\\", "'") else "'\\" + ch + "'"
        out.append(f"        {{ {lit}, {{ {', '.join(f'0x{v:02x}' for v in rows)} }} }},")
    out += ["    };", "    for (const auto& g : t) if (g.ch == ch) return &g;", "    return &t[0];   // ' ' sorts first", "}",
            "} // namespace rack", ""]
    assert chars[0] == ' '
    path = os.path.join(ROOT, "Source", "rack", "LcdFont.h")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w").write("\n".join(out))

def readout_glyphs():
    """[(character, advance, outline)], 1000 units per em, y down, baseline at 0."""
    c = cairo.Context(cairo.ImageSurface(cairo.FORMAT_A8, 8, 8)); out = []
    c.select_font_face(FONT_ADV, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD); c.set_font_size(1000)
    for ch in READOUT_CHARS:
        c.new_path(); c.move_to(0, 0); c.text_path(ch); ops = []
        for kind, pts in c.copy_path():
            ops.append({cairo.PATH_MOVE_TO: "m", cairo.PATH_LINE_TO: "l", cairo.PATH_CURVE_TO: "c", cairo.PATH_CLOSE_PATH: "z"}[kind] + "".join(f" {round(v)}" for v in pts))
        while ops and ops[-1][0] == "m": ops.pop()
        ops = [o for i, o in enumerate(ops) if not (o[0] == "m" and i + 1 < len(ops) and ops[i + 1][0] == "m")]
        out.append((ch, round(c.text_extents(ch)[4]), " ".join(ops)))
    return out

def readout_font_header():
    out = ["// ReadoutFont.h - GENERATED by tools/unit_art.py: outlines of TeX Gyre Adventor Bold (GUST font licence). Do not edit.",
           "#pragma once", "", "namespace rack", "{",
           "// 1000 units per em, y down, baseline at 0; shape: m x y, l x y, c x1 y1 x2 y2 x y, z (juce::Path::restoreFromString)",
           "struct ReadoutGlyph { char ch; int advance; const char* shape; };", "inline constexpr ReadoutGlyph kReadoutGlyphs[] = {"]
    out += [f'    {{ {ch!r}, {adv}, "{shape}" }},' for ch, adv, shape in readout_glyphs()]
    open(os.path.join(ROOT, "Source", "rack", "ReadoutFont.h"), "w").write("\n".join(out + ["};", "} // namespace rack", ""]))

def readout_layout():
    adv = {ch: a for ch, a, _ in readout_glyphs()}; r = dict(READOUT); pad = r.pop("pad")
    w = math.ceil(sum(adv[ch] for ch in U["readout"]["widest"]) * r["size"] / 1000 + 2 * pad)
    return dict(x=CX - w / 2, w=w, baseline=round(r["y"] + r["h"] / 2 + .739 * r["size"] / 2, 2), **r)    # .739 = height of a digit

def draw_readout(p, text):
    c = p.x; r = readout_layout(); c.new_path()
    p.rr(r["x"], r["y"], r["w"], r["h"], r["radius"]); c.set_source_rgba(*hexc(r["fill"])); c.fill_preserve()
    c.set_source_rgba(*hexc(U["palette"]["halo"])); c.set_line_width(r["line"]); c.stroke()
    p.text(text, CX, r["baseline"], r["size"], r["ink"], "c", FONT_ADV)

def layout_of(unit_file, size=CARD):
    """geometry of one effect, read by the panel (Source/rack/UnitEditor.cpp)"""
    use_unit(json.load(open(unit_file))); half = dimple_sprite()[1]; geo = settings_screen()[1]
    return dict(
        unit=U["id"], size=[W, H], scale=pt.S,
        wheel=dict(cx=CX, cy=CY, r=R, sweepDeg=[-135, 135]),
        halo=dict(r=R + 14, colour=U["palette"]["halo"], coreMix=.35),
        dimple=dict(pos=KNOB["pos"], radius=R * KNOB["size"], spriteHalf=half),
        interaction=dict(INTERACTION, dragR=R + 14 + 8),
        readout=readout_layout(),
        nameHotspot=dict(x=16 + (W - 32) / 2 - 80, y=18, w=160, h=24),
        lcdColours=dict(on=pt.LCD["on"], bg=pt.LCD["bg"]),
        card=dict(size, version=version(), link=link_of(size, PAGE)) if size is CARD_SINGLE else size,
        **geo)

def generate(unit_file):
    global ART
    use_unit(json.load(open(unit_file))); uid = os.path.splitext(os.path.basename(unit_file))[0]
    res = os.path.join(ROOT, "Resources", uid); ART = os.path.join(res, "art"); os.makedirs(ART, exist_ok=True)
    save(panel(), "panel@2x.png"); save(dimple_sprite()[0], "dimple@2x.png"); save(settings_screen()[0], "settings@2x.png")
    single_card().write_to_png(os.path.join(ART, "credits@2x.png")); font_header(); readout_font_header()
    json.dump(layout_of(unit_file, CARD_SINGLE), open(os.path.join(res, "layout.json"), "w"), indent=1)
    prev = os.path.join(ROOT, "docs", "build"); os.makedirs(prev, exist_ok=True); out = lambda n: os.path.join(prev, f"{uid}_{n}.png")
    panel(True).s.write_to_png(out("main"))
    p = panel(True); draw_readout(p, U["readout"]["shown"]); p.s.write_to_png(out("readout"))
    f = LCD_COLS // len(U["soft"])
    lines = [n.ljust(LCD_COLS - len(v)) + v for n, v in U["rows"]] + ["".join(s.center(f) for s in U["soft"])]
    settings_screen(lines, 0)[0].s.write_to_png(out("settings"))
    print(f"wrote Resources/{uid} (layout.json, art), Source/rack/LcdFont.h, ReadoutFont.h, docs/build/{uid}_*.png")

def main():
    ids = sys.argv[1:]
    for f in [os.path.join(UNITS, i + ".json") for i in ids] if ids else sorted(glob.glob(os.path.join(UNITS, "*.json"))): generate(f)

if __name__ == "__main__":
    main()
