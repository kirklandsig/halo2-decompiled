"""Every link in the guides leads somewhere: in the pages at the top of the repository, in docs/, port/, src/ and
include/. The test also checks page names followed by a comma, colon or opening parenthesis and a quoted
heading in the port's programs and scripts.

A link is looked at when it names a file or a folder here, a heading of a page (the part behind #), or one of this
repository's files by its address on GitHub. Other addresses are left alone, so the test needs no network. A file that
git ignores counts as missing: nobody else has it."""

import html
import posixpath
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ON_GITHUB = re.compile(r"https://github\.com/kirklandsig/halo2-decompiled/(?:blob|tree)/main/(.+)")


def without_fences(page):
    return re.sub(r"(?ms)^```.*?^```", "", page)


def links_of(page):
    """The targets of the page's links, in Markdown and in HTML. What stands in code is none."""
    page = re.sub(r"`[^`\n]*`", "", without_fences(page))
    targets = re.findall(r"\]\(\s*<?([^)\s>]+)", page) + re.findall(r'(?:href|src)="([^"]+)"', page)
    return [html.unescape(target) for target in targets]


def anchors_of(page):
    """The words behind # by which GitHub finds each heading: small letters, a hyphen for each space, underscores,
    and -1, -2 behind the second and the third heading of one name. A name given in HTML counts too."""
    anchors, seen = set(re.findall(r'(?:id|name)="([^"]+)"', page)), {}
    for heading in re.findall(r"(?m)^#{1,6} (.+)", without_fences(page)):
        words = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", heading.strip()).lower()
        anchor = re.sub(r"[^\w\- ]", "", words).replace(" ", "-")
        times = seen[anchor] = seen.get(anchor, 0) + 1
        anchors.add(anchor if times == 1 else "%s-%d" % (anchor, times - 1))
    return anchors


def broken_links(pages, files):
    """A line for each link in PAGES, {name: text}, that leads nowhere. FILES names every file that is there."""
    places = set(files) | {folder.as_posix() for name in files for folder in Path(name).parents}
    broken = []
    for name, page in pages.items():
        for target in links_of(page):
            ours = ON_GITHUB.fullmatch(target)
            if not ours and re.match(r"[a-z]+:", target):
                continue
            path, _, anchor = (ours.group(1) if ours else target).partition("#")
            if path:
                path = posixpath.normpath(posixpath.join("" if ours else posixpath.dirname(name), path))
            else:
                path = name
            if path not in places:
                broken.append("%s: (%s) names no file here" % (name, target))
            elif anchor and path in pages and anchor not in anchors_of(pages[path]):
                broken.append("%s: (%s) names no heading of %s" % (name, target, path))
    return broken


def test_every_link_of_the_guides_leads_somewhere():
    listed = subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], cwd=ROOT, capture_output=True, text=True,
                            check=True).stdout.splitlines()
    files = [name for name in listed if (ROOT / name).is_file()]
    pages = {name: (ROOT / name).read_text(encoding="utf-8") for name in files if name.endswith(".md")}
    guides = [name for name in pages if "/" not in name or name.startswith(("docs/", "port/", "src/", "include/"))]
    assert "port/README.md" in guides and sum(len(links_of(pages[name])) for name in guides) > 500
    broken = [line for line in broken_links(pages, files) if line.split(":")[0] in guides]
    assert not broken, "\n" + "\n".join(broken)


# port/docs/building.md, "The tools", as a comment or a message names a part of a page, or docs/building.md ("The tools")
NAMED = re.compile(r'(?<![\w/])((?:[\w.-]+/)*[\w.-]+\.md)`?(?:,|:| \() ?\\?"([^"\\]+)\\?"')


def named_headings(source):
    """The (page, heading) pairs that a program's comments and messages name, over the ends of their lines."""
    source = re.sub(r'"[ \t]*\n[ \t]*"', "", source).replace("\\n", " ")
    return NAMED.findall(re.sub(r"\n[ \t]*(?:#|//|\*)?[ \t]*", " ", source))


def has_heading(file, page, heading):
    """Whether a page that a file names has a heading that starts with the given text. The name goes from the top
    of the repository, or from a folder that the file is in, the nearest that has such a page."""
    found = next((folder / page for folder in file.parents if folder.is_relative_to(ROOT) and (folder / page).is_file()), None)
    return bool(found and re.search(r"(?m)^#+ " + re.escape(heading), found.read_text(encoding="utf-8")))


def test_the_ports_programs_name_headings_that_are_there():
    listed = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "port"], cwd=ROOT, capture_output=True, text=True,
                            check=True).stdout.splitlines()
    named = []
    for file in (ROOT / name for name in listed if not name.endswith(".md") and (ROOT / name).is_file()):
        source = file.read_bytes().decode("utf-8", "replace")
        named += [(file, page, heading) for page, heading in named_headings(source)]
    assert len(named) > 150
    gone = ["%s: %s has no heading \"%s\"" % (file.relative_to(ROOT), page, heading) for file, page, heading in named
            if not has_heading(file, page, heading)]
    assert not gone, "\n" + "\n".join(gone)


def test_a_heading_is_looked_for_beside_the_file_first():
    text = '/* (docs/controls.md, "Your\n   own keys"), or README.md: "Tests" */ open("README.md"), "no heading"'
    assert named_headings(text) == [("docs/controls.md", "Your own keys"), ("README.md", "Tests")]
    file = ROOT / "port" / "window" / "host" / "made_up.c"
    assert has_heading(file, "docs/controls.md", "Your own keys") and has_heading(file, "port/window/docs/controls.md", "The map")
    assert not has_heading(file, "docs/controls.md", "Two ways to draw") and not has_heading(file, "docs/gone.md", "Tests")


GOOD = """# Top
[a](docs/page.md) [b](docs/page.md#how-it-works-1) [c](docs) [d](#top) `[code](gone.md)`
```
# no heading
[code](gone.md)
```
[e](https://example.org/x) <a href="docs/x.c">f</a>
[g](https://github.com/kirklandsig/halo2-decompiled/blob/main/docs/x.c)
"""
PAGE = """# `page`: the [first](x.c)
## How it works
## How it works
[up](../README.md#top) [here](#page-the-first)
"""


def test_a_link_that_leads_nowhere_is_found():
    """Made-up pages: each good form of a link is passed over, and each bad one has its line."""
    files = ["README.md", "docs/page.md", "docs/x.c"]
    assert broken_links({"README.md": GOOD, "docs/page.md": PAGE}, files) == []
    for bad, what in (("docs/gone.md", "no file"), ("../README.md", "no file"), ("Docs/page.md", "no file"),
                      ("#no-heading", "no heading"), ("docs/page.md#how-it-works-2", "no heading"),
                      ("https://github.com/kirklandsig/halo2-decompiled/blob/main/gone.md", "no file")):
        found = broken_links({"README.md": GOOD + "[bad](%s)\n" % bad, "docs/page.md": PAGE}, files)
        assert len(found) == 1 and "(%s) names %s" % (bad, what) in found[0], (bad, found)
