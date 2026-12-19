#!/bin/sh
# Regenerates test/data/font2cpp_test_font.hpp, the header the tests of
# bin/font2cpp read (test/tools_test.cpp, test/lvfont_test.cpp).
# Needs Node.js (lv_font_conv through npx) and DejaVu Sans.
set -e
cd "$(dirname "$0")/../.."
FONT="${1:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
bin/font2cpp --size 16 --name TestFont --namespace test_fonts --no-ascii \
  --chars "ABCabc012 " --range 0xE9 "$FONT" test/data/font2cpp_test_font.hpp
