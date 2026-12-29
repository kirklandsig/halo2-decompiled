"""With --windows, link one Windows executable per C library after the preliminary Linux links.
The link step for the runnable Linux program comes afterward, unless skipped.
Reuse its generated inline units, symbol groups and choices between duplicate definitions.
Start at link_windows. WindowsLink.make shows the build order. compare_programs checks the
Linux and Windows game objects for differences that can make a network game drift apart.
windows_work_call puts a counter in front of the game's calls to the port's sound update."""

import collections
import os
import re
import shutil
import time
from pathlib import Path

import inside
import object_files
import source_tree
import two_programs_test
import whole

from .common import APART_FLAG, MISSING_FLAG, MISSING_STATUS, delete, find_tool, from_root, plural, say, write_table
from .compiler_errors import first_error
from .doubled import lacks_known_lines, set_doubles_aside
from .joined_names import inside_join, join_refused
from .names import bare_name, c_name, demangle_all
from .own_copies import keep_windows_copies
from .port_files import left_out_line
from .runtime_calls import (
    SOUND_FOLDER, SOUND_PUMP, WORK_COUNTER, WORK_ENTRY, WORK_HEAD, sound_work_call, work_call_name
)
from .undefined import GROUPS, Missing
from .windows_commands import NotMade
from .windows_files import WindowsFiles
from .windows_objects import coff_symbols_of, coff_undefined, windows_coff_name, windows_elf_name, windows_map
from .windows_run import run_windows_program
from .windows_stand_ins import windows_missing_line, windows_port_missing

DUPLICATE_RE = re.compile(r"duplicate symbol: (.*)\n((?:>>> .*\n?)*)")
UNDEFINED_RE = re.compile(r"undefined symbol: (.*)\n((?:>>> .*\n?)*)")
LINKER_ERROR_RE = re.compile(r"^\S*lld-link\S*: error: (.*)$", re.M)

Image = collections.namedtuple("Image", "library file missing twice namesake_note")


