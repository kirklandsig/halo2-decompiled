"""Replace numeric macros and enumerators in game source with their values.
This lets the runner and its checks find the same rules whether the source uses names or numbers."""
import functools
import os
import re

from runner import ROOT

# what a text is cut into: comments, texts and characters, words, numbers
PIECE_RE = re.compile(r"""//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|[A-Za-z_]\w*|\.?\d[\w.]*""", re.S)
WHOLE_RE = re.compile(r"(0[xX][0-9a-fA-F]+|0|[1-9]\d*)[uUlL]*")
PLAIN_RE = re.compile(r"-?(\d+|(\d+\.\d*|\.\d+)[fF]?)")          # a number already, whole or real
# a sum of whole numbers that work_out can evaluate (no division: Python's is another than C's)
SUM_RE = re.compile(r"([\d\s()+*|&^~-]|<<|>>)+")
INCLUDE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"', re.M)
# a macro without parameters, or the list of an enumeration
DEFINITION_RE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+([^\n]+)|\benum\b[^{};()]*\{([^{}]*)\}", re.M)
ENUMERATOR_RE = re.compile(r"\s*(\w+)\s*(?:=(.*))?", re.S)


def write_out(text, numbers):
    """Remove comments, substitute known numeric names and write recognised integer literals in decimal.
    Leave string and character literals intact."""
    def written(match):
        piece = match.group()
        if piece.startswith(("//", "/*")):
            return " "
        whole = WHOLE_RE.fullmatch(piece)
        return str(int(whole.group(1), 0)) if whole else numbers.get(piece) or piece
    return PIECE_RE.sub(written, text)


def work_out(words, numbers):
    """What the WORDS of a definition come to: a whole number in decimal, a real as it stands, None for all else."""
    words = words.strip()
    if not PLAIN_RE.fullmatch(words):
        words = write_out(words, numbers)
    if PLAIN_RE.fullmatch(words):
        return words
    try:
        return str(eval(words, {"__builtins__": {}})) if SUM_RE.fullmatch(words) else None
    except (SyntaxError, TypeError):
        return None


@functools.lru_cache(maxsize=None)
def read_definitions(path):
    """A file's own part: (the paths of the headers it includes, [(a name, the words it stands for)] in order)."""
    with open(path, errors="replace") as f:
        text = write_out(f.read(), {})
    folder = os.path.dirname(path)
    beside = [os.path.normpath(os.path.join(folder, way, name)) for name in INCLUDE_RE.findall(text)
              for way in (".", os.path.join("..", "include"))]
    found = []
    for macro, words, enumerators in DEFINITION_RE.findall(text):
        if macro:
            found.append((macro, words))
            continue
        next_words = "0"
        for entry in enumerators.split(","):
            one = ENUMERATOR_RE.fullmatch(entry)
            # An unrecognised entry makes subsequent implicit values unknown until an explicit value resets the count.
            name = one.group(1) if one else "unknown"
            if one:
                found.append((name, one.group(2) or next_words))
            next_words = name + " + 1"
    return [header for header in dict.fromkeys(beside) if os.path.isfile(header)], found


def named_numbers(path):
    """{name: its number, as text} of the enumerators and macros that the source file PATH sees, in itself and in the
    headers it includes. A name that is no number, or a different one in two places (#if), has None."""
    numbers, seen = {}, set()

    def read(file):
        if file in seen:
            return
        seen.add(file)
        headers, found = read_definitions(file)
        for header in headers:
            read(header)
        for name, words in found:
            number = work_out(words, numbers)
            numbers[name] = number if numbers.get(name, number) == number else None
    read(path)
    return numbers


@functools.lru_cache(maxsize=None)
def source_in_numbers(path):
    """The source file PATH (from the repository's root, or a whole path) without comments, with its named numbers
    written out and recognized integer literals in decimal."""
    path = os.path.normpath(os.path.join(ROOT, path))
    with open(path, errors="replace") as f:
        return write_out(f.read(), named_numbers(path))
