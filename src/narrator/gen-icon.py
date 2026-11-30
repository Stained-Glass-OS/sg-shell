#!/usr/bin/python3
# Narrator's icon, drawn here: a purple speech bubble with three sound waves.
# Our own drawing, generated at build time.
#
#   gen-icon.py OUT.ico
#
# Copyright (C) 2026 Stained Glass OS contributors
# SPDX-License-Identifier: AGPL-3.0-or-later
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import sgicon  # noqa: E402  (tools/sgicon.py: sizes, reduction, the .ico)


def draw(size):
    s = size
    u = s / 16.0
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    purple, white = (112, 48, 192, 255), (255, 255, 255, 255)
    d.rounded_rectangle([1 * u, 2 * u, 15 * u, 12 * u], radius=2.5 * u, fill=purple)
    d.polygon([(4 * u, 11 * u), (4 * u, 15 * u), (8 * u, 11 * u)], fill=purple)
    w = max(1, int(1.1 * u))
    for i, r in enumerate((1.6, 3.2, 4.8)):
        d.arc([5 * u - r * u, 7 * u - r * u, 5 * u + r * u, 7 * u + r * u], -55, 55, fill=white, width=w)
    return im


sgicon.write_ico(sys.argv[1], draw)
