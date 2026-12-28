#!/usr/bin/env python3
"""Draws the fonts of cikon_ui and writes them as LVGL fonts (4 bpp, no compression, no kerning).

    python3 tools/ui_fonts/make_fonts.py <dir with the ttf files> [out.c]

Needs Pillow. The result is components/cikon_ui/assets/ui_fonts.c, committed, so the build does
not need Python. The built-in Montserrat of LVGL has no Polish letters, these fonts have them. The
symbols (LV_SYMBOL_*) come from the built-in Montserrat 24 as the fallback of the text fonts.

The files are Montserrat-Medium.ttf and Montserrat-SemiBold.ttf from
https://github.com/JulietaUla/Montserrat (fonts/ttf), SIL Open Font License, see OFL.txt here.
    Medium    sha256 dae47428bb041f9716604e0e07b5b0c8585b3bdd8183362f75c69fe7bb3cfaf4
    SemiBold  sha256 b4e1563393d73fdff491a869441245aef31add2ec03d9c97a6dae4de07c52fd0
and LeagueGothic[wdth].ttf from https://github.com/google/fonts (ofl/leaguegothic), SIL Open Font
License, see OFL-LeagueGothic.txt here.
    sha256 3b0e998c9a0034222394ffecdd383e6948259ad037b95555b139a217629ce1d0

The digits of the clock are taller than 255 px, so LVGL needs CONFIG_LV_FONT_FMT_TXT_LARGE.
"""
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFont

ASCII = list(range(0x20, 0x7F))
DEGREE = [0xB0]
# ÓóĄąĆćĘęŁłŃńŚśŹźŻż
POLISH = [0xD3, 0xF3, 0x104, 0x105, 0x106, 0x107, 0x118, 0x119, 0x141, 0x142, 0x143, 0x144,
          0x15A, 0x15B, 0x179, 0x17A, 0x17B, 0x17C]
