"""Remove files from an earlier link that could be mistaken for part of this one.

Other builds read the tag's folders directly. They can pick up objects and generated source files
whose original sources are gone. Reports from the earlier link can also survive if this link skips them."""

import re
from pathlib import Path

from .common import delete, expand_files, stem_of
from .port_files import port_link_files, port_object_stem

LISTED_RE = re.compile(r"(?:\d{5}_)?(.+)\.o")   # an object in objects.rsp: a copy has its number before the name
OWN_OBJECTS = {"work-call"}                     # those the link itself makes, of no file (runtime_calls.py)


def game_names(files=()):
    """Object stems for every src/*.cpp file and any additional files supplied by the caller."""
    return set(stem_of(file) for file in expand_files(["src/*.cpp"]) + list(files))


def port_names():
    return set(port_object_stem(file) for file in port_link_files())


def delete_leftovers(folder, names):
    """Delete files directly in folder whose names match none of the supplied stems.
    Compare only the part before the first dot, so a.o, a.cmd and a.try0.o all belong to a."""
    ours = set(name.split(".")[0] for name in names)
    for path in folder.iterdir() if folder.is_dir() else ():
        if path.is_file() and path.name.split(".")[0] not in ours:
            path.unlink()


def delete_lists(out):
    """Delete old lists and run reports. This link may write only some of them."""
    delete(*out.glob("*.tsv"), out / "compare.txt", out / "run.txt", out / "run.log")


def other_files(out):
    """Describe object stems missing from either objects.rsp or the current source tree. Return "" if they match."""
    listed = set(LISTED_RE.fullmatch(Path(path).name).group(1)
                 for path in (out / "objects.rsp").read_text().split()) - OWN_OBJECTS
    today = game_names() | port_names()

    def named(what, names):
        names = [name.replace("__", "/") for name in sorted(names)]
        return ["%s: %s%s" % (what, ", ".join(names[:4]),
                              " and %d more" % (len(names) - 4) if len(names) > 4 else "")] if names else []
    return "; ".join(named("not in the tree any more", listed - today) + named("not in that link", today - listed))
