# Sphinx configuration for the Japanese user guide; see ../conf_common.py
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from conf_common import *  # noqa: E402,F403
from conf_common import UG_URL, context  # noqa: E402

language = "ja"
html_title = "ShapoGFX ユーザーガイド"
html_baseurl = UG_URL + "ja/"
html_context = context("ja", "組込みシステム向けの 2D/3D グラフィックスライブラリ")

# docutils.conf beside this file lets inline markup touch Japanese text without
# spaces around it. This removes the line breaks next to full-width characters,
# which browsers would show as spaces, so that the sources can have one sentence
# per line.
WIDE = "[\u3000-\u30ff\u3400-\u9fff\uff00-\uff60]"
LINE_BREAK = re.compile(f"(?<={WIDE})\n|\n(?={WIDE})")


def join_lines(app, doctree):
    from docutils import nodes

    for text in list(doctree.findall(nodes.Text)):
        if "\n" not in text or isinstance(text.parent, (nodes.FixedTextElement, nodes.literal)):
            continue
        text.parent.replace(text, nodes.Text(LINE_BREAK.sub("", str(text))))


def setup(app):
    app.connect("doctree-read", join_lines)