class WindowsLink:
    """Link the objects in WindowsFiles against each selected C library.
    Each Image maps missing symbols to the files the linker names as referring to them. For each duplicate symbol,
    it records the definitions the linker reports and the file the map names, if any."""

    def __init__(self, link):
        self.began = time.monotonic()
        self.link, self.args, self.out = link, link.args, link.out / "windows"
        self.files = WindowsFiles(link)
        self.probe, self.runtime = link.probe, self.files.runtime
        self.dlls = self.probe.windows_dll_dir(link.args)
        if not self.dlls:
            raise NotMade("no folder of 32-bit Windows DLLs found (--windows-dlls DIR)")
        self.images = []

    def make(self):
        self.files.make()
        self.make_import_libraries()
        self.count_sound_work()
        self.join_names()
        self.choose_definitions()
        self.images = [self.link_program(library) for library in self.libraries]
        self.group_missing()
        self.list_duplicates()
        self.find_lacking()

    # ---- what the linker takes

    def make_import_libraries(self):
        """Make the import libraries from the DLLs' export lists and the port and start-up objects' names,
        and choose the C libraries a program is made for.
        system has the import libraries with decorated names. own maps each Name that these objects define
        as _Name@N to N, the bytes of its arguments. owner maps _Name@N to its object file. namesakes has
        the names in own that a DLL exports too (windows_decorated_libraries in port/probe.py)."""
        files, tools = self.files, self.files.tools
        self.ports, self.games = [obj for _, obj in files.port], [obj for _, obj in files.game]
        self.c_libraries = self.probe.windows_import_libraries(tools, self.dlls, self.out, files.run)
        self.system, self.own, self.owner, self.namesakes = self.probe.windows_decorated_libraries(
            tools, self.dlls, self.out, files.run, self.ports + list(files.start.values()))
        wanted = self.args.windows_library or self.probe.WINDOWS_C_LIBRARIES
        self.libraries = [name for name in wanted if name in self.c_libraries and name in files.start]
        if not self.libraries:
            raise NotMade("no C library DLL (%s) in %s with a start-up part" % (", ".join(wanted), self.dlls))

    def count_sound_work(self):
        """Put a counting entry in front of the game's sound work call, where that can be done, and list the
        linker's inputs. object_names has each object's own name. paths has, in the same order, the file that
        the linker reads for it."""
        copies, self.entry, self.work_note = windows_work_call(self.out, self.files.run, self.files.tools["nm"], self.games,
                                                               self.ports)
        self.files.source_of.update((o.name, from_root(o.with_suffix(".s"))) for o in self.entry)
        # Keep the original object names as keys even when the linker reads modified copies from other paths.
        self.object_names = [from_root(o) for o in self.ports + self.entry + self.games]
        self.paths = self.ports + self.entry + [copies.get(o, o) for o in self.games]

    def join_names(self):
        """Give each global that names a field the address of that field inside its record.
        Use the Linux link's choice of records and offsets because Windows objects lack
        the symbol sizes needed to make that choice."""
        joined, link, source_of = inside.to_join(self.link.joined), self.link, self.files.source_of
        if not joined:
            return
        # Match Linux objects to Windows objects by their common source file.
        by_source = dict((source_of[o.name], from_root(o)) for o in self.ports + self.games)
        here = dict((key, by_source[link.source_of[key]]) for r in joined for key in r.homes + (r.record_home,)
                    if link.source_of.get(key) in by_source)
        rows = [r._replace(homes=tuple(here.get(key, key) for key in r.homes), record_home=here.get(r.record_home, r.record_home))
                for r in joined]
        try:
            self.paths = inside_join(rows, self.object_names, self.paths, self.out / "inside", windows_coff_name, object_files.Coff)
        except (ValueError, KeyError) as e:
            link.not_joined.append("windows: not joined: %s" % e)
            raise NotMade("a name inside a record could not be joined to it: %s" % e)

    def choose_definitions(self):
        """Choose between the port's and the game's definitions, following the Linux link's choices where applicable."""
        link, start = self.link, self.files.start
        begins = [start["start"]] + [start[library] for library in self.libraries]
        self.program = whole.Program(
            [(key, Path(path).read_bytes()) for key, path in zip(self.object_names, self.paths)] +
            [(from_root(o), o.read_bytes()) for o in begins], windows_elf_name)
        port, games = set(from_root(o) for o in self.ports), set(from_root(o) for o in self.games)
        self.paths, self.own_copies_note = keep_windows_copies(self.program, games, self.object_names, self.paths,
                                                               self.out / "own-copies")
        doubles = self.program.doubles(games, port)
        nowhere = set(n for n in self.program.named if n.startswith("?") and self.program.definition(n) is None)
        self.choices = whole.choose(self.program, [self.runtime.WINDOWS_ENTRY], doubles, nowhere, link.doubled_known,
                                    dict((r.name, r) for r in link.choices))
        try:
            self.paths = set_doubles_aside(self.choices, doubles, self.object_names, self.paths, self.out / "aside", object_files.Coff,
                                           windows_coff_name)
        except ValueError as e:
            raise NotMade("a definition could not be set aside: %s" % e)

    # ---- the link

    def run_linker(self, library, image, flags=(), more=()):
        """lld-link over every object, and more, for one C library."""
        files = self.files
        objects = image.with_suffix(".rsp")
        objects.write_text("\n".join('"%s"' % o for o in self.paths + [files.start["start"], files.start[library]] + list(more)) +
                           "\n")
        return files.run([files.tools["lld"]] + list(self.probe.WINDOWS_LINK_FLAGS) + [
            "/ENTRY:" + self.runtime.WINDOWS_ENTRY, "/MAP:%s" % image.with_suffix(".map"), "/OUT:%s" % image] + list(flags) +
            ["@%s" % objects, str(self.c_libraries[library][0])] + [str(lib) for lib in self.system])

    def link_program(self, library):
        """One program, and the Image of what its linker says it lacks or has twice."""
        file = self.out / ("image-%s.exe" % library)
        p = self.run_linker(library, file, ["/FORCE:UNRESOLVED"])
        text = p.stdout + p.stderr
        (self.out / ("link-%s.log" % library)).write_text(text)
        source_of = lambda path: self.files.source_of.get(os.path.basename(path), os.path.basename(path))
        places, homes = windows_map(file.with_suffix(".map"))
        missing = dict((m.group(1).strip(), sorted(set(source_of(place.split(":(")[0])
                                                       for place in re.findall(r">>> referenced by (\S+)", m.group(2)))))
                       for m in UNDEFINED_RE.finditer(text))
        twice = dict(
            (m.group(1).strip(),
             (sorted(set(source_of(place) for place in re.findall(r">>> defined at (\S+)", m.group(2)))),
              source_of(homes.get(m.group(1).strip(), ""))))
            for m in DUPLICATE_RE.finditer(text))
        if file.exists():
            self.check_program(file, places, homes, source_of)
        return Image(library, file, missing, twice, self.namesake_words(homes))

    def check_program(self, file, places, homes, source_of):
        """Record which file supplies each duplicate definition for doubled.tsv.
        Check that each joined name has the expected offset in its record.
        Add any misplaced names to link.not_joined."""
        link = self.link
        if link.windows_holds is None:
            link.windows_holds = collections.defaultdict(set)
        for r in self.choices:
            link.windows_holds[r.name].add(source_of(homes.get(windows_coff_name(r.name), "")))
        off = inside.misplaced(link.joined, dict((windows_elf_name(n), at) for at, n in places))
        link.not_joined.extend("%s is not at %s+0x%x in %s (%s)" % (name, record, at, file.name, where)
                               for name, record, at, where in off)

    def namesake_words(self, homes):
        """Return the summary's words on the names that the console's libraries and Windows' DLLs share.
        Each has to be the port's own. The words name those that are not, and those that are imported."""
        spelled = dict((name, "_%s@%d" % (name, self.own[name])) for name in self.namesakes)
        wrong = sorted(name for name, coff in spelled.items() if homes.get(coff) != self.owner.get(coff))
        imported = sorted(name for name, coff in spelled.items() if "__imp_" + coff in homes)
        return "the console's namesakes in the system DLLs: %d of %d defined by the port's objects%s, imported: %s" % (
            len(spelled) - len(wrong), len(spelled), " (not: %s)" % ", ".join(wrong) if wrong else "",
            ", ".join(imported) or "none")

    # ---- the lists

    def group_missing(self):
        """windows/undefined.tsv: every name a program lacks, by where it is or is not defined, as the Linux link groups them."""
        self.missing = collections.OrderedDict((name, [i for i in self.images if name in i.missing])
                                               for name in sorted(set(n for i in self.images for n in i.missing)))
        self.plain = demangle_all(sorted(set(self.missing) | set(n for i in self.images for n in i.twice)))
        self.rows = []
        for name, images in self.missing.items():
            elf_name = windows_elf_name(name)
            group, where = self.group_of(elf_name)
            plain = self.plain.get(name, name) if name.startswith("?") else c_name(elf_name)
            self.rows.append((Missing(group, plain, name, sorted(set(f for i in images for f in i.missing[name])), where, "", ""),
                              [i.library for i in images]))
        self.rows.sort(key=lambda r: (GROUPS.index(r[0].group), -len(r[0].objects), r[0].name))
        write_table(self.out / "undefined.tsv", ("group", "symbol", "mangled", "objects", "referenced by", "where", "missing with"), (
            (r.group, r.name, r.mangled, len(r.objects), ", ".join(r.objects), r.where, ", ".join(libraries))
            for r, libraries in self.rows))

    def group_of(self, name):
        """(group, where) of a name in the Linux objects' spelling."""
        link = self.link
        objects = link.symbols.defined_in.get(name, ())
        sources = sorted(set(link.file_of(o) for o in objects))
        if objects and all(s in self.files.not_built for s in sources):
            return "platform", "%s defines it on Linux and has no Windows build yet (%s)" % (
                ", ".join(sources), self.files.not_built[sources[0]])
        if objects and all(o in link.port_objects for o in objects):
            return "platform", "%s defines it for an ELF host only" % ", ".join(sources)
        if objects:
            return "game-not-emitted", "%s defines it in the Linux link; its COFF object does not" % ", ".join(sources[:3])
        group, where = link.grouping.group_of(name)
        if group in ("runtime", "compiler-helper"):
            where = "no object or import library of this link defines it (the Linux host's %s does)" % where
        return group, where

    def list_duplicates(self):
        """List duplicate definitions by mangled name, then by C library."""
        rows = []
        for image in self.images:
            for name, (files, kept) in image.twice.items():
                rows.append((self.plain.get(name, name), name, ", ".join(files), kept, image.library))
        rows.sort(key=lambda row: (row[1], row[4]))
        write_table(self.out / "duplicates.tsv", ("symbol", "mangled", "defined by", "kept from", "with"), rows)

    def find_lacking(self):
        """List missing symbols referenced by the port separately from those reachable from the entry point or root sections.
        For a whole-game build, remove the executables if a reachable symbol is missing and unaccepted,
        unless --allow-missing is set."""
        link = self.link
        taken = dict((r.name, r.port if r.kept == whole.PORT else r.game) for r in self.choices)
        lacks = whole.lacking(self.program, [self.runtime.WINDOWS_ENTRY], set(windows_elf_name(n) for n in self.missing),
                              link.missing_known, taken, windows_elf_name)
        self.lacks = [l._replace(asked_by=self.files.source_of.get(os.path.basename(l.asked_by), l.asked_by)) for l in lacks]
        link.windows_lacks = [("Windows", self.lacks)] if lacks else []
        self.port_missing = dict((i.library, windows_port_missing(i.file.name, [r for r, libraries in self.rows
                                                                                if i.library in libraries])) for i in self.images)
        link.windows_missing = sorted(set(name for rows in self.port_missing.values() for name, _ in rows))
        self.lacking = [l for l in self.lacks if l.reached and not l.known]
        self.refused = bool(self.lacking) and link.whole_game and not self.args.allow_missing
        for image in self.images if self.refused else ():
            image.file.unlink(missing_ok=True)

    # ---- the summary

    def not_made(self):
        """For each absent executable, report up to three duplicate definitions or the first linker error.
        Return "" if all exist or find_lacking refused them separately."""
        why = []
        for image in self.images if not self.refused else ():
            if not image.file.exists():
                errors = LINKER_ERROR_RE.findall((self.out / ("link-%s.log" % image.library)).read_text(errors="replace"))
                twice = ["%s is defined by %s" % (bare_name(self.plain.get(name, name)), " and by ".join(files))
                         for name, (files, _) in sorted(image.twice.items())]
                why.append("%s: %s" % (image.file.name, "; ".join(twice[:3]) or (errors or ["the linker gives no reason"])[0]))
        return "; ".join(why)

    def words(self):
        """The summary's lines on this link."""
        files, reused = self.files, collections.Counter(o.parent.name for o in self.files.reused)
        yield "windows link (lld-link, %s; flags: port/probe.py's WINDOWS_LINK_FLAGS; import libraries from the DLLs in %s): %d " \
            "game objects (COFF; %d keep units in place of their files' objects%s%s)%s" % (
                files.flags, self.dlls, len(files.game), files.units_used,
                "; not used: " + ", ".join(files.units_refused) if files.units_refused else "",
                "; %d game files do not compile for it (windows/codegen-fail.txt)" % files.game_refused if files.game_refused
                else "", "; objects kept from an earlier build (--reuse): %d (game %d, keep units %d, port %d)" % (
                    len(files.reused), reused["obj"], reused["keep"], reused["port"]) if self.args.reuse else "")
        kinds = collections.Counter(how.split(" (")[0] for how in files.how.values())
        yield "  the port's own code for Windows: %d of %d files built (%s)%s; windows/port-files.tsv" % (
            len(files.how), len(files.how) + len(files.not_built), "; ".join("%s %d" % kv for kv in sorted(kinds.items())),
            "; no Windows build yet: " + ", ".join("%s (%s)" % kv for kv in sorted(files.not_built.items()))
            if files.not_built else "")
        yield "  " + left_out_line(self.link.left_out, "windows", self.args.allow_left_out)
        for file, form in sorted(files.scratch.items()):
            yield "  %s built from %s in its place (--windows-source)" % (file, form)
        yield "  the game's sound work call: %s" % self.work_note
        joined = len(inside.to_join(self.link.joined))
        if joined:
            wrong = self.link.not_joined
            yield "  names inside another file's record: %d joined as in the Linux link (windows/inside/); %s" % (
                joined, "each at its place in every image" if not wrong else "WRONG: " + "; ".join(wrong))
        if self.own_copies_note:
            yield "  " + self.own_copies_note
        for image in self.images:
            yield from self.image_words(image)
        plain = demangle_all(set(n for l in self.lacks for n in (l.name,) + l.way))
        for line in lacks_known_lines("the Windows program", self.lacks, plain):
            yield "  " + line
        yield "  (windows/undefined.tsv, duplicates.tsv; %.0f s)" % (time.monotonic() - self.began)
        if self.refused:
            yield "windows link: failed, names missing: %d name%s the game can come to (%s): no program is made and link.py exits " \
                "with %d (%s goes on)" % (len(self.lacking), plural(len(self.lacking)), ", ".join(
                    bare_name(plain.get(l.name, l.name)) for l in self.lacking), MISSING_STATUS, MISSING_FLAG)

    def image_words(self, image):
        counts = collections.Counter(r.group for r, libraries in self.rows if image.library in libraries)
        yield "  %s.dll: %s; %d names missing (%s); %d defined twice%s; %s" % (
            image.library, "%s linked, %d bytes" % (image.file.name, image.file.stat().st_size) if image.file.exists() else
            "no image (windows/link-%s.log)" % image.library, len(image.missing),
            ", ".join("%s %d" % (g, counts[g]) for g in GROUPS if counts[g]) or "none", len(image.twice),
            " (windows/duplicates.tsv: %s)" % ", ".join(self.plain.get(n, n) for n in sorted(image.twice)[:3])
            if image.twice else "", image.namesake_note)
        for _, line in self.port_missing[image.library]:
            yield line


