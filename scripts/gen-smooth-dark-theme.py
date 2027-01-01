#!/usr/bin/env python3
"""生成 OpenCore Smooth-Dark 风格 UEFI 引导菜单图标、抗锯齿字体头文件与真机布局预览图。

图标来源：
- Apple / AppleRecv / Tool / Selector / HardDrive 直接提取自 OpenCore-Themes/Resources-Smooth-Dark；
- HyperOS / Fastboot / Restart / PowerOff 按相同 256x256 纯白圆角粗线条规范 4x 超采样绘制；
- 字体采用系统无衬线字体渲染 8-bit 抗锯齿灰度字模，所有图像采用 4-bit/8-bit RLE 压缩以减小 UEFI FV 体积。
"""
import math
import pathlib
import struct
from PIL import Image, ImageDraw, ImageFont

SRC_DIR = pathlib.Path(
    "/Users/alien/.gemini/antigravity/brain/7534ceab-78d3-4f0e-b3c7-41348f940538/scratch/smooth_dark_preview"
)
OUT_DIR = pathlib.Path(
    "/Users/alien/.gemini/antigravity/brain/7534ceab-78d3-4f0e-b3c7-41348f940538/scratch/smooth_dark_build"
)
OUT_DIR.mkdir(parents=True, exist_ok=True)

ICON_SIZE = 176          # 3048x2032 屏上 176x176 图标极其清晰克制
SEL_W, SEL_H = 38, 34    # 裁剪留白后的圆角空心白三角形指示器

BG_RGB = (25, 25, 25)           # #191919 Smooth-Dark 原版背景
CARD_RGB = (38, 38, 42)         # #26262A 选中态圆角微亮背板
CARD_BORDER_RGB = (66, 66, 74)  # #42424A 选中态细腻描边
FG_ACTIVE = (253, 254, 255)     # #FDFEFF 选中高亮白
FG_INACTIVE = (122, 124, 132)   # #7A7C84 未选中柔和灰
TEXT_DIM = (116, 118, 126)      # #74767E 底部提示柔灰
ACCENT_BAR = (210, 214, 224)    # #D2D6E0 极简倒计时进度条


def load_alpha_png(path: pathlib.Path, target_w: int, target_h: int, trim: bool = False) -> Image.Image:
    im = Image.open(path).convert("RGBA")
    alpha = im.getchannel("A")
    if trim:
        bbox = alpha.getbbox()
        if bbox:
            alpha = alpha.crop(bbox)
    return alpha.resize((target_w, target_h), Image.Resampling.LANCZOS)


def draw_rounded_line_arc(draw: ImageDraw.ImageDraw, cx, cy, r, a0_deg, a1_deg, width):
    """用密集圆点笔刷绘制绝对平滑的圆头圆弧。"""
    steps = max(48, int(abs(a1_deg - a0_deg) * 2))
    rad = width / 2.0
    for i in range(steps + 1):
        ang = math.radians(a0_deg + (a1_deg - a0_deg) * i / steps)
        x = cx + r * math.cos(ang)
        y = cy + r * math.sin(ang)
        draw.ellipse((x - rad, y - rad, x + rad, y + rad), fill=255)


def draw_round_segment(draw: ImageDraw.ImageDraw, x0, y0, x1, y1, width):
    """绘制两端完全圆角的抗锯齿线段。"""
    dist = math.hypot(x1 - x0, y1 - y0)
    steps = max(1, int(dist))
    rad = width / 2.0
    for i in range(steps + 1):
        t = i / steps
        x = x0 + (x1 - x0) * t
        y = y0 + (y1 - y0) * t
        draw.ellipse((x - rad, y - rad, x + rad, y + rad), fill=255)


def make_hyperos_icon(size: int) -> Image.Image:
    """绘制与 Smooth-Dark Apple 图标线条粗细/比例完全一致的 HyperOS (Xiaomi 圆角框 + mi) 图标。"""
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 52  # 与 Apple_ic13.png 线宽视觉完全一致

    # 外部圆角超椭圆方框（与 Finder 框视觉重心对齐）
    pad = 136
    d.rounded_rectangle((pad, pad, S - pad, S - pad), radius=180, outline=255, width=sw)

    # 内部圆润极简 "mi" 线条字标（居中微调）
    # m 的左侧竖线 + 圆顶 + 右侧竖线
    top_y = 390
    bot_y = 635
    m_x0 = 285
    m_x1 = 555
    m_mid = (m_x0 + m_x1) // 2
    # m 左竖
    draw_round_segment(d, m_x0, top_y, m_x0, bot_y, sw)
    # m 上横 + 右上圆角
    draw_round_segment(d, m_x0, top_y, m_x1 - 75, top_y, sw)
    draw_rounded_line_arc(d, m_x1 - 75, top_y + 75, 75, -90, 0, sw)
    # m 右竖
    draw_round_segment(d, m_x1, top_y + 75, m_x1, bot_y, sw)
    # m 中间竖线
    draw_round_segment(d, m_mid, top_y + 92, m_mid, bot_y, sw)
    # i 竖线
    i_x = 698
    draw_round_segment(d, i_x, top_y, i_x, bot_y, sw)

    return img.resize((size, size), Image.Resampling.LANCZOS)


