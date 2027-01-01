"""Test individual link steps and their reports with made-up symbols, files and tool results.

Start with check_work_list for missing platform functions, check_inline_attempts for missing inline
functions and check_replaced_code for the code that ends up in the program. For saved reports,
start with check_compare_sections, check_report_limits and check_link_summary.
The letters beside the made-up symbols are nm's: T and D for a definition, W and V for a weak one, U for a reference,
w and v for a weak reference, t for a function private to its file (port/linker/objects.py).
port/link/link_test.py runs these checks."""

import contextlib
import io
from types import SimpleNamespace
from unittest.mock import patch

from .case import ROOT, failed, fresh, options_with, passed, rel, small_link, verdict


def check_work_list(link, out):
    """Check which missing names the port still has to write and which it can do without.
    game_owner must accept only the owners of the game and of its physics library.
    platform_work must list missing platform names by how many objects ask for them, most first. It skips a weak
    reference from the port alone and keeps one the game also makes.
    optional_line must name only rows marked OPTIONAL_WHERE and return None when none have that mark.
    group_missing must give that mark to a platform name that only the port refers to, and only weakly."""
    def row(name, count, weak="", by=link.NAMED_BY_GAME, group="platform"):
        return link.Missing(group, name, name, ["src/made_up.cpp"] * count, "", weak, by)
    owners = ("game", "third:physics_library", "third:physics_library:math", "", "games", "third:other")
    if [owner for owner in owners if link.game_owner(owner)] != list(owners[:3]):
        return failed("worklist: wrong owners for game definitions")
    rows = [row("two", 2), row("asked", 9, "weak", link.NAMED_BY_PORT), row("host", 9, group="runtime"), row("nine", 9),
            row("game", 1, "weak"), row("both", 1, "weak", link.NAMED_BY_BOTH), row("port", 3, "", link.NAMED_BY_PORT)]
    got = [r.name for r in link.platform_work(rows)]
    if got != ["nine", "port", "two", "both", "game"]:
        return failed("worklist: %s" % got)
    asked = link.Missing("platform", "port_made", "port_made", ["port/made/up.c"], link.OPTIONAL_WHERE, "weak", link.NAMED_BY_PORT)
    said, none = link.optional_line(rows + [asked]), link.optional_line(rows)
    multiple = link.optional_line([asked, asked._replace(name="another")])
    if not said or not multiple or not said.endswith("calls it only where there is one, and none gives it") or \
            not multiple.endswith("calls each only where there is one, and none gives them"):
        return failed("worklist: singular and plural optional names: %s, %s" % (said, multiple))
    if none is not None or "port_made (called by port/made/up.c)" not in said or said.count("called by") != 1:
        return failed("worklist: a function of the port's that no file gives: %s, %s" % (said, none))
    # Check the marker at its source, including a weak reference supplied by the host.
    symbols = link.Symbols({"port.o": [("optional", "w", 0), ("host", "w", 0), ("needed", "U", 0), ("shared", "w", 0),
                                       ("mixed", "v", 0)],
                            "other.o": [("needed", "w", 0), ("mixed", "U", 0), ("optional", "w", 0)],
                            "game.o": [("shared", "w", 0)]})
    made = small_link(fresh(out / "work-list"), [("game.o", "game.cpp")],
                      [("port.o", "port.c"), ("other.o", "other.c")], symbols=symbols)
    made.readable = lambda names: {name: name for name in names}
    groups = SimpleNamespace(group_of=lambda name: ("runtime" if name == "host" else "platform", ""))
    with link.replaced(Grouping=lambda _: groups):
        link.group_missing(made)
    marked = [r.name for r in made.rows if r.where == link.OPTIONAL_WHERE]
    if marked != ["optional"] or [r.name for r in link.platform_work(made.rows)] != ["mixed", "needed", "shared"]:
        return failed("worklist: optional names in undefined.tsv: %s" % (made.rows,))
    return passed("worklist: the platform's names by how many objects reference them; a weak name of the port's own code alone "
                  "is left out, and the summary names it")


