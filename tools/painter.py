#!/usr/bin/env python3
"""The painter behind the art tools: colours, the 5x7 display font, and how a panel, a frame with its title, the wheel,
the lit ring, the display and the keys are drawn (cairo, light from the top left). It writes nothing by itself."""
import math, random
import cairocffi as cairo

S = 2.0                                                     # the art is made at twice the size
FONT_ADV, FONT_LAB = "TeX Gyre Adventor", "Montserrat"
W, H = 360, 400                                             # one panel

# ---------------------------------------------------------------- 5x7 dot-matrix font, upper case
F = {
 ' ': ["....."]*7,
 '!': ["..X..","..X..","..X..","..X..","..X..",".....","..X.."], '#': [".X.X.",".X.X.","XXXXX",".X.X.","XXXXX",".X.X.",".X.X."],
 '&': [".XX..","X..X.","X.X..",".X...","X.X.X","X..X.",".XX.X"], "'": ["..X..","..X..",".X...",".....",".....",".....","....."],
 '(': ["...X.","..X..",".X...",".X...",".X...","..X..","...X."], ')': [".X...","..X..","...X.","...X.","...X.","..X..",".X..."],
 '*': [".....","..X..","X.X.X",".XXX.","X.X.X","..X..","....."], ',': [".....",".....",".....",".....",".XX..","..X..",".X..."],
 '_': [".....",".....",".....",".....",".....",".....","XXXXX"],   # the cursor while a number is typed
 '?': [".XXX.","X...X","....X","...X.","..X..",".....","..X.."],
 'A': [".XXX.","X...X","X...X","XXXXX","X...X","X...X","X...X"], 'B': ["XXXX.","X...X","X...X","XXXX.","X...X","X...X","XXXX."],
 'C': [".XXX.","X...X","X....","X....","X....","X...X",".XXX."], 'D': ["XXX..","X..X.","X...X","X...X","X...X","X..X.","XXX.."],
 'E': ["XXXXX","X....","X....","XXXX.","X....","X....","XXXXX"], 'F': ["XXXXX","X....","X....","XXXX.","X....","X....","X...."],
 'G': [".XXX.","X...X","X....","X.XXX","X...X","X...X",".XXXX"], 'H': ["X...X","X...X","X...X","XXXXX","X...X","X...X","X...X"],
 'I': [".XXX.","..X..","..X..","..X..","..X..","..X..",".XXX."], 'J': ["..XXX","...X.","...X.","...X.","...X.","X..X.",".XX.."],
 'K': ["X...X","X..X.","X.X..","XX...","X.X..","X..X.","X...X"], 'L': ["X....","X....","X....","X....","X....","X....","XXXXX"],
 'M': ["X...X","XX.XX","X.X.X","X.X.X","X...X","X...X","X...X"], 'N': ["X...X","X...X","XX..X","X.X.X","X..XX","X...X","X...X"],
 'O': [".XXX.","X...X","X...X","X...X","X...X","X...X",".XXX."], 'P': ["XXXX.","X...X","X...X","XXXX.","X....","X....","X...."],
 'Q': [".XXX.","X...X","X...X","X...X","X.X.X","X..X.",".XX.X"], 'R': ["XXXX.","X...X","X...X","XXXX.","X.X..","X..X.","X...X"],
 'S': [".XXXX","X....","X....",".XXX.","....X","....X","XXXX."], 'T': ["XXXXX","..X..","..X..","..X..","..X..","..X..","..X.."],
 'U': ["X...X","X...X","X...X","X...X","X...X","X...X",".XXX."], 'V': ["X...X","X...X","X...X","X...X","X...X",".X.X.","..X.."],
 'W': ["X...X","X...X","X...X","X.X.X","X.X.X","X.X.X",".X.X."], 'X': ["X...X","X...X",".X.X.","..X..",".X.X.","X...X","X...X"],
 'Y': ["X...X","X...X",".X.X.","..X..","..X..","..X..","..X.."], 'Z': ["XXXXX","....X","...X.","..X..",".X...","X....","XXXXX"],
 '0': [".XXX.","X...X","X..XX","X.X.X","XX..X","X...X",".XXX."], '1': ["..X..",".XX..","..X..","..X..","..X..","..X..",".XXX."],
 '2': [".XXX.","X...X","....X","...X.","..X..",".X...","XXXXX"], '3': ["XXXXX","...X.","..X..","...X.","....X","X...X",".XXX."],
 '4': ["...X.","..XX.",".X.X.","X..X.","XXXXX","...X.","...X."], '5': ["XXXXX","X....","XXXX.","....X","....X","X...X",".XXX."],
 '6': ["..XX.",".X...","X....","XXXX.","X...X","X...X",".XXX."], '7': ["XXXXX","....X","...X.","..X..",".X...",".X...",".X..."],
 '8': [".XXX.","X...X","X...X",".XXX.","X...X","X...X",".XXX."], '9': [".XXX.","X...X","X...X",".XXXX","....X","...X.",".XX.."],
 '+': [".....","..X..","..X..","XXXXX","..X..","..X..","....."], '-': [".....",".....",".....","XXXXX",".....",".....","....."],
 '.': [".....",".....",".....",".....",".....",".XX..",".XX.."], '%': ["XX...","XX..X","...X.","..X..",".X...","X..XX","...XX"],
 ':': [".....",".XX..",".XX..",".....",".XX..",".XX..","....."], '<': ["...X.","..X..",".X...","X....",".X...","..X..","...X."],
 '>': [".X...","..X..","...X.","....X","...X.","..X..",".X..."], '[': [".XXX.",".X...",".X...",".X...",".X...",".X...",".XXX."],
 ']': [".XXX.","...X.","...X.","...X.","...X.","...X.",".XXX."], '/': [".....","....X","...X.","..X..",".X...","X....","....."],
 '=': [".....",".....","XXXXX",".....","XXXXX",".....","....."],
}

