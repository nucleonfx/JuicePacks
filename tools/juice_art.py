#!/usr/bin/env python3
"""Art and layout of Juice Factory, the effects rack: 2U with a fifth column for logo, presets and buttons; 3U with a header; a button switches
between them. The four effects are those of tools/unit_art.py.

Writes Resources/juice/:
  layout.json                       both formats: size, places of the four units, display, buttons, logo; the effects by host ID
  unit_<name>.json                  layout of one effect (wheel, halo, dimple, keys, readout), read by the generic panel
  art/<2u|3u>_<on|off>.jpg          the whole rack, 2x, all four units with wheels: everything lit / everything dim
  art/<2u|3u>_<on|off>_set.jpg      the same with the SETTINGS controls of all four units
  art/dimple.png, credits_<name>.png, credits_juice.png
and docs/build/preview_*.png  full compositions to compare with the headless editor (tools/render_juice.cpp).
The editor shows, per column and for the logo part, the lit or the dim picture (Source/juice/JuiceEditor.cpp). Drawn by the editor: lit halo, dimple,
readout, hover, hold glow, preset name, button labels, pressed keys.
Usage: python3 tools/juice_art.py          (needs cairocffi, numpy, Pillow; fonts TeX Gyre Adventor and Montserrat)"""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cairocffi as cairo
from PIL import Image
import unit_art as ua, painter as pt
from painter import hexc, FONT_ADV, FONT_LAB

ROOT = ua.ROOT; OUT = os.path.join(ROOT, "Resources", "juice"); ART = os.path.join(OUT, "art"); PREV = os.path.join(ROOT, "docs", "build")
UNITS = [("detune", "LEMON TWIST", .40), ("delay", "CHERRY ECHO", .20), ("space", "BLUEBERRY HALL", .21), ("ambient", "GRAPE ESCAPE", .41)]
HOST_ID = {u: json.load(open(os.path.join(ua.UNITS, u + ".json")))["id"] for u, _, _ in UNITS}
COL = ["#ffd23a", "#ff2740", "#2f7dff", "#b42dff"]           # lemon, cherry, blueberry, grape: the halo colours of the four units
INK, DIM_INK, DIM_LOGO, DIM_LINE = "#f4f4f0", "#7d7d79", (.62, .62, .61), "#4b4c50"
LABEL = 17.5                                                # unit names: 14 / 0.8, so that at the opening size (0.8) they are as big as on the single plugins
DIM = .70                                                   # how far the outline of a unit that is off goes towards the panel colour
DOT = 1.75 * 1.2 * .68; PITCH = DOT * 1.18                  # preset display: 5x7 dots, cell 6 wide
ICON = dict(w=26, h=18, line=1.7, gap=7, series=[[[0, 9], [11, 9]], [[13, 9], [26, 9]]], heads=dict(series=[[11, 9], [26, 9]], parallel=[[26, 3.2], [26, 14.8]]),
            parallel=[[[0, 9], [8, 9]], [[26, 3.2], [13, 3.2], [8, 9], [13, 14.8], [26, 14.8]]], head=[4.2, 3.4])      # at text size 15; strokes and arrow heads in a box of 26 x 18
FORMATS = {
    "2u": dict(w=2060, h=386, ear=90, y=-14, slot=(44, 27)),       # real 2U: 5.43 : 1, this 5.34 : 1; the empty top of the panels is cut off
    "3u": dict(w=1600, h=442, ear=80, y=42, slot=(40, 25)),        # real 3U: 3.62 : 1, exactly
}

# ---------------------------------------------------------------- logo: hollow letters filled with juice
def advances(c, t, size, sp):
    c.select_font_face(FONT_ADV, cairo.FONT_SLANT_ITALIC, cairo.FONT_WEIGHT_BOLD); c.set_font_size(size)
    return [c.text_extents(ch)[4] + sp for ch in t]

def ink(c, t, size, sp):
    w = advances(c, t, size, sp); a, b = c.text_extents(t[0]), c.text_extents(t[-1])
    return a[0], sum(w) - w[-1] + b[0] + b[2]

def fit(c, t, width):                                       # size at which the ink of the text is exactly this wide
    lo, hi = 8, 260
    for _ in range(40):
        m = (lo + hi) / 2; a, b = ink(c, t, m, m * .05); lo, hi = (m, hi) if b - a < width else (lo, m)
    return lo