def check_known_rows(link, out):
    """Check how read_names_known and read_reach_known read the two lists of known findings.
    Both distinguish missing and empty files, skip comments and use the last row for each key.
    read_names_known keeps only the kinds it is asked for. The reason in a row of the reach list is optional."""
    folder = fresh(out / "known-rows")
    names, reach = folder / "names.tsv", folder / "reach.tsv"
    if link.read_names_known(["body"], names) is not None or link.read_reach_known(reach) is not None:
        return failed("known rows: a missing list counted as empty")
    heading = "# note\n \nheading\n\n# another note\n"
    names.write_text(heading)
    reach.write_text("")
    if link.read_names_known(["body"], names) != {} or link.read_reach_known(reach) != {}:
        return failed("known rows: a heading or blank file counted as a row")
    names.write_text(heading + "body\tf\t2\told\nbody\tf\t3\tnew\nglobal\tg\t2\tskip\n")
    reach.write_text(heading + "global\tfile\t-\tg\t4\t-2\n")
    if link.read_names_known(["body"], names) != {("body", "f"): (3, "new")} or \
            link.read_reach_known(reach) != {("global", "file", "-", "g"): (4, -2, "")}:
        return failed("known rows: wrong keys, numbers or reasons")
    return passed("known rows: absent and empty lists, headings, filtering and optional reasons")


def check_compare_sections(link, out):
    """The loop comparison, when available, precedes file and name changes in compare.txt."""
    folder = fresh(out / "compare-sections")
    tag = str(folder.relative_to(ROOT / "build" / "port"))
    step = small_link(folder, args=options_with(link, compare=tag))
    (folder / "undefined.tsv").write_text("heading\n")
    (folder / "results.json").write_text('{"files":[]}')
    titles = ["files that now build", "files that no longer build", "new undefined names", "undefined names now resolved"]
    for loops, available in ((None, False), ([], False), ([], True)):
        if available:
            (folder / "loops.tsv").write_text("heading\nendless\tf.cpp\tf()\tf\n")
        link.compare(step, loops)
        text = (folder / "compare.txt").read_text()
        found = [line[2:] for line in text.splitlines() if line.startswith("# ")]
        if available and found and found[0].startswith("against the earlier run") and "endless loop gone\tf.cpp\tf" in text:
            found.pop(0)
        elif available:
            return failed("compare sections: missing loop report")
        if found != titles:
            return failed("compare sections: %r" % found)
    return passed("compare sections: optional loops, then files and names")


def check_definition_sites(link, out):
    """Prefer the source's definition over a header and never borrow an unrelated unqualified definition."""
    header = link.Def("a.h", 2, "variable", "header", "")
    own = link.Def("a.cpp", 8, "variable", "external", "int")
    index = SimpleNamespace(defs={"f": [header, own], "A::f": [header]})
    step = small_link(out, [("a.o", "a.cpp")], index=index, plain={})
    got = [link.defined_at(step, name, "a.o") for name in ("f", "A::f", "B::f")]
    if got != ["a.cpp:8 (int)", "a.h:2", "a.cpp"]:
        return failed("definition sites: %s" % got)
    return passed("definition sites: source, header and no matching scope")


def check_windows_lacks(link, out):
    """Check that the report lists programs with reachable, unaccepted names in program order.
    Check the wording for one missing name and for two."""
    step = small_link(out)
    missing = SimpleNamespace(name="first", reached=True, known=False, why="")
    accepted = SimpleNamespace(name="ok", reached=True, known=True, why="")
    unused = SimpleNamespace(name="gone", reached=False, known=False, why="")
    step.windows_lacks = [("A", [accepted, unused]), ("B", [unused, missing]), ("C", [missing, accepted])]
    link.say_not_whole(step, {})
    if step.record["lacking"] != [["the B program", ["first"]], ["the C program", ["first"]]]:
        return failed("Windows lacks: %r" % step.record["lacking"])
    if any("function%s or variable%s" % (suffix, suffix) not in link.lacks_known_lines("test", [unused] * count, {})[0]
           for count, suffix in ((1, ""), (2, "s"))):
        return failed("Windows lacks: singular or plural")
    return passed("Windows lacks: only programs with unaccepted reachable names, in order")


def check_unfilled(link, out):
    """Only weak C placeholders whose names differ from the last strong game definition are unfilled."""
    step = small_link(out, [("a", "a.cpp"), ("b", "b.cpp")], [("p", "p.c"), ("q", "q.cpp")])
    step.tables = {"a": [("?f@@A", "T", 1), ("?n@@3HA", "D", 4)],
                   "b": [("?f@@B", "T", 2), ("?g@@A", "W", 1)],
                   "p": [("?f@@A", "W", 1), ("?n@@3HA", "V", 4), ("?g@@B", "W", 1),
                         ("?f@C@@A", "W", 1), ("?f@@C", "T", 1)],
                   "q": [("?f@@A", "W", 1)]}
    found = link.find_unfilled(step)
    if found != [("?f@@A", "?f@@B", "p.c")]:
        return failed("unfilled: %r" % found)
    return passed("unfilled: weak C placeholder, differing and identical names, scoped and weak game symbols")


