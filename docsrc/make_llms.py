#!/usr/bin/env python3
"""Write llms.txt and llms-full.txt, the entry points of the site for language models.

    make_llms.py OUTDIR

llms.txt is an index (https://llmstxt.org/): what the library is and one link
per page of the user guide, to its reStructuredText source, which is plain text.
llms-full.txt is everything in one file: AGENTS.md, then every page of the
guide in the order of the table of contents.

Both are generated from AGENTS.md and docsrc/en/ (the English guide) at each build of the site
(.github/workflows/publish-docs.yml, `make site`), so they are never
committed and cannot fall behind the guide.
"""

import re
import sys
from pathlib import Path

DOCSRC = Path(__file__).resolve().parent
GUIDE = DOCSRC / "en"
REPO = DOCSRC.parent
SITE = "https://shapoco.github.io/shapo-gfx"
RAW = "https://raw.githubusercontent.com/shapoco/shapo-gfx/main"
BLOB = "https://github.com/shapoco/shapo-gfx/blob/main"

SUMMARY = (
    "ShapoGFX is a 2D/3D software renderer for microcontrollers that drive small displays, "
    "in dependency-free C++17: a 2D drawing API (shapes, images, bitmap fonts, vector paths, "
    "skeletal animation) and a scanline 3D renderer that needs neither a frame buffer nor a Z "
    "buffer. It allocates no memory and draws a frame in strips of rows."
)

ADORNMENT = re.compile(r"^([=\-~#*^\"'`+.:_])\1{3,}\s*$")


def toctree():
    """[(caption, [page, ...]), ...] of index.rst, pages without the .rst suffix."""
    sections, caption, pages, inside = [], None, [], False
    for line in (GUIDE / "index.rst").read_text(encoding="utf-8").splitlines():
        if line.startswith(".. toctree::"):
            if pages:
                sections.append((caption, pages))
            caption, pages, inside = None, [], True
            continue
        if not inside:
            continue
        m = re.match(r"\s+:caption:\s*(.+)", line)
        if m:
            caption = m.group(1).strip()
        elif line.strip().endswith(".rst"):
            pages.append(line.strip()[: -len(".rst")])
        elif line.strip() and not line.startswith(" "):
            inside = False
    if pages:
        sections.append((caption, pages))
    return sections


# One line per page of the user guide: what a reader finds there. A page of the
# table of contents without an entry stops the build, so that new pages get one.
DESCRIPTIONS = {
    "intro/overview": "what the library is, namespaces, pixel formats, main limitations",
    "intro/getting_started": "installation, use from CMake / ESP-IDF / PlatformIO, every "
    "compile-time option with its default, settings per target, minimal 2D and 3D programs",
    "gfx2d/pixel": "`Color`, the pixel formats and their memory layout, blend modes, pixel helpers",
    "gfx2d/surface": "`Texture` (read-only image) and `Surface` (drawing target)",
    "gfx2d/strip_queue": "sending a frame to the panel as a stream of short strips by DMA",
    "gfx2d/graphics2d": "the 2D context: state, clipping, transforms, shapes, images, "
    "blending, text calls",
    "gfx2d/fonts": "GFXfont and LVGL bitmap fonts, the bundled fonts, converting your own",
    "gfx2d/vg": "vector paths, fills and strokes, gradients, antialiasing, pictures from SVG",
    "gfx2d/rig": "2D skeletal animation of DragonBones characters and animated SVG",
    "gfx3d/concepts": "how the scanline renderer works: rendering flow, lighting, "
    "environment maps, translucency, layers, optional features, memory and arena sizing",
    "gfx3d/graphics3d": "the 3D context: scene building, camera, lights, materials, rendering "
    "in bands, statistics",
    "gfx3d/shapes": "the built-in shapes (cube, sphere, torus, ...) and metaballs",
    "gfx3d/scene": "meshes, nodes and static scene graphs, skins, animation through a visitor",
    "gfx3d/shader": "custom vertex and span shaders",
    "gfx3d/depth": "fog, the depth output of render(), shadow-map depth maps, depth of field",
    "gfx3d/rig": "3D skeletal animation: skinning, glTF keyframe animations, posing and "
    "blending a rig::Instance",
    "gfx3d/math": "vectors and matrices, hashing and noise, projection helpers",
    "tools/img2cpp": "images to `Texture` headers, optionally compressed",
    "tools/font2cpp": "TrueType fonts to antialiased bitmap font headers",
    "tools/gltf2cpp": "glTF 2.0 models, skins and animations to scene headers",
    "tools/dbones2cpp": "DragonBones armatures to rig headers",
    "tools/svg2cpp": "SVG to vector pictures or animated rigs",
    "performance_tuning": "what to try when a program is too slow or out of memory, by "
    "symptom, with measured effects",
    "samples": "the demo programs: what each shows, and where their sources are",
}


