#!/usr/bin/env python3
"""Cartoon Shiba Inu sprite generator for ShibaPet.

Every frame is a small, parametric SVG rendered through cairosvg at 320x320
(160x160 pt at @2x).  The Shiba is drawn from scratch, no third-party art.
"""
import io
import math
import os
import sys

import cairosvg

W = H = 320
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "resources", "shiba-sprites")
OUT = os.path.normpath(OUT)

# ---------------------------------------------------------------- palette ----
INK = "#4A2C18"
ORANGE = "#F3A245"
ORANGE_DARK = "#E08B2D"
CREAM = "#FFF3DF"
CREAM_DARK = "#F4DFC0"
INNER_EAR = "#F7C4AA"
BLUSH = "#F58E84"
TONGUE = "#F27D8F"
EYE = "#2B1A0F"
HEART = "#FF6F91"
HEART_LIGHT = "#FFA6BC"
SKY = "#7BD3F7"
SLEEP_BLUE = "#4C7FE3"
GOLD = "#FFD45E"
DARK_BG = "#3B2A1E"


def esc(color, opacity=None):
    if opacity is None:
        return color
    return f'fill-opacity="{opacity}"'


def shiba_svg(
    bob=0.0,
    head_bob=0.0,
    tilt=0.0,
    tail=0.0,
    ear_l=0.0,
    ear_r=0.0,
    leg_l=0.0,
    leg_r=0.0,
    blink=False,
    happy_eyes=False,
    tongue=True,
    eye_dx=0.0,
    eye_dy=0.0,
    squash=0.0,
    shadow=1.0,
    body_dx=0.0,
    happy_blush=1.0,
    paw_wave=0.0,
):
    """Return the SVG for one pose of the Shiba.

    bob        body vertical offset (px, +down)
    head_bob   extra head offset
    tilt       head rotation (deg)
    tail       tail curl rotation (deg)
    ear_l/ear_r  ear rotation (deg)
    leg_l/leg_r  leg lift (px)
    squash     vertical squash factor for landing (-0.06..0.08)
    """
    oc = f'stroke="{INK}" stroke-width="5" stroke-linejoin="round" stroke-linecap="round"'

    # ---- silhouette geometry ------------------------------------------------
    # head union: head ellipse + cheek circles
    hx, hy = 160.0, 132.0
    cheek_l = (104.0, 162.0, 40.0)
    cheek_r = (216.0, 162.0, 40.0)
    body = (160.0, 232.0, 66.0, 52.0)

    def ear_path(side):
        s = 1 if side == "l" else -1
        # base at (x,86)->tip, then inner slope to (148,60)
        if side == "l":
            return "M 112,88 L 96,34 Q 93,24 103,27 L 151,57 Q 129,68 112,88 Z"
        return "M 208,88 L 224,34 Q 227,24 217,27 L 169,57 Q 191,68 208,88 Z"

    def ear_inner(side):
        if side == "l":
            return "M 114,76 L 104,42 Q 102,36 107,39 L 141,58 Q 126,64 114,76 Z"
        return "M 206,76 L 216,42 Q 218,36 213,39 L 179,58 Q 194,64 206,76 Z"

    def ear_pivot(side):
        return (124, 80) if side == "l" else (196, 80)

    # body squashes around its bottom
    sq_y = 1.0 + squash
    sq_bob = bob

    parts = []
    parts.append(
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 320 320">'
    )
    parts.append(
        """<defs>
        <clipPath id="headclip">
          <ellipse cx="160" cy="132" rx="86" ry="69"/>
          <circle cx="104" cy="162" r="40"/>
          <circle cx="216" cy="162" r="40"/>
          <ellipse cx="160" cy="184" rx="58" ry="26"/>
        </clipPath>
        <clipPath id="bodyclip">
          <ellipse cx="160" cy="228" rx="61" ry="47"/>
        </clipPath>
        <linearGradient id="coat" x1="0" y1="0" x2="0" y2="1">
          <stop offset="0" stop-color="#F9B763"/>
          <stop offset="0.62" stop-color="#F3A245"/>
          <stop offset="1" stop-color="#E48F30"/>
        </linearGradient>
        <linearGradient id="cream" x1="0" y1="0" x2="0" y2="1">
          <stop offset="0" stop-color="#FFF8EA"/>
          <stop offset="1" stop-color="#F8E4C4"/>
        </linearGradient>
        <radialGradient id="cheekglow" cx="0.5" cy="0.5" r="0.5">
          <stop offset="0" stop-color="#FFFFFF" stop-opacity="0.35"/>
          <stop offset="1" stop-color="#FFFFFF" stop-opacity="0"/>
        </radialGradient>
      </defs>"""
    )

    # ---- ground shadow ------------------------------------------------------
    parts.append(
        f'<ellipse cx="160" cy="296" rx="{66 + 4 * abs(squash) * 12:.1f}" ry="10" '
        f'fill="#2B1A0F" fill-opacity="{0.16 * shadow:.3f}"/>'
    )

    # ---- tail (behind chest, curling over the back) -------------------------
    parts.append(
        f'<g transform="translate(240 206) rotate({tail:.2f}) translate(-240 -206)">'
        f'<circle cx="240" cy="204" r="27" fill="{ORANGE}" stroke="{INK}" stroke-width="5"/>'
        # inner spiral (rolled tail)
        f'<path d="M 252,213 A 14,14 0 1 0 245,189" fill="none" stroke="{ORANGE_DARK}" stroke-width="6" '
        f'stroke-linecap="round" opacity="0.9"/>'
        f'<path d="M 245,189 A 8,8 0 1 0 249,201" fill="none" stroke="{ORANGE_DARK}" stroke-width="5" '
        f'stroke-linecap="round" opacity="0.8"/>'
        # cream tip
        f'<ellipse cx="253" cy="186" rx="13" ry="9.5" transform="rotate(40 253 186)" fill="{CREAM}" '
        f'stroke="{INK}" stroke-width="4.4"/>'
        f'</g>'
    )

    # ---- body ---------------------------------------------------------------
    parts.append(f'<g transform="translate(0 {sq_bob:.2f})">')
    # legs (in front of the lower body so the paws read clearly)
    for lx, lift in ((134.0, leg_l), (186.0, leg_r)):
        parts.append(
            f'<g transform="translate(0 {-lift:.2f})">'
            f'<rect x="{lx-17:.1f}" y="246" width="34" height="50" rx="16" fill="{ORANGE}" stroke="{INK}" stroke-width="5"/>'
            f'<path d="M {lx-17:.1f},276 a 17,17 0 0 0 34,0 l 0,4 a 17,17 0 0 1 -34,0 Z" fill="{CREAM}" stroke="{INK}" stroke-width="4"/>'
            f'<path d="M {lx-17:.1f},276 a 17,17 0 0 0 34,0 l 0,4 a 17,17 0 0 1 -34,0 Z" fill="{CREAM}"/>'
            f'</g>'
        )
    parts.append(
        f'<ellipse cx="160" cy="228" rx="61" ry="47" fill="url(#coat)" stroke="{INK}" stroke-width="5"/>'
    )
    # cream chest + belly (clipped)
    parts.append(
        f'<g clip-path="url(#bodyclip)">'
        f'<ellipse cx="160" cy="258" rx="33" ry="26" fill="url(#cream)"/>'
        f'<ellipse cx="160" cy="220" rx="28" ry="24" fill="url(#cream)"/>'
        f'</g>'
    )
    parts.append("</g>")

    # ---- head group ---------------------------------------------------------
    parts.append(
        f'<g transform="translate({body_dx:.2f} {sq_bob + head_bob:.2f}) '
        f'translate(160 150) rotate({tilt:.2f}) translate(-160 -150)">'
    )
    # ears behind head silhouette: outline + fill, rotated around base
    for side, ang in (("l", ear_l), ("r", ear_r)):
        px, py = ear_pivot(side)
        parts.append(
            f'<g transform="rotate({ang:.2f} {px} {py})">'
            f'<path d="{ear_path(side)}" fill="{ORANGE}" stroke="{INK}" stroke-width="5"/>'
            f'<path d="{ear_inner(side)}" fill="{INNER_EAR}"/>'
            f'</g>'
        )
    # head silhouette: stroke pass + fill pass
    sil = (
        f'<ellipse cx="160" cy="132" rx="86" ry="69"/>'
        f'<circle cx="104" cy="162" r="40"/>'
        f'<circle cx="216" cy="162" r="40"/>'
        f'<ellipse cx="160" cy="184" rx="58" ry="26"/>'
    )
    parts.append(f'<g fill="{ORANGE}" stroke="{INK}" stroke-width="5">{sil}</g>')
    parts.append(f'<g fill="url(#coat)">{sil}</g>')

    # cream face (clipped)
    parts.append(
        '<g clip-path="url(#headclip)">'
        f'<ellipse cx="160" cy="176" rx="78" ry="44" fill="url(#cream)"/>'
        f'<circle cx="102" cy="166" r="38" fill="url(#cream)"/>'
        f'<circle cx="218" cy="166" r="38" fill="url(#cream)"/>'
        # subtle cream shading under the cheeks
        f'<ellipse cx="160" cy="196" rx="60" ry="16" fill="{CREAM_DARK}" fill-opacity="0.55"/>'
        # forehead white blaze (small diamond)
        f'<path d="M160,84 L171,112 Q160,124 149,112 Z" fill="{CREAM}" fill-opacity="0.0"/>'
        "</g>"
    )

    # eyebrow dots
    parts.append(
        f'<ellipse cx="125" cy="101" rx="10.5" ry="6.8" transform="rotate(-14 125 101)" fill="{CREAM}"/>'
        f'<ellipse cx="195" cy="101" rx="10.5" ry="6.8" transform="rotate(14 195 101)" fill="{CREAM}"/>'
    )

    # blush
    parts.append(
        f'<ellipse cx="97" cy="163" rx="15" ry="8.5" fill="{BLUSH}" fill-opacity="{0.55*happy_blush:.3f}"/>'
        f'<ellipse cx="223" cy="163" rx="15" ry="8.5" fill="{BLUSH}" fill-opacity="{0.55*happy_blush:.3f}"/>'
    )

    # eyes
    exl, exr, ey = 124.0 + eye_dx, 196.0 + eye_dx, 131.0 + eye_dy
    if blink:
        for ex in (exl, exr):
            parts.append(
                f'<path d="M {ex-12:.1f},{ey:.1f} Q {ex:.1f},{ey+7:.1f} {ex+12:.1f},{ey:.1f}" '
                f'fill="none" stroke="{INK}" stroke-width="5" stroke-linecap="round"/>'
            )
    elif happy_eyes:
        for ex in (exl, exr):
            parts.append(
                f'<path d="M {ex-12.5:.1f},{ey+5:.1f} Q {ex:.1f},{ey-8:.1f} {ex+12.5:.1f},{ey+5:.1f}" '
                f'fill="none" stroke="{INK}" stroke-width="5.5" stroke-linecap="round"/>'
            )
    else:
        for ex in (exl, exr):
            parts.append(f'<circle cx="{ex:.1f}" cy="{ey:.1f}" r="14.5" fill="{EYE}"/>')
            parts.append(f'<circle cx="{ex-4.8:.1f}" cy="{ey-5.2:.1f}" r="4.8" fill="#FFFFFF"/>')
            parts.append(f'<circle cx="{ex+4.6:.1f}" cy="{ey+5.0:.1f}" r="2.3" fill="#FFFFFF" fill-opacity="0.9"/>')
            parts.append(
                f'<circle cx="{ex:.1f}" cy="{ey:.1f}" r="14.5" fill="none" stroke="{INK}" stroke-width="3" opacity="0.35"/>'
            )

    # nose
    parts.append(
        f'<path d="M151,148 Q160,141 169,148 Q167,159 160,161 Q153,159 151,148 Z" fill="{EYE}"/>'
        f'<ellipse cx="156.5" cy="149.5" rx="3.2" ry="2" fill="#FFFFFF" fill-opacity="0.55"/>'
    )

    # mouth
    if tongue:
        parts.append(
            f'<path d="M 151,164 Q 160,190 169,164 Z" fill="{TONGUE}" stroke="{INK}" stroke-width="4.2" stroke-linejoin="round"/>'
        )
    parts.append(
        f'<path d="M 142,164 Q 151,177 160,164 Q 169,177 178,164" fill="none" '
        f'stroke="{INK}" stroke-width="4.6" stroke-linecap="round" stroke-linejoin="round"/>'
    )
    # whisker dots
    for wx, wy in ((110, 172), (122, 178), (210, 172), (198, 178)):
        parts.append(f'<circle cx="{wx}" cy="{wy}" r="2.1" fill="{INK}" fill-opacity="0.35"/>')

    # a raised waving paw (optional)
    if paw_wave > 0:
        parts.append(
            f'<g transform="translate(0 -8)" opacity="{paw_wave:.2f}">'
            f'<rect x="98" y="196" width="34" height="46" rx="17" transform="rotate(-34 115 218)" '
            f'fill="{ORANGE}" stroke="{INK}" stroke-width="5"/>'
            f'<ellipse cx="96" cy="196" rx="17" ry="15" transform="rotate(-34 96 196)" fill="{CREAM}" stroke="{INK}" stroke-width="4"/>'
            f'</g>'
        )

    parts.append("</g>")  # head group
    parts.append("</svg>")
    return "".join(parts)