def hexc(h, a=1.0):
    h = h.lstrip('#'); return (int(h[0:2], 16) / 255, int(h[2:4], 16) / 255, int(h[4:6], 16) / 255, a)

def mix(c1, c2, t):
    a, b = hexc(c1), hexc(c2); return tuple(a[i] + (b[i] - a[i]) * t for i in range(3)) + (1.0,)

# ---------------------------------------------------------------- colours; line, halo and soft_key are set per effect (unit_art.use_unit)
PAL = dict(bg="#0c0c0d", line="#f2d21b", ink="#f4f4f0", keyink="#26262a", soft_key="#c9a93c", halo="#ffd23a")
LCD = dict(bg="#3b6a2a", bg2="#2c5520", on="#d2f7a0", off="#457a33", glow="#c8ff8a")      # light text on green

# the wheel: sheen = strength of the light fan, axis (radians), lobe = its sharpness, pitch of the grooves; pos and size of the dimple as parts of the radius
WHEEL = dict(sheen=.10, axis=.75, lobe=2, pos=.66, size=.24, pitch=1.25)
KEYPAD = [["1", "2", "3", "+1"], ["4", "5", "6", "-1"], ["7", "8", "9", "CXL"], ["+/-", "0", "DEL", "ENT"]]
KP_W = 4 * 54 + 3 * 14