def title_of(text):
    lines = text.splitlines()
    for i in range(len(lines) - 1):
        if lines[i].strip() and not ADORNMENT.match(lines[i]) and ADORNMENT.match(lines[i + 1]):
            return lines[i].strip()
    return None


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    sections = toctree()
    agents = (REPO / "AGENTS.md").read_text(encoding="utf-8")

    index = ["# ShapoGFX", "", "> " + SUMMARY, ""]
    index += [
        "The pages below are the sources of the user guide (reStructuredText, plain text). "
        f"The same in HTML: {SITE}/ug/en/ . Everything in one file: {SITE}/llms-full.txt . "
        "The public headers carry the contract of every function in comments and are the "
        "final reference.",
        "",
        "## Start here",
        "",
        f"- [AGENTS.md]({RAW}/AGENTS.md): for a coding agent that builds an application with "
        "the library: what it does not do, how a frame is drawn, recipes, where to read",
        "- [sgfx-examples](https://github.com/shapoco/sgfx-examples): one starter project per "
        "board (panel output, frame loop, build files, a preview on the PC) to copy",
        "",
    ]
    full = [
        "# ShapoGFX: everything in one file",
        "",
        "> " + SUMMARY,
        "",
        f"Generated from AGENTS.md and docsrc/en/ of {BLOB.rsplit('/blob', 1)[0]} . "
        "Each part starts with a line `===== FILE: path =====`. The pages of the user guide are "
        "reStructuredText.",
        "",
        "===== FILE: AGENTS.md =====",
        "",
        agents.rstrip(),
        "",
    ]
    for caption, pages in sections:
        index += [f"## {caption or 'User guide'}", ""]
        for page in pages:
            text = (GUIDE / f"{page}.rst").read_text(encoding="utf-8")
            if page not in DESCRIPTIONS:
                sys.exit(f"make_llms.py: add a line for {page} to DESCRIPTIONS")
            index.append(f"- [{title_of(text)}]({RAW}/docsrc/en/{page}.rst): {DESCRIPTIONS[page]}")
            full += [f"===== FILE: docsrc/en/{page}.rst ({SITE}/ug/en/{page}.html) =====", "", text.rstrip(), ""]
        index.append("")
    headers = sorted(
        p.relative_to(REPO).as_posix()
        for d in ("include/shapoco/gfx2d", "include/shapoco/gfx3d")
        for p in (REPO / d).glob("*.hpp")
    )
    index += ["## Public headers", ""]
    index += [f"- [{h}]({RAW}/{h})" for h in headers]
    index += [
        "",
        "## Optional",
        "",
        f"- [SPEC.md]({RAW}/SPEC.md): index of the design specification (spec/), written for "
        "the maintainers of the library",
        "- [sgfx-examples/demo](https://github.com/shapoco/sgfx-examples/tree/main/demo): the "
        "demo programs, built for the browser and for the boards",
        "",
    ]
    (out / "llms.txt").write_text("\n".join(index), encoding="utf-8")
    (out / "llms-full.txt").write_text("\n".join(full), encoding="utf-8")
    print(f"llms.txt: {len(index)} lines, llms-full.txt: {sum(len(x) + 1 for x in full)} bytes")


if __name__ == "__main__":
    main()