# ------------------------------------------------------------------ FX art ---

def heart_path(cx, cy, s, rot=0.0):
    # classic heart with two lobes, s = half width
    d = (
        f"M {cx},{cy + 0.95*s} "
        f"C {cx - 1.35*s},{cy + 0.35*s} {cx - 1.25*s},{cy - 0.75*s} {cx - 0.45*s},{cy - 0.75*s} "
        f"C {cx - 0.15*s},{cy - 0.75*s} {cx},{cy - 0.45*s} {cx},{cy - 0.25*s} "
        f"C {cx},{cy - 0.45*s} {cx + 0.15*s},{cy - 0.75*s} {cx + 0.45*s},{cy - 0.75*s} "
        f"C {cx + 1.25*s},{cy - 0.75*s} {cx + 1.35*s},{cy + 0.35*s} {cx},{cy + 0.95*s} Z"
    )
    return f'<path d="{d}" transform="rotate({rot:.1f} {cx} {cy})"/>'


def sparkle_path(cx, cy, s):
    d = (
        f"M {cx},{cy - s} Q {cx + 0.18*s},{cy - 0.18*s} {cx + s},{cy} "
        f"Q {cx + 0.18*s},{cy + 0.18*s} {cx},{cy + s} "
        f"Q {cx - 0.18*s},{cy + 0.18*s} {cx - s},{cy} "
        f"Q {cx - 0.18*s},{cy - 0.18*s} {cx},{cy - s} Z"
    )
    return f'<path d="{d}"/>'


