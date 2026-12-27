#!/usr/bin/env python3
"""Draws the icons of cikon_ui and writes them as A8 LVGL images (the skin recolors them).

    python3 tools/ui_icons/make_icons.py [out.c]

Needs Pillow. The result is components/cikon_ui/assets/ui_icons.c, committed, so the build does
not need Python. The Ethernet icon repeats the shape of the web dashboard (16 unit grid, scaled
by 4). The Thread icon is the Thread mark, drawn to the measures of
https://brands.home-assistant.io/thread/icon@2x.png. THREAD and its mark are trademarks of the
Thread Group. The Bluetooth mark is a trademark of the Bluetooth SIG.
"""
import math
import pathlib
import sys

from PIL import Image, ImageChops, ImageDraw

GRID = 64  # the drawings are made on a 64 unit grid
SS = 8  # supersampling, the downscale gives the smooth edges
TILE_SIZE = 72
LINK_SIZE = 32
RADIO_SIZE = 20
WEATHER_SIZE = (56, 46)  # wider than tall like the clouds, drawn in pixels
DETAIL_SIZE = 32


def dims(size):
    return size if isinstance(size, tuple) else (size, size)


def canvas(size):
    w, h = dims(size)
    return Image.new("L", (w * SS, h * SS), 0)


def unit(size):
    # The weather icons are drawn in their own pixels, the others on the 64 unit grid
    return SS if isinstance(size, tuple) else size * SS / GRID


def line(draw, u, x0, y0, x1, y1, width):
    draw.line([x0 * u, y0 * u, x1 * u, y1 * u], fill=255, width=round(width * u))
    for x, y in ((x0, y0), (x1, y1)):
        r = width / 2
        draw.ellipse([(x - r) * u, (y - r) * u, (x + r) * u, (y + r) * u], fill=255)


def dot(draw, u, x, y, r, fill=255):
    draw.ellipse([(x - r) * u, (y - r) * u, (x + r) * u, (y + r) * u], fill=fill)


def arc_round(draw, u, cx, cy, radius, a0, a1, width):
    draw.arc([(cx - radius) * u, (cy - radius) * u, (cx + radius) * u, (cy + radius) * u], a0, a1,
             fill=255, width=round(width * u))
    for angle in (a0, a1):
        dot(draw, u, cx + radius * math.cos(math.radians(angle)),
            cy + radius * math.sin(math.radians(angle)), width / 2)


