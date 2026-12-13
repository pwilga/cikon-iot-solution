#!/usr/bin/env python3
"""Turns a device's display.yaml into the settings the display component is built with.

Run from cikon_display/CMakeLists.txt at configure time. Writes display_generated.h into the
component's build directory and prints the panel type on stdout, which picks the backend source.

A bad display.yaml exits non-zero with a message naming the field, which CMake turns into a
configure error.
"""

import argparse
import re
import sys
from pathlib import Path

import yaml

# Settings of a parallel RGB panel. All are required, plus type and data_gpios.
RGB_NUMBERS = (
    "width", "height", "frame_buffers",
    "pclk_hz", "pclk_gpio", "de_gpio",
    "hsync_gpio", "hsync_pulse_width", "hsync_back_porch", "hsync_front_porch",
    "vsync_gpio", "vsync_pulse_width", "vsync_back_porch", "vsync_front_porch",
)
RGB_OPTIONAL = {"pclk_active_neg", "backlight"}
RGB_DATA_PINS = 16  # the frame buffer is RGB565


class ConfigError(Exception):
    pass


def display_gen_is_number(value):
    return type(value) is int and value >= 0


def display_gen_load(path):
    config = yaml.safe_load(path.read_text())
    if not isinstance(config, dict):
        raise ConfigError("expected a map of settings")

    if config.get("type") != "rgb":
        raise ConfigError("'type' must be rgb")

    required = set(RGB_NUMBERS) | {"type", "data_gpios"}
    missing = required - config.keys()
    if missing:
        raise ConfigError(f"missing {sorted(missing)}")
    unknown = config.keys() - required - RGB_OPTIONAL
    if unknown:
        raise ConfigError(f"unknown {sorted(unknown)}")

    for key in RGB_NUMBERS:
        if not display_gen_is_number(config[key]):
            raise ConfigError(f"'{key}' must be a whole number, zero or more")

    pins = config["data_gpios"]
    if (not isinstance(pins, list) or len(pins) != RGB_DATA_PINS
            or not all(display_gen_is_number(pin) for pin in pins)):
        raise ConfigError(f"'data_gpios' must list {RGB_DATA_PINS} pins")

    # One frame cannot be protected from tearing and takes as much memory as two
    if config["frame_buffers"] not in (2, 3):
        raise ConfigError("'frame_buffers' must be 2 or 3")

    if not isinstance(config.get("pclk_active_neg", False), bool):
        raise ConfigError("'pclk_active_neg' must be true or false")

    backlight = config.get("backlight")
    if backlight is not None and not re.fullmatch(r"[a-z0-9_]+", str(backlight)):
        raise ConfigError("'backlight' must be a light's command name, such as lcd_backlight")

    return config


def display_gen_emit_header(config, source_name):
    backlight = config.get("backlight")
    pins = ", ".join(str(pin) for pin in config["data_gpios"])

    panel = [
        "#define DISPLAY_RGB_PANEL_CONFIG",
        "    {",
        "        .clk_src = LCD_CLK_SRC_DEFAULT,",
        "        .timings =",
        "            {",
        f"                .pclk_hz = {config['pclk_hz']},",
        f"                .h_res = {config['width']},",
        f"                .v_res = {config['height']},",
        f"                .hsync_pulse_width = {config['hsync_pulse_width']},",
        f"                .hsync_back_porch = {config['hsync_back_porch']},",
        f"                .hsync_front_porch = {config['hsync_front_porch']},",
        f"                .vsync_pulse_width = {config['vsync_pulse_width']},",
        f"                .vsync_back_porch = {config['vsync_back_porch']},",
        f"                .vsync_front_porch = {config['vsync_front_porch']},",
        f"                .flags = {{.pclk_active_neg = {int(config.get('pclk_active_neg', False))}}},",
        "            },",
        f"        .data_width = {RGB_DATA_PINS},",
        "        .in_color_format = LCD_COLOR_FMT_RGB565,",
        "        .out_color_format = LCD_COLOR_FMT_RGB565,",
        f"        .num_fbs = {config['frame_buffers']},",
        "        .dma_burst_size = 64,",
        f"        .hsync_gpio_num = {config['hsync_gpio']},",
        f"        .vsync_gpio_num = {config['vsync_gpio']},",
        f"        .de_gpio_num = {config['de_gpio']},",
        f"        .pclk_gpio_num = {config['pclk_gpio']},",
        "        .disp_gpio_num = -1,",
        f"        .data_gpio_nums = {{{pins}}},",
        "        .flags = {.fb_in_psram = 1},",
        "    }",
    ]

    return "\n".join([
        f"// Generated from {source_name} by display_gen.py, do not edit",
        "#pragma once",
        "",
        f"#define DISPLAY_TYPE_{config['type'].upper()}",
        f"#define DISPLAY_WIDTH {config['width']}",
        f"#define DISPLAY_HEIGHT {config['height']}",
        f"#define DISPLAY_FRAME_BUFFERS {config['frame_buffers']}",
        "#define DISPLAY_BACKLIGHT " + (f'"{backlight}"' if backlight else "NULL"),
        "",
        " \\\n".join(panel),
        "",
    ])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("yaml", type=Path)
    parser.add_argument("--out-header", type=Path, required=True)
    args = parser.parse_args()

    try:
        config = display_gen_load(args.yaml)
    except ConfigError as e:
        print(f"{args.yaml}: {e}", file=sys.stderr)
        return 1

    args.out_header.write_text(display_gen_emit_header(config, args.yaml.name))
    print(config["type"])
    return 0


if __name__ == "__main__":
    sys.exit(main())