def compare_programs(link, pairs):
    """Compare pairs of Linux and Windows game objects with port/link/two_programs_test.py.
    Different library calls can change rounding. Unoptimised builds also reveal changes in call order.
    Either difference can make a network game drift apart. Record the differences in link.differ, from which
    report.end_status takes the link's status, and return the summary lines."""
    pairs = [(str(a), str(b)) for a, b in pairs if a.exists() and b.exists()]
    if not pairs:
        return []
    test, plain_build = two_programs_test, not two_programs_test.optimised(link.syntax_cmd)
    total, same, asks, turned = test.compare(pairs, link.args.jobs, plain_build)
    plain = demangle_all(sorted(set(n for _, name, a, b in asks + turned for n in (name, a, b) if isinstance(n, str))))
    said = lambda name: bare_name(plain.get(name, name))
    game_files = source_tree.by_name()
    link.differ = ["%s (%s) asks for %s on Linux and %s on Windows" % (
        said(name), game_files[stem + ".cpp"], ", ".join(linux) or "nothing", ", ".join(windows) or "nothing")
        for stem, name, linux, windows in asks]
    link.differ += ["%s (%s) calls %s on Linux where it calls %s on Windows" % (
        said(name), game_files[stem + ".cpp"], said(linux), said(windows)) for stem, name, linux, windows in turned]
    if total and same < test.SAME_AT_LEAST * total and link.whole_game:
        link.differ.append("only %.1f %% of the functions have the same instructions, and %.0f %% is usual: a flag or a header is "
                           "not the same for both" % (100 * same / total, 100 * test.SAME_AT_LEAST))
    asking = "all ask the system for the same" if not asks else \
        "WRONG: %d ask%s the system for something else" % (len(asks), plural(len(asks), "s", ""))
    order = "" if not plain_build else "; all make their calls in the same order" if not turned else \
        "; WRONG: %d make%s calls in another order" % (len(turned), plural(len(turned), "s its", " their"))
    return ["held against the Linux program: %d game functions in both, %d with the same instructions (%.1f %%); %s%s" % (
        total, same, 100 * same / max(total, 1), asking, order)] + ["  " + line for line in link.differ[:20]]