def outline(c, t, x, base, size, only=None):
    w = advances(c, t, size, size * .05); x -= ink(c, t, size, size * .05)[0]; c.new_path()
    for i, (ch, a) in enumerate(zip(t, w)):
        if only is None or i in only: c.move_to(x, base); c.text_path(ch)
        x += a

def word(c, t, x, base, size, groups, lw, lit):
    """groups: [(letters, colour)]; dim: empty glasses with a grey line"""
    cap = .739 * size; col = hexc(INK)[:3] if lit else DIM_LOGO
    outline(c, t, x, base, size); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_source_rgba(0, 0, 0, .6); c.set_line_width(lw + 2.4); c.stroke_preserve()
    c.set_source_rgb(.02, .02, .02); c.fill_preserve(); c.set_source_rgb(*col); c.set_line_width(lw); c.stroke()
    if not lit: return
    a, e = ink(c, t, size, size * .05); w = e - a; k = size / 40; top = base - .58 * cap
    for letters, q in groups:
        c.save(); outline(c, t, x, base, size, letters); c.clip(); c.move_to(x - 10, base + 5); X = x - 10
        while X < x + w + 10:
            c.line_to(X, top + 1.9 * k ** .6 * math.sin(X / (11 * k ** .7)) + .9 * k ** .6 * math.sin(X / (5 * k ** .7))); X += 1
        c.line_to(X, base + 5); c.close_path(); q = hexc(q)[:3]; g = cairo.LinearGradient(0, top, 0, base)
        g.add_color_stop_rgb(0, *[v + (1 - v) * .28 for v in q]); g.add_color_stop_rgb(.35, *q); g.add_color_stop_rgb(1, *[v * .72 for v in q]); c.set_source(g); c.fill(); c.restore()
    outline(c, t, x, base, size); c.set_source_rgb(*col); c.set_line_width(lw); c.stroke()

NAME = "JUICE FACTORY"
def one_line(c, x, base, size, lw, lit):                    # the logo on one line: three letters per juice
    ids = [i for i in range(len(NAME)) if NAME[i] != " "]
    word(c, NAME, x, base, size, [(ids[3 * k:3 * k + 3], COL[k]) for k in range(4)], lw, lit)

# ---------------------------------------------------------------- panel parts
def slot(p, x, y, w, h):                                    # empty rack hole
    c = p.x; r = h / 2
    p.rr(x - w / 2 - 2, y - h / 2 - 2, w + 4, h + 4, r + 2); g = cairo.LinearGradient(0, y - h / 2 - 2, 0, y + h / 2 + 2)
    for o, v in ((0, .02), (.5, .09), (1, .36)): g.add_color_stop_rgb(o, v, v, v)
    c.set_source(g); c.fill(); p.rr(x - w / 2, y - h / 2, w, h, r); c.set_source_rgb(0, 0, 0); c.fill()
    c.save(); p.rr(x - w / 2, y - h / 2, w, h, r); c.clip(); g = cairo.LinearGradient(0, y + h / 2 - 5, 0, y + h / 2); g.add_color_stop_rgba(0, 1, 1, 1, 0); g.add_color_stop_rgba(1, 1, 1, 1, .13)
    c.set_source(g); c.paint(); c.restore()

def button(p, r):                                           # without its label: the editor writes that
    c = p.x; x, y, w, h = r["x"], r["y"], r["w"], r["h"]
    p.rr(x, y, w, h, 5); c.set_source_rgb(.02, .02, .02); c.fill()
    g = cairo.LinearGradient(0, y, 0, y + h); g.add_color_stop_rgb(0, .20, .20, .20); g.add_color_stop_rgb(1, .11, .11, .11); p.rr(x + 1, y + 1, w - 2, h - 2.5, 4); c.set_source(g); c.fill()
    p.rr(x + .5, y + .5, w - 1, h - 1, 4.5); c.set_source_rgba(1, 1, 1, .20); c.set_line_width(1); c.stroke()

def display(p, d):                                          # white on black, unlit dots
    c = p.x; x, y, w, h = d["x"], d["y"], d["w"], d["h"]
    p.rr(x, y, w, h, 4); c.set_source_rgb(0, 0, 0); c.fill(); p.rr(x + 2.5, y + 2.5, w - 5, h - 5, 2.5); q = hexc("#0b0c0e")[:3]
    g = cairo.LinearGradient(0, y, 0, y + h); g.add_color_stop_rgb(0, *[v * 1.12 + .012 for v in q]); g.add_color_stop_rgb(1, *[v * .88 for v in q]); c.set_source(g); c.fill()
    c.set_source_rgba(*hexc("#f2f4f5")[:3], .06)
    for i in range(d["cols"]):
        for yy in range(7):
            for xx in range(5): c.rectangle(d["x0"] + (6 * i + xx) * PITCH, d["y0"] + yy * PITCH, DOT, DOT)
    c.fill()