def fx_svg(body):
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 320 320">'
        f"{body}</svg>"
    )


def blank_svg():
    return fx_svg("")


PIXELS = 480  # 160 pt at @3x


def render(svg, path):
    png = cairosvg.svg2png(bytestring=svg.encode("utf-8"),
                           output_width=PIXELS, output_height=PIXELS)
    with open(path, "wb") as f:
        f.write(png)


def ease_out(t):
    return 1 - (1 - t) ** 3


def ease_in(t):
    return t ** 3


def clamp01(t):
    return 0.0 if t < 0 else 1.0 if t > 1 else t


# ------------------------------------------------------------ main frames ----

def gen_pet(frames_dir):
    """8-frame trot-in-place idle loop."""
    n = 8
    for i in range(n):
        p = i / n * 2 * math.pi
        bob = math.sin(p) * 3.0
        squash = 0.035 * (1 + math.sin(p + 0.9)) - 0.035
        svg = shiba_svg(
            bob=bob,
            head_bob=math.sin(p - 0.4) * 1.4,
            tilt=math.sin(p + 0.2) * 2.0,
            tail=math.sin(2 * p) * 16.0,
            ear_l=math.sin(p + 1.0) * 4.0,
            ear_r=math.sin(p + 2.0) * 4.0,
            leg_l=max(0.0, math.sin(p)) * 5.0,
            leg_r=max(0.0, math.sin(p + math.pi)) * 5.0,
            blink=(i == 5),
            tongue=True,
            squash=squash,
        )
        render(svg, os.path.join(frames_dir, f"pet_{i:02d}.png"))


