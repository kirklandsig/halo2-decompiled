"""Read values from a running program by name, offset and index.
Start at watch_parse for the --watch syntax and watch_globals for the addresses.
read_watches takes one sample. WatchList adds watches while the program runs."""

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
ERROR_PREVIEW_LENGTH = 12
WATCH_DATA_TYPES = "BbDdGgSsRr"     # nm letters for data sections, including read-only data but excluding weak symbols


class WatchError(ValueError):
    """A --watch spec that cannot be read, with the reason in words."""


def watch_number(text, base):
    """Report a number that matches the syntax but cannot be converted, such as 08 in g+08."""
    try:
        return int(text, base)
    except ValueError:
        raise WatchError("invalid number '%s'" % text[:ERROR_PREVIEW_LENGTH]) from None


class WatchReader:
    """Reads the text of one watch's expression from the left; labels: {label: (position, kind)} of the watches before it."""

    def __init__(self, text, labels):
        self.text, self.labels, self.at = text, labels, 0

    def preview(self):
        """Show the start of the unparsed text in an error message."""
        return self.text[self.at:self.at + ERROR_PREVIEW_LENGTH]

    def take(self, mark):
        """Consume mark if it comes next and return whether it matched."""
        found = self.text.startswith(mark, self.at)
        self.at += len(mark) if found else 0
        return found

    def match(self, pattern, what):
        m = pattern.match(self.text, self.at)
        if not m:
            raise WatchError("%s is missing at '%s'" % (what, self.preview()))
        self.at = m.end()
        return m.group(0)

    def number(self):
        return watch_number(self.match(WATCH_NUMBER_RE, "a number"), 0)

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
        """Parse an index after '+['. A bare name matching an earlier label uses that watch's value.
        Otherwise parse a nested expression, followed by the optional mask and scale."""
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
            raise WatchError("']' is missing at '%s'" % self.preview())
        return "index", source, mask, self.number() if self.take("*") else 1


def watch_kind(m):
    """A watch's kind from WATCH_KIND_RE's match, or a whole number of 4 bytes without one."""
    if m is None:
        return "number", 4
    if m.group(1):
        size = watch_number(m.group(1), 10)
        if not 1 <= size <= 8:
            raise WatchError("a size is 1 to 8 bytes")
        return "number", size
    return ("float", int(m.group(3) or 1)) if m.group(2) else ("double", 1)


def watch_parse(spec, labels):
    """Parse one --watch spec into (label or None, expression, kind).
    labels maps earlier labels to (position, kind).
    The parser reports invalid specs with WatchError.

    expression   (NAME, list of steps)
    step         ("add", number), ("through", offset) or ("index", source, mask or None, scale)
    source       ("watch", position) or ("expression", expression)
    kind         ("number", 1 to 8 bytes), ("float", 1 to 4 values) or ("double", 1)

    The parser strips surrounding whitespace. Spaces inside a spec are invalid.
      spec  := [LABEL '='] expr [':' (SIZE | 'float' [1-4] | 'double')]
      expr  := NAME step*
      step  := '+' NUMBER | '-' NUMBER | '->' NUMBER
             | '+[' (LABEL | expr) ['&' NUMBER] ']' ['*' NUMBER]"""
    text = spec.strip()
    label = WATCH_LABEL_RE.match(text)
    if label:
        if label.group(1) in labels:
            raise WatchError("the label %s is given twice" % label.group(1))
        text = text[label.end():]
    ending = WATCH_KIND_RE.search(text)
    kind = watch_kind(ending)
    reader = WatchReader(text[:ending.start()] if ending else text, labels)
    expression = reader.expression()
    preview = reader.preview()
    if preview:
        raise WatchError("'%s' cannot be read" % preview)
    return label.group(1) if label else None, expression, kind


def watch_names(expr):
    """Every global's name an expression reads, its indexes' too."""
    name, steps = expr
    got = [name]
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            got += watch_names(step[1][1])
    return got


def map_watch(expr, address_of):
    """Apply address_of to each global, including those used as indexes."""
    name, steps = expr
    address = address_of(name)
    placed = []
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            inner = map_watch(step[1][1], address_of)
            step = ("index", ("expression", inner), step[2], step[3])
        placed.append(step)
    return address, placed


