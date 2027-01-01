#!/usr/bin/env python3
"""生成 OpenCore Smooth-Dark 两行分层 UEFI 引导菜单图标、抗锯齿字体头文件与真机布局预览图。

视觉层级：
- 主行（操作系统）：macOS / HyperOS 使用 176x176 粗白圆角线条大图标 + 280x280 选中圆角卡片 + 下方原版空心白三角 Selector；
- 次行（维护与电源工具）：Init Data / Fastboot / Tools / Restart / Power Off 使用紧凑圆角胶囊按钮 + 44x44 精致小图标 + 28px 字体，
  其中高危操作 Init Data 在选中态使用暗红警示胶囊，与普通工具清晰区分。
"""
import math
import pathlib
from PIL import Image, ImageChops, ImageDraw, ImageFont

REPO_ROOT = pathlib.Path(__file__).resolve().parents[1]
MI_REF_PNG = REPO_ROOT / "assets" / "hyperos-mi-ref.png"

SRC_DIR = pathlib.Path(
    "/Users/alien/.gemini/antigravity/brain/7534ceab-78d3-4f0e-b3c7-41348f940538/scratch/smooth_dark_preview"
)
OUT_DIR = pathlib.Path(
    "/Users/alien/.gemini/antigravity/brain/7534ceab-78d3-4f0e-b3c7-41348f940538/scratch/smooth_dark_build"
)
OUT_DIR.mkdir(parents=True, exist_ok=True)

OS_ICON_SIZE = 176       # 主行 OS 大图标
TOOL_ICON_SIZE = 44      # 次行工具胶囊内小图标
SEL_W, SEL_H = 38, 34    # 主行选中项下方圆角空心白三角

BG_RGB = (25, 25, 25)            # #191919 Smooth-Dark 原版背景
CARD_RGB = (38, 38, 42)          # #26262A 主行选中圆角卡片
CARD_BORDER_RGB = (66, 66, 74)   # #42424A 主行选中描边
PILL_BG = (31, 31, 35)           # #1F1F23 次行未选中胶囊底
PILL_BORDER = (49, 49, 55)       # #313137 次行未选中胶囊细框
PILL_SEL_BG = (48, 48, 54)       # #303036 次行选中胶囊底
PILL_SEL_BORDER = (138, 140, 150)# #8A8C96 次行选中高亮框
DANGER_BG = (54, 28, 32)         # #361C20 高危项选中暗红底
DANGER_BORDER = (224, 92, 92)    # #E05C5C 高危项选中警示框
DANGER_FG = (255, 178, 178)      # #FFB2B2 高危项选中浅红文字/图标
DANGER_IDLE_FG = (166, 114, 118) # #A67276 高危项未选中低饱和微红提示
FG_ACTIVE = (253, 254, 255)      # #FDFEFF 选中纯白
FG_INACTIVE = (122, 124, 132)    # #7A7C84 未选中柔灰
PILL_IDLE_FG = (144, 146, 154)   # #90929A 次行未选中文字/图标
TEXT_DIM = (116, 118, 126)       # #74767E 底部提示
ACCENT_BAR = (210, 214, 224)     # #D2D6E0 倒计时进度条


def load_alpha_png(path: pathlib.Path, target_w: int, target_h: int, trim: bool = False) -> Image.Image:
    im = Image.open(path).convert("RGBA")
    alpha = im.getchannel("A")
    if trim:
        bbox = alpha.getbbox()
        if bbox:
            alpha = alpha.crop(bbox)
    return alpha.resize((target_w, target_h), Image.Resampling.LANCZOS)


def draw_rounded_line_arc(draw: ImageDraw.ImageDraw, cx, cy, r, a0_deg, a1_deg, width):
    steps = max(48, int(abs(a1_deg - a0_deg) * 2))
    rad = width / 2.0
    for i in range(steps + 1):
        ang = math.radians(a0_deg + (a1_deg - a0_deg) * i / steps)
        x = cx + r * math.cos(ang)
        y = cy + r * math.sin(ang)
        draw.ellipse((x - rad, y - rad, x + rad, y + rad), fill=255)


def draw_round_segment(draw: ImageDraw.ImageDraw, x0, y0, x1, y1, width):
    dist = math.hypot(x1 - x0, y1 - y0)
    steps = max(1, int(dist))
    rad = width / 2.0
    for i in range(steps + 1):
        t = i / steps
        x = x0 + (x1 - x0) * t
        y = y0 + (y1 - y0) * t
        draw.ellipse((x - rad, y - rad, x + rad, y + rad), fill=255)


