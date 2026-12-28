#!/usr/bin/env python3
"""Builds the README previews (contact sheets, trot GIF, action sheet)."""
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
SPR = os.path.join(ROOT, "resources", "shiba-sprites")
DOCS = os.path.join(ROOT, "docs")
os.makedirs(DOCS, exist_ok=True)

BG = (255, 247, 234)
INK = (74, 44, 24)
WARM = (255, 224, 178)


def font(size):
    try:
        return ImageFont.truetype("/root/.fonts/ZCOOLKuaiLe-Regular.ttf", size)
    except Exception:
        return ImageFont.load_default()


def load(name):
    return Image.open(os.path.join(SPR, name)).convert("RGBA")


def rounded(draw, box, r, fill):
    draw.rounded_rectangle(box, radius=r, fill=fill)


def pet_sheet():
    frames = [load(f"pet_{i:02d}.png") for i in range(8)]
    cell = 300
    cols = 4
    pad, top = 24, 64
    W = cols * cell + 2 * pad
    H = 2 * cell + top + pad + 34
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    d.text((pad, 16), "柴犬桌宠 · 8 帧小跑循环", font=font(30), fill=INK)
    for i, fr in enumerate(frames):
        x = pad + (i % cols) * cell
        y = top + (i // cols) * cell
        rounded(d, (x + 6, y + 6, x + cell - 6, y + cell - 6), 26, (255, 250, 240))
        fr = fr.resize((cell - 30, cell - 30))
        img.paste(fr, (x + 15, y + 15), fr)
    d.text((pad, H - 30), "pet_00.png … pet_07.png  (480×480 @3x → 160 pt)",
           font=font(16), fill=(150, 110, 70))
    img.save(os.path.join(DOCS, "pet_sheet.png"))
    print("pet_sheet.png")


def trot_gif():
    frames = [load(f"pet_{i:02d}.png").resize((240, 240)) for i in range(8)]
    bg = Image.new("RGBA", (240, 240), BG + (255,))
    out = []
    for fr in frames:
        out.append(Image.alpha_composite(bg, fr).convert("P", palette=Image.ADAPTIVE))
    out[0].save(os.path.join(DOCS, "shiba_trot.gif"), save_all=True, append_images=out[1:],
                duration=125, loop=0, disposal=2)
    print("shiba_trot.gif")


def actions_sheet():
    acts = [
        ("fx_pet", 12, "单击 → 摸头爱心"),
        ("fx_bark", 10, "双击 → 汪!"),
        ("fx_sleep", 12, "长按 → 打盹 Zzz"),
        ("fx_jump", 8, "上滑 → 蹦跳"),
        ("fx_run_l", 8, "左滑 → 小跑"),
        ("fx_run_r", 8, "右滑 → 小跑"),
        ("fx_spin", 10, "双指 → 转圈"),
    ]
    picks = [4, 3, 5, 4, 3, 3, 4]
    cell = 210
    cols = 4
    rows = 2
    pad = 22
    W = cols * cell + pad * 2
    H = 56 + rows * (cell + 44) + pad
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    d.text((pad, 12), "交互动作：单击 / 双击 / 长按 / 上滑 / 左右滑 / 双指", font=font(28), fill=INK)
    for i, (name, n, label) in enumerate(acts):
        x = pad + (i % cols) * cell
        y = 56 + (i // cols) * (cell + 44)
        rounded(d, (x + 4, y + 4, x + cell - 4, y + cell + 2), 22, (52, 62, 86))
        fr = load(f"{name}_{picks[i]:02d}.png").resize((cell - 20, cell - 20))
        img.paste(fr, (x + 10, y + 10), fr)
        d.text((x + 12, y + cell + 6), label, font=font(17), fill=(120, 82, 48))
    # last cell = the pet on a light tile for contrast
    x = pad + 3 * cell
    y = 56 + (cell + 44)
    rounded(d, (x + 4, y + 4, x + cell - 4, y + cell + 2), 22, (255, 250, 240))
    fr = load("pet_03.png").resize((cell - 20, cell - 20))
    img.paste(fr, (x + 10, y + 10), fr)
    d.text((x + 12, y + cell + 6), "主角 · 赤柴", font=font(17), fill=(120, 82, 48))
    img.save(os.path.join(DOCS, "actions_sheet.png"))
    print("actions_sheet.png")


def icon_preview():
    icon = Image.open(os.path.join(ROOT, "app", "Assets.xcassets", "AppIcon.appiconset",
                                   "icon-1024.png")).convert("RGBA")
    icon.resize((256, 256)).save(os.path.join(DOCS, "appicon-256.png"))
    print("appicon-256.png")


if __name__ == "__main__":
    pet_sheet()
    trot_gif()
    actions_sheet()
    icon_preview()
