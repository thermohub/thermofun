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
REPOSITORY = "https://github.com/thermohub/thermofun/blob/master/"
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
NO_GLOSSARY_LINKS = {"glossary", "reference/vocabulary"}   # and the API pages (api/)


def _glossary_words():
    import yaml
    words = yaml.safe_load((DOCS / "reference" / "vocabulary.yaml").read_text())["glossary"]["words"]
    plain = lambda text: re.sub(r"[`*]", "", " ".join(text.split()))
    return {w["word"]: plain(w["meaning"]) for w in words if w.get("autolink", True)}


def _link_glossary_words(app, doctree, docname):
    from docutils import nodes
    from sphinx import addnodes
    if docname in NO_GLOSSARY_LINKS or docname.startswith("api/") or app.builder.format != "html":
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
    app.connect("source-read", _expand_cpp_headers)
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
    "github_version": "master",
    "doc_path": "docs",
}


# The C++ API: Doxygen reads the public headers (ThermoFun/PublicHeaders.cmake) and writes XML; Breathe renders it in the pages
# of api/cpp/ with the theme of the site. doxygen is needed to build the site (conda install doxygen, or the package of your
# system).
def _cpp_api():
    import shutil
    import subprocess
    out = DOCS / "_build" / "cpp-xml"
    if shutil.which("doxygen") is None:
        raise RuntimeError("doxygen is needed for the C++ API pages: conda install doxygen, or the package of your system")
    source = DOCS.parent / "ThermoFun"
    listed = (source / "PublicHeaders.cmake").read_text()
    block = listed[listed.index("set(THERMOFUN_PUBLIC_HEADERS"):]
    headers = [line.strip() for line in block[:block.index(")")].splitlines()[1:] if line.strip()]
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    settings = {
        "PROJECT_NAME": '"ThermoFun"',
        "INPUT": " ".join('"%s"' % (source / h) for h in headers),
        "STRIP_FROM_PATH": '"%s"' % source,
        "STRIP_FROM_INC_PATH": '"%s"' % source,
        "OUTPUT_DIRECTORY": '"%s"' % out,
        "GENERATE_XML": "YES",
        "XML_OUTPUT": "xml",
        "GENERATE_HTML": "NO",
        "GENERATE_LATEX": "NO",
        "EXTRACT_ALL": "YES",
        "EXTRACT_PRIVATE": "NO",
        "JAVADOC_AUTOBRIEF": "YES",
        "MARKDOWN_SUPPORT": "YES",
        "BUILTIN_STL_SUPPORT": "YES",
        "EXCLUDE_SYMBOLS": "detail::* *::detail::* Impl",
        "ENABLE_PREPROCESSING": "YES",
        "MACRO_EXPANSION": "YES",
        "PREDEFINED": '"__attribute__(x)="',   # visibility("default") on some classes
        "QUIET": "YES",
        "WARNINGS": "NO",
        "WARN_IF_UNDOCUMENTED": "NO",
    }
    done = subprocess.run(["doxygen", "-"], input="\n".join("%s = %s" % kv for kv in settings.items()), text=True, capture_output=True,
                          env={k: v for k, v in os.environ.items() if k != "LD_PRELOAD"})   # the preload of a local build is not for doxygen
    if done.returncode:
        raise RuntimeError("doxygen failed: " + done.stderr[-2000:])
    return str(out / "xml")


extensions.append("breathe")
_CPP_XML = _cpp_api()
breathe_projects = {"ThermoFun": _CPP_XML}
breathe_default_project = "ThermoFun"
breathe_default_members = ("members",)
breathe_show_include = True
cpp_index_common_prefix = ["ThermoFun::", "ThermoFun::model::", "Reaktoro_::"]


# A page of api/cpp/ writes one line `{cpp-header} <header>` (a fenced block) for each header it shows. It becomes a directive of
# Breathe for each class of the header (nested classes come with their class) and for each function, enum, typedef and variable
# declared in it, from the XML of doxygen. (doxygenfile shows the free functions only with the whole namespace, on every page.)
CPP_HEADER = re.compile(r"```\{cpp-header\}\s+(\S+)\s*```")


def _cpp_header_directives(header):
    import xml.etree.ElementTree as ET
    xml = pathlib.Path(_CPP_XML)
    out = []
    compound = ET.parse(xml / "index.xml").getroot()
    files = [c for c in compound.findall("compound") if c.get("kind") == "file"]
    target = None
    for c in files:
        root = ET.parse(xml / (c.get("refid") + ".xml")).getroot().find("compounddef")
        location = root.find("location")
        if location is not None and location.get("file") == header:
            target = root
            break
    if target is None:
        raise RuntimeError("doxygen has no header " + header)
    classes = [(e.text, e.get("refid")) for e in target.findall("innerclass")]
    names = {name for name, _ in classes}
    for name, refid in classes:
        if "::detail::" in name or name.rsplit("::", 1)[0] in names:   # a nested class comes with its class
            continue
        kind = "doxygenstruct" if refid.startswith("struct") else "doxygenclass"
        out.append("```{%s} %s\n:members:\n```" % (kind, name))
    for c in compound.findall("compound"):
        if c.get("kind") != "namespace" or "detail" in c.findtext("name", ""):
            continue
        root = ET.parse(xml / (c.get("refid") + ".xml")).getroot().find("compounddef")
        namespace = root.findtext("compoundname")
        for m in root.iter("memberdef"):
            location = m.find("location")
            if location is None or location.get("file") != header:
                continue
            kind, name = m.get("kind"), namespace + "::" + m.findtext("name")
            if kind == "function":
                args = m.findtext("argsstring") or "()"
                depth, end = 0, len(args)
                for i, ch in enumerate(args):
                    depth += ch == "("
                    depth -= ch == ")"
                    if depth == 0 and ch == ")":
                        end = i + 1
                        break
                out.append("```{doxygenfunction} %s%s\n```" % (name, args[:end]))
            elif kind in ("enum", "typedef", "variable", "define"):
                out.append("```{doxygen%s} %s\n```" % (kind, name))
    return "\n\n".join(out) if out else "(nothing public)"


def _expand_cpp_headers(app, docname, source):
    if docname.startswith("api/cpp/"):
        source[0] = CPP_HEADER.sub(lambda m: _cpp_header_directives(m[1]), source[0])
