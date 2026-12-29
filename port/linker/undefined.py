"""Group the names no object defines by where their definitions should come from.
Start at group_missing, which writes undefined.tsv. Grouping.group_of shows which checks run first."""

import collections
import csv
import re

from .common import ROOT, from_root, run
from .names import ADDR_NAME_RE, c_convention, c_name, name_parts
from .objects import UNDEF_TYPES, Symbols
from .run_threads import THREAD_REAL, THREAD_WRAP, thread_wrap_on
from .source_index import GAME_BUILD_ONLY, NEVER_BUILT

# Grouping checks the host, game files, port declarations and functions.csv before falling back to game declarations.
GROUPS = ("game-not-compiled",          # the source file has no object in this link
          "game-other-signature",       # a built object defines it with another signature or type
          "game-not-emitted",           # a built file lacks the definition or emits only another variant
          "game-no-source",             # a game or physics library name with no definition found outside the stubs
          "platform",                   # a name for the port to supply, sometimes optional, including calls the
                                        # host's convention cannot serve
          "runtime",                    # the PC's C or C++ library defines it
          "compiler-helper")            # the compiler's own support libraries or the linker do

# who asks for a missing name: the game's objects, which the port has to answer, the port's own code alone, or both
NAMED_BY_GAME, NAMED_BY_BOTH, NAMED_BY_PORT = "game", "game, port", "port"

# group_missing marks weak platform references from the port alone with this text. optional_line finds them by it.
OPTIONAL_WHERE = "called by the port's own code only where there is one (a weak reference)"

Missing = collections.namedtuple("Missing", "group name mangled objects where weak named_by")


def optional_platform_reference(group, weak, named_by):
    """Return True for a platform name marked weak and referenced only by the port."""
    return group == "platform" and bool(weak) and named_by == NAMED_BY_PORT


def optional_line(rows):
    """The summary's line for missing platform names only the port's own code asks for, and weakly, or None."""
    found = ["%s (called by %s)" % (r.name, ", ".join(r.objects)) for r in rows if r.where == OPTIONAL_WHERE]
    if not found:
        return None
    called, missing = ("it", "it") if len(found) == 1 else ("each", "them")
    return "not in the program, and nothing fails for it: %s. A file of the port calls %s only where there is one, and " \
        "none gives %s" % ("; ".join(found), called, missing)


def named_by(objects, port_objects):
    if not objects - port_objects:
        return NAMED_BY_PORT
    return NAMED_BY_BOTH if objects & port_objects else NAMED_BY_GAME


def platform_work(rows):
    """What the port has still to write, by how many objects ask for each name. One that only the port's own code asks for,
    and weakly, is not on it: nothing waits for it."""
    required = (r for r in rows if r.group == "platform" and not optional_platform_reference(r.group, r.weak, r.named_by))
    return sorted(required, key=lambda r: (-len(r.objects), r.name))


def load_functions_csv():
    """Index functions.csv by retail address and by plain name.
    Each address gives (owner, source file). Each plain name gives the first owner listed for it."""
    by_va, by_name = {}, {}
    with open(ROOT / "config" / "functions.csv", newline="") as f:
        for row in csv.DictReader(f):
            by_va[row.get("va", "").lower().zfill(8)] = (row.get("owner", ""), row.get("source", ""))
            plain = re.sub(r"@\d+$", "", row.get("name", "").lstrip("_?@")).split("@")[0]
            if plain:
                by_name.setdefault(plain, row.get("owner", ""))
    return by_va, by_name


def game_owner(owner):
    return owner == "game" or owner.startswith("third:physics_library")


