"""--watch: values read from a running program through names, offsets and indexes."""

import os
import re
import struct
import subprocess
import threading
from pathlib import Path

from .common import find_tool


WATCH_NUMBER_RE = re.compile(r"0x[0-9a-fA-F]+|\d+")
WATCH_NAME_RE = re.compile(r"\w+")
WATCH_LABEL_RE = re.compile(r"(\w+)=")
WATCH_KIND_RE = re.compile(r":(?:(\d+)|(float)([1-4]?)|(double))$")
WATCH_INDEX_DEPTH = 4       # how deep an index's own expression may nest


class WatchError(ValueError):
    """A --watch spec that cannot be read, with the reason in words."""


class WatchReader:
    """Reads the text of one watch's expression from the left; labels: {label: (position, kind)} of the watches before it."""

    def __init__(self, text, labels):
        self.text, self.labels, self.at = text, labels, 0

    def rest(self):
        return self.text[self.at:self.at + 12]

    def take(self, mark):
        """Whether the text goes on with this mark, which is then behind."""
        found = self.text.startswith(mark, self.at)
        self.at += len(mark) if found else 0
        return found

    def match(self, pattern, what):
        m = pattern.match(self.text, self.at)
        if not m:
            raise WatchError("%s is missing at '%s'" % (what, self.rest()))
        self.at = m.end()
        return m.group(0)

    def number(self):
        return int(self.match(WATCH_NUMBER_RE, "a number"), 0)

    def expression(self, depth=0):
        """(NAME, [step])"""
        name, steps = self.match(WATCH_NAME_RE, "a global's name"), []
        while True:
            if self.take("->"):
                steps.append(("through", self.number()))
            elif self.take("+["):
                steps.append(self.index(depth))
            elif self.take("+"):
                steps.append(("add", self.number()))
            elif self.take("-"):
                steps.append(("add", -self.number()))
            else:
                return name, steps

    def index(self, depth):
        """The step of an index, from behind its '+['."""
        if depth >= WATCH_INDEX_DEPTH:
            raise WatchError("indexes nest at most %d deep" % WATCH_INDEX_DEPTH)
        label = WATCH_NAME_RE.match(self.text, self.at)
        if label and label.group(0) in self.labels and self.text[label.end():label.end() + 1] in ("]", "&"):
            position, kind = self.labels[label.group(0)]
            if kind[0] != "number":
                raise WatchError("the index %s is a %s, not a whole number" % (label.group(0), kind[0]))
            source, self.at = ("watch", position), label.end()
        else:
            source = "expression", self.expression(depth + 1)
        mask = self.number() if self.take("&") else None
        if not self.take("]"):
            raise WatchError("']' is missing at '%s'" % self.rest())
        return "index", source, mask, self.number() if self.take("*") else 1


def watch_kind(m):
    """A watch's kind from WATCH_KIND_RE's match, or a whole number of 4 bytes without one."""
    if m is None:
        return "number", 4
    if m.group(1):
        if not 1 <= int(m.group(1)) <= 8:
            raise WatchError("a size is 1 to 8 bytes")
        return "number", int(m.group(1))
    return ("float", int(m.group(3) or 1)) if m.group(2) else ("double", 1)


def watch_parse(spec, labels):
    """One --watch spec read: (label or None, expression, kind). An expression is (NAME, [step]) and a step ("add", number),
    ("through", offset) or ("index", source, mask or None, scale), a source being ("watch", position of an earlier watch) or
    ("expression", expression). kind: ("number", bytes 1 to 8), ("float", count 1 to 4) or ("double", 1). labels: {label:
    (position, kind)} of the watches before this one. WatchError says why a spec cannot be read.

    The grammar (spaces are not allowed):
      spec  := [LABEL '='] expr [':' (SIZE | 'float' [1-4] | 'double')]
      expr  := NAME step*
      step  := '+' NUMBER | '-' NUMBER | '->' NUMBER
             | '+[' (LABEL | expr) ['&' NUMBER] ']' ['*' NUMBER]"""
    text, label = spec.strip(), WATCH_LABEL_RE.match(spec.strip())
    if label:
        if label.group(1) in labels:
            raise WatchError("the label %s is given twice" % label.group(1))
        text = text[label.end():]
    ending = WATCH_KIND_RE.search(text)
    kind = watch_kind(ending)
    reader = WatchReader(text[:ending.start()] if ending else text, labels)
    expression = reader.expression()
    if reader.rest():
        raise WatchError("'%s' cannot be read" % reader.rest())
    return label.group(1) if label else None, expression, kind


def watch_names(expr):
    """Every global's name an expression reads, its indexes' too."""
    name, steps = expr
    got = [name]
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            got += watch_names(step[1][1])
    return got


def watch_place(expr, addrs):
    """An expression with each name replaced by its address, or None when the program lacks one."""
    name, steps = expr
    if name not in addrs:
        return None
    placed = []
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            inner = watch_place(step[1][1], addrs)
            if inner is None:
                return None
            step = ("index", ("expression", inner), step[2], step[3])
        placed.append(step)
    return addrs[name], placed


