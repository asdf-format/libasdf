import os
import re
from datetime import datetime
from pathlib import Path

import sys

from docutils.parsers.rst import directives
from sphinx.directives.patches import Code

sys.path.insert(0, str(Path(__file__).parent / '_ext'))


# -- Project information ------------------------------------------------------
def read_config_h() -> tuple[str, str, str]:
    """Read package data out of config.h if possible"""
    project = 'libasdf'
    release = '0.3.0'

    config_h_path = Path(__file__).parent.parent / 'config.h'

    if not config_h_path.is_file():
        version = '.'.join(release.split('.')[:2])
        return project, version, release

    content = config_h_path.read_text()
    if (m := re.search(r'#define\s+PACKAGE_NAME\s+"([^"]+)"', content)):
        project = m.group(1)

    if (m := re.search(r'#define\s+PACKAGE_VERSION\s+"([^"]+)"', content)):
        release = m.group(1)

    version = '.'.join(release.split('.')[:2])
    return project, version, release


project, version, release = read_config_h()
author = 'The ASDF Developers'
copyright = f"{datetime.now().year}, {author}"

# It is a C library--use the 'c' domain by default
primary_domain = 'c'
default_role = 'c:expr'

# -- Options for HTML output ---------------------------------------------------
html_title = f"{project} v{release}"

# Output file base name for HTML help builder.
htmlhelp_basename = project + "doc"

# -- Options for LaTeX output --------------------------------------------------
latex_documents = [(
    "index",
    project + ".tex",
    project + " Documentation", author, "manual"
)]

# -- Options for manual page output --------------------------------------------
# Each tuple is (source doc, name, description, authors, manual section).  The
# ``asdf`` entry generates an asdf(1) man page from the command-line tool page;
# build it with ``make man-page`` in this directory.
man_pages = [
    ("index", project.lower(), project + " Documentation", [author], 1),
    (
        "usage/cli",
        "asdf",
        "command-line utility for inspecting and extracting data from ASDF files",
        [author],
        1,
    ),
]


todo_include_todos = True


# Epilogue appended to each rst file; use this to append commonly used link
# references
rst_epilog = ''

with open('links.rst') as fobj:
    rst_epilog += fobj.read()

exclude_patterns = [
    'links.rst'
]


# Enable nitpicky mode - which ensures that all references in the docs
# resolve.

nitpicky = True

# Nitpicks to ignore
# Because we use c:expr as the default role which is *very* convenient, any
# standard C identifiers used within backticks will try to resolve as well.
# I haven't found any Sphinx documents that cover the C standard library
# (someone should write one!) so we list most of those here when they come up
# in the docs.  Try to keep this sorted...
nitpick_ignore = [
    ('c:identifier', '_Float16'),
    ('c:identifier', 'ERANGE'),
    ('c:identifier', 'FILE'),
    ('c:identifier', 'NULL'),
    ('c:identifier', 'errno'),
    ('c:identifier', 'file'),
    ('c:identifier', 'free'),
    ('c:identifier', 'int16_t'),
    ('c:identifier', 'int32_t'),
    ('c:identifier', 'int64_t'),
    ('c:identifier', 'int8_t'),
    ('c:identifier', 'malloc'),
    ('c:identifier', 'mktime'),
    ('c:identifier', 'ndarray'),
    ('c:identifier', 'open'),
    ('c:identifier', 'size_t'),
    ('c:identifier', 'ssize_t'),
    ('c:identifier', 'strtod'),
    ('c:identifier', 'timespec'),
    ('c:identifier', 'timespec_get'),
    ('c:identifier', 'tm'),
    ('c:identifier', 'uint16_t'),
    ('c:identifier', 'uint32_t'),
    ('c:identifier', 'uint64_t'),
    ('c:identifier', 'uint8_t'),

# Struct tags of opaque types; Hawkmoth references the tag rather than the
# typedef name, so the tag itself never gets a target
# https://github.com/jnikula/hawkmoth/issues/11
    ('c:identifier', 'asdf_value'),

# libasdf identifiers that should be documented but aren't yet
    ('c:identifier', 'asdf_event_t'),
    ('c:identifier', 'asdf_history_entry_t'),
    ('c:identifier', 'asdf_library_set'),
    # Has a doc comment, but asdf/parser.h has no API page yet
    ('c:identifier', 'asdf_parser_cfg_t'),
    ('c:identifier', 'asdf_tag_t'),
    ('c:identifier', 'asdf_version_t'),
    ('c:identifier', 'libasdf_software'),

# libasdf-gwcs identifiers that should be documented but aren't yet
    ('c:identifier', 'asdf_value_is_gwcs'),
]

# Add intersphinx mappings
# e.g. intersphinx_mapping["semantic_version"] = ("https://python-semanticversion.readthedocs.io/en/latest/", None)
intersphinx_mapping = {
    'asdf': ('https://www.asdf-format.org/projects/asdf/en/stable', None),
    'asdf-standard': ('https://www.asdf-format.org/projects/asdf-standard/en/latest/', None),
    'asdf-website': ('https://www.asdf-format.org/en/latest/', None),
    'libasdf-gwcs': ('https://libasdf-gwcs.readthedocs.io/en/latest/', None),
    'numpy': ('https://numpy.org/doc/stable/', None)
}

extensions = [
    'sphinx.ext.extlinks',
    'sphinx.ext.intersphinx',
    'sphinx.ext.todo',
    'hawkmoth',
    # Local; see docs/_ext/
    'index_grouping',
]

