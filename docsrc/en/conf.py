# Sphinx configuration for the English user guide; see ../conf_common.py
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from conf_common import *  # noqa: E402,F403
from conf_common import UG_URL, context  # noqa: E402

language = "en"
html_title = "ShapoGFX User Guide"
# Gives every page a canonical link and the og:url of the OGP tags
html_baseurl = UG_URL + "en/"
html_context = context("en", "2D/3D graphics libraries for embedded systems.")