def watch_moved(addr, steps, delta):
    """An expression's address and steps with each global's address moved by delta: a Windows program's lie where Wine put it."""
    moved = []
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            inner = watch_moved(step[1][1][0], step[1][1][1], delta)
            step = ("index", ("expression", inner), step[2], step[3])
        moved.append(step)
    return (addr + delta) & 0xffffffff, moved


def image_names(image, want=None):
    """{plain name: address} of a program's data symbols, or of those in want; the first of two with one plain name."""
    addrs = {}
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) != 3 or parts[1] not in "BbDdGgSsRr":
            continue
        m = re.match(r"^\??(\w+?)(?:$|[^\w])", parts[2])
        if m and (want is None or m.group(1) in want):
            addrs.setdefault(m.group(1), int(parts[0], 16))
    return addrs


def watch_renumbered(steps, kept):
    """An expression's steps with each index by label pointed at its watch's new position (kept: {old: new}); None when that
    watch was left out."""
    done = []
    for step in steps:
        if step[0] == "index":
            kind, source = step[1]
            if kind == "watch":
                source = kept.get(source)
            else:
                inner = watch_renumbered(source[1], kept)
                source = None if inner is None else (source[0], inner)
            if source is None:
                return None
            step = "index", (kind, source), step[2], step[3]
        done.append(step)
    return done


def watch_globals(image, specs, names=None, have=()):
    """--watch's specs (watch_parse) placed in the program: ([(spec, address, steps, kind)] in the order given, the specs that
    cannot be placed, {spec: why}). The globals' addresses are the program's symbols', or names' ({plain name: address}, a
    Windows program's from its map). have: the watches (rows as these) the new ones join, whose labels they may use."""
    got, bad, why, labels, parsed = [], [], {}, {}, []
    base = len(have)
    for i, w in enumerate(have):
        m = WATCH_LABEL_RE.match(w[0])
        if m:
            labels[m.group(1)] = (i, w[3])
    for spec in specs:
        try:
            label, expr, kind = watch_parse(spec, labels)
        except WatchError as e:
            bad.append(spec)
            why[spec] = str(e)
            continue
        parsed.append((spec, label, expr, kind))
        if label:
            labels[label] = (base + len(parsed) - 1, kind)
    if not parsed:
        return [], bad, why
    want = set(n for spec, label, expr, kind in parsed for n in watch_names(expr))
    addrs = dict((n, names[n]) for n in want if n in names) if names is not None else image_names(image, want)
    # a label's index names a position in parsed: the watches kept are numbered anew
    kept = dict((i, i) for i in range(base))
    for i, (spec, label, expr, kind) in enumerate(parsed, base):
        placed = watch_place(expr, addrs)
        steps = watch_renumbered(placed[1], kept) if placed is not None else None
        if steps is None:
            missing = [n for n in watch_names(expr) if n not in addrs]
            bad.append(spec)
            why[spec] = "not in the image: %s" % ", ".join(missing) if missing else \
                "the watch its index names was left out"
            continue
        kept[i] = base + len(got)
        got.append((spec.strip(), placed[0], steps, kind))
    return got, bad, why


def watch_size(kind):
    """The bytes a watch's kind reads."""
    return kind[1] if kind[0] == "number" else 4 * kind[1] if kind[0] == "float" else 8


def watch_index(value, mask, size):
    """An index under its mask, or None when it is missing or all ones there, the game's own 'none'."""
    if value is None:
        return None
    if mask is not None:
        value &= mask
        none = mask
    else:
        none = (1 << (8 * size)) - 1
    return None if value == none else value


def watch_address(read_mem, addr, steps, vals, kinds):
    """The address an expression's steps lead to, or None. vals and kinds: the earlier watches' in this sample."""
    for step in steps:
        if step[0] == "add":
            addr = (addr + step[1]) & 0xffffffff
        elif step[0] == "through":
            b = read_mem(addr, 4)
            addr = struct.unpack("<I", b)[0] if b and len(b) == 4 else 0
            if not addr:
                return None
            addr = (addr + step[1]) & 0xffffffff
        else:
            source, mask, scale = step[1], step[2], step[3]
            if source[0] == "watch":
                v, size = vals[source[1]], watch_size(kinds[source[1]])
            else:
                iaddr, isteps = source[1]
                a = watch_address(read_mem, iaddr, isteps, vals, kinds)
                b = read_mem(a, 4) if a else None
                v, size = (struct.unpack("<I", b)[0] if b and len(b) == 4 else None), 4
            v = watch_index(v, mask, size)
            if v is None:
                return None
            addr = (addr + v * scale) & 0xffffffff
    return addr or None


def read_watches(read_mem, watches):
    """Each watch's value or None: a number for a whole-number kind, the bytes for a float or double (watch_text)."""
    vals, kinds = [], []
    for spec, addr, steps, kind in watches:
        a = watch_address(read_mem, addr, steps, vals, kinds)
        size = watch_size(kind)
        b = read_mem(a, size) if a else None
        if not b or len(b) != size:
            v = None
        elif kind[0] == "number":
            v = int.from_bytes(b, "little")
        else:
            v = bytes(b)
        vals.append(v)
        kinds.append(kind)
    return vals