def check_inline_attempts(link, out):
    """Check how link.Unit tries to make the compiler emit a game file's inline functions.
    A second attempt calls directly only the functions that are missing and not local to the file. On a tie the
    earlier attempt stays. take then restores the chosen attempt's files and deletes the temporary objects."""
    folder = fresh(out / "inline-attempts")
    first = [("present", "T", 2), ("local", "t", 1)]
    better = first + [("missing", "W", 1)]
    entries = [(name, name, name) for name in ("present", "local", "missing")]

    class Trial(link.Unit):
        def attempt(self, forms, plain_inline=False):
            symbols = self.second_symbols if plain_inline else first
            attempt = SimpleNamespace(number=len(self.tries), forms=forms, symbols=symbols, log="")
            self.tries.append(attempt)
            return attempt

        def take(self, best):
            self.symbols = best.symbols

    for second, want in ((None, first), ([("missing", "T", 1)], first), (better, better)):
        trial = Trial(small_link(folder), "trial.cpp", entries, [])
        trial.second_symbols = second
        trial.log.parent.mkdir(exist_ok=True)
        trial.make()
        if trial.symbols is not want or trial.tries[-1].forms != dict(present="plain", local="plain", missing="call"):
            return failed("inline attempts: wrong attempt or direct calls")
    step = small_link(folder, symbols_of_file={"trial.cpp": first})
    unit = link.Unit(step, "trial.cpp", entries, [])
    earlier = link.Try(0, {"present": "typed"}, False, [], {}, "", "earlier", {})
    best = link.Try(1, {"present": "plain"}, False, first, {}, "", "best", {})
    unit.tries.extend([earlier, best])
    unit.kept_try(0).write_bytes(b"earlier")
    unit.kept_try(1).write_bytes(b"best")
    with link.replaced(write_record=lambda *args: None):
        unit.take(best)
    if unit.object.read_bytes() != b"best" or unit.source.read_text() != "best" or any(folder.rglob("*.try*.o")):
        return failed("inline attempts: wrong files restored or temporary objects left")
    if [row[-1] for row in unit.rows] != ["kept", "not kept: file-local (static) in its file",
                                         "not kept: the unit does not emit it"]:
        return failed("inline attempts: %r" % unit.rows)
    return passed("inline attempts: only missing functions retried, failure and tie keep the earlier object")


def check_type_differences(link, out):
    """The report lists a global type conflict before a function return type conflict and omits matching uses."""
    def save(name, columns, data):
        header.extend(columns)
        rows.extend(data)
    header, rows = [], []
    made = SimpleNamespace(out=out, microsoft=True, index=link.SourceIndex(), file_of=str,
                           tell=lambda *args: None, write_list=save,
                           tables={"a": [("?x@@3A", "D", 4), ("?f@@A", "T", 0)],
                                   "b": [("?x@@3B", "U", 0), ("?f@@B", "U", 0)]},
                           plain={"?x@@3A": "int x", "?x@@3B": "float x",
                                  "?f@@A": "int __cdecl f(void)", "?f@@B": "float __cdecl f(void)"})
    made.tables["a"].extend([("?missing", "T", 0), ("?generated", "T", 0)])
    made.plain["?generated"] = "double __cdecl `generated'::f(void)"
    link.list_type_clashes(made)
    if header[-1:] != ["source files"] or [r[-1] for r in rows] != ["a", "b", "b", "a"]:
        return failed("type differences: source column %s in %s" % (header, rows))
    if [r[:2] for r in rows] != [("x", "type")] * 2 + [("f(void)", "function: return type or convention")] * 2:
        return failed("type differences: %s" % rows)
    made.plain["?x@@3B"], made.plain["?f@@B"] = "int x", "int __cdecl f(void)"
    rows.clear()
    link.list_type_clashes(made)
    return verdict("type differences", [str(row) for row in rows], "conflicting global and function types only")


