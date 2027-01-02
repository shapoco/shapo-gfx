#!/usr/bin/env python3
"""Write the pages that forward old URLs of the user guide to the current ones.

    make_redirects.py OUTDIR

The guide was the "reference manual" at /ref/ until 2027-01. Releases up to then,
other projects and other sites link there, so every page of it forwards to the same
page below /ug/en/, with its #anchor. /ug/ itself forwards to the English guide.
"""

import sys
from pathlib import Path

SITE = "https://shapoco.github.io/shapo-gfx"

# The pages of the manual when it moved. Do not add new pages; when one of these
# is renamed in the guide, map it to its new name here.
OLD_PAGES = {
    page: page
    for page in """
    index performance_tuning samples
    intro/overview intro/getting_started
    gfx2d/pixel gfx2d/surface gfx2d/strip_queue gfx2d/graphics2d gfx2d/fonts gfx2d/vg gfx2d/rig
    gfx3d/concepts gfx3d/graphics3d gfx3d/shapes gfx3d/scene gfx3d/shader gfx3d/depth gfx3d/rig
    gfx3d/math
    tools/img2cpp tools/font2cpp tools/gltf2cpp tools/dbones2cpp tools/svg2cpp
    """.split()
}

# The script comes first: unlike the refresh it keeps the anchor. The links are
# relative so that they also work in a local preview.
TEMPLATE = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<script>location.replace('{rel}' + location.search + location.hash);</script>
<meta http-equiv="refresh" content="0; url={rel}">
<link rel="canonical" href="{url}">
<title>ShapoGFX User Guide</title>
</head>
<body>
<p>This page has moved to <a href="{rel}">{url}</a>.</p>
</body>
</html>
"""


def main():
    out = Path(sys.argv[1])
    moves = {f"ref/{old}.html": f"ug/en/{new}.html" for old, new in OLD_PAGES.items()}
    moves["ug/index.html"] = "ug/en/index.html"
    for old, new in moves.items():
        if not (out / new).is_file():
            sys.exit(f"make_redirects.py: {old} forwards to {new}, which does not exist")
        target = new.removesuffix("index.html")
        rel = "../" * old.count("/") + target
        path = out / old
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(TEMPLATE.format(rel=rel, url=f"{SITE}/{target}"), encoding="utf-8")
    print(f"{len(moves)} redirects")


if __name__ == "__main__":
    main()