# ÓĄĆĘŁŃŚŹŻ
POLISH_UPPER = [0xD3, 0x104, 0x106, 0x118, 0x141, 0x143, 0x15A, 0x179, 0x17B]
DIGITS = [ord(c) for c in "0123456789"]
UPPER = [ord(c) for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ"]
# · – › ← →
SIGNS = [0xB7, 0x2013, 0x203A, 0x2190, 0x2192]
TEXT = ASCII + DEGREE + POLISH + SIGNS

# The fonts are a type scale. The name says the role of the text and its step within the role, from
# the largest: l, m, s. The size is set only here, so a font can grow or shrink and keep its name.
#
#   display  large numbers, only the signs they need
#   title    headings, SemiBold
#   body     running text and values, Medium
#   label    captions and the names of things, SemiBold
#   clock    the screen saver, League Gothic: the digits, the seconds and the temperature, the date
#
# symbol, file, size in px, code points, the font with the symbols, digits of one width (a number
# that changes does not move what stands beside it)
FONTS = [
    # the temperature of the weather card
    ("ui_font_display_l", "Montserrat-Medium.ttf", 120, DIGITS + [ord("-")] + DEGREE, None,
     False),
    # the clock
    ("ui_font_display_m", "Montserrat-Medium.ttf", 48, DIGITS + [ord(":"), ord(" ")], None, True),
    # the large numbers and the name of the chip
    ("ui_font_display_s", "Montserrat-Medium.ttf", 40,
     DIGITS + UPPER + [ord(c) for c in " -,."], None, True),
    ("ui_font_title", "Montserrat-SemiBold.ttf", 24, TEXT, "lv_font_montserrat_24", True),
    ("ui_font_body_l", "Montserrat-Medium.ttf", 24, TEXT, "lv_font_montserrat_24", False),
    # the name of a row in a card
    ("ui_font_body_m", "Montserrat-Medium.ttf", 15, TEXT, None, True),
    # a note beside a value
    ("ui_font_body_s", "Montserrat-Medium.ttf", 13, TEXT, None, True),
    # captions in capitals
    ("ui_font_label_l", "Montserrat-SemiBold.ttf", 15, TEXT, None, True),
    # the title of a part of a card
    ("ui_font_label_s", "Montserrat-SemiBold.ttf", 13, TEXT, None, True),
    # the hours and the minutes, digits 330 px tall
    ("ui_font_clock_l", "LeagueGothic[wdth].ttf", 440, DIGITS, None, True),
    # the seconds and the temperature, digits 110 px tall
    ("ui_font_clock_m", "LeagueGothic[wdth].ttf", 146, DIGITS + [ord("-")] + DEGREE, None, True),
    # the date in capitals, 50 px tall
    ("ui_font_clock_s", "LeagueGothic[wdth].ttf", 66,
     DIGITS + UPPER + POLISH_UPPER + [ord(c) for c in " ,"], None, False),
]


def render(font, size, codepoint):
    """One glyph: (advance in 1/16 px, box w, box h, offset x, offset y, 4 bpp pixels)."""
    char = chr(codepoint)
    advance = round(font.getlength(char) * 16)
    side = size * 3
    img = Image.new("L", (side, side), 0)
    # the baseline is at 2/3 of the height, the origin at 1/3 of the width
    ImageDraw.Draw(img).text((size, size * 2), char, font=font, fill=255, anchor="ls")
    box = img.getbbox()
    if box is None:
        return advance, 0, 0, 0, 0, b""
    left, top, right, bottom = box
    pixels = img.crop(box).tobytes()
    levels = [(v * 15 + 127) // 255 for v in pixels]
    if len(levels) % 2:
        levels.append(0)
    packed = bytes((levels[i] << 4) | levels[i + 1] for i in range(0, len(levels), 2))
    return advance, right - left, bottom - top, left - size, size * 2 - bottom, packed


def height_of(glyphs, codepoint):
    advance, w, h, ofs_x, ofs_y, bitmap = glyphs[codepoint]
    return h + ofs_y


def tabular(glyphs):
    """Gives the digits the advance of the widest one, each drawn in the middle of it."""
    widest = max(glyphs[cp][0] for cp in DIGITS if cp in glyphs)
    for cp in DIGITS:
        if cp in glyphs:
            advance, w, h, ofs_x, ofs_y, data = glyphs[cp]
            glyphs[cp] = (widest, w, h, ofs_x + round((widest - advance) / 32), ofs_y, data)


def font_source(symbol, path, size, codepoints, symbols, digits_tabular):
    font = ImageFont.truetype(str(path), size, layout_engine=ImageFont.Layout.BASIC)
    codepoints = sorted(set(codepoints))
    glyphs = {cp: render(font, size, cp) for cp in codepoints}
    if digits_tabular:
        tabular(glyphs)

    bitmap = bytearray()
    entries = ["    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, "
               ".ofs_y = 0} /* id = 0 reserved */,\n"]
    for cp in codepoints:
        advance, w, h, ofs_x, ofs_y, data = glyphs[cp]
        entries.append(f"    {{.bitmap_index = {len(bitmap)}, .adv_w = {advance}, .box_w = {w}, "
                       f".box_h = {h}, .ofs_x = {ofs_x}, .ofs_y = {ofs_y}}}, /* U+{cp:04X} */\n")
        bitmap += data

    # runs of neighbouring code points share one cmap, their glyph ids are neighbours too
    cmaps = []
    start = 0
    for i in range(1, len(codepoints) + 1):
        if i == len(codepoints) or codepoints[i] != codepoints[i - 1] + 1:
            cmaps.append((codepoints[start], i - start, start + 1))
            start = i

    ascent = max(h + ofs_y for _, _, h, _, ofs_y, _ in glyphs.values())
    descent = max(-ofs_y for _, _, _, _, ofs_y, _ in glyphs.values())
    descent = max(descent, 0)
    cap = height_of(glyphs, ord("H") if ord("H") in glyphs else ord("0"))
    x_height = height_of(glyphs, ord("x") if ord("x") in glyphs else ord("0"))

    out = [f"/* {symbol}: {path.stem} {size} px, {len(codepoints)} glyphs, {len(bitmap)} bytes */\n"]
    out.append(f"static const LV_ATTRIBUTE_LARGE_CONST uint8_t {symbol}_bitmap[] = {{\n")
    for i in range(0, len(bitmap), 24):
        out.append("    " + ", ".join(f"0x{b:02x}" for b in bitmap[i:i + 24]) + ",\n")
    out.append("};\n\n")
    out.append(f"static const lv_font_fmt_txt_glyph_dsc_t {symbol}_glyphs[] = {{\n")
    out += entries
    out.append("};\n\n")
    out.append(f"static const lv_font_fmt_txt_cmap_t {symbol}_cmaps[] = {{\n")
    for range_start, length, glyph_id in cmaps:
        out.append(f"    {{.range_start = {range_start}, .range_length = {length}, "
                   f".glyph_id_start = {glyph_id}, .unicode_list = NULL, .glyph_id_ofs_list = NULL, "
                   f".list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}},\n")
    out.append("};\n\n")
    out.append(f"static const lv_font_fmt_txt_dsc_t {symbol}_dsc = {{\n"
               f"    .glyph_bitmap = {symbol}_bitmap,\n    .glyph_dsc = {symbol}_glyphs,\n"
               f"    .cmaps = {symbol}_cmaps,\n    .kern_dsc = NULL,\n    .kern_scale = 0,\n"
               f"    .cmap_num = {len(cmaps)},\n    .bpp = 4,\n    .kern_classes = 0,\n"
               f"    .bitmap_format = 0,\n}};\n\n")
    out.append(f"const lv_font_t {symbol} = {{\n"
               f"    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,\n"
               f"    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,\n"
               f"    .line_height = {ascent + descent},\n    .base_line = {descent},\n"
               f"    .cap_height = {cap},\n    .x_height = {x_height},\n"
               f"    .subpx = LV_FONT_SUBPX_NONE,\n    .underline_position = -{max(1, size // 12)},\n"
               f"    .underline_thickness = {max(1, size // 16)},\n    .static_bitmap = 1,\n"
               f"    .dsc = &{symbol}_dsc,\n"
               f"    .fallback = {'UI_SYMBOLS' if symbols else 'NULL'},\n    .user_data = NULL,\n"
               f"}};\n\n")
    return "".join(out), len(bitmap)


def main():
    source = pathlib.Path(sys.argv[1])
    default = pathlib.Path(__file__).resolve().parents[2] / "components/cikon_ui/assets/ui_fonts.c"
    target = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else default

    out = ["// Generated by tools/ui_fonts/make_fonts.py, do not edit\n", "// clang-format off\n",
           "// Montserrat, Copyright 2024 The Montserrat.Git Project Authors, SIL Open Font License\n",
           "// 1.1 (tools/ui_fonts/OFL.txt). League Gothic, Copyright 2010 The League Gothic Project\n",
           "// Authors, SIL Open Font License 1.1 (tools/ui_fonts/OFL-LeagueGothic.txt). The glyphs\n",
           "// are rendered into bitmaps.\n\n",
           '#include "ui_internal.h"\n\n',
           "#if !LV_FONT_FMT_TXT_LARGE\n"
           "#error The digits of the clock are taller than 255 px: set CONFIG_LV_FONT_FMT_TXT_LARGE\n"
           "#endif\n\n",
           "// The symbols (LV_SYMBOL_*) are not in these fonts\n",
           "#if LV_FONT_MONTSERRAT_24\n#define UI_SYMBOLS (&lv_font_montserrat_24)\n#else\n"
           "#define UI_SYMBOLS NULL\n#endif\n\n"]
    total = 0
    for symbol, name, size, codepoints, symbols, digits_tabular in FONTS:
        text, size_bytes = font_source(symbol, source / name, size, codepoints, symbols,
                                       digits_tabular)
        out.append(text)
        total += size_bytes
        print(f"{symbol}: {size_bytes} bytes of bitmaps")
    target.write_text("".join(out))
    print("wrote", target, "bitmaps", total, "bytes")


if __name__ == "__main__":
    main()