def angle_mask(p, cx, cy, f):
    """Alpha mask over the whole surface: alpha = f(angle around (cx, cy)) in user space (cairo angles, y down)."""
    import numpy as np
    h, w = p.s.get_height(), p.s.get_width()
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    t = np.arctan2(yy / S - cy, xx / S - cx)
    fv = np.vectorize(f, otypes=[np.float32])
    lut_t = np.linspace(-math.pi, math.pi, 2048, dtype=np.float32)
    a = np.interp(t, lut_t, fv(lut_t)).clip(0, 1)
    a8 = (a * 255 + .5).astype(np.uint8)
    buf = np.zeros((h, w, 4), np.uint8); buf[..., 0] = buf[..., 1] = buf[..., 2] = buf[..., 3] = a8
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    stride = surf.get_stride(); data = surf.get_data()
    arr = np.ndarray((h, stride // 4, 4), np.uint8, data); arr[:, :w, :] = buf; surf.mark_dirty()
    return surf

def devmask(c, m):
    c.save(); c.identity_matrix(); c.mask_surface(m, 0, 0); c.restore()   # masks are in device pixels


class Painter:
    def __init__(self, w, h):
        self.w, self.h, self.c = w, h, PAL
        self.s = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(w * S), int(h * S))
        self.x = cairo.Context(self.s); self.x.scale(S, S)

    # ---- primitives
    def rr(self, x, y, w, h, r):
        c = self.x; c.new_path()
        c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
        c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi); c.close_path()

    def font(self, fam, size, bold=True, italic=False):
        self.x.select_font_face(fam, cairo.FONT_SLANT_ITALIC if italic else cairo.FONT_SLANT_NORMAL,
                                cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL)
        self.x.set_font_size(size)

    def text(self, s, x, y, size, col, anchor="c", fam=FONT_LAB, bold=True, italic=False, spacing=0.0):
        c = self.x; self.font(fam, size, bold, italic)
        widths = [c.text_extents(ch)[4] for ch in s]
        tw = sum(widths) + spacing * max(0, len(s) - 1)
        x0 = x - tw / 2 if anchor == "c" else x - tw if anchor == "r" else x
        c.new_path()
        for ch, wd in zip(s, widths):
            c.move_to(x0, y); c.text_path(ch); x0 += wd + spacing
        c.set_source_rgba(*hexc(col)); c.fill()
        return tw

    # ---- brushed black panel
    def panel(self):
        c, w, h = self.x, self.w, self.h
        c.set_source_rgba(*hexc(self.c["bg"])); c.paint()
        rnd = random.Random(3)
        for i in range(int(h * 3)):
            y = i / 3; g = rnd.uniform(0.0, 0.05)
            c.set_source_rgba(1, 1, 1, g * 0.5); c.rectangle(0, y, w, 0.33); c.fill()
        g = cairo.LinearGradient(0, 0, 0, h)
        g.add_color_stop_rgba(0, 1, 1, 1, 0.06); g.add_color_stop_rgba(0.5, 1, 1, 1, 0.0); g.add_color_stop_rgba(1, 0, 0, 0, 0.35)
        c.set_source(g); c.rectangle(0, 0, w, h); c.fill()
        c.set_source_rgba(1, 1, 1, 0.10); c.rectangle(0, 0.5, w, 1); c.fill()

    def titled(self, x, y, w, h, title, size=14, r=14):
        """Outline with a title breaking the top line, centred in its gap by its ink box."""
        c = self.x
        self.rr(x, y, w, h, r); c.set_source_rgba(*hexc(self.c["line"])); c.set_line_width(2.6); c.stroke()
        self.font(FONT_ADV, size, True, True)
        xb, yb, tw, th, xa, ya = c.text_extents(title)
        ink_w = tw + 1.0 * (len(title) - 1); gap = 10       # letter spacing used by text(); x bearing ~0 for these caps
        gx1 = x + (w - ink_w) / 2 - gap; gx2 = gx1 + ink_w + 2 * gap
        c.set_source_rgba(*hexc(self.c["bg"])); c.rectangle(gx1, y - 4, gx2 - gx1, 8); c.fill()
        self.text(title, gx1 + gap - xb, y + size * .36, size, self.c["ink"], "l", FONT_ADV, True, True, 1.0)

    # ---- the ring around the wheel: a light pipe, lit from 0 to the value
    def ring(self, cx, cy, r, value=None):
        """value None: the unlit track only"""
        c = self.x; rl = r + 14; halo = PAL["halo"]
        def arc(d0, d1): c.new_path(); c.arc(cx, cy, rl, math.radians(d0 - 90), math.radians(d1 - 90))
        arc(-135, 135); c.set_source_rgba(0, 0, 0, 1); c.set_line_width(7); c.set_line_cap(cairo.LINE_CAP_ROUND); c.stroke()
        arc(-135, 135); c.set_source_rgba(*mix(halo, "#000000", .82)); c.set_line_width(4); c.stroke()
        if value is not None:
            a = -135 + 270 * value
            for wdt, al in ((16, .08), (11, .14), (7, .3)):
                arc(-135, a); c.set_source_rgba(*hexc(halo, al)); c.set_line_width(wdt); c.stroke()
            arc(-135, a); c.set_source_rgba(*mix(halo, "#ffffff", .35)); c.set_line_width(3.2); c.stroke()
        c.set_line_cap(cairo.LINE_CAP_BUTT)

    # ---- the wheel, without its dimple: that one moves
    def wheel(self, cx, cy, r):
        c, k = self.x, WHEEL
        fan = lambda t: k["sheen"] * abs(math.cos(t - k["axis"])) ** k["lobe"]       # two opposite light lobes
        # shadow, side (thickness), top
        g = cairo.RadialGradient(cx + 3, cy + 12, r * .75, cx + 3, cy + 12, r * 1.25)
        g.add_color_stop_rgba(0, 0, 0, 0, .9); g.add_color_stop_rgba(1, 0, 0, 0, 0)
        c.arc(cx + 3, cy + 12, r * 1.25, 0, 2 * math.pi); c.set_source(g); c.fill()
        g = cairo.LinearGradient(cx - r, 0, cx + r, 0)
        g.add_color_stop_rgb(0, .05, .05, .05); g.add_color_stop_rgb(.35, .17, .17, .18); g.add_color_stop_rgb(1, .03, .03, .03)
        c.arc(cx, cy + 5, r, 0, 2 * math.pi); c.set_source(g); c.fill()
        c.arc(cx, cy, r, 0, 2 * math.pi); c.set_source_rgb(.045, .045, .05); c.fill()
        # face: base, light fan and grooves; the fan is a smooth per-pixel mask (no wedge seams)
        rf = r - 5
        fanmask = angle_mask(self, cx, cy, lambda t: fan(t) / max(k["sheen"], 1e-6))
        c.push_group()
        g = cairo.RadialGradient(cx, cy, 0, cx, cy, rf)
        g.add_color_stop_rgba(0, 1, 1, 1, k["sheen"] * .35); g.add_color_stop_rgba(.5, 1, 1, 1, k["sheen"] * .8); g.add_color_stop_rgba(1, 1, 1, 1, k["sheen"] * .55)
        c.arc(cx, cy, rf, 0, 2 * math.pi); c.set_source(g); c.fill()
        rr, j = rf - .6, 0                                                    # lit groove crests (raked by the light)
        while rr > 2.5:
            c.new_path(); c.arc(cx, cy, rr, 0, 2 * math.pi)
            c.set_source_rgba(1, 1, 1, min(1, 1.6 * k["sheen"]) * (1 if j % 2 == 0 else .35)); c.set_line_width(.45); c.stroke()
            rr -= k["pitch"]; j += 1
        lit = c.pop_group()
        c.set_source(lit); devmask(c, fanmask)
        rr, j = rf - .6, 0                                                    # grooves everywhere: faint crest, dark trough
        while rr > 2.5:
            fade = min(1.0, max(0.0, (rr - 4) / 26))
            c.new_path(); c.arc(cx, cy, rr, 0, 2 * math.pi); c.set_source_rgba(1, 1, 1, (.035 if j % 2 == 0 else .012) * fade); c.set_line_width(.45); c.stroke()
            c.new_path(); c.arc(cx, cy, rr - k["pitch"] * .5, 0, 2 * math.pi); c.set_source_rgba(0, 0, 0, .5 * fade); c.set_line_width(.45); c.stroke()
            rr -= k["pitch"]; j += 1
        # rim: bevel lit all round, brighter where the light falls and at the top; inner step ring
        rimmask = angle_mask(self, cx, cy, lambda t: min(1.0, .16 + .30 * fan(t) / max(k["sheen"], 1e-6) + .14 * (.5 - .5 * math.sin(t))))
        c.push_group()
        c.new_path(); c.arc(cx, cy, r - .8, 0, 2 * math.pi); c.set_source_rgb(1, 1, 1); c.set_line_width(1.5); c.stroke()
        c.set_source(c.pop_group()); devmask(c, rimmask)
        stepmask = angle_mask(self, cx, cy, lambda t: .08 + .22 * fan(t) / max(k["sheen"], 1e-6))
        c.push_group()
        c.new_path(); c.arc(cx, cy, rf + 1.2, 0, 2 * math.pi); c.set_source_rgb(1, 1, 1); c.set_line_width(.9); c.stroke()
        c.set_source(c.pop_group()); devmask(c, stepmask)
        c.new_path(); c.arc(cx, cy, rf + 2.6, 0, 2 * math.pi); c.set_source_rgba(0, 0, 0, .7); c.set_line_width(1.2); c.stroke()

    # ---- LCD (5x7 dot matrix)
    def lcd(self, x, y, cols, rows, lines, dot=1.6, invert_row=None, ink_centre=False):
        c, L = self.x, LCD
        pitch = dot * 1.18; cw = 6 * pitch; chh = 9 * pitch
        w = cols * cw + 14; h = rows * chh + 12
        self.rr(x - 4, y - 4, w + 8, h + 8, 5); c.set_source_rgba(0, 0, 0, 1); c.fill()        # bezel
        self.rr(x - 4, y - 4, w + 8, h + 8, 5); c.set_source_rgba(1, 1, 1, .12); c.set_line_width(1); c.stroke()
        g = cairo.LinearGradient(0, y, 0, y + h); g.add_color_stop_rgba(0, *hexc(L["bg"])[:3], 1); g.add_color_stop_rgba(1, *hexc(L["bg2"])[:3], 1)
        c.rectangle(x, y, w, h); c.set_source(g); c.fill()
        for r in range(rows):
            line = (lines[r] if r < len(lines) else "").upper().ljust(cols)[:cols]
            inv = invert_row == r
            if inv:
                c.set_source_rgba(*hexc(L["on"])); c.rectangle(x + 5, y + 6 + r * chh - pitch, cols * cw + 2, chh); c.fill()
            for i, ch in enumerate(line):
                glyph = F.get(ch, F[' '])
                gx = x + 7 + i * cw + ((pitch - dot / 2) if ink_centre else 0); gy = y + 6 + r * chh
                for yy in range(7):
                    for xx in range(5):
                        lit = glyph[yy][xx] == 'X'
                        if inv: col = L["bg"] if lit else None
                        else:   col = L["on"] if lit else L["off"]
                        if col is None: continue
                        if lit and L["glow"] and not inv:
                            c.set_source_rgba(*hexc(L["glow"], .25)); c.rectangle(gx + xx * pitch - .5, gy + yy * pitch - .5, dot + 1, dot + 1); c.fill()
                        c.set_source_rgba(*hexc(col)); c.rectangle(gx + xx * pitch, gy + yy * pitch, dot, dot); c.fill()
        g = cairo.LinearGradient(0, y, 0, y + h * .5); g.add_color_stop_rgba(0, 1, 1, 1, .16); g.add_color_stop_rgba(1, 1, 1, 1, 0)
        c.rectangle(x, y, w, h * .5); c.set_source(g); c.fill()                                  # glass
        return w, h

    # ---- 3D key: dark well, side wall at the bottom, top face with highlight
    def key(self, x, y, w, h, face, label=None, label_ink="#222", label_size=11, fam=FONT_ADV, depth=5, r=3.5, pressed=False):
        c = self.x
        self.rr(x - 3, y - 3, w + 6, h + depth + 5, r + 2); c.set_source_rgba(0, 0, 0, .85); c.fill()   # well
        self.rr(x - 3, y - 3, w + 6, h + depth + 5, r + 2); c.set_source_rgba(1, 1, 1, .08); c.set_line_width(1); c.stroke()
        d = 1.5 if pressed else depth
        oy = depth - d
        side = mix(face, "#000000", .55)
        self.rr(x, y + oy + 2, w, h + d - 2, r); c.set_source_rgba(*side); c.fill()               # side wall
        g = cairo.LinearGradient(0, y + oy, 0, y + oy + h)
        g.add_color_stop_rgba(0, *mix(face, "#ffffff", .30)[:3], 1); g.add_color_stop_rgba(.45, *hexc(face)[:3], 1)
        g.add_color_stop_rgba(1, *mix(face, "#000000", .18)[:3], 1)
        self.rr(x, y + oy, w, h, r); c.set_source(g); c.fill()
        self.rr(x + .7, y + oy + .7, w - 1.4, h - 1.4, r - .5); c.set_source_rgba(1, 1, 1, .45); c.set_line_width(.9); c.stroke()
        if label:
            self.text(label, x + w / 2, y + oy + h / 2 + label_size * .36, label_size, label_ink, "c", fam, True)

    def pushkey(self, x, y, w, h, face, depth=5):
        """Square / rectangular key in a dark well with a raised circle on top."""
        c = self.x
        self.rr(x - 4, y - 4, w + 8, h + depth + 7, 5); c.set_source_rgba(0, 0, 0, .9); c.fill()          # well
        self.rr(x - 4, y - 4, w + 8, h + depth + 7, 5); c.set_source_rgba(1, 1, 1, .07); c.set_line_width(1); c.stroke()
        self.rr(x, y + 2, w, h + depth - 2, 3); c.set_source_rgba(*mix(face, "#000000", .6)); c.fill()    # side wall
        g = cairo.LinearGradient(0, y, 0, y + h)
        g.add_color_stop_rgba(0, *mix(face, "#ffffff", .18)[:3], 1); g.add_color_stop_rgba(1, *mix(face, "#000000", .22)[:3], 1)
        self.rr(x, y, w, h, 3); c.set_source(g); c.fill()
        self.rr(x + .6, y + .6, w - 1.2, h - 1.2, 2.5); c.set_source_rgba(1, 1, 1, .30); c.set_line_width(.8); c.stroke()
        cx, cy = x + w / 2, y + h / 2
        r = min(w, h) * .34
        path = lambda dx=0, dy=0: (c.new_path(), c.arc(cx + dx, cy + dy, r, 0, 2 * math.pi))
        path(1.2, 2.2); c.set_source_rgba(0, 0, 0, .35); c.fill()                                         # cap shadow
        path(0, 1.2); c.set_source_rgba(*mix(face, "#000000", .35)); c.fill()                             # cap side
        g = cairo.LinearGradient(0, cy - h * .3, 0, cy + h * .3)
        g.add_color_stop_rgba(0, *mix(face, "#ffffff", .35)[:3], 1); g.add_color_stop_rgba(.55, *hexc(face)[:3], 1)
        g.add_color_stop_rgba(1, *mix(face, "#000000", .12)[:3], 1)
        path(); c.set_source(g); c.fill()
        path(); c.set_source_rgba(0, 0, 0, .25); c.set_line_width(.8); c.stroke()