def check_callback_types(link, out):
    """A global function pointer's type includes the parameters after its name."""
    step = small_link(fresh(out / "callback-types"), microsoft=True, index=link.SourceIndex(),
                      tables={"a": [("?callback@@3A", "D", 4)], "b": [("?callback@@3B", "U", 0)]},
                      plain={"?callback@@3A": "int (__cdecl *callback)(int)",
                             "?callback@@3B": "int (__cdecl *callback)(float)"})
    link.list_type_clashes(step)
    rows = (step.out / "type-clashes.tsv").read_text().splitlines()[1:]
    if [r.split("\t")[:3] for r in rows] != [["callback", "type", "int (__cdecl*)(%s)" % t] for t in ("int", "float")]:
        return failed("callback types: %s" % rows)
    return passed("callback types: different parameter types in the two files")


def check_function_sites(link):
    """Prefer a qualified definition, then the plain name, then a local declaration.
    Only a definition lookup falls back to a header definition."""
    index = link.SourceIndex()
    index.scan_file("a.h", "inline void A::f() {}")
    index.scan_file("a.cpp", "void f();\nvoid B::f() {}\nvoid A::f() {}")
    index.scan_file("b.cpp", "void f();")
    index.defs["D::f"].append(link.Def("b.cpp", 0, "function", "external", "D::f"))
    for name, source, role, site in (("A::f", "a.cpp", "definition", "a.cpp:3"),
                                     ("C::f", "a.cpp", "definition", "a.cpp:2"),
                                     ("A::f", "b.cpp", "definition", "b.cpp:1"),
                                     ("D::f", "b.cpp", "definition", "b.cpp:1"),
                                     ("A::f", "c.cpp", "definition", "a.h:1"),
                                     ("A::f", "c.cpp", "declaration", "c.cpp:0"),
                                     ("f", "b.cpp", "declaration", "b.cpp:1")):
        got = link.function_site(index, name, source, role)
        if got != site:
            return failed("function sites: %s in %s gave %s, expected %s" % (name, source, got, site))
    return passed("function sites: scoped and plain definitions, declarations and headers")


def check_report_limits(link, out):
    """Check that the summary lists at most six new names and six gone names.
    Check that bodies.tsv lists at most four files for each form.
    What is left over is marked. Zero names and an exact fit of six get no mark."""
    keys = [("body", name) for name in "abcdefg"]
    note = link.names_known_note({}, keys, [], {"a": "first"})
    if not note.endswith("7 (first; b; c; d; e; f; ...) new, 0 gone"):
        return failed("report limits: " + note)
    if not link.names_known_note({}, [], keys[:6], {}).endswith("0 new, 6 (a; b; c; d; e; f) gone"):
        return failed("report limits: shortened an exact fit")
    step = small_link(fresh(out / "report-limits"), microsoft=True)
    rows = [("a", "code", [(8, "abcd"), (9, "abcdef")], "a")]
    with link.replaced(body_rows=lambda *args: (rows, 1), read_names_known=lambda kinds: {}):
        link.list_bodies(step)
    forms = (step.out / "bodies.tsv").read_text().splitlines()[1].split("\t")[4]
    if forms != "8 bytes in 4: a, b, c, d; 9 bytes in 6: a, b, c, d (+2)":
        return failed("report limits: " + forms)
    return passed("report limits: six names, four files and the count left over")


def check_tool_failures(link, out):
    """Both code lists keep the diagnostic's tail and fall back to a silent tool's status."""
    folder = fresh(out / "tool-failures")
    for error, expected in (("  ", "exit 7"), ("before" + "x" * 300 + "\n", "x" * 300)):
        result = SimpleNamespace(returncode=7, stdout="", stderr=error)
        with link.replaced(run=lambda command: result):
            for read in (link.loop_rows, link.reach_rows):
                if read([], folder, 1) != (None, expected):
                    return failed("tool failures: " + read.__name__)
    return passed("tool failures: silent and long diagnostics from both tools")


def check_duplicate_sizes(link, out):
    """Repeated sizes count once, and unknown sizes sort last."""
    tables = {"a": [("equal", "D", 4), ("weak", "V", None), ("mixed", "D", 8)],
              "b": [("equal", "D", 4), ("weak", "V", 4), ("mixed", "D", 2)]}
    step = small_link(fresh(out / "duplicate-sizes"), symbols=link.Symbols(tables), plain={},
                      index=SimpleNamespace(defs={}))
    link.list_duplicates(step)
    rows = [line.split("\t") for line in (step.out / "duplicates.tsv").read_text().splitlines()[1:]]
    sizes = [(row[0], row[4], row[5]) for row in rows]
    if sizes != [("equal", "yes", "4"), ("mixed", "no", "2, 8"), ("weak", "no", "4, None")]:
        return failed("duplicate sizes: %r" % sizes)
    return passed("duplicate sizes: strong and weak definitions, repeated and unknown sizes")


