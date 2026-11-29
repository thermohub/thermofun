# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

# The site of the documentation, built with Sphinx from the Markdown pages of this folder:
#   pip install -r docs/requirements.txt
#   sphinx-build -W --keep-going -b html docs docs/_build/html
# The tutorials are notebooks (MyST Markdown) and run at each build, with the thermofun that Python imports.

import os
import pathlib
import re

project = "ThermoFun"
author = "ThermoFun contributors"
copyright = "2026, ThermoFun contributors"

extensions = [
    "myst_nb",
    "sphinx_copybutton",
    "sphinx.ext.autodoc",
]

# the Python API page: the signatures and docstrings of the built module (pybind11)
autodoc_member_order = "groupwise"
autodoc_typehints = "signature"

# the pages are Markdown; the notebooks are the Markdown pages with a kernel in their front matter
source_suffix = {".md": "myst-nb"}
root_doc = "index"
exclude_patterns = ["_build", "**/.ipynb_checkpoints", "**/output"]

myst_enable_extensions = ["dollarmath", "amsmath", "colon_fence", "deflist"]
myst_heading_anchors = 3

# run each notebook at each build, and stop at the first error of a cell
nb_execution_mode = os.environ.get("THERMOFUN_DOCS_EXECUTE", "force")
nb_execution_raise_on_error = True
nb_execution_timeout = 300
nb_merge_streams = True

# a link to a file of the repository outside this folder goes to that file on GitHub
DOCS = pathlib.Path(__file__).resolve().parent
REPOSITORY = "https://github.com/thermohub/thermofun/blob/v2/"
LINK = re.compile(r"\]\((?!https?:|#|mailto:)([^)#\s]+)(#[^)\s]*)?\)")


def _outside_links_to_github(app, docname, source):
    folder = (DOCS / docname).parent

    def replace(match):
        target = (folder / match[1]).resolve()
        if target.is_relative_to(DOCS) or not target.exists():
            return match[0]
        return "](%s%s%s)" % (REPOSITORY, target.relative_to(DOCS.parent).as_posix(), match[2] or "")

    source[0] = LINK.sub(replace, source[0])


# The words of the glossary (docs/glossary.md, from docs/reference/vocabulary.yaml): the first use of a word on a page links to
# its entry, with its meaning as the tooltip. Not in titles, code, links, the glossary itself and the generated API pages; a word
# with `autolink: false` is an ordinary word in running text too (such as "terms" or "status").
NO_GLOSSARY_LINKS = {"glossary", "api/python-full", "reference/vocabulary"}


def _glossary_words():
    import yaml
    words = yaml.safe_load((DOCS / "reference" / "vocabulary.yaml").read_text())["glossary"]["words"]
    plain = lambda text: re.sub(r"[`*]", "", " ".join(text.split()))
    return {w["word"]: plain(w["meaning"]) for w in words if w.get("autolink", True)}


def _link_glossary_words(app, doctree, docname):
    from docutils import nodes
    from sphinx import addnodes
    if docname in NO_GLOSSARY_LINKS or app.builder.format != "html":
        return
    terms = app.env.get_domain("std")._terms     # lower-case word -> (docname, anchor)
    meanings = {w.lower(): m for w, m in _glossary_words().items() if w.lower() in terms}
    if not meanings:
        return
    pattern = re.compile(r"\b(%s)(s|es)?\b" % "|".join(re.escape(w) for w in sorted(meanings, key=len, reverse=True)), re.I)
    skip = (nodes.title, nodes.reference, nodes.literal, nodes.literal_block, nodes.raw, nodes.term, nodes.rubric,
            addnodes.desc, addnodes.pending_xref, nodes.comment, nodes.target)
    done = set()
    for text in list(doctree.findall(nodes.Text)):
        parent = text.parent
        if parent is None or any(isinstance(a, skip) for a in _ancestors(parent)):
            continue
        source = str(text)
        pieces, at = [], 0
        for match in pattern.finditer(source):
            word = match[1].lower()
            if word in done:
                continue
            done.add(word)
            todoc, anchor = terms[word]
            uri = app.builder.get_relative_uri(docname, todoc) + "#" + anchor
            pieces += [nodes.Text(source[at:match.start()]),
                       nodes.reference(match[0], match[0], refuri=uri, reftitle=meanings[word], classes=["glossary-word"])]
            at = match.end()
        if pieces:
            pieces.append(nodes.Text(source[at:]))
            index = parent.index(text)
            parent.remove(text)
            for k, piece in enumerate(pieces):
                parent.insert(index + k, piece)


