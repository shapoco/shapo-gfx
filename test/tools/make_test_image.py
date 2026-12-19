#!/usr/bin/env python3
"""Generate test/data/test_image.png (13x7, procedural RGBA) and its headers in
every pixel format with bin/img2cpp, plus the keyed (--out-key) ones. test/tools_test.cpp recomputes the same
pixels and compares them with the generated textures.

  python3 test/tools/make_test_image.py
"""

import os
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "data")
BIN = os.path.join(HERE, "..", "..", "bin", "img2cpp")


def pixel(x, y):
    # Keep in sync with testImagePixel() in test/tools_test.cpp
    return ((x * 19) % 256, (y * 36) % 256, (x * y * 7) % 256, 0 if (x + y) % 5 == 0 else 255)


def main():
    img = Image.new("RGBA", (13, 7))
    for y in range(7):
        for x in range(13):
            img.putpixel((x, y), pixel(x, y))
    png = os.path.join(DATA, "test_image.png")
    img.save(png)
    for fmt in ("rgb565_swapped", "rgb565", "argb4444", "rgb444", "gray1"):
        out = os.path.join(DATA, f"test_image_{fmt}.hpp")
        subprocess.check_call([sys.executable, BIN, "-f", fmt, "--namespace", f"test_image_{fmt}",
                               "--name", "texture", png, out])
    # The key is what pixel(1, 1) quantizes to in each format: escaped there
    for fmt in ("rgb565_swapped", "rgb565", "rgb444"):
        out = os.path.join(DATA, f"test_image_{fmt}_keyed.hpp")
        subprocess.check_call([sys.executable, BIN, "-f", fmt, "--out-key", "#102408",
                               "--namespace", f"test_image_{fmt}_keyed", "--name", "texture", png, out])

    # Compressed (--compress): the small image, a larger one whose stream
    # uses dynamic Huffman codes and long matches, and the same stored
    # (level 0), each beside the uncompressed header it must expand to
    big = Image.new("RGBA", (96, 64))
    for y in range(64):
        for x in range(96):
            if y < 16:
                c = (200, 40, 40, 255)                      # flat: long matches
            elif y < 32:
                c = ((x * 8) % 256, 128, (y * 16) % 256, 255)  # a repeating gradient
            else:
                n = (x * 73856093 ^ y * 19349663 ^ (x * y) * 83492791) & 0xFFFFFF  # noise: literals
                c = (n & 255, (n >> 8) & 255, (n >> 16) & 255, 255 if (x + y) % 7 else 0)
            big.putpixel((x, y), c)
    big_png = os.path.join(DATA, "test_image_big.png")
    big.save(big_png)
    for src, stem, fmt, extra in (
            (png, "test_image_rgb565_swapped_compressed", "rgb565_swapped", []),
            (big_png, "test_image_big_rgb565_swapped", "rgb565_swapped", None),
            (big_png, "test_image_big_rgb565_swapped_compressed", "rgb565_swapped", []),
            (big_png, "test_image_big_rgb565_swapped_stored", "rgb565_swapped", ["--compress-level", "0"]),
            (big_png, "test_image_big_argb4444", "argb4444", None),
            (big_png, "test_image_big_argb4444_compressed", "argb4444", [])):
        opts = [] if extra is None else ["--compress"] + extra
        subprocess.check_call([sys.executable, BIN, "-f", fmt, "--namespace", stem, "--name", "texture"]
                              + opts + [src, os.path.join(DATA, stem + ".hpp")])


if __name__ == "__main__":
    main()
