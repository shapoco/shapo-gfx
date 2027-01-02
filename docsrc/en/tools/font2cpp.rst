font2cpp: Converting TrueType Fonts to C++ Code
################################################################################

``bin/font2cpp`` converts a TrueType / OpenType font into a C++ header of antialiased bitmap fonts
(LVGL fonts, see :doc:`../gfx2d/fonts`), one per size, holding only the characters asked for.
It runs `lv_font_conv <https://github.com/lvgl/lv_font_conv>`_ and wraps its output so that the header can be
included as it is.

.. code-block:: sh

   bin/font2cpp --size 24 MyFont.ttf my_font.hpp                       # ASCII, 24 px: fonts::MyFont24
   bin/font2cpp --size 18 --size 32 --name Jp --chars-from 'app/*.cpp' NotoSansJP-Bold.ttf jp.hpp
   bin/font2cpp --size 40 --no-ascii --chars "0123456789:." --name Digits MyFont.ttf digits.hpp
   bin/font2cpp --size 16 --range 0x3040-0x30FF --range 0xA0-0xFF MyFont.ttf kana.hpp

.. code-block:: cpp

   #include "jp.hpp"

   g.setFont(&fonts::Jp32);
   g.drawString(10, 10, "東京 晴れ");

.. important::

   ``--chars-from`` takes the characters of the files it reads, so it covers the text written in the program's
   sources and nothing else. Text that arrives at run time (weather conditions, place names, messages from a
   server) needs its characters named with ``--chars`` or ``--range``, or a file of the possible strings given to
   ``--chars-from``. A character the font lacks is drawn as nothing: check the screen with real data. A whole CJK
   range is megabytes; list the strings the service can send instead where that is possible.

Node.js is required: the tool runs ``lv_font_conv`` if it is on the path and ``npx --yes lv_font_conv`` otherwise
(which downloads it on first use). The script itself needs no Python package.

Options
================================================================================

.. csv-table::
   :header: "Option", "Default", "Description"

   "``--size N``", "Required", "Height in pixels. Repeat it for several sizes; each becomes a font named ``<name><size>``"
   "``--name``", "From the file name, in CamelCase", "Base name of the fonts"
   "``--namespace``", "``fonts``", "Namespace of the fonts"
   "``--bpp``", "``4``", "Bits per pixel: 1, 2, 4 or 8. 4 gives 16 levels, which is enough for smooth text; 1 gives the smallest data"
   "``--chars TEXT``", "None", "Characters to include, as a string"
   "``--chars-from FILE``", "None", "Includes every character of a UTF-8 file. Repeatable, and a quoted pattern (``'app/*.cpp'``) is expanded by the tool, so the set can follow the string literals of the program"
   "``--range R``", "None", "A range of code points in lv_font_conv's syntax (``0x3040-0x309F``, ``0xE9``). Repeatable"
   "``--no-ascii``", "Off", "Leaves out ASCII (0x20 to 0x7E), which is otherwise always included"
   "``--compress``", "Off", "Keeps the bitmaps RLE-compressed. Smaller, but drawing needs ``SHAPOGFX2D_LVGL_FONT_COMPRESSED`` and an arena, and is slower"
   "``--no-kerning``", "Off", "Leaves out the kerning tables"
   "``--lv-font-conv CMD``", "Found automatically", "The command that runs lv_font_conv"

Characters the font has no glyph for are listed and left out (drawing one advances by nothing).

Output
================================================================================

.. code-block:: cpp

   #include "shapoco/gfx2d/lv_font_conv.h"

   namespace fonts {
   namespace Jp32_data {              // the tables of lv_font_conv, one namespace per font
   using namespace shapoco::gfx2d;
   inline const uint8_t glyph_bitmap[] = { ... };
   ...
   }
   inline const shapoco::gfx2d::lv_font_t &Jp32 = Jp32_data::Jp32;
   }  // namespace fonts

- The definitions are ``inline``: the header can be included from every file that draws text, and the program holds one
  copy of the data. (The headers of the other tools define ``static`` data and belong in one .cpp file.)
- Data size is roughly the number of glyphs times their area times ``bpp / 8``: ASCII and 64 Japanese characters of
  a bold typeface at 32 px and 4 bits per pixel take 45 KB of flash. Convert only the characters the program shows.
- **The line box follows the glyphs converted.** lv_font_conv takes the line height and the baseline from the tallest
  and the lowest glyph of the set, so a font of digits only has no room below the baseline, and two sizes or two
  character sets of one typeface do not share a line height by proportion. To place text by what is visible instead of by
  the line box, use the ink box of ``textMetrics()`` (:doc:`../gfx2d/graphics2d`).
- The license of the typeface governs the generated bitmaps (see "Using your own fonts" in :doc:`../gfx2d/fonts`).