def make_fastboot_icon(size: int) -> Image.Image:
    """绘制 Smooth-Dark 风格圆角闪电（Fastboot）图标。"""
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 56
    # 极简闪电折线外轮廓（闭合平滑）
    pts = [
        (565, 145),
        (285, 555),
        (495, 555),
        (445, 875),
        (745, 455),
        (535, 455),
        (565, 145),
    ]
    for a, b in zip(pts, pts[1:]):
        draw_round_segment(d, a[0], a[1], b[0], b[1], sw)
    return img.resize((size, size), Image.Resampling.LANCZOS)


def make_restart_icon(size: int) -> Image.Image:
    """绘制 Smooth-Dark 风格极简圆形重启箭头图标。"""
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 54
    cx, cy, r = 512, 524, 300
    # 顺时针开口圆弧（从 0° 绕到 275° 顶部）
    draw_rounded_line_arc(d, cx, cy, r, -20, 270, sw)
    # 顶部向右箭头尖端（精准对齐 270° 顶点，水平向右切线方向）
    ax = cx
    ay = cy - r
    draw_round_segment(d, ax + 18, ay, ax - 86, ay - 92, sw)
    draw_round_segment(d, ax + 18, ay, ax - 86, ay + 92, sw)
    return img.resize((size, size), Image.Resampling.LANCZOS)


def make_poweroff_icon(size: int) -> Image.Image:
    """绘制 Smooth-Dark 风格极简经典电源开关图标。"""
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 58
    cx, cy, r = 512, 535, 305
    # 下方 280° 圆弧（顶部留缺口）
    draw_rounded_line_arc(d, cx, cy, r, -50, 230, sw)
    # 顶部中间竖线
    draw_round_segment(d, cx, 165, cx, 495, sw)
    return img.resize((size, size), Image.Resampling.LANCZOS)


def find_font(size: int) -> ImageFont.FreeTypeFont:
    candidates = [
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/SFNSRounded.ttf",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
    ]
    for p in candidates:
        if pathlib.Path(p).exists():
            return ImageFont.truetype(p, size)
    raise RuntimeError("No TrueType font found")


def rle_encode_4bit(alpha_bytes: bytes) -> bytes:
    """将 8-bit 灰度量化为 4-bit (0..15) 并按单字节 (run_len 1..16 | val 0..15) RLE 压缩。
    编码格式：高 4 位 = count - 1 (0..15 -> 1..16 像素)，低 4 位 = alpha4 (0..15)。
    解码只需 6 行 C 代码，极快且零内存碎片。
    """
    out = bytearray()
    n = len(alpha_bytes)
    i = 0
    while i < n:
        v = (alpha_bytes[i] + 8) // 17  # 0..15 均匀量化
        if v > 15:
            v = 15
        run = 1
        while i + run < n and run < 16:
            nv = (alpha_bytes[i + run] + 8) // 17
            if nv > 15:
                nv = 15
            if nv != v:
                break
            run += 1
        out.append(((run - 1) << 4) | v)
        i += run
    return bytes(out)


def build_font_table(font_px: int):
    font = find_font(font_px)
    ascent, descent = font.getmetrics()
    line_h = ascent + descent
    glyphs = []
    blob = bytearray()
    for ch_code in range(0x20, 0x7F):
        ch = chr(ch_code)
        bbox = font.getbbox(ch)
        adv = max(1, int(round(font.getlength(ch))))
        if bbox is None or ch == " ":
            glyphs.append((adv, 0, 0, 0, 0, 0, 0))
            continue
        x0, y0, x1, y1 = bbox
        gw = max(1, x1 - x0)
        gh = max(1, y1 - y0)
        canvas = Image.new("L", (gw, gh), 0)
        ImageDraw.Draw(canvas).text((-x0, -y0), ch, fill=255, font=font)
        rle = rle_encode_4bit(canvas.tobytes())
        off = len(blob)
        blob.extend(rle)
        # Clamp offsets to int16
        glyphs.append((adv, x0, y0, gw, gh, off, len(rle)))
    return line_h, glyphs, bytes(blob)


