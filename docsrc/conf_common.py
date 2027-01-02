# Sphinx settings shared by the languages of the ShapoGFX user guide.
# en/conf.py and ja/conf.py import everything from here and add what differs;
# paths are relative to those directories.
# https://www.sphinx-doc.org/en/master/usage/configuration.html

import os

project = "ShapoGFX"
copyright = "2026, Shapoco"
author = "Shapoco"

extensions = []

templates_path = ["../_templates"]
exclude_patterns = ["_build", "Thumbs.db", ".DS_Store", ".gitignore"]

# -- HTML output -------------------------------------------------------------

html_theme = "sphinx_rtd_theme"
html_static_path = ["../_static"]
html_css_files = ["custom.css"]
html_short_title = "ShapoGFX"
# Shared with the hand-written pages under docs/; Sphinx copies it into _static/
html_favicon = "../../docs/favicon.ico"
html_show_sourcelink = False
html_copy_source = False

html_theme_options = {
    "navigation_depth": 3,
    "collapse_navigation": False,
    "prev_next_buttons_location": "both",
}

# Published URL of the guide; the language directory is appended to it
UG_URL = "https://shapoco.github.io/shapo-gfx/ug/"


def context(lang, description):
    """html_context of a language: the "Edit on GitHub" link at the top of every
    page, and what _templates/layout.html needs."""
    # Languages of the site being built (see LANGS in the Makefile); each page
    # links to its counterparts when there is more than one
    names = {"en": "English", "ja": "日本語"}
    langs = os.environ.get("UG_LANGS", lang).split()
    return {
        "display_github": True,
        "github_user": "shapoco",
        "github_repo": "shapo-gfx",
        "github_version": "main",
        "conf_py_path": f"/docsrc/{lang}/",
        "ug_url": UG_URL,
        "ug_lang": lang,
        "ug_langs": [(code, names[code]) for code in langs],
        "ug_description": description,
    }


# Default highlighting language of code blocks
highlight_language = "cpp"
