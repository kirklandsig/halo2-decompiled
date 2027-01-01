"""Index definitions and declarations by name in the game's source and the port's headers.

Start with SourceIndex.scan to see which files it reads and when it reuses saved results.
SourceIndex.scan_file finds definitions and declarations in one file from its text alone.
Other modules also use strip_source to blank comments and split_top to split parameters and operands."""

import bisect
import collections
import functools
import glob
import hashlib
import io
import json
import os
import re
from pathlib import Path

import source_tree

from .common import ROOT
from .names import ADDR_NAME_RE


COMMENT_STRING_RE = re.compile(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", re.S)
# The mark above a function in the game's source: its address in the original Xbox executable (docs/DECOMPILING.md).
RETAIL_RE = re.compile(r"@retail\s+0x([0-9a-fA-F]+)")
DEFINE_RE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)", re.M)
ATTR_RE = re.compile(r"__declspec\s*\([^()]*(?:\([^()]*\)[^()]*)*\)|__attribute__\s*\(\(.*?\)\)", re.S)
# A function's name at the end of the text before its '(': with or without scopes, an operator or a destructor too.
FUNC_NAME_RE = re.compile(r"((?:~?[A-Za-z_]\w*(?:<[^<>]*>)?\s*::\s*)*"
                          r"(?:operator\s*(?:\(\s*\)|[^\s\w(][^\s(]*|[A-Za-z_][\w\s\*&]*?)|~?[A-Za-z_]\w*))\s*$")