class Grouping:
    """Which group a missing name belongs to, and in words where it is or is not defined."""

    def __init__(self, link):
        self.link, self.index, self.host, self.symbols, self.plain = link, link.index, link.host, link.symbols, link.plain
        self.built = set(link.source_of.values())
        self.status = dict((r["file"], r["status"]) for r in link.results)
        self.by_address, self.by_plain_name = load_functions_csv()
        # the built objects' definitions by their qualified name, without parameters
        self.defined_as = collections.defaultdict(set)
        for name in link.symbols.defined_in:
            self.defined_as[name_parts(self.plain.get(name, name), name)[0]].add(name)
        # the outermost scopes (namespaces, classes) with a member defined outside src/stubs/
        self.game_scopes = set(key.split("::")[0] for key, defs in self.index.defs.items()
                               if "::" in key and any(not d.file.startswith("src/stubs/") for d in defs))

    def group_of(self, mangled):
        """Return the first matching group and the explanation for undefined.tsv's 'where' column."""
        name = self.plain.get(mangled, mangled)
        qualified, ident, cls = name_parts(name, mangled)
        return self.answered_by_the_pc(mangled) or \
            self.in_a_game_file(mangled, name, qualified, ident, cls) or \
            self.declared_by_the_port(qualified, ident) or \
            self.in_functions_csv(qualified, ident) or \
            self.by_declaration(qualified, ident, cls)

    def answered_by_the_pc(self, mangled):
        """Return the group and explanation of a name that the linker or the PC's libraries define, or None.
        If the libraries define only the plain C name and the game calls it with another convention, the port has to
        supply it, and the group is "platform"."""
        host = self.host
        if mangled in host.helper:
            return "compiler-helper", host.helper[mangled]
        if mangled in self.link.image_defines:
            return "compiler-helper", "defined by the linker"
        if mangled in host.runtime:
            return "runtime", host.runtime[mangled]
        plain = c_name(mangled) if self.link.microsoft and not mangled.startswith("?") else mangled
        if plain != mangled and (plain in host.runtime or plain in host.helper):
            return "platform", "the host's %s defines %s as a C call; the game calls it as %s" % (
                host.runtime.get(plain) or host.helper.get(plain), plain, c_convention(mangled))
        return None

    def text_definitions(self, qualified, ident, cls):
        """Find candidate definitions in the source. For a class table or type information, look for external methods.
        Otherwise prefer external or weak definitions and use file-local functions as a last resort."""
        index = self.index
        if cls:
            return [d for key, defs in index.defs.items() if key.startswith(cls + "::")
                    for d in defs if d.kind == "function" and d.linkage == "external"]
        defs = index.defs.get(qualified, []) if "::" in qualified else \
            [d for d in index.defs.get(ident, []) if d.kind != "function" or d.type_or_qualified_name == ident]
        defs = [d for d in defs if d.file.startswith("src/")]
        found = [d for d in defs if d.linkage in ("external", "weak")]
        # A header's extern declaration can give a const global external linkage.
        # This check accepts any variable declaration in include/ and any internal variable in src/ with that name.
        if not found and "::" not in qualified and \
                any(f.startswith("include/") for f, line, text in index.var_decls.get(ident, ())):
            found = [d for d in defs if d.kind == "variable" and d.linkage == "internal"]
        return found or [d for d in defs if d.kind == "function" and d.linkage == "internal"]

    def in_a_game_file(self, mangled, name, qualified, ident, cls):
        """Return the group and explanation of a name that the game's source or the built objects account for.
        Return None if neither does. Definitions in src/stubs/ do not count.
        Check unbuilt sources first, then other symbols with the same qualified name.
        An identical demangled name means another variant. A different one suggests a signature mismatch."""
        found = [d for d in self.text_definitions(qualified, ident, cls) if not d.file.startswith("src/stubs/")]
        files = sorted(set(d.file for d in found))
        unbuilt = [f for f in files if f not in self.built]
        if unbuilt:
            return "game-not-compiled", "; ".join("%s:%d (%s)" % (d.file, d.line, self.status.get(d.file, "not probed"))
                                                  for d in found if d.file in unbuilt[:3])
        others = [] if cls else sorted(o for o in self.defined_as.get(qualified, ()) if o != mangled)
        same = [o for o in others if self.plain.get(o, o) == name]
        if same:
            return "game-not-emitted", "only another variant of it is emitted (%s, in %s)" % (same[0], self.definers(same[0]))
        if others:
            return "game-other-signature", "defined as " + "; ".join(
                "%s in %s" % (self.plain.get(o, o), self.definers(o)) for o in others[:2])
        if not found:
            return None
        d, branch = found[0], self.index.branch_at(found[0].file, found[0].line)
        return "game-not-emitted", "%s:%d (%s)" % (
            d.file, d.line, "inside #if GAME_BUILD" if branch == GAME_BUILD_ONLY else
            "inside #if 0" if branch == NEVER_BUILT else
            "inline" if d.linkage == "weak" else "static in its file" if d.linkage == "internal" else
            "an inline declaration elsewhere")

    def definers(self, mangled):
        return ", ".join(sorted(self.link.file_of(o) for o in self.symbols.defined_in[mangled])[:2])

    def declared_by_the_port(self, qualified, ident):
        if "::" in qualified:
            return None
        if ident in self.index.declared_port:
            return "platform", "declared at " + self.index.declared_port[ident]
        if ident in self.host.runtime_names:
            return "runtime", "C name declared with C++ linkage (%s)" % self.host.runtime[ident]
        return None

    def in_functions_csv(self, qualified, ident):
        """Return the missing name's group and explanation from functions.csv, or None if undecided.
        Look up the retail address in the name or the source's @retail line. For entries of the game and the
        physics library, check whether the source was built, exists or is missing. Other owners point
        to the platform. If the address lookup fails, a library name can still identify the platform."""
        m = ADDR_NAME_RE.search(ident)
        address = m.group(1) if m else self.index.retail.get(qualified, "")
        if address and address.zfill(8) in self.by_address:
            owner, source = self.by_address[address.zfill(8)]
            if not game_owner(owner):
                return "platform", "library function in config/functions.csv"
            if source in self.built:
                return "game-not-emitted", "%s (functions.csv; not found in its text)" % source
            if source and (ROOT / source).exists():
                return "game-not-compiled", "%s (functions.csv, %s)" % (source, self.status.get(source, "not probed"))
            return "game-no-source", "functions.csv: %s" % (source or "no source")
        if ident in self.by_plain_name and not game_owner(self.by_plain_name[ident]):
            return "platform", "library function in config/functions.csv"
        return None

    def game_declarations(self, ident):
        return [d for d in self.index.decls.get(ident, ()) if not d[0].startswith(("port/", "src/stubs/"))]

    def by_declaration(self, qualified, ident, cls):
        """Return the group and explanation of a name that no earlier check placed.
        Judge it by who declares it, and a member by who declares its class or namespace."""
        index, declared = self.index, self.game_declarations(ident)
        in_header = [d for d in declared if d[0].startswith("include/")]
        scopes = [s for s in qualified.split("::")[:-1] if s]
        stubs = sorted(set(d.file for d in index.defs.get(ident, []) if d.file.startswith("src/stubs/")))
        stub = "; stub in " + stubs[0] if stubs else ""
        if scopes:
            for scope in scopes:
                if scope in index.declared_port:
                    return "platform", "its scope %s is declared at %s" % (scope, index.declared_port[scope])
            local = [d for scope in scopes for d in self.game_declarations(scope)]
            if scopes[0] not in self.game_scopes and not any(d[0].startswith("include/") for d in local):
                return "platform", "its scope %s is declared only locally in game source files%s, and the game defines no " \
                    "member of it" % ("::".join(scopes), " (%s:%d)" % local[0][:2] if local else "")
        elif declared and not in_header and not ADDR_NAME_RE.search(ident) and \
                all(f.startswith("src/") and f.endswith(".cpp") and what in ("variable", "function declaration")
                    for f, line, what in declared):
            return "platform", "declared only locally in game source files (%s:%d), defined nowhere" % declared[0][:2]
        if cls or scopes or in_header or index.is_game_name(ident):
            at = in_header or declared
            return "game-no-source", ("declared at %s:%d" % at[0][:2] if at else "declared in the game") + stub
        if declared:
            return "platform", "declared only in game source files (%s:%d), defined nowhere%s" % (*declared[0][:2], stub)
        return "platform", "declared by no game source file"