def watched_row(read_mem, watches):
    """read_watches' values, or None when the program ended meanwhile and not one of the names can be read."""
    vals = read_watches(read_mem, watches)
    if all(v is None for v in vals) and not any(read_mem(addr, 1) for spec, addr, steps, kind in watches):
        return None
    return vals


def watch_text(value, kind):
    """A watched value as watch.tsv writes it: a whole number in hex, a float or double as a decimal number (several in a row
    with spaces)."""
    if value is None:
        return ""
    if kind[0] == "number":
        return "0x%x" % value
    if kind[0] == "float":
        return " ".join("%.7g" % x for x in struct.unpack("<%df" % kind[1], value))
    return "%.15g" % struct.unpack("<d", value)[0]


class WatchFile(object):
    """--watch-file: watches in --watch's own form, one a line (what follows a # is a comment), read again before a sample when
    the file has changed. A last line without its line end may be half written: it counts once a second look finds it the
    same. A line changed or taken out stops no watch."""

    def __init__(self, path):
        self.path, self.mark, self.tail = path, None, None

    def look(self, whole=False):
        """The file's specs, in order, when it has changed since the last look (or a last line without its end has not), else
        none. whole: the last line counts as it is."""
        try:
            st = os.stat(self.path)
            mark = (st.st_mtime_ns, st.st_size, st.st_ino)
            if mark == self.mark and self.tail is None:
                return []
            with open(self.path, encoding="utf-8", errors="replace") as f:
                lines = f.read().split("\n")
        except OSError:
            return []
        self.mark, last = mark, lines.pop()
        if last.strip() and (whole or last == self.tail):
            lines.append(last)
            last = ""
        self.tail = last if last.strip() else None
        return [spec for spec in (line.split("#", 1)[0].strip() for line in lines) if spec]


def watch_file_of(args):
    """A run's own reader of --watch-file's file, or None (each run reads the file from its start)."""
    path = getattr(args, "watch_file", None)
    return WatchFile(path) if path else None


class WatchList(object):
    """A sampler's watches: those the run starts with, and those added while it goes (--watch-file's new lines, a
    --sample-module file's view.watch). The list only grows, so a sample's values stay in the order of the watches it
    knew."""
    watch_from, watch_addrs, watch_source, watch_log = None, None, None, None
    watch_shift = 0             # how far the run has the image from its own addresses (WindowsSampler.at)

    def start_watches(self, image, names, specs, source=None, log=None):
        """The watches the run starts with. image: the file the globals' addresses are read from, or names: {plain name:
        address}. source: a WatchFile, or None. log: where an added watch is written, emptied here."""
        self.watch_from, self.watch_addrs, self.watch_source, self.watch_log = image, names, source, log
        self.watches, self.watch_bad, self.watch_why = \
            watch_globals(image, specs, names) if specs else ([], [], {})
        self.watched, self.watch_lock = [], threading.Lock()
        if log is not None and Path(log).exists():
            os.unlink(log)

    def add_watches(self, specs, seconds=None):
        """More watches, read from the next sample on. One that is watched already is passed over, so a caller can give its
        whole list again. Returns {spec: why} for those that cannot be read."""
        with self.watch_lock:
            have, new = set(w[0] for w in self.watches), []
            for spec in (s.strip() for s in specs):
                if spec and spec not in have:
                    have.add(spec)
                    new.append(spec)
            if not new:
                return {}
            if self.watch_addrs is None:
                self.watch_addrs = image_names(self.watch_from)      # once a run, not at each addition
            got, bad, why = watch_globals(self.watch_from, new, self.watch_addrs, self.watches)
            if self.watch_shift:
                got = [(w[0],) + watch_moved(w[1], w[2], self.watch_shift) + (w[3],) for w in got]
            # a new list, never the old one longer: a sample may be reading that one
            self.watches = self.watches + got
            taken, told = set(w[0] for w in got), dict(self.watch_why)
            self.watch_bad = [b for b in self.watch_bad if b not in taken and b not in why] + bad
            self.watch_why = dict((b, w) for b, w in list(self.watch_why.items()) + list(why.items())
                                  if b not in taken)
            if self.watch_log is not None:
                first = not Path(self.watch_log).exists()
                with open(self.watch_log, "a") as f:
                    if first:
                        f.write("seconds\twatch\tread\n")
                    for spec in new:
                        if spec in why and told.get(spec) == why[spec]:
                            continue                    # said when it first came
                        f.write("%s\t%s\t%s\n" % ("" if seconds is None else "%.2f" % seconds, spec,
                                                 "no: " + why[spec] if spec in why else "from the next sample"))
            return dict((b, why[b]) for b in bad)

    def look_for_watches(self, seconds):
        """--watch-file, looked at as a sample is due and before it is taken: its new lines' watches are in that sample."""
        if self.watch_source is not None:
            specs = self.watch_source.look()
            if specs:
                self.add_watches(specs, seconds)