def watch_place(expr, addrs):
    """An expression with each name replaced by its address, or None when the program lacks one."""
    try:
        return map_watch(expr, addrs.__getitem__)
    except KeyError:
        return None


def watch_moved(addr, steps, delta):
    """Shift every global address by delta, including those in nested indexes, to match where Wine loads the image."""
    return map_watch((addr, steps), lambda address: (address + delta) & 0xffffffff)


def move_watches(watches, delta):
    """Return a new list of watches at the loaded addresses so an earlier sample can keep using the old list."""
    return [(spec,) + watch_moved(addr, steps, delta) + (kind,) for spec, addr, steps, kind in watches]


def image_names(image, want=None):
    """{plain name: address} of a program's data symbols, or of those in want; the first of two with one plain name."""
    addrs = {}
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) != 3 or parts[1] not in WATCH_DATA_TYPES:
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
    """Resolve specs against the image's symbols or the supplied name-to-address map.
    have contains existing watches whose labels the new specs may use.
    Return the new (spec, address, steps, kind) rows in input order, rejected specs and a reason for each rejection."""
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
    # Labels count existing watches first, then all parsed specs. Remap their positions as unresolved specs drop out.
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


def read_word(read_mem, address):
    """Read an unsigned little-endian word, or return None if fewer than four bytes are available."""
    data = read_mem(address, 4)
    return struct.unpack("<I", data)[0] if data and len(data) == 4 else None


def watch_address(read_mem, addr, steps, vals, kinds):
    """Follow the steps from addr, returning the final address or None if it cannot be resolved.
    A labelled index uses an earlier value and its width from this sample. A nested expression reads a 4-byte index."""
    for step in steps:
        if step[0] == "add":
            addr = (addr + step[1]) & 0xffffffff
        elif step[0] == "through":
            addr = read_word(read_mem, addr)
            if not addr:
                return None
            addr = (addr + step[1]) & 0xffffffff
        else:
            source, mask, scale = step[1], step[2], step[3]
            if source[0] == "watch":
                v, size = vals[source[1]], watch_size(kinds[source[1]])
            else:
                index_addr, index_steps = source[1]
                address = watch_address(read_mem, index_addr, index_steps, vals, kinds)
                v = read_word(read_mem, address) if address else None
                size = 4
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
    """Return the watches' values for one sample.
    If all values are missing, keep the row only if some watch's base address is still readable.
    Otherwise return None to avoid an empty final row when the program exits."""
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
    """Read one --watch spec per line, ignoring comments from # to the end of the line.
    The sampler checks for changes before each sample. Editing or deleting a line leaves existing watches active."""

    def __init__(self, path):
        self.path, self.mark, self.tail = path, None, None

    def look(self, whole=False):
        """Return all specs in file order on a reread, or [] if the file is unchanged or unreadable.
        Unless whole is true, accept a final line without a newline only after two identical reads.
        A pending final line forces a reread even when the file is unchanged."""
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
    watch_image, watch_addrs, watch_file, watch_log = None, None, None, None
    watch_shift = 0             # bytes from the image's linked base to where the run loaded it (set by WindowsSampler.move_base)

    def start_watches(self, image, names, specs, source=None, log=None):
        """The watches the run starts with. image: the file the globals' addresses are read from, or names: {plain name:
        address}. source: a WatchFile, or None. log: where an added watch is written, deleted here if present."""
        self.watch_image, self.watch_addrs, self.watch_file, self.watch_log = image, names, source, log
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
                self.watch_addrs = image_names(self.watch_image)      # once a run, not at each addition
            got, bad, why = watch_globals(self.watch_image, new, self.watch_addrs, self.watches)
            if self.watch_shift:
                got = move_watches(got, self.watch_shift)
            # a new list, never the old one longer: a sample may be reading that one
            self.watches = self.watches + got
            taken = {w[0] for w in got}
            told = self.watch_why
            self.watch_bad = [b for b in self.watch_bad if b not in taken and b not in why] + bad
            reasons = told.copy()
            reasons.update(why)
            for spec in taken:
                reasons.pop(spec, None)
            self.watch_why = reasons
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
            return why

    def look_for_watches(self, seconds):
        """Check --watch-file before taking a sample. The sample includes new watches that add_watches accepts."""
        if self.watch_file is not None:
            specs = self.watch_file.look()
            if specs:
                self.add_watches(specs, seconds)