def refused_with_linux(link):
    """Why the Linux link's end leaves nothing to link for Windows, or None."""
    if join_refused(link):
        return "a name that has to be joined to a record cannot be (inside.tsv; %s links the images with it apart)" % APART_FLAG
    if link.lack_refused:
        return "the Linux link's program lacks what the game can come to, and so would this one (missing.tsv; %s goes on)" % \
            MISSING_FLAG
    if not link.microsoft:
        return "it follows the port's compiler (--compiler clang with the msvc-elf target), whose keep units and groups it uses"
    return None


def why_not_run(windows):
    """Why --windows-run runs nothing, or None."""
    if windows.refused:
        return "the program lacks what the line above names (%s lets the run go on)" % MISSING_FLAG
    if windows.link.windows_missing and not windows.args.allow_missing:
        lacking = [image.file.name for image in windows.images if windows.port_missing[image.library]]
        count = len(windows.link.windows_missing)
        return "%s lack%s %d name%s the port's own files refer to (%s lets the run go on)" % (
            " and ".join(lacking), plural(len(lacking), "s", ""), count, plural(count), MISSING_FLAG)
    return None


def link_windows(link):
    """Builds a Windows executable for each selected C library and writes the linker's lists.
    With --windows-run, it relinks for the first C library with stand-ins and runs the program under Wine."""
    if not link.args.windows:
        return
    delete(*(link.out / "windows").glob("image-*.exe"))             # an earlier link's
    refused = refused_with_linux(link)
    if refused:
        link.windows_not_made = refused
        link.tell("windows", "windows link: not made: " + refused)
        return
    windows = None
    try:
        windows = WindowsLink(link)
        windows.make()
        link.tell("windows", *windows.words())
        link.windows_not_made = windows.not_made()
        link.tell("windows", *("  " + line for line in compare_programs(link, windows.files.pairs)))
        if link.args.windows_run is not None:
            why_not = why_not_run(windows)
            link.tell("windows", *(["  windows run: not made: " + why_not] if why_not else run_windows_program(windows)))
    except NotMade as e:
        link.windows_not_made = str(e)
        link.tell("windows", *e.lines)
    finally:
        if windows is not None and windows.out.exists():
            windows.files.write_log()
    say(link.lines["windows"][0])
    if link.windows_missing:
        link.tell("windows missing", windows_missing_line(link.windows_missing, link.args.allow_missing))


