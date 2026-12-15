# MeshFox logo artwork (vector): an S-curved fox tail with a white tip.
# Used by gen_logo.py (bitmap) and for docs/meshfox-logo.png.
import cairocffi as cairo, math

ORANGE = (0.97, 0.50, 0.12)
ORANGE_DARK = (0.82, 0.35, 0.07)
OUTLINE = (0.42, 0.17, 0.04)
WHITE = (0.98, 0.97, 0.95)

# Centerline: an S from the base (bottom left) to the tip (top right).
P = [(30, 97), (90, 88), (-2, 42), (80, 5)]

def spine(t):
    u = 1 - t
    x = u**3*P[0][0] + 3*u*u*t*P[1][0] + 3*u*t*t*P[2][0] + t**3*P[3][0]
    y = u**3*P[0][1] + 3*u*u*t*P[1][1] + 3*u*t*t*P[2][1] + t**3*P[3][1]
    return x, y

def width(t):
    # Thin at the base, bushiest a bit past the middle, pointed tip.
    return 1.5 + 18.0 * math.sin(math.pi * min(1.0, t ** 0.9)) ** 0.8

def outline(n=120, tufts=()):
    left, right = [], []
    for i in range(n + 1):
        t = i / n
        x, y = spine(t)
        x2, y2 = spine(min(1, t + 1e-3)); x1, y1 = spine(max(0, t - 1e-3))
        dx, dy = x2 - x1, y2 - y1; L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L, dx / L
        w = width(t)
        bump = 0.0
        for (tc, side, amp) in tufts:  # little fur flicks along the edge
            if side == 'L':
                bump_l = amp * max(0.0, 1 - abs(t - tc) / 0.025)
            else:
                bump_l = 0
        left.append((x + nx * w, y + ny * w))
        right.append((x - nx * w, y - ny * w))
    return left, right

def add_tufts(pts, ts, amp, n=120, sign=1):
    out = list(pts)
    for tc in ts:
        i = int(tc * n)
        if 1 <= i < len(out) - 1:
            (ax, ay), (bx, by) = out[i - 1], out[i + 1]
            dx, dy = bx - ax, by - ay; L = math.hypot(dx, dy) or 1
            nx, ny = -dy / L * sign, dx / L * sign
            # flick swept toward the tip
            out[i] = (out[i][0] + nx * amp + dx / L * amp * 1.2, out[i][1] + ny * amp + dy / L * amp * 1.2)
    return out

def tail(ctx):
    left, right = outline()
    pts = left + right[::-1]
    ctx.new_path(); ctx.move_to(*pts[0])
    for p in pts[1:]: ctx.line_to(*p)
    ctx.close_path()

def tip_cut(ctx):
    # White tip: everything past t ~ 0.74, with a flame-shaped boundary.
    x, y = spine(0.74)
    ctx.new_path()
    ctx.move_to(x - 30, y - 6)
    ctx.line_to(x - 14, y + 2); ctx.line_to(x - 9, y - 6); ctx.line_to(x - 2, y + 4)
    ctx.line_to(x + 4, y - 4); ctx.line_to(x + 12, y + 5); ctx.line_to(x + 30, y + 2)
    ctx.line_to(110, -10); ctx.line_to(x - 30, -10); ctx.close_path()

def discs(ctx, grow=0.0, n=400):
    """The tail as a union of discs along the centerline (no folds)."""
    ctx.new_path()
    for i in range(n + 1):
        t = i / n
        x, y = spine(t)
        r = width(t) + grow
        if r <= 0: continue
        ctx.new_sub_path(); ctx.arc(x, y, r, 0, 2 * math.pi)

def draw(ctx, S, bg=None):
    ctx.scale(S / 100.0, S / 100.0)
    if bg:
        ctx.set_source_rgb(*bg); ctx.paint()
    ctx.translate(6, 3); ctx.scale(0.88, 0.88)  # margin all round
    ctx.set_fill_rule(cairo.FILL_RULE_WINDING)
    discs(ctx, 3.0); ctx.set_source_rgb(*OUTLINE); ctx.fill()      # outline = grown silhouette
    discs(ctx, 0.0); ctx.set_source_rgb(*ORANGE); ctx.fill()
    ctx.save(); discs(ctx, 0.0); ctx.clip()
    # Shade the outer (right) half with a band offset from the centerline.
    ctx.new_path()
    for i in range(161):
        t = i / 160; x, y = spine(t); x2, y2 = spine(min(1, t + 1e-3)); x1, y1 = spine(max(0, t - 1e-3))
        dx, dy = x2 - x1, y2 - y1; L = math.hypot(dx, dy) or 1
        px, py = x + dy / L * width(t) * 0.35, y - dx / L * width(t) * 0.35
        (ctx.move_to if i == 0 else ctx.line_to)(px, py)
    for i in range(160, -1, -1):
        t = i / 160; x, y = spine(t); x2, y2 = spine(min(1, t + 1e-3)); x1, y1 = spine(max(0, t - 1e-3))
        dx, dy = x2 - x1, y2 - y1; L = math.hypot(dx, dy) or 1
        ctx.line_to(x + dy / L * 40, y - dx / L * 40)
    ctx.close_path(); ctx.set_source_rgb(*ORANGE_DARK); ctx.fill()
    tip_cut(ctx); ctx.set_source_rgb(*WHITE); ctx.fill()
    ctx.set_source_rgba(*OUTLINE, 0.5); ctx.set_line_width(1.6); ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    for (t0, t1, off) in [(0.15, 0.32, -3), (0.36, 0.55, 6), (0.45, 0.62, -7)]:
        ctx.new_path()
        for i in range(21):
            t = t0 + (t1 - t0) * i / 20
            x, y = spine(t); x2, y2 = spine(t + 1e-3)
            dx, dy = x2 - x, y2 - y; L = math.hypot(dx, dy) or 1
            px, py = x - dy / L * off, y + dx / L * off
            (ctx.move_to if i == 0 else ctx.line_to)(px, py)
        ctx.stroke()
    ctx.restore()

