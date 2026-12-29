"""Connect game objects built with GCC or clang's Linux target to the port's Microsoft-named definitions.

Start with bridge_names. Bridge.make shows how the link checks names, builds the bridge
and records its decisions.

The bridge object supplies jumps between names for the same function. A jump leaves arguments and
results untouched. Where the names alone cannot establish a match, the compiler checks the declaration
in a game file that uses it.

The bridge also handles four special cases.

- A missing constructor or destructor variant can jump to the other variant if the source has no
  virtual bases. C1 and D1 are the complete-object variants, C2 and D2 the base-object variants.
- The bridge puts two zero words before the function slots in each Linux virtual function table
  it generates. Each slot points to code that jumps through the corresponding slot in the port's table.
- Data symbols take their Linux names in the object copies (Renames.data).
- A Microsoft-named C++ call from the port can jump to the function the game uses. This lets both
  use the same library to allocate and release memory. A competing port definition becomes local
  to its object (Renames.local).

Leave the game's runtime and compiler helper calls to runtime_calls.py. Record the decisions in linux-names.tsv."""

import collections
import concurrent.futures
import os
import re
import shutil

from .common import ROOT, from_root, plural, run, say, stem_of, write_table
from .compiler_errors import ERROR_RE, first_error
from .link_copies import assemble_command
from .names import MS_DATA_RE, decorated_c_name, demangle_all, linux_key, name_parts, other_variant, strip_params
from .objects import STACK_NOTE, STRONG_TYPES, UNDEF_TYPES, read_symbols, source_by_object
from .runtime_calls import GAME_RUNTIME_PREFIX

LINUX_NAMES_ARITY = 24      # the most parameters a checked declaration may have

ABI_CHECK_ATTEMPTS = 4       # Includes retries after removing rejected candidates.
ABI_CHECK_LISTING_LINES = 7  # Lines to search after each label for the classification words.
# Each compiler check ends with a fixed word after its three classification values.
ABI_CHECK_WORDS = 4
ABI_CHECK_FINAL_WORD = 1

CC_CDECL, CC_STDCALL, CC_FASTCALL, CC_MEMBER, CC_DATA = 1, 2, 3, 4, 5
CC_NAMES = {CC_CDECL: "__cdecl", CC_STDCALL: "__stdcall", CC_FASTCALL: "__fastcall",
            CC_MEMBER: "a member call", CC_DATA: "data"}
CC_NUMBER = {name: number for number, name in CC_NAMES.items()}
MS_TABLE_RE = re.compile(r"^\?\?_7([A-Za-z_]\w*)@@6B@$")     # a plain class's table of virtual functions


def abi_parameters(count, implicit_sizes=()):
    """Build template parameters, argument types and their total size, including any implicit arguments."""
    types = ["A%d" % i for i in range(count)]
    params = "".join(", class " + name for name in types)
    sizes = list(implicit_sizes) + ["slot<%s>::size" % name for name in types]
    return params, ", ".join(types), " + ".join(sizes) or "0"


def abi_check_templates():
    """Generate C++98 templates that classify function types for the compiler checks.
    port_cc gives the calling convention (CC_NAMES). port_bytes counts argument bytes, rounding
    each argument up to a multiple of four and counting references and the implicit object as pointers.
    port_aggregate tells whether the result is a class or union."""
    out = ["namespace port_link_abi {",
           "template <class T> struct slot { enum { size = (sizeof(T) + 3) & ~3 }; };",
           "template <class T> struct slot<T &> { enum { size = 4 }; };",
           "template <class T> struct of { enum { port_cc = 0, port_bytes = -1, port_aggregate = 0 }; };"]
    # A member without an explicit convention takes an implicit object pointer.
    for n in range(LINUX_NAMES_ARITY + 1):
        ps, args, size = abi_parameters(n, ("4",))  # The object pointer occupies four bytes.
        for const in ("", " const"):
            out.append("template <class R, class C%s> struct of<R (C::*)(%s)%s> { enum { port_cc = %d, "
                       "port_bytes = %s, port_aggregate = __is_class(R) || __is_union(R) }; };" % (
                           ps, args, const, CC_MEMBER, size))
    # each convention written out: the default one is not always cdecl (the probe's clang command makes fastcall the default,
    # as the console's /Gr)
    for num, attr in ((CC_CDECL, " __attribute__((cdecl))"), (CC_STDCALL, " __attribute__((stdcall))"),
                      (CC_FASTCALL, " __attribute__((fastcall))")):
        for n in range(LINUX_NAMES_ARITY + 1):
            ps, args, size = abi_parameters(n)
            out.append("template <class R%s> struct of<R%s (%s)> { enum { port_cc = %d, port_bytes = %s, "
                       "port_aggregate = __is_class(R) || __is_union(R) }; };" % (ps, attr, args, num, size))
    out.append("}")
    return "\n".join(out) + "\n"