def windows_work_entry_text(target):
    """The counting entry's assembly for a Windows object, which jumps to target, the work call's own name there. Its feature
    symbol says that it has no exception handlers, as the compiler's objects do."""
    return "\n".join([WORK_HEAD, "\t.def\t@feat.00;", "\t.scl\t3;", "\t.type\t0;", "\t.endef",
                      "\t.globl\t@feat.00", ".set @feat.00, 1",
                      "\t.text", "\t.globl\t_%s" % WORK_ENTRY, "_%s:" % WORK_ENTRY,
                      "\tlock incl\t_%s" % WORK_COUNTER, '\tjmp\t"%s"' % target, "\t.data",
                      "\t.globl\t_%s" % WORK_COUNTER, "\t.p2align\t2", "_%s:" % WORK_COUNTER, "\t.long\t0", ""])


def windows_work_call(win, wrun, nm, game_objects, port_objects, work=None):
    """Count calls from the game to the port's sound update. Redirect calls in copies of the game objects
    to an entry that increments the counter and jumps to the original function.
    Return ({game object: copy}, [entry object], summary), or ({}, [], reason) if counting is unavailable."""
    work = work or sound_work_call()
    if not work:
        return {}, [], "not counted (no function of %s has %s's call as its whole body)" % (
            SOUND_FOLDER, SOUND_PUMP)
    callers = collections.defaultdict(set)
    for obj, n in coff_undefined(nm, game_objects):
        if work_call_name(n, work):
            callers[n].add(obj)
    if not callers:
        return {}, [], "not counted (no game object calls %s)" % work
    # Only a port object can supply the Windows entry's target. The Linux plan considers the whole link.
    defined = {name for definitions, _ in coff_symbols_of(nm, port_objects).values() for name in definitions}
    names = defined.intersection(callers)
    if len(names) != 1:
        return {}, [], "not counted (%s defined by a port object)" % (
            "none of its names (%s) is" % ", ".join(sorted(callers)) if not names else
            "%d of its names are" % len(names))
    name, = names
    if '"' in name or not name.isprintable():
        return {}, [], "not counted (its name %s cannot be named in the entry)" % name
    objcopy = find_tool("llvm-objcopy")
    if not objcopy:
        return {}, [], "not counted (it needs llvm-objcopy)"
    wdir = win / "work-call"
    if wdir.exists():
        shutil.rmtree(wdir)
    wdir.mkdir(parents=True)
    src, entry = wdir / "work-call.s", wdir / "work-call.obj"
    src.write_text(windows_work_entry_text(name))
    p = wrun(["clang", "--target=i686-pc-windows-msvc", "-c", src, "-o", entry])
    if p.returncode or not entry.exists():
        return {}, [], "not counted (the counting entry does not assemble: %s)" % first_error(p.stderr)[2]
    swap = {}
    for obj in sorted(callers[name]):
        copy = wdir / obj.name
        if copy in swap.values() or wrun([objcopy, "--redefine-sym", "%s=_%s" % (name, WORK_ENTRY), obj,
                                          copy]).returncode or not copy.exists():
            return {}, [], "not counted (llvm-objcopy did not copy %s)" % obj.name
        swap[obj] = copy
    return swap, [entry], "a counting entry in front of %s for %d game object%s (windows/work-call/)" % (
        name, len(swap), "" if len(swap) == 1 else "s")