def gen_fx_pet(frames_dir):
    """Single tap: hearts & sparkles blooming around the head (12 frames)."""
    n = 12
    hearts = [
        # (start frame, x, y, scale, sway, rot)
        (0.0, 118, 78, 13, -16, -12),
        (1.0, 160, 58, 17, 6, 4),
        (2.0, 203, 80, 12, 18, 14),
        (3.5, 140, 92, 10, -8, -6),
        (4.5, 188, 96, 11, 10, 8),
    ]
    for i in range(n):
        t = i / (n - 1)
        e = ease_out(t)
        fade = 1.0 - max(0.0, (t - 0.62) / 0.38)
        body = []
        for (sf, hx, hy, hs, sway, rot) in hearts:
            lt = (i - sf) / 9.0
            if lt < 0 or lt > 1:
                continue
            e2 = ease_out(lt)
            cx = hx + sway * e2
            cy = hy - 46 * e2
            s = hs * (0.45 + 0.75 * ease_out(min(1.0, lt * 2.4)))
            op = min(1.0, lt * 4.0) * (1.0 - max(0.0, (lt - 0.6) / 0.4))
            if op <= 0.01:
                continue
            body.append(
                f'<g opacity="{op:.3f}" fill="{HEART}">'
                f'<g stroke="#FFFFFF" stroke-width="3.5" stroke-opacity="0.85">{heart_path(cx, cy, s, rot)}</g>'
                f'<path fill="{HEART_LIGHT}" fill-opacity="0.85" d="M {cx - s*0.55:.1f},{cy - s*0.45:.1f} '
                f'q {s*0.3:.1f},{-s*0.35:.1f} {s*0.55:.1f},{-s*0.05:.1f} q {-s*0.35:.1f},{-s*0.1:.1f} {-s*0.55:.1f},{s*0.25:.1f} Z"/>'
                "</g>"
            )
        # sparkles
        for (sf, sx, sy, ss) in ((0.5, 96, 116, 9), (2.2, 226, 118, 8), (3.0, 160, 30, 7)):
            lt = (i - sf) / 8.0
            if 0 <= lt <= 1:
                s = ss * math.sin(math.pi * min(1.0, lt * 1.2)) + 1
                body.append(
                    f'<g transform="translate({sx} {sy})" fill="{GOLD}" opacity="{max(0.0, 1.0 - lt):.2f}">'
                    f"{sparkle_path(0, 0, s)}</g>"
                )
        if i == n - 1:
            body = []
        render(fx_svg("".join(body)), os.path.join(frames_dir, f"fx_pet_{i:02d}.png"))


