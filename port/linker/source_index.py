"""Index definitions and declarations by name in the game's source and the port's headers.

Start with SourceIndex.scan to see which files it reads and when it reuses saved results.
SourceIndex.scan_file finds definitions and declarations in one file from its text alone."""

import bisect
import collections
import glob
import hashlib
import io
import json
import os
import re
from pathlib import Path

from .common import ROOT
from .names import ADDR_NAME_RE


COMMENT_STRING_RE = re.compile(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", re.S)
RETAIL_RE = re.compile(r"@retail\s+0x([0-9a-fA-F]+)")
DEFINE_RE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)", re.M)
ATTR_RE = re.compile(r"__declspec\s*\([^()]*(?:\([^()]*\)[^()]*)*\)|__attribute__\s*\(\(.*?\)\)", re.S)
FUNC_NAME_RE = re.compile(r"((?:~?[A-Za-z_]\w*(?:<[^<>]*>)?\s*::\s*)*"
                          r"(?:operator\s*(?:\(\s*\)|[^\s\w(][^\s(]*|[A-Za-z_][\w\s\*&]*?)|~?[A-Za-z_]\w*))\s*$")
TYPE_HEAD_RE = re.compile(r"^(?:typedef\s+)?(?:struct|class|union|enum)\b")
STORAGE_WORDS = ("extern", "static", "inline", "__inline", "__forceinline", "typedef",
                 "register", "auto", "virtual", "explicit", "friend", "mutable")


def blank(m):
    s = m.group(0)
    if s[0] in "\"'":
        return s[0] + re.sub(r"[^\n]", " ", s[1:-1]) + s[-1]
    return re.sub(r"[^\n]", " ", s)


def strip_source(text):
    """Comments and literal contents blanked, preprocessor lines blanked; every offset and line number is kept."""
    text = COMMENT_STRING_RE.sub(blank, text)
    out = []
    cont = False
    for line in text.split("\n"):
        if cont or line.lstrip().startswith("#"):
            cont = line.rstrip().endswith("\\")
            out.append(" " * len(line))
        else:
            out.append(line)
    return "\n".join(out)


def split_top(s, sep=","):
    """s split at sep outside brackets."""
    parts, depth, cur = [], 0, []
    for c in s:
        if c in "([{<":
            depth += 1
        elif c in ")]}>":
            depth = max(0, depth - 1)
        if c == sep and depth == 0:
            parts.append("".join(cur))
            cur = []
        else:
            cur.append(c)
    parts.append("".join(cur))
    return parts


def top_paren(s):
    """Index of the first '(' outside brackets, or -1."""
    depth = 0
    for i, c in enumerate(s):
        if c in "[{<":
            depth += 1
        elif c in "]}>":
            depth = max(0, depth - 1)
        elif c == "(" and depth == 0:
            return i
    return -1


def collapse_braces(s):
    """Every brace group at the outer level replaced by '{}'."""
    prev = None
    while prev != s:
        prev = s
        s = re.sub(r"\{[^{}]*\}", "\x01", s)
    return s.replace("\x01", "{}")


Def = collections.namedtuple("Def", "file line kind linkage type")
INCLUDE_ANY_RE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
SOURCE_RECORD = "source-index.json"      # in the tag's folder: what SourceIndex.scan read in each file