def make_hyperos_icon(size: int) -> Image.Image:
    """从官方原版超椭圆 MI Logo 精准提取超椭圆描边（与 Finder 等线宽）与完整 MI 字标。"""
    S = 1024
    im_s = Image.open(MI_REF_PNG).convert("RGBA").resize((S, S), Image.Resampling.LANCZOS)
    _, _, b, a = im_s.split()
    apx, bpx = a.load(), b.load()

    # 提取橙色区域（alpha > 0 且蓝色通道低）
    orange = Image.new("L", (S, S), 0)
    opx = orange.load()
    for y in range(S):
        for x in range(S):
            av = apx[x, y]
            if av > 0 and bpx[x, y] < 160:
                opx[x, y] = av

    # 凸超椭圆按行扫描填充完整外轮廓
    outer_solid = Image.new("L", (S, S), 0)
    spx = outer_solid.load()
    for y in range(S):
        xs = [x for x in range(S) if opx[x, y] > 16]
        if not xs:
            continue
        x0, x1 = xs[0], xs[-1]
        for x in range(x0, x1 + 1):
            spx[x, y] = opx[x, y] if (x < x0 + 6 or x > x1 - 6) else 255

    # 实心超椭圆减去橙色区域即得 100% 原版抗锯齿 MI 字标
    mi_exact = ImageChops.subtract(outer_solid, orange)

    inner = 744
    pad = (S - inner) // 2
    outer_pad = Image.new("L", (S, S), 0)
    outer_pad.paste(outer_solid.resize((inner, inner), Image.Resampling.LANCZOS), (pad, pad))

    # 0.888 内缩比例使外框线宽与 Finder (Apple_ic13) 视觉完全等粗
    hole = int(round(inner * 0.888))
    hpad = (S - hole) // 2
    hole_pad = Image.new("L", (S, S), 0)
    hole_pad.paste(outer_solid.resize((hole, hole), Image.Resampling.LANCZOS), (hpad, hpad))
    ring = ImageChops.subtract(outer_pad, hole_pad)

    mi_sz = int(round(inner * 0.90))
    mpad = (S - mi_sz) // 2
    mi_pad = Image.new("L", (S, S), 0)
    mi_pad.paste(mi_exact.resize((mi_sz, mi_sz), Image.Resampling.LANCZOS), (mpad, mpad))

    return ImageChops.lighter(ring, mi_pad).resize((size, size), Image.Resampling.LANCZOS)


def make_fastboot_icon(size: int) -> Image.Image:
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 78  # 小尺寸下加粗一点，缩小到 44px 依然锐利清晰
    pts = [
        (565, 130),
        (275, 555),
        (495, 555),
        (440, 890),
        (755, 455),
        (535, 455),
        (565, 130),
    ]
    for a, b in zip(pts, pts[1:]):
        draw_round_segment(d, a[0], a[1], b[0], b[1], sw)
    return img.resize((size, size), Image.Resampling.LANCZOS)


def make_restart_icon(size: int) -> Image.Image:
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 80
    cx, cy, r = 512, 530, 305
    draw_rounded_line_arc(d, cx, cy, r, -20, 270, sw)
    ax, ay = cx, cy - r
    draw_round_segment(d, ax + 20, ay, ax - 100, ay - 105, sw)
    draw_round_segment(d, ax + 20, ay, ax - 100, ay + 105, sw)
    return img.resize((size, size), Image.Resampling.LANCZOS)


def make_poweroff_icon(size: int) -> Image.Image:
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 80
    cx, cy, r = 512, 540, 305
    draw_rounded_line_arc(d, cx, cy, r, -48, 228, sw)
    draw_round_segment(d, cx, 145, cx, 495, sw)
    return img.resize((size, size), Image.Resampling.LANCZOS)


def make_init_data_icon(size: int) -> Image.Image:
    """绘制清晰的圆角警示/重置数据图标（44px 下比繁复齿轮更易读）。"""
    S = 1024
    img = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(img)
    sw = 76
    # 圆角警示三角 + 感叹号（高危数据重置一眼辨识）
    p_top = (512, 165)
    p_bl = (155, 815)
    p_br = (869, 815)
    draw_round_segment(d, p_top[0], p_top[1], p_br[0], p_br[1], sw)
    draw_round_segment(d, p_br[0], p_br[1], p_bl[0], p_bl[1], sw)
    draw_round_segment(d, p_bl[0], p_bl[1], p_top[0], p_top[1], sw)
    # 感叹号竖线与圆点
    draw_round_segment(d, 512, 390, 512, 585, sw)
    d.ellipse((512 - 44, 685 - 44, 512 + 44, 685 + 44), fill=255)
    return img.resize((size, size), Image.Resampling.LANCZOS)