def gen_fx_bark(frames_dir):
    """Double tap: speech bubble 汪! pops above the head (10 frames)."""
    n = 10
    for i in range(n):
        t = i / (n - 1)
        body = []
        if t < 0.22:
            k = ease_out(t / 0.22)
            scale, op = 0.35 + 0.78 * k, min(1.0, k * 2.2)
        elif t < 0.72:
            scale, op = 1.0 + 0.03 * math.sin((t - 0.22) * 30), 1.0
        else:
            k = (t - 0.72) / 0.28
            scale, op = 1.03 - 0.12 * k, 1.0 - k
        if i == n - 1:
            op = 0.0
        if op > 0.01:
            cx, cy = 212, 58
            # bubble
            body.append(
                f'<g opacity="{op:.3f}" transform="translate({cx} {cy}) scale({scale:.3f}) translate({-cx} {-cy})">'
                f'<path d="M 158,34 h 108 a 22,22 0 0 1 22,22 v 26 a 22,22 0 0 1 -22,22 h -74 '
                f'l -20,20 l 4,-20 h -18 a 22,22 0 0 1 -22,-22 v -26 a 22,22 0 0 1 22,-22 Z" '
                f'fill="#FFFFFF" stroke="{INK}" stroke-width="5" stroke-linejoin="round"/>'
                # tail of the bubble pointing to the mouth
                f'<path d="M 196,100 l 6,16 l 14,-14 Z" fill="#FFFFFF" stroke="{INK}" stroke-width="4" stroke-linejoin="round"/>'
                f'<path d="M 190,98 l 26,0 l -14,12 Z" fill="#FFFFFF"/>'
                f'<text x="212" y="86" text-anchor="middle" font-family="ZCOOL KuaiLe" '
                f'font-size="40" fill="{INK}">汪!</text>'
                f"</g>"
            )
            # little shout lines near the mouth
            if 0.1 <= t <= 0.8:
                la = math.sin(t * math.pi)
                for ang, ln in ((-150, 14), (-120, 12), (-30, 12), (0, 14)):
                    x1 = 132 + 20 * math.cos(math.radians(ang))
                    y1 = 152 + 20 * math.sin(math.radians(ang))
                    x2 = 132 + (20 + ln) * math.cos(math.radians(ang))
                    y2 = 152 + (20 + ln) * math.sin(math.radians(ang))
                    body.append(
                        f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" '
                        f'stroke="{INK}" stroke-width="4" stroke-linecap="round" opacity="{0.75*la:.2f}"/>'
                    )
        render(fx_svg("".join(body)), os.path.join(frames_dir, f"fx_bark_{i:02d}.png"))