def sig_key(d, ms):
    """Build a key for comparing a demangled Microsoft function name with a Linux one.
    When ms is true, use linux_key to remove the return type and access specifier from
    llvm-undname's output. Return None if it cannot find the parameter list.
    Otherwise start with c++filt's output, which can include a template function's return type.
    Remove calling conventions, type keywords such as struct and class, and spaces from both forms."""
    if ms:
        d = linux_key(d)
        if d is None:
            return None
    d = re.sub(r"\b(?:__)?(?:cdecl|stdcall|fastcall|thiscall|vectorcall)\b", "", d)
    d = re.sub(r"\b(?:struct|class|union|enum)\s+", "", d)
    d = d.replace("__int64", "long long").replace("__ptr32", "").replace("(void)", "()")
    return re.sub(r"\s+", "", d)


VIRTUAL_BASE_RE = re.compile(r"^\s*(?:class|struct)\s+[^;(){}]*:\s*(?:[^;(){}]*,\s*)?"
                             r"(?:virtual\b|(?:public|protected|private)\s+virtual\b)", re.M)


def virtual_bases():
    """Where the source in src/, include/, port/compat/ and port/platform/ declares a class with a virtual base:
    file:line, or none."""
    hits = []
    for base in ("src", "include", "port/compat", "port/platform"):
        for dirpath, dirs, names in os.walk(ROOT / base):
            for nm in sorted(names):
                if not nm.endswith((".cpp", ".h", ".hpp", ".inl")):
                    continue
                path = os.path.join(dirpath, nm)
                try:
                    with open(path, errors="replace") as source:
                        text = source.read()
                except OSError:
                    continue
                for m in VIRTUAL_BASE_RE.finditer(text):
                    hits.append("%s:%d" % (from_root(path), text.count("\n", 0, m.start()) + 1))
    return hits


MS_NUMBER_SIZES = {"char": 1, "bool": 1, "short": 2, "wchar_t": 2, "int": 4, "long": 4, "float": 4, "double": 8,
                   "__int64": 8}


def ms_number_size(demangled, name):
    """The size in bytes of a global whose Microsoft name, demangled, gives it a plain number type (long g, unsigned char g,
    double g), or None: a pointer's form stands for a pointer and for an array of any length alike, and a class's size is not
    in the name."""
    head = demangled.strip()
    if not head.endswith(name):
        return None
    words = [w for w in head[:-len(name)].split() if w not in ("signed", "unsigned", "const", "volatile")]
    if not words or any(w not in MS_NUMBER_SIZES for w in words):
        return None
    if words == ["long", "long"]:
        return 8
    if words in (["long", "int"], ["short", "int"]):
        return MS_NUMBER_SIZES[words[0]]
    if words == ["long", "double"]:
        return 8
    return MS_NUMBER_SIZES[words[0]] if len(words) == 1 else None


BRIDGE_FILE_LIMIT = 4  # First source files to show for a name.
Row = collections.namedtuple("Row", "name plain target_name convention bytes asked_in checked_in answer status",
                             defaults=("", "", "", "", "", ""))


class Candidate:
    """A name the game lacks and what of the port's might answer it: a "C" name (its Microsoft forms are looked up), a
    "function", "data", or a "variant" of a constructor or destructor.
    plain and target_plain are the demangled forms of name and target_name. Only a "function" has a target_plain."""

    def __init__(self, name, plain, target_name, kind, target_plain=""):
        self.name, self.plain, self.kind = name, plain, kind
        self.target_name, self.target_plain = target_name, target_plain
        self.convention = None                  # the one the port defines it with (CC_NAMES); None: any its C forms have