def display_geometry(x, y, w, h):
    n = int((w - 18) // (6 * PITCH))
    return dict(x=x, y=y, w=w, h=h, cols=n, dot=DOT, pitch=PITCH, x0=x + (w - n * 6 * PITCH + PITCH) / 2, y0=y + h / 2 - 7 * PITCH / 2 + (PITCH - DOT) / 2, ink="#f2f4f5", glow=.10)

def icon(p, x, y, g, parallel, col):                       # the two pictures of the SER / PAR button; the editor draws the same from layout.json
    c = p.x; k = g["w"] / 26; which = "parallel" if parallel else "series"; hx, hy = g["head"]; c.new_path()
    for line in g[which]:
        for i, (a, b) in enumerate(line): (c.line_to if i else c.move_to)(x + k * a, y + k * (b - 9))
    for a, b in g["heads"][which]: c.move_to(x + k * (a - hx), y + k * (b - 9 - hy)); c.line_to(x + k * a, y + k * (b - 9)); c.line_to(x + k * (a - hx), y + k * (b - 9 + hy))
    c.set_source_rgba(*hexc(col)); c.set_line_width(g["line"]); c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND); c.stroke(); c.set_line_cap(cairo.LINE_CAP_BUTT)

def neon(p, x, y, w, h, lit):                               # outline of the fifth column: the four juices, glowing; dim: quiet grey
    c = p.x
    for lw, a in (((15, .06), (10, .12), (6, .25), (2.6, 1)) if lit else ((2.6, 1),)):
        p.rr(x, y, w, h, 14)
        if lit:
            g = cairo.LinearGradient(x, 0, x + w, 0)
            for o, q in zip((.04, .34, .66, .96), COL): g.add_color_stop_rgba(o, *hexc(q)[:3], a)
            c.set_source(g)
        else: c.set_source_rgb(*hexc(DIM_LINE)[:3])
        c.set_line_width(lw); c.stroke()

def row(x, y, w, h, ids):                                   # equal buttons, 6 apart
    b = (w - 6 * (len(ids) - 1)) / len(ids); return [dict(id=i, x=x + k * (b + 6), y=y, w=b, h=h) for k, i in enumerate(ids)]

def geometry(fmt):
    f = FORMATS[fmt]; e = f["ear"]
    g = dict(size=[f["w"], f["h"]], units=[dict(id=HOST_ID[u], x=e + 360 * i, y=f["y"]) for i, (u, _, _) in enumerate(UNITS)])
    if fmt == "2u":
        X, W, Y, B = e + 1440 + 16, f["w"] - 2 * e - 1440 - 32, 16, 370; x, w = X + 22, W - 44; h, y = 44, B - 22 - 98
        g.update(frame=dict(x=X, y=Y, w=W, h=B - Y), logoArea=dict(x=e + 1440, y=0, w=f["w"] - e - 1440, h=f["h"]), logo=dict(x=x, y=Y + 22, w=w, h=y - Y - 22))
        arrows, bx, by, label = 44, x, y + h + 10, 15
    else:
        x, w, h, y = e + 16, 328, 40, 11
        g.update(logoArea=dict(x=0, y=0, w=f["w"], h=60), logo=dict(x=e + 1080 - 100, y=y, w=360 + 84, h=h))
        arrows, bx, by, label = 40, x + 360, y, 14
    g["display"] = display_geometry(x + arrows + 6, y, w - 2 * arrows - 12, h)
    g["buttons"] = [dict(id="prev", x=x, y=y, w=arrows, h=h), dict(id="next", x=x + w - arrows, y=y, w=arrows, h=h)] + row(bx, by, w, h, ["save", "route", "format", "power"])
    g["label"] = dict(size=label, arrow=15, ink=INK, dimInk=DIM_INK, icon=dict(ICON, w=ICON["w"] * label / 15, h=ICON["h"] * label / 15, line=ICON["line"] * label / 15, gap=ICON["gap"] * label / 15))
    return g

