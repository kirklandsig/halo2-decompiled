"""What an earlier link left in a tag's folder, and must not stay:

- what it made of a file that is not in the tree any more, one that was renamed, deleted or cut into several. The Windows link
  and the programs that make another system's game (port/compat/not_x86/link_arm.py) read such a folder as it lies, and would
  take it for a part of today's game;
- its lists, which tell of the earlier program."""

import re
from pathlib import Path

from .common import delete, expand_files, stem_of
from .port_files import port_link_files, port_object_stem

LISTED_RE = re.compile(r"(?:\d{5}_)?(.+)\.o")   # an object in objects.rsp: a copy has its number before the name
OWN_OBJECTS = {"work-call"}                     # those the link itself makes, of no file (runtime_calls.py)


def game_names(files=()):
    """The names of the game files' objects, without an ending: of the tree's, and of these."""
    return set(stem_of(file) for file in expand_files(["src/*.cpp"]) + list(files))


def port_names():
    return set(port_object_stem(file) for file in port_link_files())


def delete_leftovers(folder, names):
    """Deletes the files of a folder that belong to none of these names. An object, its record, its log and its unit are called
    as their source file is, up to the first dot."""
    ours = set(name.split(".")[0] for name in names)
    for path in folder.iterdir() if folder.is_dir() else ():
        if path.is_file() and path.name.split(".")[0] not in ours:
            path.unlink()


def delete_lists(out):
    """Deletes an earlier link's lists and the report of its run. This link writes only the lists it is asked for; another one
    would stay, and be read as telling of the new program."""
    delete(*out.glob("*.tsv"), out / "compare.txt", out / "run.txt", out / "run.log")


def other_files(out):
    """How a finished link's list of objects differs from the files of the tree, in words; "" where each stands for the other."""
    listed = set(LISTED_RE.fullmatch(Path(path).name).group(1) for path in (out / "objects.rsp").read_text().split()) - OWN_OBJECTS
    today = game_names() | port_names()

    def named(what, names):
        names = [name.replace("__", "/") for name in sorted(names)]
        return ["%s: %s%s" % (what, ", ".join(names[:4]), " and %d more" % (len(names) - 4) if len(names) > 4 else "")] if names else []
    return "; ".join(named("not in the tree any more", listed - today) + named("not in that link", today - listed))