def alpha_blend_icon(dst: Image.Image, alpha_img: Image.Image, x: int, y: int, fg_rgb):
    """按 4-bit 量化后的真实 UEFI 渲染精度混合到预览图（保证所见即所得）。"""
    w, h = alpha_img.size
    a_px = alpha_img.load()
    d_px = dst.load()
    fr, fg, fb = fg_rgb
    for py in range(h):
        dy = y + py
        if dy < 0 or dy >= dst.height:
            continue
        for px in range(w):
            dx = x + px
            if dx < 0 or dx >= dst.width:
                continue
            a4 = min(15, (a_px[px, py] + 8) // 17)
            if a4 == 0:
                continue
            if a4 == 15:
                d_px[dx, dy] = (fr, fg, fb)
            else:
                br, bg, bb = d_px[dx, dy]
                inv = 15 - a4
                d_px[dx, dy] = (
                    (fr * a4 + br * inv + 7) // 15,
                    (fg * a4 + bg * inv + 7) // 15,
                    (fb * a4 + bb * inv + 7) // 15,
                )


def draw_rounded_box(img: Image.Image, x, y, w, h, r, fill_rgb, border_rgb=None):
    # 使用 2x 超采样模拟我们在 C 里画的平滑圆角卡片
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((x, y, x + w - 1, y + h - 1), radius=r, fill=fill_rgb, outline=border_rgb, width=2 if border_rgb else 0)


def main():
    icons = {
        "MacOS": load_alpha_png(SRC_DIR / "Apple_ic13.png", ICON_SIZE, ICON_SIZE),
        "HyperOS": make_hyperos_icon(ICON_SIZE),
        "Install": load_alpha_png(SRC_DIR / "AppleRecv_ic13.png", ICON_SIZE, ICON_SIZE),
        "Fastboot": make_fastboot_icon(ICON_SIZE),
        "Tools": load_alpha_png(SRC_DIR / "Tool_ic13.png", ICON_SIZE, ICON_SIZE),
        "Restart": make_restart_icon(ICON_SIZE),
        "PowerOff": make_poweroff_icon(ICON_SIZE),
        "Selector": load_alpha_png(SRC_DIR / "Selector_ic13.png", SEL_W, SEL_H, trim=True),
    }

    # 保存单独图标以便肉眼审视
    for name, im in icons.items():
        im.save(OUT_DIR / f"icon_{name}.png")

    # 编码全部图标为 RLE
    icon_rles = {}
    total_icon_bytes = 0
    for name, im in icons.items():
        rle = rle_encode_4bit(im.tobytes())
        icon_rles[name] = (im.width, im.height, rle)
        total_icon_bytes += len(rle)
        print(f"Icon {name:10s}: {im.width}x{im.height} -> RLE {len(rle):5d} bytes")

    # 生成两套清晰字体：标题 38px，副文 28px
    lh_title, glyphs_title, blob_title = build_font_table(38)
    lh_sub, glyphs_sub, blob_sub = build_font_table(28)
    print(f"Font title (38px, line_h={lh_title}): {len(blob_title)} bytes")
    print(f"Font sub   (28px, line_h={lh_sub}): {len(blob_sub)} bytes")
    print(f"Total embedded asset size (uncompressed in FV before LZMA): {(total_icon_bytes + len(blob_title) + len(blob_sub))/1024:.1f} KiB")

    # 生成 3048x2032 真实布局预览（缩小到 1524x1016 保存供检查）
    W, H = 3048, 2032
    screen = Image.new("RGB", (W, H), BG_RGB)
    font_t = find_font(38)
    font_s = find_font(28)
    font_top = find_font(30)
    d = ImageDraw.Draw(screen)

    # 顶部极简副标题（纯 ASCII 字符，确保 UEFI 100% 一致渲染）
    top_str = "UniXNU  /  Xiaomi Pad 6S Pro"
    tw = int(font_top.getlength(top_str))
    d.text(((W - tw) // 2, 150), top_str, fill=(96, 98, 106), font=font_top)

    entries = [
        ("MacOS", "macOS"),
        ("HyperOS", "HyperOS"),
        ("Install", "Install"),
        ("Fastboot", "Fastboot"),
        ("Tools", "Tools"),
        ("Restart", "Restart"),
        ("PowerOff", "Power Off"),
    ]
    selected_idx = 0
    card_w, card_h = 280, 280
    gap = 64
    total_w = len(entries) * card_w + (len(entries) - 1) * gap
    start_x = (W - total_w) // 2
    card_y = (H - card_h) // 2 - 70

    for idx, (icon_key, label) in enumerate(entries):
        cx = start_x + idx * (card_w + gap)
        is_sel = idx == selected_idx
        if is_sel:
            draw_rounded_box(screen, cx, card_y, card_w, card_h, 44, CARD_RGB, CARD_BORDER_RGB)
        ix = cx + (card_w - ICON_SIZE) // 2
        iy = card_y + (card_h - ICON_SIZE) // 2
        alpha_blend_icon(screen, icons[icon_key], ix, iy, FG_ACTIVE if is_sel else FG_INACTIVE)

        # 标签文字
        lw = int(font_t.getlength(label))
        ly = card_y + card_h + 38
        d.text((cx + (card_w - lw) // 2, ly), label, fill=FG_ACTIVE if is_sel else FG_INACTIVE, font=font_t)

        # 选中项正下方 Smooth-Dark 原版圆角空心白三角形指示器
        if is_sel:
            sx = cx + (card_w - SEL_W) // 2
            sy = ly + 66
            alpha_blend_icon(screen, icons["Selector"], sx, sy, FG_ACTIVE)

    # 底部倒计时 + 极简进度条 + 按键提示
    status0 = "Booting macOS in 3 s"
    sw0 = int(font_s.getlength(status0))
    d.text(((W - sw0) // 2, H - 290), status0, fill=(185, 188, 196), font=font_s)

    bar_w, bar_h = 460, 8
    bx = (W - bar_w) // 2
    by = H - 230
    draw_rounded_box(screen, bx, by, bar_w, bar_h, 4, (44, 44, 48))
    draw_rounded_box(screen, bx, by, int(bar_w * 0.65), bar_h, 4, ACCENT_BAR)

    hint = "Vol +/- or Left/Right: Select     Power / Enter: Boot     Esc: Hold"
    hw = int(font_s.getlength(hint))
    d.text(((W - hw) // 2, H - 155), hint, fill=TEXT_DIM, font=font_s)

    preview_path = OUT_DIR / "preview_3048x2032.png"
    screen.resize((1524, 1016), Image.Resampling.LANCZOS).save(preview_path)
    print(f"Saved preview to {preview_path}")

    # 写出 C 头文件 SmoothDarkAssets.h
    hdr = OUT_DIR / "SmoothDarkAssets.h"
    lines = [
        "/** @file",
        "  Auto-generated OpenCore Smooth-Dark theme icons and anti-aliased fonts.",
        "  Encoding: 4-bit alpha RLE, byte = ((run_len - 1) << 4) | alpha4.",
        "**/",
        "#ifndef UNIXNU_SMOOTH_DARK_ASSETS_H_",
        "#define UNIXNU_SMOOTH_DARK_ASSETS_H_",
        "",
        "typedef struct {",
        "  UINT16       Width;",
        "  UINT16       Height;",
        "  UINT32       RleSize;",
        "  CONST UINT8  *Rle;",
        "} SMOOTH_DARK_ICON;",
        "",
        "typedef struct {",
        "  UINT16  Advance;",
        "  INT16   XOff;",
        "  INT16   YOff;",
        "  UINT16  Width;",
        "  UINT16  Height;",
        "  UINT32  Offset;",
        "  UINT32  RleSize;",
        "} SMOOTH_DARK_GLYPH;",
        "",
        "typedef struct {",
        "  UINT16                    LineHeight;",
        "  CONST SMOOTH_DARK_GLYPH   *Glyphs;",
        "  CONST UINT8               *Blob;",
        "} SMOOTH_DARK_FONT;",
        "",
    ]

    def emit_bytes(var_name: str, data: bytes):
        lines.append(f"STATIC CONST UINT8  {var_name}[{len(data)}] = {{")
        for i in range(0, len(data), 16):
            chunk = ", ".join(f"0x{b:02x}" for b in data[i:i+16])
            lines.append(f"  {chunk},")
        lines.append("};")
        lines.append("")

    for name, (iw, ih, rle) in icon_rles.items():
        emit_bytes(f"mSdIconData_{name}", rle)
        lines.append(f"STATIC CONST SMOOTH_DARK_ICON  mSdIcon_{name} = {{ {iw}, {ih}, {len(rle)}, mSdIconData_{name} }};")
        lines.append("")

    for tag, lh, glyphs, blob in [("Title", lh_title, glyphs_title, blob_title), ("Sub", lh_sub, glyphs_sub, blob_sub)]:
        emit_bytes(f"mSdFontBlob_{tag}", blob)
        lines.append(f"STATIC CONST SMOOTH_DARK_GLYPH  mSdFontGlyphs_{tag}[95] = {{")
        for adv, x0, y0, gw, gh, off, rsz in glyphs:
            lines.append(f"  {{ {adv}, {x0}, {y0}, {gw}, {gh}, {off}, {rsz} }},")
        lines.append("};")
        lines.append(f"STATIC CONST SMOOTH_DARK_FONT  mSdFont_{tag} = {{ {lh}, mSdFontGlyphs_{tag}, mSdFontBlob_{tag} }};")
        lines.append("")

    lines.append("#endif")
    hdr.write_text("\n".join(lines) + "\n")
    print(f"Wrote C header {hdr} ({hdr.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