def draw_logo(p, fmt, g, lit):
    c = p.x
    if fmt == "2u":
        neon(p, *[g["frame"][k] for k in "xywh"], lit); L = g["logo"]; s1, s2 = fit(c, "JUICE", L["w"]), fit(c, "FACTORY", L["w"]); c1, c2 = .739 * s1, .739 * s2
        top = L["y"] + (L["h"] - c1 - 16 - c2) / 2 - 4
        word(c, "JUICE", L["x"], top + c1, s1, [([0, 1, 2], COL[0]), ([3, 4], COL[1])], 2.8, lit)
        word(c, "FACTORY", L["x"], top + c1 + 16 + c2, s2, [([0, 1, 2, 3], COL[2]), ([4, 5, 6], COL[3])], 2.4, lit)
    else:
        b = g["display"]; size = (b["h"] - 2) / .739; a, e = ink(c, NAME, size, size * .05)
        one_line(c, FORMATS["3u"]["ear"] + 1440 - 16 - (e - a), b["y"] + b["h"] / 2 + (b["h"] - 2) / 2, size, 2, lit)

def rack(fmt, lit, settings=False, moving=None):
    """moving: dict(on=[4 flags], logo=flag, name=text, power=text, parallel=flag) draws the parts that belong to the editor, for the previews"""
    f = FORMATS[fmt]; g = geometry(fmt); p = pt.Painter(f["w"], f["h"]); p.panel(); c = p.x; w, h, e = f["w"], f["h"], f["ear"]
    for x0 in (0, w - e):                                   # ears
        c.rectangle(x0, 0, e, h); c.set_source_rgba(1, 1, 1, .028); c.fill(); lx = e if x0 == 0 else w - e
        c.rectangle(lx - 1, 0, 2, h); c.set_source_rgba(0, 0, 0, .85); c.fill(); c.rectangle(lx + 1, 0, 1, h); c.set_source_rgba(1, 1, 1, .10); c.fill()
        for q in (1 / 6, 5 / 6): slot(p, x0 + e / 2, h * q, *f["slot"])
    p.c = dict(p.c)
    for i, (u, name, v) in enumerate(UNITS):
        U = json.load(open(os.path.join(ua.UNITS, u + ".json"))); ua.use_unit(U); on = moving["on"][i] if moving else lit
        p.c["line"] = U["palette"]["line"] if on else "#%02x%02x%02x" % tuple(round(255 * a) for a in pt.mix(U["palette"]["line"], "#141414", DIM)[:3]); p.c["ink"] = INK if on else DIM_INK
        c.save(); c.translate(g["units"][i]["x"], f["y"]); p.titled(16, 30, 328, 354, name, LABEL); p.c["ink"] = INK
        if settings: ua.settings_screen(p=p)
        else:
            p.ring(ua.CX, ua.CY, ua.R); p.wheel(ua.CX, ua.CY, ua.R)
            own = ua.panel().s                              # the wheel's sheen is drawn in device space: take the wheel from the effect's own panel
            c.save(); c.new_path(); c.arc(ua.CX, ua.CY, ua.R + 1, 0, 2 * math.pi); c.clip(); c.scale(1 / pt.S, 1 / pt.S); c.set_source_surface(own, 0, 0); c.paint(); c.restore()
            if moving:
                a = math.radians(-135 + 270 * v); c.push_group(); p.ring(ua.CX, ua.CY, ua.R, v)
                ua.cap_dimple(p, ua.CX + ua.R * ua.KNOB["pos"] * math.sin(a), ua.CY - ua.R * ua.KNOB["pos"] * math.cos(a), ua.R * ua.KNOB["size"]); c.pop_group_to_source(); c.paint_with_alpha(1 if on else .3)
        c.restore()
    draw_logo(p, fmt, g, moving["logo"] if moving else lit); display(p, g["display"])
    for b in g["buttons"]: button(p, b)
    if moving:
        d = g["display"]; on = moving["logo"]; t = moving["name"].upper().center(d["cols"])
        for glow in (1, 0):
            for i, ch in enumerate(t):
                for yy in range(7):
                    for xx in range(5):
                        if pt.F.get(ch, pt.F[" "])[yy][xx] == ".": continue
                        X, Y = d["x0"] + (6 * i + xx) * PITCH, d["y0"] + yy * PITCH; k = 1 if on else .5
                        if glow: c.arc(X + DOT / 2, Y + DOT / 2, DOT * 2.1, 0, 7); c.set_source_rgba(*hexc(d["ink"])[:3], d["glow"] * k); c.fill()
                        else: c.rectangle(X, Y, DOT, DOT); c.set_source_rgba(*hexc(d["ink"])[:3], k); c.fill()
        lab = dict(prev="<", next=">", save="SAVE", route="PAR" if moving.get("parallel") else "SER", format="3U" if fmt == "2u" else "2U", power=moving["power"]); L = g["label"]
        for b in g["buttons"]:
            s = L["arrow"] if b["id"] in ("prev", "next") else L["size"]
            q = INK if on or b["id"] == "power" else DIM_INK; x, y = b["x"] + b["w"] / 2, b["y"] + b["h"] / 2
            if b["id"] == "route":                          # text and picture together in the middle
                adv = {ch: a for ch, a, _ in ua.readout_glyphs()}; full = sum(adv[ch] for ch in lab["route"]) * s / 1000 + L["icon"]["gap"] + L["icon"]["w"]
                icon(p, x + full / 2 - L["icon"]["w"], y, L["icon"], moving.get("parallel"), q); x -= (L["icon"]["gap"] + L["icon"]["w"]) / 2
            p.text(lab[b["id"]], x, y + .739 * s / 2, s, q, "c", FONT_ADV)
    return p.s