def _ancestors(node):
    while node is not None:
        yield node
        node = node.parent


def setup(app):
    app.connect("source-read", _outside_links_to_github)
    app.connect("doctree-resolved", _link_glossary_words)
    app.add_css_file("glossary.css")

html_theme = "pydata_sphinx_theme"
html_static_path = ["_static"]
html_title = "ThermoFun"
html_theme_options = {
    "github_url": "https://github.com/thermohub/thermofun",
    "use_edit_page_button": True,
    "navigation_with_keys": False,
    "show_toc_level": 2,
}
html_context = {
    "github_user": "thermohub",
    "github_repo": "thermofun",
    "github_version": "v2",
    "doc_path": "docs",
}


# The C++ API: Doxygen on the public headers (ThermoFun/PublicHeaders.cmake), published at cpp/ of the site. Without doxygen the
# site is built without it, unless THERMOFUN_DOCS_CPP=required (the docs workflow), which makes it an error.
def _cpp_api():
    import shutil
    import subprocess
    out = DOCS / "_build" / "cpp-api"
    if shutil.which("doxygen") is None:
        if os.environ.get("THERMOFUN_DOCS_CPP") == "required":
            raise RuntimeError("doxygen is needed for the C++ API (THERMOFUN_DOCS_CPP=required)")
        return []
    source = DOCS.parent / "ThermoFun"
    listed = (source / "PublicHeaders.cmake").read_text()
    block = listed[listed.index("set(THERMOFUN_PUBLIC_HEADERS"):]
    headers = [line.strip() for line in block[:block.index(")")].splitlines()[1:] if line.strip()]
    shutil.rmtree(out, ignore_errors=True)
    (out / "cpp").mkdir(parents=True)
    settings = {
        "PROJECT_NAME": '"ThermoFun C++ API"',
        "INPUT": " ".join('"%s"' % (source / h) for h in headers),
        "STRIP_FROM_PATH": '"%s"' % source,
        "STRIP_FROM_INC_PATH": '"%s"' % source,
        "OUTPUT_DIRECTORY": '"%s"' % out,
        "HTML_OUTPUT": "cpp",
        "GENERATE_HTML": "YES",
        "GENERATE_LATEX": "NO",
        "GENERATE_TREEVIEW": "YES",
        "EXTRACT_ALL": "YES",
        "EXTRACT_PRIVATE": "NO",
        "HIDE_UNDOC_RELATIONS": "YES",
        "JAVADOC_AUTOBRIEF": "YES",
        "MARKDOWN_SUPPORT": "YES",
        "BUILTIN_STL_SUPPORT": "YES",
        "EXCLUDE_SYMBOLS": "detail::* *::detail::* Impl",
        "SEARCHENGINE": "YES",
        "QUIET": "YES",
        "WARNINGS": "NO",
        "WARN_IF_UNDOCUMENTED": "NO",
    }
    done = subprocess.run(["doxygen", "-"], input="\n".join("%s = %s" % kv for kv in settings.items()), text=True, capture_output=True,
                          env={k: v for k, v in os.environ.items() if k != "LD_PRELOAD"})   # the preload of a local build is not for doxygen
    if done.returncode:
        raise RuntimeError("doxygen failed: " + done.stderr[-2000:])
    return [str(out)]


html_extra_path = _cpp_api()
