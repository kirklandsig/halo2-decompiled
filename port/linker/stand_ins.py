"""--stand-in: a value for a game global that nothing in the source sets (port/link/stand_ins.cpp)."""

import os
import re
import sys

from .common import ROOT
from .source_index import SourceIndex


# Each stand-in is a block of this file, turned on by a macro: the prefix and the global's name. The names are read from the
# file, so a new block needs no change here.
STAND_INS_FILE = "port/link/stand_ins.cpp"
STAND_IN_PREFIX = "PORT_LINK_STAND_IN_"
STAND_IN_RE = re.compile(r"^\s*#\s*if(?:def\s+|\s+defined\s*\(?\s*)" + STAND_IN_PREFIX + r"(\w+)", re.M)
STAND_IN_LINE_RE = re.compile(r"^port link: stand-in: (.*)$", re.M)


def stand_ins_offered(root=None):
    """The names port/link/stand_ins.cpp offers (its PORT_LINK_STAND_IN_ blocks), in the file's order; none when the file is
    missing."""
    path = (root or ROOT) / STAND_INS_FILE
    try:
        text = path.read_text(errors="replace")
    except OSError:
        return []
    names = []
    for n in STAND_IN_RE.findall(text):
        if n not in names:
            names.append(n)
    return names


def stand_in_defines(args, src):
    """The macros --stand-in adds to the stand-ins' own file (and to no other file, so the game's objects are the same with or
    without it)."""
    if src != STAND_INS_FILE:
        return []
    return ["-D" + STAND_IN_PREFIX + n for n in getattr(args, "stand_in", None) or ()]


# The game's source fills such a global itself where a start-up registration takes its address (a record of the global, a
# function that makes its object and the next record). It makes the object only into an empty global, so with a stand-in the
# game's start-up would make none of its own: the stand-in is then left out. The address counts in code this link compiles
# only, not in a comment or a string, and not a field's address through the global.
OWN_ANSWER_SOURCES = (("src", "*.cpp"), ("include", "*.h"))
SOURCE_TOKENS_RE = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', re.S)


def code_only(text):
    """text with its comments and its string and character literals blanked (each newline kept, so line numbers stay)."""
    return SOURCE_TOKENS_RE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def stand_in_own_answers(names, game_build, files=None, root=None):
    """{name: "file:line"} of the stand-ins' globals that the game's source fills itself in this link: the first place where a
    file takes the global's address. game_build: whether GAME_BUILD is defined; files: the link's, None for every one."""
    root = root or ROOT
    names = list(names)
    if not names:
        return {}
    pattern = re.compile(r"(?<![&\w])&\s*(?:::\s*)?(%s)\b(?!\s*(?:->|\.|\[|\())" % "|".join(map(re.escape, names)))
    linked = None if files is None else set(os.path.normpath(f) for f in files)
    found = {}
    for folder, pat in OWN_ANSWER_SOURCES:
        for path in sorted((root / folder).glob(pat)):
            rel = "%s/%s" % (folder, path.name)
            if folder == "src" and linked is not None and rel not in linked:
                continue
            try:
                data = path.read_bytes()
            except OSError:
                continue
            if not any(n.encode() in data for n in names):
                continue
            raw = data.decode("latin-1")
            text = code_only(raw)
            index = None
            for m in pattern.finditer(text):
                if m.group(1) in found:
                    continue
                line = text.count("\n", 0, m.start()) + 1
                if index is None:
                    index = SourceIndex()
                    index.conditions(rel, raw)
                branch = index.branch_at(rel, line)
                if branch == "never" or (branch == 1 and not game_build) or (branch == 0 and game_build):
                    continue
                found[m.group(1)] = "%s:%d" % (rel, line)
    return found


def game_build_defined(cmd):
    """Whether a compile command defines GAME_BUILD (to anything but 0)."""
    on = False
    for c in cmd:
        m = re.fullmatch(r"-([DU])\s*GAME_BUILD(?:=(.*))?", c)
        if m:
            on = m.group(1) == "D" and (m.group(2) or "1").strip() != "0"
    return on


def build_words(game_build):
    return "GAME_BUILD=1" if game_build else "without GAME_BUILD"


def stand_in_elsewhere(names, game_build, root=None):
    """{name: "file:line, build"} of the names whose global the game's source fills itself in either build, whatever files the
    link has."""
    found = {}
    for build in (game_build, not game_build):
        rest = [n for n in names if n not in found]
        for n, where in stand_in_own_answers(rest, build, root=root).items():
            found[n] = "%s, %s" % (where, build_words(build))
    return found


def stand_in_choice(asked, offered, own, elsewhere):
    """--stand-in's names for this link: (kept, left out, refused). Left out is one whose global the game's source fills in
    this link (own), and one the file no longer offers where the source fills it in some build (elsewhere): scripts still
    pass such a name. One nobody fills is refused."""
    kept, left, refused = [], [], []
    for n in dict.fromkeys(asked):
        (left if n in own else kept if n in offered else left if n in elsewhere else refused).append(n)
    return kept, left, refused


def stand_in_own_line(name, game_build, offered, own, elsewhere):
    """Why a stand-in is left out."""
    if name in own:
        return "--stand-in %s: left out: the game source fills %s itself in this link (%s), through a start-up registration " \
            "that takes its address (%s), and makes no block of its own beside a stand-in%s" % (
                name, name, build_words(game_build), own[name],
                "" if name in offered else " (%s has no stand-in for it: retired)" % STAND_INS_FILE)
    return "--stand-in %s: left out: %s has no stand-in for it (retired), and the game source fills %s itself only in another " \
        "build or another file (%s), not in this link (%s), so nothing fills it in this run" % (
            name, STAND_INS_FILE, name, elsewhere[name], build_words(game_build))


def choose_stand_ins(args, game_build, files):
    """--stand-in for this link: args.stand_in keeps the names it builds, and args.stand_in_left gets the others, {name: why}.
    Returns the lines that say so before anything is built."""
    offered = stand_ins_offered()
    own = stand_in_own_answers(args.stand_in, game_build, files) if args.stand_in else {}
    rest = [n for n in args.stand_in if n not in own and n not in offered]
    elsewhere = stand_in_elsewhere(rest, game_build) if rest else {}
    args.stand_in, left, refused = stand_in_choice(args.stand_in, offered, own, elsewhere)
    if refused:
        sys.exit("--stand-in: %s not offered by %s (it offers: %s)" % (
            ", ".join(refused), STAND_INS_FILE, ", ".join(offered) or "none"))
    args.stand_in_left = dict((n, stand_in_own_line(n, game_build, offered, own, elsewhere)) for n in left)
    return list(args.stand_in_left.values())