FUNCTION_POINTER_RE = re.compile(r"\(\s*(?:\*\s*(?:(?:const|volatile)\s+)*)+(\w+)\s*(?:\[[^\]]*\]\s*)*\)(?=\s*\()")
DECLARATOR_NAME_RE = re.compile(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$")
TYPE_HEAD_RE = re.compile(r"^(?:typedef\s+)?(?:struct|class|union|enum)\b")
NON_TYPE_WORDS = {"extern", "static", "inline", "__inline", "__forceinline", "typedef",
                  "register", "auto", "virtual", "explicit", "friend", "mutable", "const", "volatile"}


def blank(m):
    """Return spaces for a comment matched by COMMENT_STRING_RE. A literal keeps its quotes and gets spaces between them.
    Newlines stay in both."""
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


def words_of(text):
    """Return the distinct words in a declaration so that qualifiers match only as whole words."""
    return set(re.findall(r"\b\w+\b", text))


def collapse_braces(s):
    """Every brace group at the outer level replaced by '{}'."""
    prev = None
    while prev != s:
        prev = s
        s = re.sub(r"\{[^{}]*\}", "\x01", s)
    return s.replace("\x01", "{}")


# One definition. kind is "function" or "variable". linkage is one of
#   "internal"  a static variable, a static function without '::' or a const global without extern or volatile
#               If the declarator contains '*', check const and volatile only after its last '*'.
#               Otherwise the scanner checks the shared type and the declarator together.
#   "weak"      an inline function unless already counted as internal
#   "header"    external, but written in a header; a function with a scope in its name stays "external"
#   "external"  every other
# The last field is a function's qualified name, or a variable's type and declarator, such as "int *pointer".
Def = collections.namedtuple("Def", "file line kind linkage type_or_qualified_name")
INCLUDE_ANY_RE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
SOURCE_RECORD = "source-index.json"      # in the tag's folder: what SourceIndex.scan read in each file


def scanner_hash():
    """Identify the scanner that produced a saved source index."""
    return hashlib.sha1(Path(__file__).read_bytes()).hexdigest()


# Branch values stored in the source index. The stack uses None for unknown conditions.
GAME_BUILD_ONLY = 1
MATCHING_BUILD_ONLY = 0
NEVER_BUILT = "never"
ELSE_BRANCH = {GAME_BUILD_ONLY: MATCHING_BUILD_ONLY, MATCHING_BUILD_ONLY: GAME_BUILD_ONLY}


class SourceIndex:
    """What the game's source and the port's headers define and declare, each with its file and line, read from the text
    alone."""

    def __init__(self):
        self.defs = collections.defaultdict(list)       # qualified or plain name -> [Def]
        # what is "macro", "type", "typedef", "variable", "function" or "function declaration"
        self.decls = collections.defaultdict(list)      # plain name -> [(file, line, what)]
        self.var_decls = collections.defaultdict(list)  # plain name -> [(file, line, type and declarator: "int *pointer")]
        self.declared_port = {}                         # name -> "file:line" under port/
        self.retail = {}                                # function name -> retail address
        self.cond_ranges = {}                           # file -> [(first, last line, branch)]
        self.includes = {}                              # file -> the names its #include "..." lines give
        self.kept_files = 0                             # how many files scan took from the record
        self._found = {}                                # file -> the files those names find (direct_includes)
        self._inc = {}                                  # source -> all its transitive includes
        self._there = {}                                # a file's path -> whether there is one

    def scan(self, record=None, reuse=False):
        """Index the source files and headers below. Save each file's facts if record is supplied.
        With reuse, load saved facts only when both the file and source_index.py match their saved hashes."""
        # The game's sources come before the stand-ins of src/stubs/, so that their declarations keep precedence.
        found = [sorted(os.path.relpath(path, ROOT) for path in glob.iglob(str(ROOT / pattern), recursive=True))
                 for pattern in ("src/stubs/*.cpp", "port/compat/**/*.h", "port/platform/**/*.h")]
        files = source_tree.sources(ROOT) + found[0] + source_tree.headers(ROOT) + found[1] + found[2]
        by = scanner_hash()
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
                # Use the same line endings and replacement characters as read_text(errors="replace").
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
        """Start a process that runs scan and writes the record while the caller compiles. Return its process ID, which
        beside_done waits for. Call this before any compiler thread starts, since it forks."""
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
    def record_matches_scanner(record):
        """Whether the record starts with the hash of source_index.py as it is now."""
        try:
            with open(record) as f:
                prefix = '{"source_index.py": "%s"' % scanner_hash()
                return f.read(len(prefix)) == prefix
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
        """The index's lists and tuples become arrays in JSON. The index must cover only the one file rel.
        add_facts puts the facts into another index."""
        return {"defs": [[k, [list(d[1:]) for d in v]] for k, v in self.defs.items()],
                "decls": [[k, [x[1:] for x in v]] for k, v in self.decls.items()],
                "var_decls": [[k, [x[1:] for x in v]] for k, v in self.var_decls.items()],
                "retail": list(self.retail.items()), "cond_ranges": self.cond_ranges.get(rel, []),
                "includes": self.includes.get(rel, [])}

    def note_decl(self, rel, line, name, what):
        """Record a declaration and keep the first port location for each name."""
        self.decls[name].append((rel, line, what))
        if rel.startswith("port/"):
            self.declared_port.setdefault(name, "%s:%d" % (rel, line))

    def add_facts(self, rel, facts):
        """Adds one file's facts, as scan_file would on this index."""
        for k, v in facts["defs"]:
            self.defs[k] += [Def(rel, *d) for d in v]
        for name, declarations in facts["decls"]:
            for line, what in declarations:
                self.note_decl(rel, line, name, what)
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
                        val = GAME_BUILD_ONLY
                    elif re.fullmatch(r"!\s*\(?\s*GAME_BUILD\s*\)?", rest):
                        val = MATCHING_BUILD_ONLY
                    elif rest == "0":
                        val = NEVER_BUILT
                stack.append((val, no))
            elif stack:
                val, start = stack.pop()
                if val is not None:
                    ranges.append((start, no, val))
                if what != "endif":
                    stack.append((ELSE_BRANCH.get(val) if what == "else" else None, no))
        if ranges:
            self.cond_ranges[rel] = ranges

    def branch_at(self, rel, line):
        """Return the recorded branch around a line. 1 means the game build alone, 0 the checker's build alone.
        'never' means a line inside #if 0. None means no recorded branch.
        The innermost recorded branch decides, but 'never' always wins."""
        best = None
        for lo, hi, val in self.cond_ranges.get(rel, ()):
            if lo <= line <= hi:
                if val == NEVER_BUILT:
                    return NEVER_BUILT
                if best is None or lo > best[0]:
                    best = (lo, val)
        return best[1] if best else None

    def transitive_includes(self, rel, seen=None):
        """The files a file includes by quoted name, directly or through others."""
        if seen is None:
            seen = set()
        for cand in self.direct_includes(rel):
            if cand not in seen:
                seen.add(cand)
                self.transitive_includes(cand, seen)
        return seen

    def direct_includes(self, rel):
        """The files a file's own #include "..." lines find, beside it or among the game's, looked for once."""
        if rel not in self._found:
            if rel not in self.includes:         # a file scan does not read
                try:
                    self.includes[rel] = INCLUDE_ANY_RE.findall((ROOT / rel).read_text(errors="replace"))
                except OSError:
                    self.includes[rel] = []
            found = self._found[rel] = []
            for h in self.includes[rel]:
                beside = os.path.normpath(os.path.join(os.path.dirname(rel), h))
                if beside not in self._there:
                    self._there[beside] = os.path.exists(os.path.join(ROOT, beside))
                if self._there[beside]:
                    found.append(beside)
                elif h in self._game_files:
                    found.append(self._game_files[h])
        return self._found[rel]

    @functools.cached_property
    def _game_files(self):
        """{a game file's name: its path}"""
        return source_tree.by_name(ROOT)

    def visible_decl(self, name, src, is_def):
        """Return (file, line) for a global visible from src. If is_def, prefer its definition in src.
        Otherwise look for a declaration in src, then its headers. Return (src, 0) if none is found."""
        if is_def:
            for definition in self.defs.get(name, ()):
                if definition.file == src:
                    return src, definition.line
        declarations = self.var_decls.get(name, ())
        for file, line, _ in declarations:
            if file == src:
                return file, line
        if src not in self._inc:
            self._inc[src] = self.transitive_includes(src)
        for file, line, _ in declarations:
            if file in self._inc[src]:
                return file, line
        return src, 0

    def is_game_name(self, name):
        """Return True if the index recognizes name as a game name.
        A retail address suffix qualifies. So does a definition outside src/stubs/ if it
        defines a variable or the function's full name matches name.
        A declaration outside port/ and src/stubs/ also qualifies unless it is a function prototype."""
        if any(not d.file.startswith("src/stubs/") and (d.kind != "function" or d.type_or_qualified_name == name)
               for d in self.defs.get(name, ())) or ADDR_NAME_RE.search(name):
            return True
        whats = set(w for f, l, w in self.decls.get(name, ())
                    if not f.startswith(("port/", "src/stubs/")))
        return bool(whats - {"function declaration"})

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
        # In an unnamed or single-name namespace or an extern "C" block, declarations still count as top-level.
        stack = []
        start = 0         # start of the current top-level item
        pending = None    # function name and prefix, line of the definition and offset of its opening brace
        for m in re.finditer(r"[{};]", text):
            c, pos = m.group(0), m.start()
            depth = stack.count("body")
            if c == "{":
                if depth == 0:
                    head = text[start:pos]
                    # strip_source has blanked the text between quotes, so extern "C" stands here as extern " ".
                    hs = head.strip()
                    if re.search(r"(?:^|\s)extern\s*\"\s*\"\s*$", hs) or \
                            re.search(r"(?:^|\s)namespace(?:\s+\w+)?\s*$", hs) or hs == "":
                        if hs == "" and not stack:
                            stack.append("body")
                            pending = None
                            continue
                        stack.append("transparent")
                        start = pos + 1
                        continue
                    function = self.function_head(hs)
                    lead = start + len(head) - len(head.lstrip())
                    pending = (function, line_of(lead), pos) if function else None
                stack.append("body")
            elif c == "}":
                if not stack:
                    start = pos + 1
                    continue
                kind = stack.pop()
                if kind == "transparent":
                    start = pos + 1
                    continue
                if depth == 1 and pending is not None:
                    function, line, brace = pending
                    self.function_def(rel, line, function, is_header, retail_marks, brace)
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
    def function_head(hs):
        """After stripping attributes, return the qualified name and its prefix, or None for an unrecognized head."""
        h = ATTR_RE.sub(" ", hs)
        if TYPE_HEAD_RE.match(h) or h.startswith("template") or h.startswith("typedef"):
            return None
        i = top_paren(h)
        if i < 0:
            return None
        before = h[:i]
        # An '=' before the '(' means an initializer, not a function. Of the operators with an '=' in their name only
        # "operator=" and "operator ==" pass, spelled just so. "operator==" without the space is refused.
        if "=" in before.replace("operator=", "").replace("operator ==", ""):
            return None
        match = FUNC_NAME_RE.search(before)
        if not match:
            return None
        return re.sub(r"\s+", "", match.group(1)), before[:match.start()]

    def function_def(self, rel, line, function, is_header, retail_marks, brace):
        qual, prefix = function
        words = words_of(prefix)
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
        d = Def(rel, line, "function", linkage, qual)
        self.defs[qual].append(d)
        if ident != qual:
            self.defs[ident].append(d)
        self.note_decl(rel, line, ident, "function")
        # Outside headers, take the nearest unused @retail mark before the brace. Keep the first address per name.
        k = bisect.bisect_right([p for p, _ in retail_marks], brace) - 1
        if k >= 0 and not is_header:
            self.retail.setdefault(qual, retail_marks[k][1])
            del retail_marks[:k + 1]

    def statement(self, rel, line, st, is_header):
        """Index a top-level statement, including any variables declared after a type's closing brace."""
        s = collapse_braces(ATTR_RE.sub(" ", st))
        s = re.sub(r"\s+", " ", s).strip()
        if not s or s.startswith(("template", "using", "friend", "return", "#")):
            return
        if s.startswith("typedef"):
            m = re.search(r"\(\s*(?:__\w+\s*)?\*?\s*(\w+)\s*\)\s*\(", s) or \
                DECLARATOR_NAME_RE.search(s)
            if m:
                self.note_decl(rel, line, m.group(1), "typedef")
            tag = re.match(r"typedef (?:struct|class|union|enum) (\w+)", s)
            if tag:
                self.note_decl(rel, line, tag.group(1), "type")
            return
        tm = TYPE_HEAD_RE.match(s)
        if tm:
            m = re.match(r"(?:struct|class|union|enum)\s+(\w+)", s)
            if m:
                self.note_decl(rel, line, m.group(1), "type")
            head, braces, rest = s.partition("{}")
            rest = rest.strip()
            if rest:
                self.declarators(rel, line, head + braces, rest, is_header, extern=False)
            return
        extern = bool(re.match(r"extern\b(?!\s*\"\s*\"\s*\{)", s))
        s2 = re.sub(r"^extern\s*(\"\s*\"\s*)?", "", s)
        # Pass None so declarators infers the shared type from the first declarator, as in int *p, q.
        self.declarators(rel, line, None, s2, is_header, extern)

    def declarators(self, rel, line, spec, s, is_header, extern):
        """Record a function declaration or the variables that share a type in a comma-separated list."""
        parts = split_top(s)
        first = parts[0]
        # A '(' before any '=' can introduce a function declaration or a function pointer.
        i = top_paren(first)
        eq = first.find("=")
        if i >= 0 and (eq < 0 or i < eq) and not FUNCTION_POINTER_RE.match(first, i):
            before = first[:i]
            m = FUNC_NAME_RE.search(before)
            if m:
                ident = re.sub(r"\s+", "", m.group(1)).split("::")[-1]
                self.note_decl(rel, line, ident, "function declaration")
            return
        decls = [part.partition("=")[0] for part in parts]
        if spec is None:
            head = decls[0].strip()
            m = FUNCTION_POINTER_RE.search(head) or DECLARATOR_NAME_RE.search(head)
            if not m:
                return
            spec = re.sub(r"(?:[*&]\s*(?:(?:const|volatile)\s*)*)+$", "", head[:m.start()]).rstrip()
            decls[0] = head[len(spec):]
        words = words_of(spec)
        if not words - NON_TYPE_WORDS:
            return     # no type: not a declaration this scanner understands
        for decl, part in zip(decls, parts):
            dtext = decl.strip()
            pointer = FUNCTION_POINTER_RE.search(dtext)
            m = pointer or DECLARATOR_NAME_RE.search(dtext)
            if not m or m.group(1) in ("const", "volatile"):
                continue
            name = m.group(1)
            self.variable(rel, line, name, spec, is_header, extern or "extern" in words,
                          spec + " " + dtext, words, pointer[0] if pointer else dtext, init="=" in part)

    def variable(self, rel, line, name, spec, is_header, extern, typetext, words=None, decl="",
                 init=False):
        words = words or words_of(spec)
        self.note_decl(rel, line, name, "variable")
        typetext = re.sub(r"\s+", " ", typetext).strip()
        self.var_decls[name].append((rel, line, typetext))
        if extern:
            if not init:
                return
            linkage = "external"
        elif "static" in words:
            linkage = "internal"
        else:
            tail = decl.split("*")[-1] if "*" in decl else spec + " " + decl
            # A const global is the file's own unless it is also volatile. Only const after the last '*' qualifies the pointer.
            linkage = "internal" if re.search(r"\bconst\b", tail) and \
                not re.search(r"\bvolatile\b", tail) else "external"
        if is_header and linkage == "external":
            linkage = "header"
        self.defs[name].append(Def(rel, line, "variable", linkage, typetext))