def gen_fx_sleep(frames_dir):
    """Long press: drifting Z z z (12 frames)."""
    n = 12
    for i in range(n):
        t = i / (n - 1)
        body = []
        for j, (sx, sy, size, off) in enumerate(((198, 100, 34, 0.0), (218, 68, 25, 0.16), (232, 42, 18, 0.32))):
            lt = clamp01((t - off) / 0.55)
            if lt <= 0 or lt >= 1:
                continue
            e = ease_out(lt)
            x = sx + 10 * e + 4 * math.sin(lt * 6 + j)
            y = sy - 14 * e
            op = min(1.0, lt * 4) * (1 - max(0.0, (lt - 0.65) / 0.35))
            body.append(
                f'<g opacity="{op:.3f}" transform="translate({x:.1f} {y:.1f}) rotate({-10 + 6*j:.1f})">'
                f'<text x="0" y="0" text-anchor="middle" font-family="ZCOOL KuaiLe" font-size="{size}" '
                f'fill="{SLEEP_BLUE}" stroke="#FFFFFF" stroke-width="6" stroke-linejoin="round" paint-order="stroke">Z</text>'
                f"</g>"
            )
        render(fx_svg("".join(body)), os.path.join(frames_dir, f"fx_sleep_{i:02d}.png"))


def gen_fx_jump(frames_dir):
    """Swipe up: dust puff + upward chevrons (8 frames)."""
    n = 8
    for i in range(n):
        t = i / (n - 1)
        body = []
        # chevrons under the belly (white halo + gold)
        for j, (cy, off) in enumerate(((266, 0.0), (238, 0.14))):
            lt = clamp01((t - off) / 0.6)
            if 0 < lt < 1:
                op = math.sin(math.pi * lt)
                y = cy - 26 * ease_out(lt)
                d = f"M 138,{y:.1f} L 160,{y-16:.1f} L 182,{y:.1f}"
                body.append(
                    f'<path d="{d}" fill="none" stroke="#FFFFFF" stroke-width="14" stroke-linecap="round" '
                    f'stroke-linejoin="round" opacity="{op*0.9:.2f}"/>'
                    f'<path d="{d}" fill="none" stroke="#F5A623" stroke-width="8" stroke-linecap="round" '
                    f'stroke-linejoin="round" opacity="{op:.2f}"/>'
                )
        # dust cloud at the feet
        lt = clamp01(t / 0.7)
        if 0 < lt < 1:
            op = math.sin(math.pi * lt)
            e = ease_out(lt)
            for dirx in (-1, 1):
                cx0 = 160 + dirx * (58 + 30 * e)
                cy0 = 286 - 10 * e
                for (dx, dy, r) in ((-14, 2, 11), (2, -6, 14), (14, 3, 10)):
                    body.append(
                        f'<circle cx="{cx0 + dirx*dx:.1f}" cy="{cy0 + dy:.1f}" r="{r*(0.6+0.6*e):.1f}" '
                        f'fill="{CREAM}" stroke="{INK}" stroke-width="4" opacity="{op*0.95:.2f}"/>'
                    )
        render(fx_svg("".join(body)), os.path.join(frames_dir, f"fx_jump_{i:02d}.png"))


def gen_fx_run(frames_dir, direction):
    """swipe left/right: speed lines + dust (8 frames)."""
    n = 8
    sgn = -1 if direction == "l" else 1  # lines trail behind motion
    for i in range(n):
        t = i / (n - 1)
        body = []
        lt = clamp01(t / 0.7)
        if 0 < lt < 1:
            op = math.sin(math.pi * lt)
            slide = 26 * ease_out(lt)
            for k, (ly, ln, off) in enumerate(((150, 46, 0.0), (176, 62, 0.08), (204, 40, 0.16), (128, 34, 0.22))):
                a = clamp01((lt - off) / 0.6)
                if a <= 0 or a >= 1:
                    continue
                x1 = 160 + sgn * (64 + slide + 10 * a)
                x2 = x1 + sgn * ln * (0.5 + 0.6 * a)
                body.append(
                    f'<line x1="{x1:.1f}" y1="{ly}" x2="{x2:.1f}" y2="{ly}" stroke="{INK}" stroke-width="6" '
                    f'stroke-linecap="round" opacity="{op * math.sin(math.pi * a) * 0.7:.2f}"/>'
                )
            # dust behind
            for k in range(3):
                a = clamp01((lt - 0.1 * k) / 0.6)
                if 0 < a < 1:
                    x = 160 + sgn * (72 + 30 * a + 10 * k)
                    y = 278 - 8 * a - 4 * k
                    r = 8 + 7 * a
                    body.append(
                        f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r:.1f}" fill="{CREAM}" stroke="{INK}" '
                        f'stroke-width="4" opacity="{math.sin(math.pi * a) * 0.85:.2f}"/>'
                    )
        render(fx_svg("".join(body)), os.path.join(frames_dir, f"fx_run_{direction}_{i:02d}.png"))