def find_font(size: int) -> ImageFont.FreeTypeFont:
    for p in (
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/SFNSRounded.ttf",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
    ):
        if pathlib.Path(p).exists():
            return ImageFont.truetype(p, size)
    raise RuntimeError("No TrueType font found")


def rle_encode_4bit(alpha_bytes: bytes) -> bytes:
    out = bytearray()
    n = len(alpha_bytes)
    i = 0
    while i < n:
        v = min(15, (alpha_bytes[i] + 8) // 17)
        run = 1
        while i + run < n and run < 16:
            nv = min(15, (alpha_bytes[i + run] + 8) // 17)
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
        gw, gh = max(1, x1 - x0), max(1, y1 - y0)
        canvas = Image.new("L", (gw, gh), 0)
        ImageDraw.Draw(canvas).text((-x0, -y0), ch, fill=255, font=font)
        rle = rle_encode_4bit(canvas.tobytes())
        off = len(blob)
        blob.extend(rle)
        glyphs.append((adv, x0, y0, gw, gh, off, len(rle)))
    return line_h, glyphs, bytes(blob)


def alpha_blend_icon(dst: Image.Image, alpha_img: Image.Image, x: int, y: int, fg_rgb):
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


def draw_rounded_box(img: Image.Image, x, y, w, h, r, fill_rgb, border_rgb=None, bw=2):
    ImageDraw.Draw(img).rounded_rectangle(
        (x, y, x + w - 1, y + h - 1),
        radius=r,
        fill=fill_rgb,
        outline=border_rgb,
        width=bw if border_rgb else 0,
    )


def render_preview(icons, selected_id: str, out_path: pathlib.Path):
    W, H = 3048, 2032
    screen = Image.new("RGB", (W, H), BG_RGB)
    font_t = find_font(40)
    font_s = find_font(28)
    d = ImageDraw.Draw(screen)

    top_str = "UniXNU  /  Xiaomi Pad 6S Pro"
    tw = int(font_s.getlength(top_str))
    d.text(((W - tw) // 2, 130), top_str, fill=(96, 98, 106), font=font_s)

    # 主行：操作系统大卡片
    os_entries = [
        ("xnu", "MacOS", "macOS"),
        ("hyperos", "HyperOS", "HyperOS"),
    ]
    card_w, card_h, gap = 300, 300, 120
    total_os_w = len(os_entries) * card_w + (len(os_entries) - 1) * gap
    os_start_x = (W - total_os_w) // 2
    card_y = 540

    for idx, (eid, ikey, label) in enumerate(os_entries):
        cx = os_start_x + idx * (card_w + gap)
        is_sel = eid == selected_id
        if is_sel:
            draw_rounded_box(screen, cx, card_y, card_w, card_h, 48, CARD_RGB, CARD_BORDER_RGB, bw=2)
        ix = cx + (card_w - OS_ICON_SIZE) // 2
        iy = card_y + (card_h - OS_ICON_SIZE) // 2
        alpha_blend_icon(screen, icons[ikey], ix, iy, FG_ACTIVE if is_sel else FG_INACTIVE)

        lw = int(font_t.getlength(label))
        ly = card_y + card_h + 38
        d.text((cx + (card_w - lw) // 2, ly), label, fill=FG_ACTIVE if is_sel else FG_INACTIVE, font=font_t)

        if is_sel:
            sx = cx + (card_w - SEL_W) // 2
            sy = ly + 66
            alpha_blend_icon(screen, icons["Selector"], sx, sy, FG_ACTIVE)

    # 极细淡雅分隔线
    sep_w = 560
    d.rectangle(((W - sep_w) // 2, 1145, (W + sep_w) // 2, 1146), fill=(44, 44, 48))

    # 次行：维护/设置/电源类紧凑胶囊按钮
    tool_entries = [
        ("install", "Install", "Init Data", True),
        ("fastboot", "Fastboot", "Fastboot", False),
        ("reset", "Restart", "Restart", False),
        ("shutdown", "PowerOff", "Power Off", False),
    ]
    pill_w, pill_h, p_gap = 250, 88, 36
    total_tool_w = len(tool_entries) * pill_w + (len(tool_entries) - 1) * p_gap
    tool_start_x = (W - total_tool_w) // 2
    pill_y = 1235

    for idx, (eid, ikey, label, is_danger) in enumerate(tool_entries):
        px = tool_start_x + idx * (pill_w + p_gap)
        is_sel = eid == selected_id
        if is_sel:
            bg = DANGER_BG if is_danger else PILL_SEL_BG
            bd = DANGER_BORDER if is_danger else PILL_SEL_BORDER
            fg = DANGER_FG if is_danger else FG_ACTIVE
        else:
            bg = PILL_BG
            bd = (72, 42, 46) if is_danger else PILL_BORDER
            fg = DANGER_IDLE_FG if is_danger else PILL_IDLE_FG
        draw_rounded_box(screen, px, pill_y, pill_w, pill_h, 44, bg, bd, bw=2)

        lw = int(font_s.getlength(label))
        content_w = TOOL_ICON_SIZE + 18 + lw
        content_x = px + (pill_w - content_w) // 2
        iy = pill_y + (pill_h - TOOL_ICON_SIZE) // 2
        alpha_blend_icon(screen, icons[ikey], content_x, iy, fg)
        d.text((content_x + TOOL_ICON_SIZE + 18, pill_y + (pill_h - 34) // 2 - 1), label, fill=fg, font=font_s)

    # 底部状态区
    if selected_id == "install":
        s0 = "Erase macOS Data and initialize it from this installation seed?"
        d.text(((W - int(font_s.getlength(s0))) // 2, H - 300), s0, fill=(248, 113, 113), font=font_s)
        s1 = "<  Cancel  >"
        d.text(((W - int(font_s.getlength(s1))) // 2, H - 220), s1, fill=FG_ACTIVE, font=font_s)
        s2 = "Volume keys: choose     Power key: confirm"
        d.text(((W - int(font_s.getlength(s2))) // 2, H - 145), s2, fill=TEXT_DIM, font=font_s)
    else:
        s0 = "Booting macOS in 3 s"
        d.text(((W - int(font_s.getlength(s0))) // 2, H - 295), s0, fill=(185, 188, 196), font=font_s)
        bar_w, bar_h = 460, 8
        bx, by = (W - bar_w) // 2, H - 230
        draw_rounded_box(screen, bx, by, bar_w, bar_h, 4, (44, 44, 48))
        draw_rounded_box(screen, bx, by, int(bar_w * 0.66), bar_h, 4, ACCENT_BAR)
        hint = "Vol +/- or Left/Right: Select     Power / Enter: Boot     Esc: Hold"
        d.text(((W - int(font_s.getlength(hint))) // 2, H - 155), hint, fill=TEXT_DIM, font=font_s)

    screen.resize((1524, 1016), Image.Resampling.LANCZOS).save(out_path)


def main():
    icons = {
        "MacOS": load_alpha_png(SRC_DIR / "Apple_ic13.png", OS_ICON_SIZE, OS_ICON_SIZE),
        "HyperOS": make_hyperos_icon(OS_ICON_SIZE),
        "Install": make_init_data_icon(TOOL_ICON_SIZE),
        "Fastboot": make_fastboot_icon(TOOL_ICON_SIZE),
        "Tools": load_alpha_png(SRC_DIR / "Tool_ic13.png", TOOL_ICON_SIZE, TOOL_ICON_SIZE),
        "Restart": make_restart_icon(TOOL_ICON_SIZE),
        "PowerOff": make_poweroff_icon(TOOL_ICON_SIZE),
        "Selector": load_alpha_png(SRC_DIR / "Selector_ic13.png", SEL_W, SEL_H, trim=True),
    }

    icon_rles = {}
    total_icon_bytes = 0
    for name, im in icons.items():
        rle = rle_encode_4bit(im.tobytes())
        icon_rles[name] = (im.width, im.height, rle)
        total_icon_bytes += len(rle)
        print(f"Icon {name:10s}: {im.width:3d}x{im.height:<3d} -> RLE {len(rle):5d} bytes")

    lh_title, glyphs_title, blob_title = build_font_table(40)
    lh_sub, glyphs_sub, blob_sub = build_font_table(28)
    print(f"Font title (40px, line_h={lh_title}): {len(blob_title)} bytes")
    print(f"Font sub   (28px, line_h={lh_sub}): {len(blob_sub)} bytes")
    print(f"Total embedded asset size: {(total_icon_bytes + len(blob_title) + len(blob_sub))/1024:.1f} KiB")

    render_preview(icons, "xnu", OUT_DIR / "preview_tworow_os.png")
    render_preview(icons, "install", OUT_DIR / "preview_tworow_danger.png")

    hdr = OUT_DIR / "SmoothDarkAssets.h"
    lines = [
        "/** @file",
        "  Auto-generated OpenCore Smooth-Dark two-row theme icons and anti-aliased fonts.",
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
    print(f"Wrote {hdr} ({hdr.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