def lamp(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    d.polygon([v * u for v in (21, 8, 43, 8, 52, 33, 12, 33)], fill=255)
    d.rectangle([29.5 * u, 33 * u, 34.5 * u, 50 * u], fill=255)
    d.rounded_rectangle([17 * u, 50 * u, 47 * u, 57 * u], radius=3.5 * u, fill=255)
    return img


def ceiling(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([6 * u, 6 * u, 58 * u, 11 * u], radius=2.5 * u, fill=255)
    d.rectangle([30 * u, 10 * u, 34 * u, 19 * u], fill=255)
    d.pieslice([12 * u, -1 * u, 52 * u, 39 * u], 0, 180, fill=255)
    line(d, u, 32, 45, 32, 54, 3.4)
    line(d, u, 20, 43, 15, 50, 3.4)
    line(d, u, 44, 43, 49, 50, 3.4)
    return img


def strip(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)

    def wave(x):
        return 32 + 9 * math.sin(2 * math.pi * (x - 8) / 48)

    points = [(8 + i * 0.25, wave(8 + i * 0.25)) for i in range(int(48 / 0.25) + 1)]
    d.line([c * u for p in points for c in p], fill=255, width=round(9 * u), joint="curve")
    for x, y in (points[0], points[-1]):
        dot(d, u, x, y, 4.5)
    for x in (12, 22, 32, 42, 52):
        dot(d, u, x, wave(x), 2.4, fill=0)
    return img


# A band centered on its radius, with round ends on that same radius
def arc_band(draw, u, cx, cy, radius, a0, a1, width):
    outer = radius + width / 2
    draw.arc([(cx - outer) * u, (cy - outer) * u, (cx + outer) * u, (cy + outer) * u], a0, a1,
             fill=255, width=round(width * u))
    for angle in (a0, a1):
        dot(draw, u, cx + radius * math.cos(math.radians(angle)),
            cy + radius * math.sin(math.radians(angle)), width / 2)


# The dot and as many arcs as the signal allows, level 4 is the full icon
def wifi(level):
    def draw(size):
        img, u = canvas(size), unit(size)
        d = ImageDraw.Draw(img)
        dot(d, u, 32, 49, 5.5)
        for i, radius in enumerate((14, 26, 38)):
            if i + 2 <= level:
                arc_band(d, u, 32, 50, radius, 225, 315, 7.5)
        return img
    return draw


def ethernet(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([(8.8 - 3) * u, (18 - 3) * u, (55.2 + 3) * u, (46 + 3) * u],
                        radius=8.6 * u, outline=255, width=round(6 * u))
    for x in (20, 32, 44):
        line(d, u, x, 46, x, 37, 6)
    return img


# The circle of the mark is solid and the T in it cut out, so the skin colors the circle. The
# measures are those of the 512 px mark, scaled to the 64 unit grid.
def thread(size):
    img, u = canvas(size), unit(size)
    ImageDraw.Draw(img).ellipse([2 * u, 2 * u, 62 * u, 62 * u], fill=255)
    cut = Image.new("L", img.size, 0)
    d = ImageDraw.Draw(cut)
    s, w = 1 / 8, 52 / 8

    def band(cx, cy, radius, a0, a1):
        outer = radius + w / 2
        d.arc([(cx - outer) * u, (cy - outer) * u, (cx + outer) * u, (cy + outer) * u], a0, a1,
              fill=255, width=round(w * u))

    band(173 * s, 297 * s, 68 * s, 90, 270)  # the hook on the left, up round to the bar
    d.rectangle([173 * s * u, (229 * s - w / 2) * u, 331.5 * s * u, (229 * s + w / 2) * u],
                fill=255)  # the bar
    band(331.5 * s, 176.5 * s, 52.5 * s, 170, 460)  # the loop, over the top into the stem
    d.rectangle([(278.5 * s - w / 2) * u, 176.5 * s * u, (278.5 * s + w / 2) * u, 64 * u],
                fill=255)  # the stem, down through the circle's edge
    return ImageChops.subtract(img, cut)


def bluetooth(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    line(d, u, 31, 8, 31, 56, 5)  # the stem
    line(d, u, 31, 8, 45, 21, 5)
    line(d, u, 45, 21, 18, 44, 5)
    line(d, u, 31, 56, 45, 43, 5)
    line(d, u, 45, 43, 18, 20, 5)
    return img


# Four nodes, each linked to the others
def mesh(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    nodes = [(32, 11), (11, 49), (53, 49), (32, 35)]
    for i, a in enumerate(nodes):
        for b in nodes[i + 1:]:
            line(d, u, *a, *b, 3.6)
    for x, y in nodes:
        dot(d, u, x, y, 7.5)
    return img


def sun_rays(draw, u, cx, cy, inner, outer, width):
    for k in range(8):
        a = math.radians(k * 45)
        line(draw, u, cx + inner * math.cos(a), cy + inner * math.sin(a),
             cx + outer * math.cos(a), cy + outer * math.sin(a), width)


def sun(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    dot(d, u, 28, 23, 10.5)
    sun_rays(d, u, 28, 23, 15.5, 21.5, 4.2)
    return img


# The sun behind a cloud, the cloud (cloud_front) is drawn over it
def sun_peek(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    dot(d, u, 18, 18, 8.5)
    sun_rays(d, u, 18, 18, 12.8, 17.5, 3.6)
    return img


# The shape of the Meteocons cloud: a long flat body with a small bump and a big one on it, the
# body is about three times as long as it is high. Around (28, 23), scale and shift move it.
def cloud_shape(draw, u, scale=1.0, shift_x=0.0, shift_y=0.0):
    def p(x, y):
        return 28 + (x - 28) * scale + shift_x, 23 + (y - 23) * scale + shift_y

    def circle(x, y, r):
        cx, cy = p(x, y)
        dot(draw, u, cx, cy, r * scale)

    x0, y0 = p(4, 21.1)
    x1, y1 = p(52, 37.1)
    draw.rounded_rectangle([x0 * u, y0 * u, x1 * u, y1 * u], radius=8 * scale * u, fill=255)
    circle(18.9, 19.2, 8.2)
    circle(32.8, 20.3, 11.4)


def cloud(size):
    img, u = canvas(size), unit(size)
    cloud_shape(ImageDraw.Draw(img), u)
    return img


# Smaller and lower, to leave the sun peeking out behind it
def cloud_front(size):
    img, u = canvas(size), unit(size)
    cloud_shape(ImageDraw.Draw(img), u, 0.92, 3, 4)
    return img


# Higher, to leave room for rain or snow under it
def cloud_high(size):
    img, u = canvas(size), unit(size)
    cloud_shape(ImageDraw.Draw(img), u, 0.86, 0, -5)
    return img


def rain(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    for x in (18, 28, 38):
        line(d, u, x + 1, 33, x - 2, 42, 3.4)
    return img


def snow(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    for x, y in ((17, 36.5), (39, 36.5), (28, 40.5)):
        for k in range(3):
            a = math.radians(k * 60 + 90)
            dx, dy = 3.9 * math.cos(a), 3.9 * math.sin(a)
            line(d, u, x - dx, y - dy, x + dx, y + dy, 2.2)
    return img


# Points up, the screen turns it to where the wind blows
def wind_arrow(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    d.polygon([v * u for v in (32, 6, 50, 52, 32, 42, 14, 52)], fill=255)
    return img


def drop(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    dot(d, u, 32, 40, 16)
    d.polygon([v * u for v in (32, 4, 46.5, 33, 17.5, 33)], fill=255)
    return img


def gauge(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    arc_round(d, u, 32, 36, 24, 150, 390, 6)
    line(d, u, 32, 36, 44, 22, 5)
    dot(d, u, 32, 36, 6)
    return img


def umbrella(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    d.pieslice([6 * u, 8 * u, 58 * u, 60 * u], 180, 360, fill=255)
    line(d, u, 32, 30, 32, 50, 5)
    arc_round(d, u, 25, 50, 7, 0, 180, 5)
    return img


# Half a sun over the horizon
def horizon(size):
    img, u = canvas(size), unit(size)
    d = ImageDraw.Draw(img)
    line(d, u, 6, 54, 58, 54, 5)
    d.pieslice([18 * u, 34 * u, 46 * u, 62 * u], 180, 360, fill=255)
    for a in (200, 240, 300, 340):
        r = math.radians(a)
        line(d, u, 32 + 19 * math.cos(r), 48 + 19 * math.sin(r), 32 + 25 * math.cos(r),
             48 + 25 * math.sin(r), 4.5)
    return img


def leaf(size):
    img, u = canvas(size), unit(size)
    shape = Image.new("L", img.size, 0)
    ImageDraw.Draw(shape).ellipse([20 * u, 4 * u, 44 * u, 60 * u], fill=255)
    img.paste(shape.rotate(-45, resample=Image.BICUBIC, center=(32 * u, 32 * u)), (0, 0))
    line(ImageDraw.Draw(img), u, 8, 56, 20, 44, 4)
    return img


# The Thread page draws its icons with a line, round at the ends and the corners, on a box of
# `side` units
def line_icon(side, width, paint):
    def draw(size):
        img = canvas(size)
        paint(ImageDraw.Draw(img), size * SS / side, width)
        return img
    return draw


def path(draw, u, width, points, closed=False):
    if closed:
        points = points + points[:1]
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        line(draw, u, x0, y0, x1, y1, width)


# The line on the outline, half of it out like in SVG
def ring(draw, u, width, cx, cy, r):
    outer = r + width / 2
    draw.ellipse([(cx - outer) * u, (cy - outer) * u, (cx + outer) * u, (cy + outer) * u],
                 outline=255, width=round(width * u))


def frame(draw, u, width, x0, y0, x1, y1, radius):
    w = width / 2
    draw.rounded_rectangle([(x0 - w) * u, (y0 - w) * u, (x1 + w) * u, (y1 + w) * u],
                           radius=(radius + w) * u, outline=255, width=round(width * u))


def node_device(d, u, w):  # a screen on its stand
    frame(d, u, w, 4, 6, 24, 19, 2.5)
    line(d, u, 10, 23, 18, 23, w)
    line(d, u, 14, 19, 14, 23, w)


def node_router(d, u, w):
    ring(d, u, w, 14, 14, 4)
    for x0, y0, x1, y1 in ((14, 4, 14, 10), (14, 18, 14, 24), (4, 14, 10, 14), (18, 14, 24, 14)):
        line(d, u, x0, y0, x1, y1, w)


def node_wifi(d, u, w):
    dot(d, u, 14, 21, w * 0.8)
    for radius in (6, 11):
        d.arc([(14 - radius - w / 2) * u, (21 - radius - w / 2) * u, (14 + radius + w / 2) * u,
               (21 + radius + w / 2) * u], 225, 315, fill=255, width=round(w * u))
        for angle in (225, 315):
            dot(d, u, 14 + radius * math.cos(math.radians(angle)),
                21 + radius * math.sin(math.radians(angle)), w / 2)


def node_mesh(d, u, w):
    for x, y in ((14, 6), (6, 21), (22, 21)):
        ring(d, u, w, x, y, 3)
    line(d, u, 12.4, 8.6, 7.6, 18.4, w)
    line(d, u, 15.6, 8.6, 20.4, 18.4, w)
    line(d, u, 9, 21, 19, 21, w)


def node_border_router(d, u, w):  # a box with its lights, wired up and down
    frame(d, u, w, 4, 9, 24, 19, 3)
    for x in (9, 14, 19):
        dot(d, u, x, 14, w / 2)
    for x0, y0, x1, y1 in ((9, 9, 9, 5), (19, 9, 19, 5), (9, 19, 9, 23), (19, 19, 19, 23)):
        line(d, u, x0, y0, x1, y1, w)


def node_ethernet(d, u, w):  # the socket
    path(d, u, w, [(6, 8), (22, 8), (22, 18), (18, 18), (18, 22), (10, 22), (10, 18), (6, 18)],
         closed=True)
    for x in (10, 14, 18):
        line(d, u, x, 12, x, 14, w)


def node_internet(d, u, w):  # the globe
    ring(d, u, w, 14, 14, 10)
    line(d, u, 4, 14, 24, 14, w)
    half = w / 2
    d.ellipse([(9.5 - half) * u, (4 - half) * u, (18.5 + half) * u, (24 + half) * u], outline=255,
              width=round(w * u))


# A link that is down: a gap cut across the icon, a thin slash in it from the top left down
def crossed_out(paint):
    def draw(size):
        img = paint(size)
        w, h = img.size
        d = ImageDraw.Draw(img)
        x0, y0, x1, y1 = 0.14 * w, 0.12 * h, 0.86 * w, 0.88 * h
        for fill, width in ((0, 0.19 * w), (255, 0.075 * w)):
            d.line([x0, y0, x1, y1], fill=fill, width=round(width))
            for x, y in ((x0, y0), (x1, y1)):
                d.ellipse([x - width / 2, y - width / 2, x + width / 2, y + width / 2], fill=fill)
        return img
    return draw


NODE_SIZE = 26

ICONS = [
    ("lamp", lamp, TILE_SIZE),
    ("ceiling", ceiling, TILE_SIZE),
    ("strip", strip, TILE_SIZE),
    ("wifi_1", wifi(1), LINK_SIZE),
    ("wifi_2", wifi(2), LINK_SIZE),
    ("wifi_3", wifi(3), LINK_SIZE),
    ("wifi_4", wifi(4), LINK_SIZE),
    ("ethernet", ethernet, LINK_SIZE),
    ("wifi_off", crossed_out(wifi(4)), LINK_SIZE),
    ("ethernet_off", crossed_out(ethernet), LINK_SIZE),
    ("thread_off", crossed_out(thread), LINK_SIZE),
    ("thread", thread, LINK_SIZE),
    # The radios of the processor
    ("radio_wifi", wifi(4), RADIO_SIZE),
    ("radio_bluetooth", bluetooth, RADIO_SIZE),
    ("radio_mesh", mesh, RADIO_SIZE),
    # The forecast icons are layers: the one behind (sun, rain, snow) and the cloud over it
    ("wx_sun", sun, WEATHER_SIZE),
    ("wx_sun_peek", sun_peek, WEATHER_SIZE),
    ("wx_cloud", cloud, WEATHER_SIZE),
    ("wx_cloud_front", cloud_front, WEATHER_SIZE),
    ("wx_cloud_high", cloud_high, WEATHER_SIZE),
    ("wx_rain", rain, WEATHER_SIZE),
    ("wx_snow", snow, WEATHER_SIZE),
    # The weather details
    ("wind", wind_arrow, DETAIL_SIZE),
    ("drop", drop, DETAIL_SIZE),
    ("gauge", gauge, DETAIL_SIZE),
    ("umbrella", umbrella, DETAIL_SIZE),
    ("horizon", horizon, DETAIL_SIZE),
    ("leaf", leaf, DETAIL_SIZE),
    # The stops on the way from Thread to the internet, on a box of 28 units
    ("node_device", line_icon(28, 2.2, node_device), NODE_SIZE),
    ("node_mesh", line_icon(28, 2.2, node_mesh), NODE_SIZE),
    ("node_router", line_icon(28, 2.2, node_router), NODE_SIZE),
    ("node_border_router", line_icon(28, 2.2, node_border_router), NODE_SIZE),
    ("node_ethernet", line_icon(28, 2.2, node_ethernet), NODE_SIZE),
    ("node_wifi", line_icon(28, 2.2, node_wifi), NODE_SIZE),
    ("node_ethernet_off", crossed_out(line_icon(28, 2.2, node_ethernet)), NODE_SIZE),
    ("node_wifi_off", crossed_out(line_icon(28, 2.2, node_wifi)), NODE_SIZE),
    ("node_internet", line_icon(28, 2.2, node_internet), NODE_SIZE),
]


def main():
    default = pathlib.Path(__file__).resolve().parents[2] / "components/cikon_ui/assets/ui_icons.c"
    target = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else default
    out = ["// Generated by tools/ui_icons/make_icons.py, do not edit\n", "// clang-format off\n",
           '#include "ui_internal.h"\n\n']
    for name, draw, size in ICONS:
        w, h = dims(size)
        data = draw(size).resize((w, h), Image.LANCZOS).tobytes()
        out.append(f"static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t "
                   f"ui_icon_{name}_map[] = {{\n")
        for i in range(0, len(data), 16):
            out.append("    " + ", ".join(str(b) for b in data[i:i + 16]) + ",\n")
        out.append("};\n")
        out.append(f"const lv_image_dsc_t ui_icon_{name} = {{\n"
                   f"    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, "
                   f".w = {w}, .h = {h}, .stride = {w}}},\n"
                   f"    .data_size = sizeof(ui_icon_{name}_map),\n"
                   f"    .data = ui_icon_{name}_map,\n}};\n\n")
    target.write_text("".join(out))
    print("wrote", target)


if __name__ == "__main__":
    main()
