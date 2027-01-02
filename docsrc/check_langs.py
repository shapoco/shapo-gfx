#!/usr/bin/env python3
"""Compare the structure of the Japanese user guide (ja/) with the English one (en/).

    check_langs.py [PAGE ...]      e.g. check_langs.py gfx2d/surface

Reports pages, headings, labels, code blocks, table rows and ``literals`` that do not
correspond, and exits with 1 if there are any. Comments in code may be translated.
It cannot tell whether the sentences say the same.
"""

import re
import sys
from pathlib import Path

DOCSRC = Path(__file__).resolve().parent
ADORNMENT = re.compile(r"^([#=\-~])\1{9,}$")
LITERAL = re.compile(r"``(.+?)``", re.S)


def strip_comments(line):
    line = re.sub(r"/\*.*?\*/", "", line)
    line = re.sub(r"//(?!/).*$", "", line) if "://" not in line else line
    return re.sub(r"(^|\s)#\s.*$|^\s*;\s.*$", "", line).strip()


def parse(path):
    text = path.read_text(encoding="utf-8")
    lines = text.splitlines()
    page = {"headings": [], "labels": [], "code": [], "table rows": [], "literals": set()}
    prose = []
    i = 0
    while i < len(lines):
        line = lines[i]
        if m := re.match(r"(\s*)\.\. (code-block|csv-table)::", line):
            indent, kind, body = len(m[1]), m[2], []
            i += 1
            while i < len(lines) and (
                not lines[i].strip() or len(lines[i]) - len(lines[i].lstrip()) > indent
            ):
                body.append(lines[i])
                i += 1
            if kind == "code-block":
                code = [s for s in map(strip_comments, body) if s]
                page["code"].append("\n".join([line.strip()] + code))
            else:
                page["table rows"].append(sum(1 for s in body if s.strip().startswith('"')))
                prose += body
            continue
        if m := re.match(r"\.\. _([\w-]+):\s*$", line):
            page["labels"].append(m[1])
        elif i and (m := ADORNMENT.match(line)) and lines[i - 1].strip():
            page["headings"].append(m[1])
        prose.append(line)
        i += 1
    page["literals"] = {" ".join(s.split()) for s in LITERAL.findall("\n".join(prose))}
    return page


def compare(name, en, ja):
    problems = []
    for key in ("headings", "labels", "table rows", "code"):
        a, b = en[key], ja[key]
        if len(a) != len(b):
            problems.append(f"{key}: {len(a)} in en, {len(b)} in ja")
        for n, (x, y) in enumerate(zip(a, b), 1):
            if x != y:
                problems.append(f"{key}: number {n} differs\n    en: {x!r}\n    ja: {y!r}")
                break
    for s in sorted(en["literals"] - ja["literals"]):
        problems.append(f"only in en: ``{s}``")
    for s in sorted(ja["literals"] - en["literals"]):
        problems.append(f"only in ja: ``{s}``")
    return [f"{name}: {p}" for p in problems]


def main():
    pages = {
        lang: {p.relative_to(DOCSRC / lang).with_suffix("").as_posix() for p in (DOCSRC / lang).rglob("*.rst")}
        for lang in ("en", "ja")
    }
    wanted = set(sys.argv[1:]) or pages["en"] | pages["ja"]
    problems = []
    for name in sorted(wanted):
        missing = [lang for lang in ("en", "ja") if name not in pages[lang]]
        if missing:
            problems.append(f"{name}: no page in {' or '.join(missing)}")
            continue
        problems += compare(name, *(parse(DOCSRC / lang / f"{name}.rst") for lang in ("en", "ja")))
    print("\n".join(problems) if problems else f"{len(wanted)} pages correspond")
    sys.exit(bool(problems))


if __name__ == "__main__":
    main()