def read_plain_image(link):
    """Put the names that the linker itself defines in image.elf into link.image_defines.
    These are the image's names without all object definitions, including local ones.
    Also record the symbol sizes that nm reports in link.image_sizes. Do nothing if there is no image.elf."""
    image = link.out / "image.elf"
    if not image.exists():
        return
    for line in run(["nm", "-S", "--defined-only", from_root(image)]).stdout.splitlines():
        parts = line.split()
        if len(parts) >= 3:
            name = link.unlink.get(parts[-1], parts[-1])
            link.image_defines.add(name)
            if len(parts) == 4:
                link.image_sizes[name] = int(parts[1], 16)
    for symbols in link.tables.values():
        link.image_defines.difference_update(name for name, kind, size in symbols if kind not in UNDEF_TYPES)


def index_symbols(link):
    """Set link.symbols, which tells who defines and who refers to each name, from link.tables.
    When thread creation is wrapped, count references to __real_pthread_create as references to pthread_create."""
    link.symbols = Symbols(link.tables, {THREAD_REAL: THREAD_WRAP} if thread_wrap_on(link.tables) else {})


def group_missing(link):
    """undefined.tsv: every name no object defines, with its group and who asks for it."""
    symbols = link.symbols
    read_plain_image(link)
    link.plain = link.readable(set(symbols.undefined) | set(symbols.defined_in))
    link.grouping = Grouping(link)
    never = set(l.name for l in link.lacks if not l.reached)
    link.rows = []
    for mangled in symbols.undefined:
        group, where = link.grouping.group_of(mangled)
        asking = symbols.asked_by[mangled]
        weak, by = mangled in symbols.asked_weakly, named_by(asking, link.port_objects)
        if optional_platform_reference(group, weak, by):
            where = OPTIONAL_WHERE
        elif mangled in never:
            where += "; the program never comes to it (missing.tsv)"
        link.rows.append(Missing(group, link.plain.get(mangled, mangled), mangled,
                                 sorted(link.file_of(o) for o in asking), where, "weak" if weak else "", by))
    link.rows.sort(key=lambda r: (GROUPS.index(r.group), -len(r.objects), r.name))
    link.write_list("undefined.tsv", ("group", "symbol", "mangled", "objects", "referenced by", "where", "weak", "named by"),
                    ((r.group, r.name, r.mangled, len(r.objects), ", ".join(r.objects), r.where, r.weak, r.named_by)
                     for r in link.rows))
    say_missing(link)


def say_missing(link):
    """The summary's lines on the missing names: by group, by who asks, and what is left for the port to write."""
    rows, port_only = link.rows, collections.Counter(r.group for r in link.rows if r.named_by == NAMED_BY_PORT)
    counts = collections.Counter(r.group for r in rows)
    game = collections.Counter(r.group for r in rows if r.named_by != NAMED_BY_PORT)
    link.tell("undefined", "undefined symbols: %d (weak references %d)" % (len(rows), sum(1 for r in rows if r.weak)),
              *("  %-22s %d%s" % (g, counts[g], " (%d only by the port's own code)" % port_only[g] if port_only[g] else "")
                for g in GROUPS),
              "  named by the game's objects: %d%s; only by the port's own code: %d (undefined.tsv's last column)" % (
                  sum(game.values()), " (%s)" % ", ".join("%s %d" % (g, game[g]) for g in GROUPS if game[g]) if game else "",
                  sum(port_only.values())))
    todo = platform_work(rows)
    link.tell("platform", "platform names to implement: %d%s" % (
        len(todo), " (%s)" % ", ".join("%s: %d" % (r.name, len(r.objects)) for r in todo[:12]) if todo else ""),
        optional_line(rows))
    link.record["undefined_by_group"] = dict(counts)
