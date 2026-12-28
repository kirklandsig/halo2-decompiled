"""What an ARM link was made of, and whether the tree still has it.

link_arm.py writes a list beside its program and beside the game's objects: each source file with the checksum it had as
the link began. The tests of the program and the builder of the app ask require_current before they begin. They compile
their own part from the tree of today. An older library beside that part has its records laid out in another way and
crashes, or it lacks what the test looks for.

Start with read_files for how the files are found and with changed for the comparison."""

import hashlib
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LIST = "made-of.tsv"
FOLDERS = ("include", "src", "port")
NO_SOURCE = (".md", ".py")              # files that no compiler reads
INCLUDE_RE = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*["<]([^">\n]+)[">]', re.M)
# what every command for the game's files names by itself, and the programs that change the compiler's input and output
ALWAYS = ["port/compat/msvc.h", "port/probe.py"] + \
    ["port/compat/not_x86/" + name for name in ("source.py", "arm64.py", "console_floats.py", "same_answers.py")]
MOST_NAMED = 3


def checksum(data):
    return hashlib.sha1(data).hexdigest()


class Tree:
    """The files of a source tree, found by the names that #include lines give them."""

    def __init__(self, root=ROOT):
        self.root, self.by_name = Path(root), {}
        for folder in FOLDERS:
            for place, _, names in os.walk(self.root / folder):
                for name in names:
                    if not name.endswith(NO_SOURCE):
                        self.by_name.setdefault(name, []).append(os.path.relpath(os.path.join(place, name), self.root))

    def included(self, text):
        """Return the files that an #include line may mean. Two files of the same name in two folders both count.
        The second test is for a whole path, which a file given with link_arm.py's --source may have in its line."""
        text = re.sub(r"^(\.\.?/)+", "", text)
        return [path for path in self.by_name.get(os.path.basename(text), ())
                if ("/" + path).endswith("/" + text) or text.endswith("/" + path)]

    def read_files(self, sources):
        """Return {path from the root: checksum} of the sources, of ALWAYS and of all that they include.
        A file that cannot be read is left out."""
        made, waiting = {}, [*ALWAYS, *map(str, sources)]
        while waiting:
            path = waiting.pop()
            if path in made:
                continue
            try:
                data = (self.root / path).read_bytes()
            except OSError:
                continue
            made[path] = checksum(data)
            for text in INCLUDE_RE.findall(data):
                waiting += self.included(text.decode("utf-8", "replace"))
        return made


def write(folder, made):
    """Write the list of a link that has ended well."""
    (Path(folder) / LIST).write_text("".join("%s\t%s\n" % pair for pair in sorted(made.items())))


def forget(folder):
    """Delete the list of the link before. A link that fails leaves none."""
    (Path(folder) / LIST).unlink(missing_ok=True)


def read(folder):
    """Return the list in a folder as {path: checksum}, or None where there is none."""
    try:
        return dict(line.split("\t") for line in (Path(folder) / LIST).read_text().splitlines())
    except (OSError, ValueError):
        return None


def changed(made, root=ROOT):
    """Return the files of a list that the tree has no more, or has with other contents."""
    def now(path):
        try:
            return checksum((Path(root) / path).read_bytes())
        except OSError:
            return None
    return sorted(path for path, before in made.items() if now(path) != before)


def fault(folder, root=ROOT):
    """Say in words why a folder's program is not the tree's. Return "" if it is."""
    made = read(folder)
    if not made:
        return "it has no list of the files it was made of (%s)" % LIST
    others = changed(made, root)
    more = " and %d more" % (len(others) - MOST_NAMED) if len(others) > MOST_NAMED else ""
    return "changed since then: " + ", ".join(others[:MOST_NAMED]) + more if others else ""


def require_current(folder, again, root=ROOT):
    """End the program if the link in a folder was made of other files than the tree has now.
    again says how to link it."""
    wrong = fault(folder, root)
    if wrong:
        sys.exit("%s was not linked from the tree as it is now (%s).\nLink it again first: %s" % (
            os.path.relpath(folder, root), wrong, again))