def picture(surface, path, quality=93):
    tmp = path + ".png"; surface.write_to_png(tmp); im = Image.open(tmp).convert("RGB"); os.remove(tmp); im.save(path, quality=quality, subsampling=0) if path.endswith(".jpg") else im.save(path)

# ---------------------------------------------------------------- the cards: after a click on a name or on the logo
PAGE = "https://github.com/nucleonfx/JuiceFactory"        # opens with a click on the link of the rack's card
def about():
    def logo(p, x, base):
        size = fit(p.x, NAME, 252); a, e = ink(p.x, NAME, size, size * .05); one_line(p.x, x - (e - a) / 2, base, size, 1.7, True)
    return ua.card(logo, ["Dry goes in, juice comes out"], [], INK, border=lambda p, *box: neon(p, *box, True), foot=[ua.DESIGNED, ua.BUILT, ua.notice(), ua.LEGAL, ua.LINK], after=32)

def main():
    os.makedirs(ART, exist_ok=True); os.makedirs(PREV, exist_ok=True)
    for fmt in FORMATS:
        for lit in (True, False):
            for st in (False, True): picture(rack(fmt, lit, st), os.path.join(ART, f"{fmt}_{'on' if lit else 'off'}{'_set' if st else ''}.jpg"))
    for u, _, _ in UNITS:
        q = json.load(open(os.path.join(ua.UNITS, u + ".json"))); line = q["palette"]["line"]; ua.card(q["card"]["top"], q["card"]["lines"], ua.HELP, line, line, down=12).write_to_png(os.path.join(ART, f"credits_{u}.png"))
        json.dump(ua.layout_of(os.path.join(ua.UNITS, u + ".json")), open(os.path.join(OUT, f"unit_{u}.json"), "w"), indent=1)
    ua.dimple_sprite()[0].s.write_to_png(os.path.join(ART, "dimple.png"))
    about().write_to_png(os.path.join(ART, "credits_juice.png"))
    ua.font_header(); ua.readout_font_header()
    json.dump(dict(formats={k: geometry(k) for k in FORMATS}, start=dict(format="2u", scale=.8), limits=dict(min=.5, max=1.5), card=dict(ua.CARD, link=ua.link_of(ua.CARD, PAGE)), version=ua.version()), open(os.path.join(OUT, "layout.json"), "w"), indent=1)
    all_on, start = [True] * 4, [True, True, True, False]
    for n, fmt, on, logo, name, pw in (("2u", "2u", start, True, "01  Freshly Squeezed", "ON"), ("2u_par", "2u", all_on, True, "08  Concentrate", "ON"), ("2u_off", "2u", [False] * 4, False, "01  Freshly Squeezed", "OFF"),
                                       ("3u", "3u", start, True, "01 Freshly Squeezed", "ON"), ("3u_par", "3u", all_on, True, "08 Concentrate", "ON"), ("3u_off", "3u", [False] * 4, False, "01 Freshly Squeezed", "OFF")):
        picture(rack(fmt, True, moving=dict(on=on, logo=logo, name=name, power=pw, parallel=n.endswith("par"))), os.path.join(PREV, f"preview_{n}.png"))
    print("wrote Resources/juice, docs/build previews")

if __name__ == "__main__":
    main()