class SourceIndex:
    """What the game's source and the port's headers define and declare, each with its file and line, read from the text
    alone."""

    def __init__(self):
        self.defs = collections.defaultdict(list)       # qualified or plain name -> [Def]
        self.decls = collections.defaultdict(list)      # plain name -> [(file, line, what)]
        self.var_decls = collections.defaultdict(list)  # plain name -> [(file, line, type)]
        self.declared_port = {}                         # name -> "file:line" under port/
        self.retail = {}                                # function name -> retail address
        self.cond_ranges = {}                           # file -> [(first, last line, branch)]
        self.includes = {}                              # file -> the names its #include "..." lines give
        self.kept_files = 0                             # how many files scan took from the record
        self._found = {}                                # file -> the files those names find (included_by)
        self._there = {}                                # a file's path -> whether there is one

    def scan(self, record=None, reuse=False):
        """Index the source files and headers below. Save each file's facts if record is supplied.
        With reuse, load saved facts only when both the file and source_index.py match their saved hashes."""
        files = []
        for pat in ("src/*.cpp", "src/**/*.cpp", "include/**/*.h", "include/*.h",
                    "src/*.h", "port/compat/**/*.h", "port/compat/*.h",
                    "port/platform/**/*.h", "port/platform/*.h"):
            for p in glob.glob(str(ROOT / pat), recursive=True):
                rel = os.path.relpath(p, ROOT)
                if rel not in files:
                    files.append(rel)
        by = hashlib.sha1(Path(__file__).read_bytes()).hexdigest()
        old = self.read_record(record, by) if record is not None and reuse else {}
        now = {}
        for rel in files:
            try:
                data = (ROOT / rel).read_bytes()
            except OSError:
                continue
            digest = hashlib.sha1(data).hexdigest()
            if old.get(rel, ("",))[0] == digest:
                now[rel] = old[rel]
                self.kept_files += 1
            else:
                one = SourceIndex()
                # (as read_text gives it: undecodable bytes replaced, one form of line end)
                one.scan_file(rel, io.TextIOWrapper(io.BytesIO(data), errors="replace").read())
                now[rel] = [digest, one.facts(rel)]
            self.add_facts(rel, now[rel][1])
        if record is not None and now != old:
            # in one step, so that a link stopped here leaves no half of it
            part = record.with_name(record.name + ".part")
            part.write_text(json.dumps({"source_index.py": by, "files": now}))
            os.replace(part, record)
        return self

    @staticmethod
    def scan_beside(record):
        """scan in a process of its own, beside the compilers; beside_done waits for it."""
        pid = os.fork()
        if pid:
            return pid
        status = 1
        try:
            SourceIndex().scan(record)
            status = 0
        finally:
            os._exit(status)

    @staticmethod
    def record_counts(record):
        """Whether the record starts with the hash of source_index.py as it is now."""
        try:
            with open(record) as f:
                by = hashlib.sha1(Path(__file__).read_bytes()).hexdigest()
                return f.read(80).startswith('{"source_index.py": "%s"' % by)
        except OSError:
            return False

    @staticmethod
    def beside_done(pid):
        """Wait for the background scan and return True if it exits with status zero."""
        try:
            return os.waitpid(pid, 0)[1] == 0
        except OSError:
            return False

    @staticmethod
    def read_record(record, by):
        """Return {file: [file hash, facts]} from the record.
        Return {} if the record is unreadable or its scanner hash differs from by."""
        try:
            got = json.loads(record.read_text())
            return got["files"] if got["source_index.py"] == by else {}
        except (OSError, ValueError, KeyError, TypeError):
            return {}

    def facts(self, rel):
        """What this index has, in lists that JSON keeps. The index must cover only the one file rel.
        add_facts puts the facts into another index."""
        return {"defs": [[k, [list(d[1:]) for d in v]] for k, v in self.defs.items()],
                "decls": [[k, [x[1:] for x in v]] for k, v in self.decls.items()],
                "var_decls": [[k, [x[1:] for x in v]] for k, v in self.var_decls.items()],
                "retail": list(self.retail.items()), "cond_ranges": self.cond_ranges.get(rel, []),
                "includes": self.includes.get(rel, [])}

    def add_facts(self, rel, facts):
        """Adds one file's facts, as scan_file would on this index."""
        for k, v in facts["defs"]:
            self.defs[k] += [Def(rel, *d) for d in v]
        for k, v in facts["decls"]:
            self.decls[k] += [(rel, line, what) for line, what in v]
            if rel.startswith("port/"):
                self.declared_port.setdefault(k, "%s:%d" % (rel, v[0][0]))
        for k, v in facts["var_decls"]:
            self.var_decls[k] += [(rel, line, what) for line, what in v]
        for k, v in facts["retail"]:
            self.retail.setdefault(k, v)
        if facts["cond_ranges"]:
            self.cond_ranges[rel] = [tuple(x) for x in facts["cond_ranges"]]
        self.includes[rel] = facts["includes"]

    def conditions(self, rel, raw):
        """Record line ranges for #if GAME_BUILD (1), #if !GAME_BUILD (0) and #if 0 ("never").
        A matching #else reverses 1 and 0. Leave #elif and the alternative to #if 0 unclassified."""
        stack, ranges = [], []
        for no, line in enumerate(raw.split("\n"), 1):
            m = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
            if not m:
                continue
            what, rest = m.group(1), re.sub(r"/[/*].*", "", m.group(2)).strip()
            if what in ("if", "ifdef", "ifndef"):
                val = None
                if what == "if":
                    if re.fullmatch(r"\(?\s*GAME_BUILD\s*\)?", rest):
                        val = 1
                    elif re.fullmatch(r"!\s*\(?\s*GAME_BUILD\s*\)?", rest):
                        val = 0
                    elif rest == "0":
                        val = "never"
                stack.append([val, no])
            elif what in ("else", "elif") and stack:
                val, start = stack[-1]
                if val is not None:
                    ranges.append((start, no, val))
                stack[-1] = [None if what == "elif" or val == "never" or val is None else 1 - val, no]
            elif what == "endif" and stack:
                val, start = stack.pop()
                if val is not None:
                    ranges.append((start, no, val))
        if ranges:
            self.cond_ranges[rel] = ranges

    def branch_at(self, rel, line):
        """'never', 1 (GAME_BUILD only), 0 (the checker's build only) or None."""
        best = None
        for lo, hi, val in self.cond_ranges.get(rel, ()):
            if lo <= line <= hi:
                if val == "never":
                    return "never"
                if best is None or lo > best[0]:
                    best = (lo, val)
        return best[1] if best else None

    def includes_of(self, rel, seen=None):
        """The files a file includes by quoted name, directly or through others."""
        if seen is None:
            seen = set()
        for cand in self.included_by(rel):
            if cand not in seen:
                seen.add(cand)
                self.includes_of(cand, seen)
        return seen

    def included_by(self, rel):
        """The files a file's own #include "..." lines find, beside it or in include/, looked for once."""
        if rel not in self._found:
            if rel not in self.includes:         # a file scan does not read
                try:
                    self.includes[rel] = INCLUDE_ANY_RE.findall((ROOT / rel).read_text(errors="replace"))
                except OSError:
                    self.includes[rel] = []
            found = self._found[rel] = []
            for h in self.includes[rel]:
                for cand in (os.path.join(os.path.dirname(rel), h), os.path.join("include", h)):
                    cand = os.path.normpath(cand)
                    if cand not in self._there:
                        self._there[cand] = os.path.exists(os.path.join(ROOT, cand))
                    if self._there[cand]:
                        found.append(cand)
                        break
        return self._found[rel]

    def visible_decl(self, name, src, is_def):
        """Return (file, line) for a global visible from src. If is_def, prefer its definition in src.
        Otherwise look for a declaration in src, then its headers. Return (src, 0) if none is found."""
        if not hasattr(self, "_inc"):
            self._inc = {}
        if src not in self._inc:
            self._inc[src] = self.includes_of(src)
        cands = self.var_decls.get(name, [])
        own = [c for c in cands if c[0] == src]
        if is_def:
            own = [d for d in self.defs.get(name, []) if d.file == src] or own
            if own:
                o = own[0]
                return (o.file, o.line) if isinstance(o, Def) else (o[0], o[1])
        if own:
            return own[0][0], own[0][1]
        hdr = [c for c in cands if c[0] in self._inc[src]]
        if hdr:
            return hdr[0][0], hdr[0][1]
        return src, 0

    def is_game_name(self, name):
        """Return True if the index recognizes name as a game name.
        A retail address suffix qualifies. So does a definition outside src/stubs/ if it
        defines a variable or the function's full name matches name.
        A declaration outside port/ and src/stubs/ also qualifies unless it is a function prototype."""
        if any(not d.file.startswith("src/stubs/") and (d.kind != "function" or d.type == name)
               for d in self.defs.get(name, ())) or ADDR_NAME_RE.search(name):
            return True
        whats = set(w for f, l, w in self.decls.get(name, ())
                    if not f.startswith(("port/", "src/stubs/")))
        return bool(whats - {"function declaration"})

    def note_decl(self, rel, line, name, what):
        self.decls[name].append((rel, line, what))
        if rel.startswith("port/"):
            self.declared_port.setdefault(name, "%s:%d" % (rel, line))

    def scan_file(self, rel, raw):
        """Index one file. Read directives and @retail marks from the original text,
        then find top-level definitions and declarations in the stripped text."""
        self.includes[rel] = INCLUDE_ANY_RE.findall(raw)
        nl = [i for i, c in enumerate(raw) if c == "\n"]

        def line_of(pos):
            return bisect.bisect_right(nl, pos) + 1

        for m in DEFINE_RE.finditer(raw):
            self.note_decl(rel, line_of(m.start()), m.group(1), "macro")
        retail_marks = [(m.start(), m.group(1).lower()) for m in RETAIL_RE.finditer(raw)]
        self.conditions(rel, raw)
        text = strip_source(raw)
        is_header = rel.endswith(".h")
        stack = []        # 't' transparent (extern "C", namespace) or 'b' body
        start = 0         # start of the current top-level item
        pending = None    # (text before the opening brace, is_function, start offset) for a top-level body
        for m in re.finditer(r"[{};]", text):
            c, pos = m.group(0), m.start()
            depth = stack.count("b")
            if c == "{":
                if depth == 0:
                    head = text[start:pos]
                    hs = head.strip()
                    if re.search(r"(?:^|\s)extern\s*\"\s*\"\s*$", hs) or \
                            re.search(r"(?:^|\s)namespace(?:\s+\w+)?\s*$", hs) or hs == "":
                        if hs == "" and not stack:
                            stack.append("b")
                            pending = (head, False, start)
                            continue
                        stack.append("t")
                        start = pos + 1
                        continue
                    pending = (head, self.is_function_head(hs), start)
                stack.append("b")
            elif c == "}":
                if not stack:
                    start = pos + 1
                    continue
                kind = stack.pop()
                if kind == "t":
                    start = pos + 1
                    continue
                if stack.count("b") == 0 and pending is not None:
                    head, is_func, hstart = pending
                    if is_func:
                        self.function_def(rel, line_of(hstart + len(head) - len(head.lstrip())),
                                          head, is_header, retail_marks, hstart + len(head))
                        start = pos + 1
                        pending = None
            elif c == ";" and depth == 0:
                stmt = text[start:pos]
                st = stmt.strip()
                if st:
                    lead = start + len(stmt) - len(stmt.lstrip())
                    self.statement(rel, line_of(lead), st, is_header)
                start = pos + 1
                pending = None

    @staticmethod
    def is_function_head(hs):
        h = ATTR_RE.sub(" ", hs)
        if TYPE_HEAD_RE.match(h) or h.startswith("template") or h.startswith("typedef"):
            return False
        i = top_paren(h)
        if i < 0:
            return False
        before = h[:i]
        if "=" in before.replace("operator=", "").replace("operator ==", ""):
            return False
        return bool(FUNC_NAME_RE.search(before))

    def function_def(self, rel, line, head, is_header, retail_marks, end):
        h = ATTR_RE.sub(" ", head).strip()
        i = top_paren(h)
        before = h[:i]
        m = FUNC_NAME_RE.search(before)
        if not m:
            return
        qual = re.sub(r"\s+", "", m.group(1))
        words = set(re.findall(r"\b\w+\b", before[:m.start()]))
        if "template" in words:
            return
        if "static" in words and "::" not in qual:
            linkage = "internal"                   # static, static inline: this file only
        elif words & {"inline", "__inline", "__forceinline"}:
            linkage = "weak"
        else:
            linkage = "external"
        if is_header and linkage == "external" and "::" not in qual:
            linkage = "header"
        ident = qual.split("::")[-1]
        d = Def(rel, line, "function", linkage, qual)     # a function's type field holds its name
        self.defs[qual].append(d)
        if ident != qual:
            self.defs[ident].append(d)
        self.note_decl(rel, line, ident, "function")
        # the nearest @retail mark before this definition's opening brace (at end), unless a definition before this one has it
        k = bisect.bisect_right([p for p, _ in retail_marks], end) - 1
        if k >= 0 and not is_header:
            self.retail.setdefault(qual, retail_marks[k][1])
            del retail_marks[:k + 1]

    def statement(self, rel, line, st, is_header):
        s = collapse_braces(ATTR_RE.sub(" ", st))
        s = re.sub(r"\s+", " ", s).strip()
        if not s or s.startswith(("template", "using", "friend", "return", "#")):
            return
        if s.startswith("typedef"):
            m = re.search(r"\(\s*(?:__\w+\s*)?\*?\s*(\w+)\s*\)\s*\(", s) or \
                re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", s)
            if m:
                self.note_decl(rel, line, m.group(1), "typedef")
            for t in re.findall(r"^typedef (?:struct|class|union|enum) (\w+)", s):
                self.note_decl(rel, line, t, "type")
            return
        tm = TYPE_HEAD_RE.match(s)
        if tm:
            m = re.match(r"(?:struct|class|union|enum)\s+(\w+)", s)
            if m:
                self.note_decl(rel, line, m.group(1), "type")
            if "{}" not in s:
                return        # a type name without a body
            rest = s.split("{}", 1)[1].strip()
            if not rest:
                return
            spec = s.split("{}", 1)[0] + "{}"
            self.declarators(rel, line, spec, rest, is_header, extern=False)
            return
        extern = bool(re.match(r"extern\b(?!\s*\"\s*\"\s*\{)", s))
        s2 = re.sub(r"^extern\s*(\"\s*\"\s*)?", "", s)
        # Pass None so declarators infers the shared type from the first declarator, as in int *p, q.
        self.declarators(rel, line, None, s2, is_header, extern)

    def declarators(self, rel, line, spec, s, is_header, extern):
        parts = split_top(s)
        first = parts[0]
        # a function declaration: the first declarator's name is followed by '('
        i = top_paren(first)
        eq = first.find("=")
        if i >= 0 and (eq < 0 or i < eq):
            before = first[:i]
            if re.search(r"\(\s*\*", first[i:i + 4]):   # a pointer to a function: a variable
                m = re.search(r"\(\s*\*\s*(\w+)", first[i:])
                if m:
                    self.variable(rel, line, m.group(1), first, is_header, extern, first)
                return
            m = FUNC_NAME_RE.search(before)
            if m:
                ident = re.sub(r"\s+", "", m.group(1)).split("::")[-1]
                self.note_decl(rel, line, ident, "function declaration")
            return
        if spec is None:
            head = re.sub(r"=.*$", "", first).strip()
            m = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", head)
            if not m:
                return
            spec = head[:m.start()].rstrip(" *&")
            raw = [first] + parts[1:]
            decls = [head[len(spec):]] + [re.sub(r"=.*$", "", p) for p in parts[1:]]
        else:
            raw = parts
            decls = [re.sub(r"=.*$", "", p) for p in parts]
        words = set(re.findall(r"\b\w+\b", spec))
        if not words - set(STORAGE_WORDS) - {"const", "volatile"}:
            return     # no type: not a declaration this scanner understands
        for d, r in zip(decls, raw):
            m = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", d.strip())
            if not m or m.group(1) in ("const", "volatile"):
                continue
            name = m.group(1)
            dtext = d.strip()
            self.variable(rel, line, name, spec, is_header, extern or "extern" in words,
                          spec + " " + dtext, words, dtext, init="=" in r)

    def variable(self, rel, line, name, spec, is_header, extern, typetext, words=None, decl="",
                 init=False):
        words = words or set(re.findall(r"\b\w+\b", spec))
        self.note_decl(rel, line, name, "variable")
        if extern and init:
            d = Def(rel, line, "variable", "header" if is_header else "external",
                    re.sub(r"\s+", " ", typetext).strip())
            self.defs[name].append(d)
            self.var_decls[name].append((rel, line, d.type))
            return
        if extern:
            self.var_decls[name].append((rel, line, re.sub(r"\s+", " ", typetext).strip()))
            return
        if "static" in words:
            linkage = "internal"
        else:
            tail = decl.split("*")[-1] if "*" in decl else spec + " " + decl
            # a const global is the file's own unless it is also volatile
            linkage = "internal" if re.search(r"\bconst\b", tail) and \
                not re.search(r"\bvolatile\b", tail) else "external"
        if is_header and linkage == "external":
            linkage = "header"
        self.defs[name].append(Def(rel, line, "variable", linkage,
                                   re.sub(r"\s+", " ", typetext).strip()))
        self.var_decls[name].append((rel, line, re.sub(r"\s+", " ", typetext).strip()))