def check_cdecl_results(link):
    """A returning __cdecl stand-in places a floating-point zero on the x87 stack only for a floating-point result."""
    for result in ("float", "double", "long double", "float *", "int"):
        plain = result + " __cdecl f(void)"
        pop, floating = link.callee_pops("?f", plain, True, False)
        code = link.standins_text([("?f", plain, "platform", pop, floating)], through=True)
        if pop != 0 or floating != (result in ("float", "double", "long double")) or ("\tfldz\n" in code) != floating:
            return failed("cdecl results: %s gave (%s, %s)" % (plain, pop, floating))
    return passed("cdecl results: only floating-point results get fldz")


def check_keep_members(link):
    """Check the statements keep_statement writes to make the compiler emit an inline function.
    The "call" form calls it directly. The "typed" form takes its address with the type spelled out.
    Only Microsoft nonstatic members need an object for the direct call and a member pointer for the typed form.
    For such a member with __stdcall, callee_pops counts 4 bytes more."""
    for prefix, member in (("public: ", True), (" private: ", True), ("protected: static ", False), ("", False)):
        args = (3, "?f", prefix + "void __thiscall A::f(int) const", "A::f")
        _, call = link.keep_statement(*args, "call")
        template, statement = link.keep_statement(*args, "typed")
        if ("->" in call) != member or ("A::*" in template) != member or (" const" in template) != member or \
                statement != "port_link_keep_typed_3(&A::f);":
            return failed("keep members: %s %s %s" % (prefix, call, template))
        pop, _ = link.callee_pops("?f", prefix + "void __stdcall A::f(int)", True, False)
        if pop != (8 if member else 4):
            return failed("keep members: wrong stack adjustment for %r" % prefix)
    if link.keep_statement(0, "_Z", "public: void A::f()", "A::f", "call")[1] != "A::f();":
        return failed("keep members: an Itanium call received an object")
    return passed("keep members: direct calls and typed pointers for members and static functions")


def check_joined_lists(link, out):
    """Check the order of the verdicts and the source names that write_inside puts into inside.tsv.
    inside_failing must return only the row that cannot be joined.
    Then check that list_past removes a stale past.tsv, even if the scan fails."""
    folder = fresh(out / "joined-lists")
    row = dict(ident="g", name="symbol", size=4, record="r", at=12, record_size=16, why="why",
               homes=["obj", "other"], record_home="obj", state="new")
    rows = [SimpleNamespace(verdict=v, **row) for v in ("constant", "joined", "apart", "cannot be joined")]
    path = folder / "inside.tsv"
    link.write_inside(path, rows, {"obj": "file"})
    expected = ["\t".join(link.INSIDE_COLUMNS)] + [
        v + "\tg\tsymbol\t4\tr\t0xc\t16\twhy\tfile, other\tfile\tnew" for v in ("cannot be joined", "joined", "apart", "constant")]
    if path.read_text() != "\n".join(expected) + "\n" or link.inside_failing(rows) != [rows[-1]]:
        return failed("joined lists: " + path.read_text())
    step = small_link(folder)
    path = folder / "past.tsv"

    def scan_raises():
        """Return True if the unoptimized link passes the scan error on to its caller."""
        try:
            link.list_past(step)
        except OSError:
            return True
        return False

    with patch.object(link.past, "outside", side_effect=OSError("scan failed")):
        for level in ("2", None):
            step.args.game_opt = level
            path.write_text("old")
            if level:
                link.list_past(step)
            elif not scan_raises():
                return failed("joined lists: missing scan failure")
            if path.exists():
                return failed("joined lists: stale past.tsv")
    return passed("joined lists: verdicts, source names and stale report removal")