# -- Options for extlinks extension --------------------------------------------

extlinks = {
    'issue': ('https://github.com/asdf-format/libasdf/issues/%s', '#%s'),
    'standard-issue': (
        'https://github.com/asdf-format/asdf-standard/issues/%s',
        'asdf-standard#%s',
    ),
}

# -- Options for hawkmoth extension --------------------------------------------

hawkmoth_root = Path(__file__).parent.parent


def _config_h_includedir():
    """
    Locate an include directory containing the generated ``asdf/config.h``.

    ``asdf/util.h`` includes it, so hawkmoth cannot parse any public header
    without it.  Set ``ASDF_BUILD_INCLUDEDIR`` to the ``include`` directory of a
    configured build tree to use its real config.h.  Otherwise one is generated
    from the template with the optional features enabled, so that the whole API
    is documented.
    """
    from_env = os.environ.get('ASDF_BUILD_INCLUDEDIR')

    if from_env:
        return from_env

    substitutions = {
        'ASDF_HAVE_FLOAT16_DEFINE': '#define ASDF_HAVE_FLOAT16 1',
        'ASDF_LOG_ENABLED_DEFINE': '#define ASDF_LOG_ENABLED 1',
        'ASDF_LOG_COLOR_DEFINE': '#define ASDF_LOG_COLOR 1',
        'ASDF_LOG_DEFAULT_LEVEL_DEFINE': '#define ASDF_LOG_DEFAULT_LEVEL ASDF_LOG_WARN',
        'ASDF_LOG_MIN_LEVEL_DEFINE': '#define ASDF_LOG_MIN_LEVEL ASDF_LOG_TRACE',
    }

    template = (hawkmoth_root / 'include' / 'asdf' / 'config.h.in').read_text()

    for name, define in substitutions.items():
        template = template.replace(f'@{name}@', define)

    includedir = Path(__file__).parent / '_build' / 'gen'
    (includedir / 'asdf').mkdir(parents=True, exist_ok=True)
    (includedir / 'asdf' / 'config.h').write_text(template)
    return str(includedir)


# These are options that should be passed to the compiler when hawkmoth processes
# files.
#
# Should see if we can glean what we need here from configure/automake output
# For now see what we can get away with by simply hard-coding...
hawkmoth_clang = [
    f'-I{hawkmoth_root}/include', f'-I{_config_h_includedir()}', '-Iinclude']


# -- Options for theme and HTML output -----------------------------------------
html_theme = "furo"
html_static_path = ["_static"]
# Override default settings from sphinx_asdf / sphinx_astropy (incompatible with furo)
html_sidebars = {}
# The name of an image file (within the static path) to use as favicon of the
# docs.  This file should be a Windows icon file (.ico) being 16x16 or 32x32
# pixels large.
html_favicon = "_static/images/favicon.ico"
html_logo = ""

globalnavlinks = {
    "ASDF Projects": "https://www.asdf-format.org",
    "Tutorials": "https://www.asdf-format.org/en/latest/tutorials/index.html",
    "Community": "https://www.asdf-format.org/en/latest/community/index.html",
}

topbanner = ""
for text, link in globalnavlinks.items():
    topbanner += f"<a href={link}>{text}</a>"

html_theme_options = {
    "light_logo": "images/logo-light-mode.png",
    "dark_logo": "images/logo-dark-mode.png",
    "announcement": topbanner,
}

pygments_style = "monokai"
# NB Dark style pygments is furo-specific at this time
pygments_dark_style = "monokai"

# -- Options for LaTeX output --------------------------------------------------

# Grouping the document tree into LaTeX files. List of tuples
# (source start file, target name, title, author, documentclass [howto/manual]).
latex_documents = [("index", project + ".tex", project + " Documentation", author, "manual")]

latex_logo = "_static/images/logo-light-mode.png"

# -- Additional extension options ----------------------------------------------

# IMHO there should be an option on the Sphinx todo directive to override this
# default; sometimes I think they are useful to show, other times not. For now
# disable all.
todo_include_todos = False

# Another shortcoming of the todo extension: It's useful give the developer
# *notice* of TODOs when building, but the warnings prevent builds that
# otherwise treat warnings as errors (this is not meant to be a structural
# warning impacting how the docs are rendered; it is an admonition (pun not
# intended).
# todo_emit_warnings = True


# -- Local extensions ----------------------------------------------------------
# See docs/_ext/index_grouping.py
index_strip_prefixes = ['asdf_', 'ASDF_']


# -- Doc-example test directive options ----------------------------------------
# The tests/scripts/extract_doc_examples.py script extracts ``.. code:: c``
# blocks from the documentation and compiles/runs them as part of the test
# suite.  A block is marked for extraction with the ``:test:`` option (whose
# value is the test name) and may declare an input file with ``:fixture:``.
#
# These options are meaningful only to the extraction script; here we simply
# extend the ``code`` directive to accept (and otherwise ignore) them so that
# the documentation still builds without "unknown option" errors.
#
# TODO: Make this more extensible; maybe spin out to a separate plugin
# Sphinx could use an extension for compilable source code doctests like this...
class TestableCode(Code):
    option_spec = dict(Code.option_spec)
    option_spec["test"] = directives.unchanged
    option_spec["fixture"] = directives.unchanged


def setup(app):
    app.add_css_file("css/globalnav.css")
    app.add_directive("code", TestableCode, override=True)