def gen_fx_spin(frames_dir):
    """Two-finger tap: orbiting stars & swirl (10 frames)."""
    n = 10
    for i in range(n):
        t = i / (n - 1)
        body = []
        lt = clamp01(t / 0.85)
        if 0 < lt < 1:
            op = math.sin(math.pi * lt)
            ang0 = lt * 2 * math.pi * 1.35
            for k in range(4):
                a = ang0 + k * math.pi / 2
                rx, ry = 92 + 6 * math.sin(lt * 6), 30
                x = 160 + rx * math.cos(a)
                y = 150 + ry * math.sin(a) - 34
                s = 13 + 4 * math.sin(lt * 9 + k)
                body.append(
                    f'<g transform="translate({x:.1f} {y:.1f}) rotate({math.degrees(a):.1f})" fill="#FFC531" '
                    f'stroke="#FFFFFF" stroke-width="4" opacity="{op:.2f}">{sparkle_path(0, 0, s)}</g>'
                )
            # swirl trail
            for k in range(3):
                a1 = ang0 - 0.2 * (k + 1)
                a2 = a1 - 0.5
                x1 = 160 + 96 * math.cos(a1)
                y1 = 150 + 32 * math.sin(a1) - 34
                x2 = 160 + 96 * math.cos(a2)
                y2 = 150 + 32 * math.sin(a2) - 34
                body.append(
                    f'<path d="M {x1:.1f},{y1:.1f} A 96,32 0 0 1 {x2:.1f},{y2:.1f}" fill="none" '
                    f'stroke="#FFFFFF" stroke-width="10" stroke-linecap="round" opacity="{op*0.8:.2f}"/>'
                    f'<path d="M {x1:.1f},{y1:.1f} A 96,32 0 0 1 {x2:.1f},{y2:.1f}" fill="none" '
                    f'stroke="#4FB3F0" stroke-width="5" stroke-linecap="round" opacity="{op*0.95:.2f}"/>'
                )
        render(fx_svg("".join(body)), os.path.join(frames_dir, f"fx_spin_{i:02d}.png"))


def gen_icons(dst):
    """App icon: Shiba face on a warm rounded square."""
    face = shiba_svg(happy_eyes=True, tongue=True)
    inner = face.split("</defs>", 1)[1].rsplit("</svg>", 1)[0]
    # zoom on the head: scale the drawing around (160,150)
    svg = (
        '<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">'
        '<defs><linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">'
        '<stop offset="0" stop-color="#FFE9C4"/><stop offset="1" stop-color="#FFC977"/></linearGradient></defs>'
        '<rect width="1024" height="1024" rx="230" fill="url(#bg)"/>'
        '<circle cx="512" cy="560" r="430" fill="#FFF3DF" fill-opacity="0.55"/>'
        f'<g transform="translate(512 566) scale(2.72) translate(-160 -150)">{inner}</g>'
        "</svg>"
    )
    png = cairosvg.svg2png(bytestring=svg.encode("utf-8"), output_width=1024, output_height=1024)
    with open(dst, "wb") as f:
        f.write(png)


def main():
    os.makedirs(OUT, exist_ok=True)
    gen_pet(OUT)
    gen_fx_pet(OUT)
    gen_fx_bark(OUT)
    gen_fx_sleep(OUT)
    gen_fx_jump(OUT)
    gen_fx_run(OUT, "l")
    gen_fx_run(OUT, "r")
    gen_fx_spin(OUT)
    render(blank_svg(), os.path.join(OUT, "blank.png"))
    gen_icons(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "app", "Assets.xcassets", "AppIcon.appiconset", "icon-1024.png"))
    print("sprites written to", OUT)


if __name__ == "__main__":
    main()