def check_link_defaults(link):
    """Keep the two sides of a link and the results of successive links independent."""
    args = link.read_options([])
    first, second = link.Link(args), link.Link(args)
    first.built.append({"object": "game.o"})
    first.windows_lacks.append("missing")
    first.tell("files", "one")
    if first.port_built or first.windows_lacking or second.built or second.windows_lacks or second.lines:
        return failed("link defaults: shared object, missing name or summary")
    if second.windows_holds is not None or second.linked or second.made or second.link_note != "no objects":
        return failed("link defaults: a fresh link already has a verdict")
    return passed("link defaults: separate lists and no verdict before linking")


def check_link_summary(link, out):
    """The full summary printed on success includes the same final newline as the file."""
    step = small_link(fresh(out / "link-summary"), flags_source="flags", syntax_cmd=[], compiled_after=1, seconds=lambda: 2)
    step.tell("files", "first", "second")
    with contextlib.redirect_stdout(io.StringIO()) as output:
        status = link.finish(step)
    saved = (step.out / "summary.txt").read_text()
    if status or output.getvalue() != saved or not saved.endswith("first\nsecond\ntime: compile 1 s, total 2 s\n"):
        return failed("link summary: %r, %r" % (saved, output.getvalue()))
    return passed("link summary: printed and saved text agree")


def check_short_build(link, out):
    """Check that --short limits the length of progress lines and of the printed summary's lines.
    The saved report keeps every character. A failed link prints its summary even after an attempted start."""
    tag = str((out / "short").relative_to(ROOT / "build" / "port"))
    flags = "x" * 150
    faults = []
    with link.replaced(SAID_MOST=[None], HELD=[], hold_tag=lambda folder: -1, stop_without_tools=lambda *args: None):
        for short, failed_link in ((True, False), (True, True), (False, False)):
            args = link.read_options(["--tag", tag, "--define", flags] + (["--short"] if short else []))
            with contextlib.redirect_stdout(io.StringIO()) as output:
                step = link.open_link(args)
                step.compiled_after = 1
                step.start_attempted = step.lack_refused = failed_link
                status = link.finish(step)
            saved = (step.out / "summary.txt").read_text()
            lines = output.getvalue().splitlines()
            limit = link.SHORT_LINE if short else None
            progress = "port link: %d files, clang (flags: %s), tag %s" % (len(step.files), step.flags_source, tag)
            expected = [link.said(line, limit) for line in [progress] + saved.splitlines()]
            if bool(status) != failed_link or flags not in saved or lines != expected:
                faults.append("short %s, failed %s, line lengths %s" % (short, failed_link, list(map(len, lines))))
    return verdict("short build", faults, "progress and summaries fit, full reports saved")


def check_host_warnings(link, out):
    """Restore the original symbol names in both links, with main removed only from the first."""
    step = small_link(fresh(out / "host-warnings"), unlink={"a.b": "a@b"}, microsoft=True)
    result = SimpleNamespace(returncode=1, stdout="", stderr="undefined reference to `main'\n"
                             "undefined reference to `a.b'\nundefined references to `a.b' follow\n")
    with link.replaced(host_link_command=lambda *args: ["link"], run=lambda cmd: result,
                       missing_functions=lambda step: ({}, []),
                       assembled=lambda *args: step.out / "test.o", stand_in_globals=lambda *args: []):
        link.link_with_libraries(step)
        link.link_program(step)
    if step.host_missing != {"a@b"} or step.unanswered != {"a@b", "main"}:
        return failed("host warnings: %s, %s" % (step.host_missing, step.unanswered))
    return passed("host warnings: repeated warnings, original names and main")


def check_replaced_code(link, out):
    """Ignore a changed relocation word but count any other byte difference against the replacement."""
    obj = fresh(out / "replacement-code") / "port.o"
    obj.touch()
    definitions = SimpleNamespace(code=lambda name: (b"x1234", [1]))
    for image, count, words in ((b"x5678", 1, "the port's (p.c)"), (b"y1234", 0, "NOT the port's")):
        rows = [["entry", "p.c", "", "", "", "replaced"]]
        with link.replaced(is_elf=lambda path: True, ObjectBodies=lambda *args: definitions,
                           text_symbols=lambda path: [(100, "entry")], data_symbols=lambda path: [],
                           image_reader=lambda path: lambda at, size: image):
            kept = link.replaced_in_image(obj, rows, {}, [{"file": "p.c", "object": rel(obj)}], {})
        if kept != count or rows[0][-1] != words:
            return failed("replaced code: %s, %s" % (kept, rows))
    return passed("replaced code: the count and verdict ignore only relocated words")