class Bridge:
    """Collect one link's decisions and generate its bridge object.

    rows    Report rows keyed by symbol name.
    jumps   (entry name, target name) pairs in assembly order.
    tables  (Linux table name, Microsoft table name, slot count) triples.
    data    Microsoft data names mapped to Linux names.
    aside   Microsoft definitions to make local, grouped by port object.
    made    The build record for the assembled object, or None."""

    def __init__(self, args, compile_cmd, out, built, port_built, tables, host, jobs):
        self.args, self.compile_cmd, self.out, self.jobs, self.host = args, compile_cmd, out, jobs, host
        self.folder = out / "linux-names"
        self.symbols = tables
        self.game_file = source_by_object(built)
        self.port_file = source_by_object(port_built)
        self.port_objects = self.port_file.keys()
        self.rows, self.jumps, self.tables, self.refused_tables = {}, [], [], []
        self.data, self.aside, self.made, self.units = {}, collections.defaultdict(set), None, []
        # Reverse-direction report rows. backed_data includes globals refused because their sizes differ.
        self.backed, self.backed_data = set(), set()
        self.read_names()

    def read_names(self):
        """Record who defines and who asks for each name, the game's objects apart from the port's.
        lacked holds the names that the game asks for and neither an object nor the host's libraries define.
        hosted holds those that only the host's libraries define. port_lacks holds the Microsoft names that
        the port asks for and no object defines."""
        self.defined = set()
        self.game_refs, self.port_refs = collections.defaultdict(set), collections.defaultdict(set)
        self.c_forms = collections.defaultdict(list)    # a C name -> [(its Microsoft name, convention, argument bytes)]
        self.port_functions, self.port_data, self.size = [], [], {}
        for obj, symbols in self.symbols.items():
            ours = obj in self.port_objects
            for name, kind, size in symbols:
                if kind not in UNDEF_TYPES:
                    self.defined.add(name)
                elif not ours:
                    self.game_refs[name].add(obj)
                elif name.startswith("?"):
                    self.port_refs[name].add(obj)
        for obj in sorted(self.port_objects):
            for name, kind, size in self.symbols.get(obj, ()):
                if kind not in STRONG_TYPES:
                    continue
                self.size.setdefault(name, size)
                decorated = decorated_c_name(name)
                if decorated and kind == "T":
                    identifier, convention, count = decorated
                    self.c_forms[identifier].append((name, CC_NUMBER[convention], int(count)))
                elif name.startswith("?"):
                    (self.port_functions if kind == "T" else self.port_data).append(name)
        lacked = sorted(n for n in self.game_refs if n not in self.defined)
        self.hosted = set(n for n in lacked if n in self.host.runtime or n in self.host.helper)
        self.lacked = [n for n in lacked if n not in self.hosted]
        self.port_lacks = sorted(n for n in self.port_refs if n not in self.defined)

    def asked_in(self, objects, files):
        """The first few files of those objects, for a row."""
        return ", ".join(sorted(set(files.get(o, o) for o in objects))[:BRIDGE_FILE_LIMIT])

    # ---- the names the game lacks

    def candidates(self):
        """Match missing game names to port definitions or another constructor or destructor variant."""
        found = [Candidate(n, n, None, "C") for n in self.lacked if re.fullmatch(r"[A-Za-z_]\w*", n) and n in self.c_forms]
        linux = [n for n in self.lacked if n.startswith("_Z")]
        plain = demangle_all(linux + self.port_functions + self.port_data) if linux else {}
        functions, data = collections.defaultdict(list), collections.defaultdict(list)
        for name in self.port_functions if linux else ():
            functions[sig_key(plain.get(name, name), True)].append(name)
        for name in self.port_data if linux else ():
            data[name_parts(plain.get(name, name), name)[0]].append(name)
        for name in linux:
            demangled = plain.get(name, name)
            key = sig_key(demangled, False)
            hits = functions.get(key, []) if key else []
            if len(hits) == 1:
                found.append(Candidate(name, demangled, hits[0], "function", plain.get(hits[0], hits[0])))
            elif not demangled.endswith(")") and demangled in data:
                found.append(Candidate(name, demangled, data[demangled][0], "data"))
        taken = set(c.name for c in found)
        for name in linux:
            other = other_variant(name)
            if name not in taken and other in self.defined:
                found.append(Candidate(name, plain.get(name, name), other, "variant"))
        return found

    def record_candidate(self, candidate, status, **more):
        """Record the decision and the first game files that refer to this candidate."""
        name = candidate.name
        callers = self.asked_in(self.game_refs[name], self.game_file)
        self.rows[name] = Row(name, candidate.plain, candidate.target_name or "", asked_in=callers, status=status, **more)

    def refuse(self, c, why, **more):
        self.record_candidate(c, "not bridged: " + why, **more)

    def decide(self, candidates):
        """Bridges or refuses what needs no compiler; returns the rest, which has to be checked."""
        variants, members, to_check = [], [], []
        virtual = virtual_bases() if any(c.kind == "variant" for c in candidates) else []
        for c in candidates:
            member = re.match(r"^(public|private|protected): (static )?", c.target_plain)
            convention = re.search(r"\b__(cdecl|stdcall|fastcall)\b", c.target_plain)
            if c.kind == "variant" and virtual:
                self.refuse(c, "a class in the game's source has a virtual base (%s), so a constructor's variants may differ" %
                            virtual[0])
            elif c.kind == "variant":
                self.bridge(c, variants)
            elif c.kind in ("C", "data"):
                c.convention = CC_DATA if c.kind == "data" else None
                to_check.append(c)
            elif member and not member.group(2):
                self.decide_member(c, members, to_check)
            elif not convention:
                self.refuse(c, "no calling convention in the Microsoft name")
            else:
                c.convention = CC_NUMBER[convention.group(0)]
                to_check.append(c)
        self.jumps += variants + members
        return to_check

    def decide_member(self, c, members, to_check):
        if "D0E" in c.name:
            self.refuse(c, "a deleting destructor (the port's is the destructor only)")
        elif not re.search(r"\b__thiscall\b", c.target_plain):
            self.refuse(c, "the port's member has a convention of its own (%s)" % c.target_plain.split("(")[0])
        elif c.target_name.startswith(("??0", "??1")):
            self.bridge(c, members, convention=CC_NAMES[CC_MEMBER],
                        answer="by its name and parameters (a constructor's or destructor's address cannot be taken)")
        else:
            c.convention = CC_MEMBER
            to_check.append(c)

    def bridge(self, c, jumps, **more):
        self.record_candidate(c, "bridged", **more)
        jumps.append((c.name, c.target_name))

    # ---- the check: how the game file that references a name declares it

    def share_out(self, to_check):
        """Return pairs of game files and the candidates to check in each file.
        Repeatedly choose the file that references the most remaining candidates and assign them to it.
        Record a refusal for each candidate that no built game file references."""
        callers = dict((c, set(self.game_file[o] for o in self.game_refs[c.name] if o in self.game_file)) for c in to_check)
        left, units = list(to_check), []
        while left:
            count = collections.Counter(f for c in left for f in callers[c])
            if not count:
                for c in left:
                    self.rows[c.name] = Row(c.name, c.plain, c.target_name or "",
                                            status="not bridged: no built game file calls it")
                break
            file = min(count, key=lambda f: (-count[f], f))
            units.append((file, [c for c in left if file in callers[c]]))
            left = [c for c in left if file not in callers[c]]
        return units

    def check_unit(self, unit):
        """Check a batch of candidates against one game file.
        Map each candidate to (file, four values from write_check) or (file, reason for failure).
        Retry without candidates whose generated lines caused compiler errors."""
        file, wanted = unit
        source = self.folder / ("check-%s.cpp" % stem_of(file))
        listing, log = source.with_suffix(".s"), source.with_suffix(".log")
        answers, left = {}, list(wanted)
        for _ in range(ABI_CHECK_ATTEMPTS):
            line_of = self.write_check(source, file, left)
            command = list(self.compile_cmd) + ["-fno-access-control", "-S", "-o", from_root(listing), from_root(source)]
            p = run(command)
            log.write_text(" ".join(command) + "\n" + p.stderr)
            if p.returncode == 0:
                answers.update(self.read_check(listing, file, left))
                break
            # Read errors backwards so each candidate keeps its first diagnostic.
            refused = dict((line_of[int(e.group("line"))], e.group("msg").strip())
                           for e in reversed(list(ERROR_RE.finditer(p.stderr)))
                           if os.path.basename(e.group("file")) == source.name and int(e.group("line")) in line_of)
            if not refused:
                answers.update((c, (file, first_error(p.stderr)[2])) for c in left)
                break
            answers.update((c, (file, why)) for c, why in refused.items())
            left = [c for c in left if c not in refused]
            if not left:
                break
        else:
            answers.update((c, (file, "the unit did not compile")) for c in left)
        return answers

    def write_check(self, source, file, wanted):
        """Writes a unit that has the compiler classify each bridge candidate as the game file declares it.
        For functions it records the calling convention, argument bytes and whether the result is a class or union.
        For data it records the variable's size. Returns the map from source lines to candidates."""
        lines = ["/* generated by port/link.py: the functions and data this game file names that the bridge",
                 "   would supply, classified as the file declares them */",
                 '#include "%s"' % os.path.relpath(ROOT / file, self.folder), abi_check_templates()]
        first, line_of = "\n".join(lines).count("\n") + 2, {}
        for number, c in enumerate(wanted):
            name = c.name if c.kind == "C" else c.plain if c.kind == "data" else strip_params(c.plain)
            name = name if "::" in name or c.kind == "C" else "::" + name
            line_of[first + number] = c
            if c.kind == "data":
                values = "%d, (int)sizeof(%s), 0" % (CC_DATA, name)
            else:
                form = "port_link_abi::of<__typeof__(%s%s)>::" % ("&" if c.convention == CC_MEMBER else "", name)
                values = "%sport_cc, %sport_bytes, %sport_aggregate" % (form, form, form)
            lines.append('extern "C" const int port_link_abi_check_%d[%d] = { %s, %d };' % (
                number, ABI_CHECK_WORDS, values, ABI_CHECK_FINAL_WORD))
        source.write_text("\n".join(lines) + "\n")
        return line_of

    def read_check(self, listing, file, wanted):
        """Read the compiler's classification of each candidate from the assembly listing.
        Return a map from candidate to (file, values). Each record has four words.
        The first three give the calling convention or data code, the argument or variable
        size in bytes, and whether the function returns a class or union. For data the
        third word is 0. The fourth word is always 1. It counts toward the record length
        but plays no part in the decision. Use (file, "not classified") if four values
        cannot be read."""
        got = dict((c, (file, "not classified")) for c in wanted)
        text = listing.read_text(errors="replace")
        pattern = r"^port_link_abi_check_(\d+):.*\n(?=((?:.*\n){1,%d}))" % ABI_CHECK_LISTING_LINES
        for m in re.finditer(pattern, text, re.M):
            values = [int(v) for v in re.findall(r"^\s*\.long\s+(-?\d+)", m.group(2), re.M)][:ABI_CHECK_WORDS]
            if len(values) == ABI_CHECK_WORDS:
                got[wanted[int(m.group(1))]] = (file, values)
        return got

    def check(self, to_check):
        """Asks the compiler about each candidate and bridges those that agree."""
        self.units, answers = self.share_out(to_check), {}
        with concurrent.futures.ThreadPoolExecutor(max(1, self.jobs)) as pool:
            for got in pool.map(self.check_unit, self.units):
                answers.update(got)
        for c in to_check:
            if c in answers:
                self.settle(c, *answers[c])

    def settle(self, c, file, answer):
        """Compare the compiler's answer with the port definition and record the decision.
        Match C calls by convention and argument bytes, data by size, and C++ calls by convention
        after candidates() has matched their signatures."""
        if isinstance(answer, str):
            target_name = c.target_name or ", ".join(form[0] for form in self.c_forms.get(c.name, ()))
            self.rows[c.name] = Row(c.name, c.plain, target_name, checked_in=file, answer=answer,
                                    status="not bridged: the check did not classify it (%s)" % answer)
            return
        convention, size, aggregate, _final_word = answer
        words = "%s, %d bytes%s" % (CC_NAMES.get(convention, "convention %d" % convention), size,
                                    ", returns a class or union" if aggregate else "")
        want, wanted_size, why = CC_NAMES.get(c.convention, ""), "", ""
        if c.kind == "C":
            forms = self.c_forms[c.name]
            form = next((form for form in forms if form[1:] == (convention, size)), None)
            want, wanted_size = CC_NAMES[(form or forms[0])[1]], (form or forms[0])[2]
            c.target_name = form[0] if form else ", ".join(form[0] for form in forms)
            why = "" if form else "the game calls it as %s; the port defines %s" % (words, c.target_name)
        elif c.kind == "data":
            wanted_size, words = self.size.get(c.target_name), "data, %d bytes" % size
            why = "" if size == wanted_size else "the game's is %d bytes, the port's %s" % (size, wanted_size)
        elif convention != c.convention:
            why = "the game calls it as %s; the port defines it as %s" % (words, want)
        self.record_candidate(c, "not bridged: " + why if why else "bridged", convention=want,
                              bytes="" if wanted_size is None else wanted_size, checked_in=file, answer=words)
        if why:
            return
        if c.kind == "data":
            self.data[c.target_name] = c.name
        else:
            self.jumps.append((c.name, c.target_name))

    # ---- the tables of virtual functions

    def find_tables(self):
        """Find the classes whose tables the port writes and a game object names. Put those to bridge in self.tables and the
        others in self.refused_tables, and add a report row for each. A virtual destructor takes one slot in the port's
        table and two in the Linux one, so every slot after it would be one off: such a class, whose deleting destructor (D0)
        is named, is left alone."""
        named = set(n for obj, symbols in self.symbols.items() if obj not in self.port_objects for n, _, _ in symbols)
        for name in sorted(self.port_data):
            m = MS_TABLE_RE.match(name)
            cls = "%d%s" % (len(m.group(1)), m.group(1)) if m else ""
            if m and "_ZTV" + cls in named and self.size.get(name):
                (self.refused_tables if "_ZN%sD0Ev" % cls in named else self.tables).append(
                    ("_ZTV" + cls, name, self.size[name] // 4))
        plain = demangle_all([t[0] for t in self.tables + self.refused_tables])
        for table in self.tables + self.refused_tables:
            linux, microsoft, slots = table
            objects = [obj for obj, symbols in self.symbols.items() if obj not in self.port_objects
                       and any(n == linux for n, _, _ in symbols)]
            self.rows[linux] = Row(
                linux, plain.get(linux, linux), microsoft, "each slot by a jump", slots * 4,
                self.asked_in(objects, self.game_file), "", "%d slots, as the port's table lays them out" % slots,
                "bridged" if table in self.tables else "not bridged: the class has a virtual destructor, one slot in the port's "
                "table and two in the Itanium one")

    # ---- the other way round: what only the port's own code names, by a Microsoft name

    def find_functions_back(self):
        """Match Microsoft __cdecl C++ names to the runtime functions the game calls, such as operator delete.
        Consider unresolved port references and port definitions the game never names.
        Prefer the game's runtime implementation (GAME_RUNTIME_PREFIX), then the host's."""
        defining_objects = collections.defaultdict(list)
        for obj in sorted(self.port_objects):
            for name, kind, _ in self.symbols.get(obj, ()):
                if kind == "T" and name.startswith("?") and name not in self.game_refs:
                    defining_objects[name].append(obj)
        game = sorted(n for n in self.game_refs if n.startswith("_Z") and
                      (n in self.hosted or GAME_RUNTIME_PREFIX + n in self.defined))
        ours = self.port_lacks + sorted(defining_objects)
        if not ours or not game:
            return
        plain, by_key = demangle_all(game + ours), collections.defaultdict(list)
        for name in game:
            by_key[sig_key(plain.get(name, name), False)].append(name)
        for name in ours:
            demangled = plain.get(name, name)
            key = sig_key(demangled, True) if demangled != name else None
            if not key or len(by_key.get(key, ())) != 1:
                continue
            if not re.search(r"\b__cdecl\b", demangled) or re.match(r"^(public|private|protected): ", demangled):
                continue
            self.bridge_back(name, demangled, by_key[key][0], defining_objects.get(name, ()))

    def bridge_back(self, name, demangled, linux, defining_objects):
        """Route port calls to the game's runtime function and make competing definitions local to their objects.
        Calls within an object that defines the function keep its local definition."""
        own = GAME_RUNTIME_PREFIX + linux
        target_name = own if own in self.defined else linux
        where = "the port's own definition for the game, %s" % own if target_name == own else \
            "the host's %s" % (self.host.runtime.get(linux) or self.host.helper.get(linux) or "runtime")
        for obj in defining_objects:
            self.aside[obj].add(name)
        why = "the port's own code calls it by this name; " if not defining_objects else \
            "%s defines it for a link whose game objects carry Microsoft names; here that definition steps aside (local to its " \
            "object), and any call by this name goes where the game's go: " % self.asked_in(defining_objects, self.port_file)
        self.rows[name] = Row(name, demangled, target_name, CC_NAMES[CC_CDECL], "",
                              self.asked_in(self.port_refs[name], self.port_file), "",
                              why + "the game's objects call the same function as %s (%s)" % (linux, where), "bridged")
        self.backed.add(name)
        self.jumps.append((name, target_name))

    def find_data_back(self):
        """Give an unresolved, unqualified Microsoft data name in the port the game's plain name
        if exactly one game object supplies a strong definition. Skip names that cannot be demangled
        and numeric types of another size."""
        wanted = {}
        for name in self.port_lacks:
            match = MS_DATA_RE.match(name)
            if match and "@" not in match.group(1):
                wanted[name] = match.group(1)
        if not wanted:
            return
        defined = collections.defaultdict(list)
        for obj, symbols in self.symbols.items():
            for name, kind, size in symbols if obj not in self.port_objects else ():
                if name in wanted.values() and kind in STRONG_TYPES and kind != "T":
                    defined[name].append((size, obj))
        plain = demangle_all(wanted)
        for name, linux in wanted.items():
            demangled = plain.get(name, name)
            if len(defined[linux]) != 1 or demangled == name:       # (a type that cannot be read is no reason to name it)
                continue
            size, obj = defined[linux][0]
            number = ms_number_size(demangled, linux)
            same = number is None or size is None or number == size
            self.rows[name] = Row(
                name, demangled, linux, CC_NAMES[CC_DATA], "" if size is None else size,
                self.asked_in(self.port_refs[name], self.port_file), "",
                "the port's own code names the game's global by this name; %s defines it as %s" % (
                    self.game_file.get(obj, obj), linux),
                "bridged" if same else "not bridged: the port names it as a number of %d bytes; the game's is %d bytes" % (
                    number, size))
            self.backed_data.add(name)
            if same:
                self.data[name] = linux

    # ---- the object, the list and the summary's words

    def assembly(self):
        lines = ["# generated by port/link.py: jumps between names for the same function in either direction, and",
                 "# the tables of virtual functions the game names (linux-names.tsv says why each one is here)", "\t.text"]
        for number, (linux, microsoft, slots) in enumerate(self.tables):
            for k in range(slots):
                lines += ["\t.p2align\t2", ".Lport_link_slot_%d_%d:" % (number, k), '\tjmp\t*"%s"+%d' % (microsoft, 4 * k)]
            lines += ['\t.section\t.data.rel.ro,"aw",@progbits', '\t.globl\t"%s"' % linux,
                      '\t.type\t"%s", @object' % linux, "\t.p2align\t2", '"%s":' % linux, "\t.long\t0, 0"]
            lines += ["\t.long\t.Lport_link_slot_%d_%d" % (number, k) for k in range(slots)]
            lines += ['\t.size\t"%s", .-"%s"' % (linux, linux), "\t.text"]
        for name, target_name in self.jumps:
            lines += ['\t.globl\t"%s"' % name, '\t.type\t"%s", @function' % name, "\t.p2align\t2",
                      '"%s":' % name, '\tjmp\t"%s"' % target_name, '\t.size\t"%s", .-"%s"' % (name, name)]
        return "\n".join(lines) + "\n" + STACK_NOTE

    def assemble(self):
        """Assemble the bridge object. On failure, discard the jumps, keep port definitions visible
        and mark successful rows as refused. The data rename map is separate and stays intact."""
        source, made = self.folder / "linux-names.s", self.folder / "linux-names.o"
        source.write_text(self.assembly())
        command = assemble_command(self, source)
        p = run(command)
        (self.folder / "linux-names.log").write_text(" ".join(command) + "\n" + p.stderr)
        if p.returncode == 0:
            self.made = {"file": from_root(source), "status": "built", "object": from_root(made)}
            return
        self.jumps, why = [], "not bridged: the bridge did not assemble (%s)" % first_error(p.stderr)[2]
        self.aside.clear()
        for name, row in self.rows.items():
            if row.status == "bridged":
                self.rows[name] = row._replace(status=why)

    def make(self):
        shutil.rmtree(self.folder, ignore_errors=True)
        self.folder.mkdir(parents=True)
        self.check(self.decide(self.candidates()))
        self.find_functions_back()
        self.find_data_back()
        self.find_tables()
        if self.jumps or self.tables:
            self.assemble()
        rows = sorted(self.rows.values(), key=lambda r: (r.status != "bridged", -len(self.game_refs[r.name]), r.name))
        write_table(self.out / "linux-names.tsv", (
            "name", "demangled", "target symbol", "its convention",
            "its argument bytes, or a global's size", "asked for in (first files)", "checked in",
            "the game file's declaration", "status"), rows)
        return rows

    def words(self):
        """The summary's line."""
        if not self.rows:
            return "linux names: none to bridge (no name the game lacks is one the port defines under a Microsoft name)"
        bridged = [r for r in self.rows.values() if r.status == "bridged"]
        return "linux names: " + "; ".join(filter(None, (
            self.game_words(bridged), self.refused_words(), self.port_words(bridged), self.global_words(bridged))))

    def game_words(self, bridged):
        """How many of the names that the game's files lack got a bridge, by kind. Most lead to the port, and a constructor's
        or destructor's other variant to the one that a game file has. The names that only the port lacks are not among them."""
        reverse = self.backed | self.backed_data
        rows = [r for r in bridged if r.name not in reverse]
        data = sum(r.convention == CC_NAMES[CC_DATA] for r in rows)
        members = sum(r.convention == CC_NAMES[CC_MEMBER] for r in rows)
        tables = len({r.name for r in rows} & {table[0] for table in self.tables})
        return "%d of %d names the game lacks bridged (linux-names.tsv): %d functions, %d of them members, checked in %d game " \
            "files, %d data and %d tables of virtual functions" % (
                len(rows), len(self.rows) - len(reverse), len(rows) - data - tables, members, len(self.units), data, tables)

    def refused_words(self):
        """The names that got no bridge, counted by reason; empty where each has one."""
        why = collections.Counter(re.sub(r"^not bridged: | \(.*$|: the game calls.*$", "", r.status)
                                  for r in self.rows.values() if r.status != "bridged")
        return "not bridged: " + ", ".join("%d %s" % (n, reason) for reason, n in why.most_common()) if why else ""

    def port_words(self, bridged):
        """The Microsoft names that only the port's own code calls; empty where there are none."""
        rows = [r for r in bridged if r.name in self.backed]
        if not rows:
            return ""
        words = "the other way round, %d Microsoft name%s only the port's own code calls: %s" % (
            len(rows), plural(len(rows)), ", ".join("%s to %s" % (r.plain, r.target_name) for r in rows))
        if self.aside:
            words += "; %d of them defined by %s, whose definitions step aside" % (
                len(set(n for names in self.aside.values() for n in names)), self.asked_in(self.aside, self.port_file))
        return words

    def global_words(self, bridged):
        """Summarize the global names checked by find_data_back and list those bridged.
        Return an empty string if it records no candidates."""
        if not self.backed_data:
            return ""
        kept = [r.target_name for r in bridged if r.name in self.backed_data]
        return "%d of %d globals of the game's that only the port's own code names given the game's names (%s)" % (
            len(kept), len(self.backed_data), ", ".join(kept) or "none")


def bridge_names(link):
    """Connect game objects with Linux names to the port's Microsoft names.
    Add the bridge object to the link if one is built. Record which data symbols to rename
    and which port definitions to make local. Report the decisions in the link summary.
    Skip this step when the game already uses Microsoft names."""
    if link.microsoft:
        return
    bridge = Bridge(link.args, link.compile_cmd, link.out, link.built, link.port_built, link.tables, link.host, link.args.jobs)
    bridge.make()
    if bridge.made:
        made = ROOT / bridge.made["object"]
        link.add_object(made.with_suffix(".s"), made, read_symbols(made))
    link.renames.data.update(bridge.data)
    link.renames.local.update(bridge.aside)
    summary = bridge.words()
    say(summary)
    link.tell("linux names", summary)
