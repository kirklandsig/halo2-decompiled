"""Test how the linker selects and builds port files.
Start with check_left_out for file selection, check_port_paths for the order of the files and their objects' names,
check_twice_named for name conflicts and check_source_pairs for replacement sources. The compiler flag checks start at
check_nopic.
See check_find_tool for tools and check_status_order for the exit status.
For the Windows link, start with check_tool_sources, check_windows_order and check_windows_headers.
The Ctrl+C checks here start at check_interrupt_notes. See also check_time_end and check_signal_end in endings.py."""

import collections
import itertools
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
from types import SimpleNamespace

from .case import ROOT, build_these, default_interrupt, failed, fresh, options_with, passed, plain_c_command, rel, small_link, \
    verdict
from .endings import press_ctrl_c


INTERRUPT_AT_END_TRIES = 6  # runs in which the child's own exit can race the time limit signal

# The child handles Ctrl+C itself. Its handler exits with status 7 unless the time limit signal ends it first.
INTERRUPT_AT_END_PROGRAM = ("import signal, sys, time\n"
                   "signal.signal(signal.SIGINT, lambda *a: sys.exit(7))\n"
                   "sys.stdout.write('ready\\n'); sys.stdout.flush()\n"
                   "time.sleep(30)\n")


def made_files(folder, *names):
    """Files of one line each, in a made-up tree."""
    for name in names:
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text("\n")


def check_left_out(link, out):
    """Check which port files the linker skips and which compile errors make the link fail.
    The list skips files used explicitly. It reports tests and sources outside the immediate subfolders of port/.
    A compile error counts against the Linux link unless --compiler is gcc and the first error with a location
    is under include/. --allow-left-out excuses these failures in the Linux link's status."""
    folder, faults = fresh(out / "left-out"), []
    made_files(folder, "port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/in_test_host.cpp", "port/a/b/deep.c",
               "port/a/b/deep_test.c", "port/top.c", "port/a/not.h")
    got = dict(link.files_left_out_by_rule(root=folder))
    want = dict([(name, link.LEFT_OUT_TEST) for name in ("port/a/in_test.c", "port/a/in_test_host.cpp", "port/a/b/deep_test.c")] +
                [(name, link.LEFT_OUT_FOLDER) for name in ("port/a/b/deep.c", "port/top.c")])
    if got != want:
        faults.append("by rule: %s (expected %s)" % (sorted(got.items()), sorted(want.items())))
    if "port/a/b/deep.c" in dict(link.files_left_out_by_rule(["port/a/b/deep.c"], root=folder)):
        faults.append("a file the link takes anyway is listed")
    for compiler, where, fails_link in (("clang", "include/a.h:1", "yes"), ("gcc", "include/a.h:1", "no"), ("gcc", "port/a/in.cpp:1", "yes")):
        row = link.left_out_unbuilt({"file": "port/a/in.cpp", "where": where, "error": "expected '('"}, compiler)
        if row.fails != fails_link:
            faults.append("one that does not compile: %s at %s: %r" % (compiler, where, row))
    shutil.rmtree(folder)
    return verdict("left out", faults, "a test and a file a folder deeper are left out by rule, a file in a folder of port/ is "
                   "not; one that does not compile fails its link")


def check_port_paths(link, out):
    """Check that the C files come before the C++ files, tests are left out and an object's name has its file's folder."""
    root = fresh(out / "port-paths")
    if link.port_link_files(root):
        return failed("port paths: sources in an empty tree")
    paths = ["port/b/a.b.c", "port/c/a.c", "port/a/b.cpp"]
    made_files(root, *paths, "port/b/c_test.c", "port/a/a_test_helper.cpp")
    stems = [link.port_object_stem(file) for file in link.port_link_files(root)]
    if link.port_link_files(root) != paths or stems != ["port__b__a.b", "port__c__a", "port__a__b"]:
        return failed("port paths: %s" % stems)
    return passed("port paths: source order, test exclusion and object names")


def check_left_out_words(link, out):
    """Check the summary and port-left-out.tsv for files the linker leaves out.
    The summary gives up to 200 characters of each failing file's error. The table lists failing files first."""
    compiled = link.LEFT_OUT_COMPILE + " for Windows"
    rows = [link.LeftOut("windows", "port/a/in_test.c", link.LEFT_OUT_TEST, fails="no"),
            link.LeftOut("windows", "port/a/in.c", compiled, "yes", "port/a/in.c:12", "use of undeclared identifier 'x'",
                         "build/port/t/windows/port/port__a__in.log"),
            link.LeftOut("linux", "port/a/in_test.c", link.LEFT_OUT_TEST, fails="no")]
    failing, named = link.left_out_failing(rows), "port/a/in.c (port/a/in.c:12: use of undeclared identifier 'x')"
    faults, test = [], "1 " + link.LEFT_OUT_TEST
    if [r.file for r in failing] != ["port/a/in.c"] or link.left_out_failing(rows, "linux") or link.left_out_named(failing) != named:
        faults.append("the failing ones: %s, %r" % (failing, link.left_out_named(failing)))
    for what, line, has, has_not in (
            ("refused", link.left_out_line(rows, "windows", False), (named, "FAILS", test), ()),
            ("allowed", link.left_out_line(rows, "windows", True), (named, link.LEFT_OUT_FLAG), ("FAILS",)),
            ("nothing failing", link.left_out_line(rows, "linux", False), ("none that fails it", test), ())):
        if not all(words in line for words in has) or any(words in line for words in has_not):
            faults.append("the line, %s: %r" % (what, line))
    table = out / "left-out-words.tsv"
    link.write_left_out(table, rows)
    lines = [line.split("\t") for line in table.read_text().splitlines()]
    table.unlink()
    if lines[0] != list(link.LEFT_OUT_COLUMNS) or len(lines) != 4 or lines[1][:4] != ["windows", "port/a/in.c", compiled, "yes"]:
        faults.append("port-left-out.tsv: %r" % lines[:2])
    return verdict("left out words", faults, "a file that does not compile is named with the place and text of the compiler's "
                   "first error, fails its link unless %s and comes first in port-left-out.tsv" % link.LEFT_OUT_FLAG)


def check_interrupt_notes(link):
    """InterruptNotes: a Ctrl+C is noted and not raised, and Python's own handler is back at the end; an interrupt that this
    process ignores is left alone."""
    faults = []
    with default_interrupt():
        notes = link.InterruptNotes()
        signal.pthread_kill(threading.main_thread().ident, signal.SIGINT)
        time.sleep(0.05)
        first, again = notes.take(), notes.take()
        notes.close()
        if not notes.times or len(first) != 1 or again or signal.getsignal(signal.SIGINT) is not signal.default_int_handler:
            faults.append("noted %s, taken %s then %s, the handler now "
                          "%s" % (notes.times, first, again, signal.getsignal(signal.SIGINT)))
        signal.signal(signal.SIGINT, signal.SIG_IGN)
        # A check that raises must still leave the next one with its original handler.
        try:
            with default_interrupt():
                raise KeyboardInterrupt
        except KeyboardInterrupt:
            if signal.getsignal(signal.SIGINT) is not signal.SIG_IGN:
                faults.append("the interrupt handler changed after a raised interrupt")
        ignored = link.InterruptNotes()
        kept = signal.getsignal(signal.SIGINT) is signal.SIG_IGN
        ignored.close()
        if ignored.noting or not kept or signal.getsignal(signal.SIGINT) is not signal.SIG_IGN:
            faults.append("an ignored interrupt is not left as it is")
    return verdict("interrupt notes", faults, "Ctrl+C is noted, not raised, and Python's handler put back; an ignored one stays "
                                              "so")


def check_interrupt_at_end(link, out):
    """Check what Run reports when Ctrl+C arrives as INTERRUPT_AT_END_PROGRAM exits.
    If Run collects the exit first, the caller gets the interrupt in its notes or as KeyboardInterrupt.
    If Run handles the interrupt first, it records the interrupt and the child's exit in run.ended.
    This test sends SIGINT to all the main thread's children."""
    folder, faults, seen = fresh(out / "interrupt-at-end"), [], collections.Counter()
    program = folder / "ends_at_interrupt.py"
    program.write_text(INTERRUPT_AT_END_PROGRAM)
    with default_interrupt():
        for i in range(INTERRUPT_AT_END_TRIES):
            signal.signal(signal.SIGINT, signal.default_int_handler)
            notes = link.InterruptNotes() if i % 2 == 0 else None
            run, timer = link.Run(sys.executable, folder, 30, [str(program)], notes=notes), threading.Timer(
                0.8 + 0.05 * i, press_ctrl_c, [link])
            timer.start()
            try:
                status = run.go().status
                late = notes.take() if notes else []
            except KeyboardInterrupt:
                status, late = "passed on", []
            finally:
                timer.cancel()
                if notes:
                    notes.close()
            ended = run.ended
            if status == 7 and not ended and notes and len(late) == 1:
                seen["the run's own end, the interrupt left in the caller's notes"] += 1
            elif status == "passed on" and not notes and not ended:
                seen["the interrupt passed on once the run's end was collected"] += 1
            elif status is None and ended.get("interrupted") is not None and ended.get("status") in (7, -link.TIME_SIGNAL) and \
                    not ended.get("killed"):
                seen["the interrupt first, then the run's end (status %s)" % ended["status"]] += 1
            else:
                faults.append("try %d (%s): status %s, ended %s, notes %s" % (i + 1, "notes" if notes else "no notes", status, ended, late))
    shutil.rmtree(folder)
    return verdict("interrupt at the end", faults, "a run that ends by itself (status 7) at the interrupt, %d tries: %s" % (
        INTERRUPT_AT_END_TRIES, "; ".join("%d %s" % (n, words) for words, n in sorted(seen.items()))))


SOURCE_FORM = r"""
/* generated by port/link/link_test.py: a scratch form of a port file. It
   reads a header of the port file's own folder and defines a name of its
   own, so the object shows which file was built. */
#include "host_paths.h"
int port_test_source_form(void) { return 324; }
"""


def check_twice_named(link, out):
    """Check that the linker explains why it stops when two port files give their objects the same name
    or two port objects both define the same symbol strongly in code (T) or data (D).
    Two weak definitions (W) may share a name. An undefined reference (U) is not a definition."""
    folder, faults = fresh(out / "twice-named"), []
    made_files(folder, "port/a/in.c", "port/a/in.cpp")
    said = link.one_object_twice(link.port_link_files(folder))
    if "port/a/in.c and port/a/in.cpp" not in (said or "") or link.one_object_twice(["port/a/in.c", "port/b/in.c"]) or \
            link.one_object_twice(link.port_link_files()):
        faults.append("two files with one name: %r" % said)
    apart = [("a.c", [("one", "T", 4), ("two", "D", 4), ("weak", "W", 4)]), ("b.c", [("weak", "W", 4), ("one", "U", 0)])]
    said = link.one_name_in_two(apart + [("c.c", [("two", "T", 8)])])
    if "two is defined in a.c and in c.c" not in (said or "") or "one is" in said or link.one_name_in_two(apart):
        faults.append("one name in two files: %r" % said)
    shutil.rmtree(folder)
    return verdict("twice named", faults, "two port files of one name in a folder, and one name defined in two, each have a "
                                          "sentence")


def check_source_pairs(link, out):
    """--source PORTFILE=FILE: a port file that the Linux link takes, and an existing file with the same ending, named
    from the tree's root when inside it; every other pair is refused with its reason.
    Overwrites and removes link-test-source-form.c in out's parent folder."""
    folder, faults, outside = fresh(out / "source-pairs"), [], out.parent / "link-test-source-form.c"
    made_files(folder, "port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/b/deep.c", "port/top.c", "forms/form.c", "forms/form.cpp")
    outside.write_text("\n")
    pairs = lambda *words: link.scratch_sources(list(words), root=folder, cwd=folder)
    files = link.port_link_files(folder)
    if files != ["port/a/in.c", "port/a/in.cpp"]:
        faults.append("the files the link takes: %s" % files)
    for words, want in ((("port/a/in.c=forms/form.c", "./port/a/in.cpp=%s" % (folder / "forms/form.cpp")),
                         {"port/a/in.c": "forms/form.c", "port/a/in.cpp": "forms/form.cpp"}),
                        (("port/a/in.c=%s" % outside,), {"port/a/in.c": str(outside)})):
        result = pairs(*words)
        if result not in ((want, ""), (want, None)):
            faults.append("%s: %s" % (words, result))
    refused = ((("port/a/in_test.c=forms/form.c",), "is a test"), (("port/a/b/deep.c=forms/form.c",), "is no file of the port"),
               (("port/top.c=forms/form.c",), "is no file of the port"), (("port/a/none.c=forms/form.c",), "is no file of the port"),
               (("port/a/in.c=forms/none.c",), "no file forms/none.c"), (("port/a/in.c",), "wants PORTFILE=FILE"),
               (("port/a/in.c=",), "wants PORTFILE=FILE"), (("port/a/in.c=forms/form.cpp",), "is built by its ending"),
               (("port/a/in.c=forms/form.c",) * 2, "given twice"))
    for words, why in refused:
        got, wrong = pairs(*words)
        if got is not None or why not in (wrong or "") or link.SOURCE_FLAG not in wrong:
            faults.append("%s: %s, %r (expected a refusal with %r)" % (words, got, wrong, why))
    outside.unlink()
    shutil.rmtree(folder)
    return verdict("source pairs", faults, "%s takes a port file and an existing file with the same ending, and refuses %d other "
                   "pairs, each with its reason" % (link.SOURCE_FLAG, len(refused)))


def built_from(link, folder, port_file, form):
    """Return build_port_sources' row for port_file built from form, the replacement file that --source names.
    Stop the check if link.py refuses the pair."""
    pairs, wrong = link.scratch_sources(["%s=%s" % (port_file, form)])
    if wrong:
        raise SystemExit("--source %s=%s: %s" % (port_file, form, wrong))
    return build_these(link, [port_file], folder / ("built-" + form.stem), scratch_sources=pairs)[0]


def check_source_built(link, out):
    """Check that --source builds a replacement file from another folder under the original object's name.
    The object defines the replacement's symbols. The compiler finds headers in the original source folder.
    The build record, summary and reach list identify the replacement.
    If compilation fails, the build record gives the error location in the replacement."""
    folder, target, faults = fresh(out / "source-built"), "port/runtime/paths.c", []
    form, bad = folder / "paths_form.c", folder / "paths_bad.c"
    form.write_text(SOURCE_FORM)
    bad.write_text(SOURCE_FORM + "int port_test_source_bad(void) { return no_such_name; }\n")
    for pairs, want in (({}, ([], "port/a/in.c")), ({"port/a/in.c": "forms/form.c"}, (["-iquote", "port/a"], "forms/form.c"))):
        got = link.source_built("port/a/in.c", pairs)
        if got != want:
            faults.append("source_built: %s" % (got,))
    good = built_from(link, folder, target, form)
    if (good["status"], good["file"], good.get("built_from")) != ("built", target, rel(form)) or \
            not good["object"].endswith("port__runtime__paths.o"):
        faults.append("the form built in the port file's place: %s" % good)
    else:
        names = set(n for n, t, _ in link.read_symbols(ROOT / good["object"]) if t in link.STRONG_TYPES)
        lines = link.scratch_lines([good])
        if names != {"port_test_source_form"} or link.reach_commands([], [], [good])[0][0] != rel(form) or \
                lines != ["  %s built from %s in its place (%s)" % (target, rel(form), link.SOURCE_FLAG)]:
            faults.append("the object's names %s, the reach list's file %s, the lines %s" % (
                sorted(names), link.reach_commands([], [], [good])[0][0], lines))
    worse = built_from(link, folder, target, bad)
    if worse["status"] != "failed" or worse.get("built_from") != rel(bad) or not worse["where"].startswith(rel(bad) + ":") or \
            "no_such_name" not in worse["error"]:
        faults.append("a form that does not compile: %s" % worse)

    # -iquote lets the copy find its original headers without hiding C library headers of the same name.
    layer, copy = "port/compat/msvc_runtime.c", folder / "layer_form.c"
    copy.write_text((ROOT / layer).read_text())
    row = built_from(link, folder, layer, copy)
    if row["status"] != "built" or row.get("built_from") != rel(copy) or "-iquote" not in row.get("command", []):
        faults.append("a copy of %s built in its place: %s" % (layer, dict((k, row.get(k)) for k in ("status", "error", "where"))))
    shutil.rmtree(folder)
    return verdict("source built", faults, "%s built from a form elsewhere has the form's one name under its own object's name, "
                   "with its folder's header found; a copy of the compiler layer's C file builds too; a form that does not "
                   "compile is a failed file with the form's place" % target)


NOPIC_SOURCE = """/* link_test nopic: a function that reads a variable of another file */
extern int port_test_far[4];
int port_test_nopic(int i) { return port_test_far[i & 3]; }
"""


def check_nopic(link, out):
    """Check when the compiler gets -fno-pic and how it accesses an external variable.
    with_no_pic appends -fno-pic unless the command already specifies a PIC or PIE setting.
    These settings control position-independent code and executables.
    The runtime source gets -fno-pic once, before the flag supplied by --port-flag.
    The test object uses the global offset table with -fPIC and accesses the variable directly with -fno-pic."""
    fails = []
    base = plain_c_command(link, "port/link")
    for cmd, want in ((base, base + ["-fno-pic"]), (base + ["-fPIC"], base + ["-fPIC"]),
                      (base + ["-fno-pic"], base + ["-fno-pic"]), (base + ["-fno-pie", "-w"], base + ["-fno-pie", "-w"]),
                      (base + ["-fpicture"], base + ["-fpicture", "-fno-pic"])):
        if link.with_no_pic(cmd) != want:
            fails.append("%s made %s" % (cmd, link.with_no_pic(cmd)))
    target = "port/runtime/paths.c"
    built = build_these(link, [target], out / "nopic", port_flag=["-fPIC"])[0]
    kinds = [f for f in built.get("command") or [] if link.PIC_WORD.fullmatch(f)]
    if built.get("status") != "built" or kinds != ["-fno-pic", "-fPIC"]:
        fails.append("%s: %s, the command's kinds of code %s" % (target, built.get("status"), kinds))
    src, tables = out / "nopic.c", []
    src.write_text(NOPIC_SOURCE)
    objdump = link.find_tool("objdump") or "objdump"
    for flag in ("-fno-pic", "-fPIC"):
        obj = out / "nopic.o"
        q = link.run(base + [flag, "-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            fails.append("the variable's reader does not compile with %s: %s" % (flag, q.stderr[-300:]))
            continue
        d = subprocess.run([objdump, "-r", str(obj)], capture_output=True, text=True, errors="replace").stdout
        tables.append((flag, "port_test_far" in d, "R_386_GOT" in d))
    if tables != [("-fno-pic", True, False), ("-fPIC", True, True)]:
        fails.append("reads through the table of addresses: %s" % tables)
    for f in fails:
        print("FAIL nopic: " + f)
    if not fails:
        print("ok   nopic: -fno-pic at the end of a port C command that names no kind of code itself (5 command cases), "
              "in the command of %s once, before --port-flag's own; an object built with it reads a variable of "
              "another file at its address, one built with -fPIC through the table" % target)
    return 1 if fails else 0


def check_compiler(link):
    """Check the default compiler and the explicit choice of GCC."""
    if link.read_options([]).compiler != "clang" or link.read_options(["--compiler", "gcc"]).compiler != "gcc":
        return failed("compiler: expected clang by default and gcc on request")
    source = "port/example/file.c"
    for compiler in ("gcc", "clang"):
        args = options_with(link, compiler=compiler)
        with link.replaced(port_link_files=lambda: [source], folder_c_command=lambda folder: None):
            command = link.port_command(args, [], source)
            if link.port_c_compilers(args) != {command[0]: ["port/example"]} or command[0] != compiler:
                return failed("compiler: tool check and default C command disagree for " + compiler)
    return passed("compiler: clang by default and gcc on request")


def check_portopt(link, out):
    """--port-opt: with_port_opt leaves a port C command as it is without a level, and with one gives the command with one -O
    flag (the level asked), every other flag in its order; the software pixel stage's file (port/graphics/graphics_pixel.c)
    compiles with its folder's command at -O3.
    --port-flag: the flag comes once into a port C file's command, changes nothing else there and is named by port_c_note."""
    base = plain_c_command(link, "port/graphics")
    made = link.with_port_opt(base, "3")
    rest = [f for f in base if not re.fullmatch(r"-O[0-3sz]?", f)]
    levels = [f for f in made if re.fullmatch(r"-O[0-3sz]?", f)]
    if link.with_port_opt(base, None) != base or levels != ["-O3"] or made[:-1] != rest:
        return failed("portopt: the command at -O3 is %s (from %s)" % (made, base))
    obj = out / "portopt-pixel.o"
    q = link.run(made + ["-c", "-o", rel(obj), "port/graphics/graphics_pixel.c"])
    if q.returncode != 0 or not obj.exists():
        return failed("portopt: port/graphics/graphics_pixel.c does not compile at -O3: %s" % q.stderr[-500:])
    target, form = "port/runtime/paths.c", out / "portflag_form.c"
    form.write_text("#ifdef PORT_TEST_FLAG\nint port_test_flag_given = 1;\n#else\nint port_test_flag_not = 1;\n#endif\n")
    flag, said, seen = "-DPORT_TEST_FLAG", {}, {}
    for flags in ([], [flag]):
        overrides = dict(scratch_sources={target: rel(form)}, port_flag=flags)
        seen[len(flags)] = build_these(link, [target], out / ("portflag%d" % len(flags)), **overrides)[0]
        said[len(flags)] = link.port_c_note(options_with(link, **overrides))

    plain, flagged = seen[0].get("command", []), seen[1].get("command", [])
    names = [[n for n, t, size in link.read_symbols(ROOT / seen[k]["object"]) if t in link.STRONG_TYPES]
             if seen[k].get("object") else seen[k].get("error") for k in (0, 1)]
    if names != [["port_test_flag_not"], ["port_test_flag_given"]] or flagged.count(flag) != 1 or \
            [f for f in flagged if f != flag] != plain or flag not in said[1] or flag in said[0]:
        return failed("portopt: --port-flag=%s: the object has %s with it and %s without; the commands %s and %s; the "
                      "summary says %r and %r" % (flag, names[1], names[0], flagged, plain, said[1], said[0]))
    return passed("portopt: the port's C command at -O3 has one -O flag and keeps the rest in order (%d flags); "
                  "the software pixel stage compiles at -O3; --port-flag adds its flag to a port C file's command once, "
                  "changes nothing else in it, and is in the summary's words" % len(rest))


HOSTFP_SOURCE = """/* link_test hostfp: a double's arithmetic, to read which instructions do it */
double port_test_hostfp(const double *a, int n)
{
    double s = 0;
    int i;
    for (i = 0; i < n; ++i)
        s = s * 0.5 + a[i] * a[i];
    return s;
}
"""

# Keep the base 2 visible to the compiler to test whether it turns pow into exp2.
HOSTFP_POWER = """/* generated by link_test.py: a power of 2 */
double pow(double x, double y);
float power_of_two(float x) { return 0.99f * (float)pow(2.0f, -2.0f * x); }
"""


def multiplies_with(link, command, source, obj):
    """Compile source and return the instruction that multiplies its doubles: 'mulsd' (SSE2) or 'fmul' (x87).
    Any instruction in the disassembly that starts with the name counts, and 'mulsd' wins if both occur.
    Return 'neither' if there is neither, or the first compiler error if compilation fails."""
    q = link.run(command + ["-c", "-o", rel(obj), rel(source)])
    if q.returncode:
        return link.first_error(q.stderr)[2]
    text = link.run([link.find_tool("llvm-objdump") or "objdump", "-d", "--no-show-raw-insn", str(obj)]).stdout
    return next((name for name in ("mulsd", "fmul") if re.search(r"\b" + name, text)), "neither")


def multiply_faults(link, folder, target, sse, plain):
    """Checks how the compiler multiplies doubles with --host-fp's flags (sse) and with the folder's own flags (plain).
    Expects mulsd for sse and for plain if it already has a host floating-point flag.
    Otherwise plain should match clang's default for the target."""
    source = folder / "hostfp.c"
    source.write_text(HOSTFP_SOURCE)
    itself = "mulsd" if any(flag in plain for flag in link.HOST_FP_FLAGS) else \
        multiplies_with(link, ["clang", target, "-O1"], source, folder / "itself.o")
    got = [multiplies_with(link, command, source, folder / name) for command, name in ((sse, "sse.o"), (plain, "plain.o"))]
    return ["a double is multiplied by %s with the flags and by %s without (expected mulsd and %s)" % (*got, itself)] \
        if got != ["mulsd", itself] else []


def check_hostfp(link, out):
    """--host-fp: a port C command gets those of HOST_FP_FLAGS it lacks, at its end; one that names an -mfpmath of its own or
    turns SSE off stays as it is, and so does each with 'folder'. With them a double is multiplied by SSE2."""
    folder, flags = fresh(out / "hostfp"), list(link.HOST_FP_FLAGS)
    sound = plain_c_command(link, "port/sound")
    sound = [f for f in sound if f not in flags and not f.startswith("-mfpmath=")]
    cases = [("a command that names neither", sound, "sse", sound + flags),
             ("the same, 'folder'", sound, "folder", sound),
             ("a command with -msse2 alone", sound + ["-msse2"], "sse", sound + ["-msse2", "-mfpmath=sse"]),
             ("a command with an -mfpmath of its own", sound + ["-mfpmath=387"], "sse", sound + ["-mfpmath=387"]),
             ("a command that turns SSE off", sound + ["-mno-sse"], "sse", sound + ["-mno-sse"])]
    faults = [] if flags == ["-msse2", "-mfpmath=sse"] else ["HOST_FP_FLAGS is %s" % flags]
    for what, command, mode, want in cases:
        got = link.with_host_fp(command, mode)
        if got != want:
            faults.append("%s with %s: %s (expected %s)" % (what, mode, got[len(command) - 2:], want[len(command) - 2:]))
    faults += multiply_faults(link, folder, "--target=i686-linux-gnu", sound + flags, sound)
    return verdict("hostfp", faults, "%s added to a port C command that names neither (%d cases); a double is then multiplied by "
                   "mulsd, and else as the compiler does by itself" % (" ".join(flags), len(cases)))


def check_hostfp_build(link, out):
    """Check which floating-point flags the compiler gets when it builds a runtime file.
    In sse mode the command must contain all HOST_FP_FLAGS.
    In folder mode it must contain all of them only if the folder's own command does."""
    source, faults = "port/runtime/paths.c", []
    own = link.folder_c_command("port/runtime") or []
    for mode, wanted in (("sse", True), ("folder", all(flag in own for flag in link.HOST_FP_FLAGS))):
        built = build_these(link, [source], out / ("hostfp-" + mode), host_fp=mode)[0]
        if built.get("status") != "built":
            faults.append("%s: not built (%s)" % (mode, built.get("error")))
        elif all(flag in built.get("command", ()) for flag in link.HOST_FP_FLAGS) != wanted:
            faults.append("%s: the command %s the flags" % (mode, "lacks" if wanted else "has"))
    return verdict("hostfp build", faults, "%s is built with them, and with 'folder' by its folder's command" % source)


def windows_commands_of(link, mode, out):
    """Return the Windows compiler commands for the requested --host-fp mode and the commands used for comparison.
    The comparison uses the probe's compiler layer and port commands. For the runtime, it replaces warning flags with -w."""
    probe = link.load_probe()
    runtime, options, layer = probe.load_runtime_test(), options_with(link, host_fp=mode), str(out / "hostfp-layer.obj")
    return link.windows_port_c_commands(options, probe, runtime, layer), {
        "layer": list(probe.windows_runtime_command(link.link_options_for_probe(options), layer)),
        "runtime": [f for f in runtime.WINDOWS_CC if not f.startswith("-W")] + ["-w"],
        "port": list(probe.WINDOWS_PORT_CC)}


def check_hostfp_windows(link, out):
    """Check --host-fp in sse and folder modes for all three Windows compiler commands.
    The compiler layer, runtime and other port files each have their own command.
    The commands for the runtime and the other port files end with WINDOWS_C_FLAGS. The layer's command does not."""
    folder, faults, flags = fresh(out / "hostfp-windows"), [], list(link.HOST_FP_FLAGS)
    (sse, owners), (plain, _) = (windows_commands_of(link, mode, folder) for mode in ("sse", "folder"))
    for kind, own in owners.items():
        library = [] if kind == "layer" else list(link.WINDOWS_C_FLAGS)
        named = any(f.startswith(("-mfpmath=", "-mno-sse")) for f in own)
        for mode, got, want in (("sse", sse, own if named else own + [f for f in flags if f not in own]), ("folder", plain, own)):
            if got.get(kind) != want + library:
                faults.append("the %s command, %s: %s (expected %s)" % (kind, mode, got.get(kind), want + library))
    if link.run(["clang", "--target=i686-pc-windows-msvc", "-c", "-x", "c", "-o", os.devnull, os.devnull]).returncode:
        return verdict("hostfp windows", faults, "the commands alone: this clang has no Windows target")
    faults += multiply_faults(link, folder, "--target=i686-pc-windows-msvc", sse["runtime"], plain["runtime"])
    return verdict("hostfp windows", faults, "the 3 commands get the flags they lack, and with 'folder' are as their owners wrote "
                   "them; a double is multiplied by mulsd")


def check_windows_power(link, out):
    """A power of 2 written in C (HOSTFP_POWER) stays a call of pow in the Windows program at --port-opt levels 0 to 3:
    msvcrt.dll has no exp2. When llvm-nm is available, check the undefined names in the runtime and port objects."""
    folder, faults, tool = fresh(out / "windows-power"), [], link.find_tool("llvm-nm")
    if not tool:
        return passed("windows power: not looked at (no llvm-nm)")
    source, (commands, _) = folder / "power.c", windows_commands_of(link, "sse", folder)
    source.write_text(HOSTFP_POWER)
    for kind, level in itertools.product(("runtime", "port"), "0123"):
        obj = folder / ("%s-%s.obj" % (kind, level))
        q = link.run(link.with_port_opt(commands[kind], level) + ["-c", rel(source), "-o", rel(obj)])
        asked = link.run([tool, "-u", str(obj)]).stdout.split() if not q.returncode else [link.first_error(q.stderr)[2]]
        if [name for name in asked if name != "U" and name != "__fltused"] != ["_pow"]:
            faults.append("the %s command at -O%s: %s (expected _pow alone)" % (kind, level, asked))
    return verdict("windows power", faults, "a power of 2 stays a call of pow with 2 commands at 4 levels")


def check_find_tool(link, out):
    """Try the plain tool first, then versioned names newest first, through the last supported version.
    Also check that expand_files lists each file once, by its path from the tree's root."""
    folder = fresh(out / "find-tool")
    tool = "port-test-tool"
    for suffix in ("-11", "-17", "-30", ""):
        executable = folder / (tool + suffix)
        executable.touch()
        executable.chmod(0o755)
        if link.find_tool(str(folder / tool)) != str(executable):
            return failed("find tool: did not prefer %s" % executable.name)
    if link.find_tool(str(folder / "missing")) is not None:
        return failed("find tool: gave a path for an absent tool")
    if link.expand_files([str(folder / "*"), str(folder / tool)]) != sorted(rel(path) for path in folder.iterdir()):
        return failed("find tool: glob expansion lost order, repeated a path or gave an absolute path")
    return passed("find tool: plain, newest version, last version and no tool, each file listed once")


def check_status_order(link, out):
    """Check that the most important of several link failures gives the exit status. Clear that failure at each step.
    The statuses, highest priority first: 3 a port file does not compile, 4 a missing name or a wrong definition,
    6 a global not joined to its record, 7 no Windows program, 8 the Linux and Windows programs differ.
    end_status takes whether a left-out file fails the link. It returns (whether status 4's failures apply, the status)."""
    step = small_link(out, doubled_wrong=["size"], not_joined=["apart"], windows_not_made="missing", differ=["calls"])
    if link.end_status(step, True) != (True, 3):
        return failed("status order: a file left out must take priority without hiding a missing name")
    for field, status in (("doubled_wrong", 4), ("not_joined", 6), ("windows_not_made", 7), ("differ", 8)):
        if link.end_status(step, False) != (status == 4, status):
            return failed("status order: expected %d for %s" % (status, field))
        setattr(step, field, None)
    if link.end_status(step, False) != (False, 0):
        return failed("status order: a complete link failed")
    return passed("status order: 3, 4, 6, 7, 8 and success")


def check_tool_sources(link, out):
    """Check which folders supply C compilers, which port files the Windows link builds and how it selects replacements.
    It builds a C++ file in port/runtime. It leaves out a C file there that is not in the runtime's Windows list."""
    root = fresh(out / "tool-sources")
    built = ("port/a/a.c", "port/a/b.c", "port/b/test.cpp", "port/runtime/of_the_game.cpp")
    left_out = ("port/runtime/backend.c", "port/skip/a_test.c", "port/skip/a_test_helper.c")
    made_files(root, *built, *left_out)
    windows = link.WindowsFiles.__new__(link.WindowsFiles)
    windows.out, windows.args = root, options_with(link)
    windows.runtime = SimpleNamespace(WINDOWS_RUNTIME=[])
    windows.command, windows.c_commands = ["c++"], {"port": ["cc"]}
    windows.scratch, windows.not_built = {"port/a/b.c": "form.c"}, {}
    with link.replaced(ROOT=root, folder_c_command=lambda folder: ["cc"]):
        compilers = link.port_c_compilers(windows.args)
        jobs = windows.port_jobs()
        if plain_c_command(link, "port/a", ["other"]) != ["cc"]:
            return failed("tool sources: ignored the folder's C command")
    with link.replaced(folder_c_command=lambda folder: None):
        if plain_c_command(link, "port/a", ["other"]) != ["other"] + link.PORT_C_FLAGS:
            return failed("tool sources: ignored the chosen C compiler")
    # Even a rejected unit must still be visible to the next scan after the build records its count.
    unit = root / "keep" / "example.cpp"
    unit.parent.mkdir()
    unit.touch()
    windows.link, windows.game, windows.tools = SimpleNamespace(out=root), [], {"nm": "nm"}
    windows.put_units_in({unit: (unit.with_suffix(".obj"), False)})
    if windows.units_used != 0 or windows.unit_sources() != [unit]:
        return failed("tool sources: the count or source list changed after refusing an inline unit")
    shutil.rmtree(root)
    if compilers != {"cc": ["port/a", "port/runtime"]} or [job[0] for job in jobs] != list(built) or \
            jobs[1][2][-6:-2] != ["-iquote", "port/a", "-c", "form.c"]:
        return failed("tool sources: %s, %s" % (compilers, jobs))
    for nm, want in ((None, ""), ("", ""), ("made-up-nm", "made-up-nm"), ("nm", shutil.which("nm") or "nm")):
        tools = link.Tools()
        probe = SimpleNamespace(nm_tool=lambda: nm, windows_dll_dir=lambda args: "")
        link.add_windows_tools(tools, windows.args, probe)
        if next(path for name, path, *_ in tools.rows if name == "llvm-nm") != want:
            return failed("tool sources: wrong nm path for %r" % nm)
    return passed("tool sources: C folders, Windows sources, replacement includes and the tool for names")


def check_windows_order(link, out):
    """Keep the link order when a C file needs fallback headers or a reused object has a different description."""
    files = link.WindowsFiles.__new__(link.WindowsFiles)
    files.args = options_with(link, jobs=1)
    files.out = fresh(out / "windows-order")
    files.runtime = SimpleNamespace(WINDOWS_START="entry.c", WINDOWS_START_LIBRARY={"z": "z.c", "a": "port/other/a.c"})
    starts = list(files.start_sources())
    if starts != [("start", "port/runtime/entry.c"), ("a", "port/other/a.c"), ("z", "port/runtime/z.c")]:
        return failed("windows order: startup sources %s" % starts)
    files.how, files.source_of = {}, {}
    files.port_jobs = lambda: [(name, files.out / (name + ".obj"), [], kind) for name, kind in (
        ("cpp", link.CPP), ("z", link.PORT), ("a", link.PORT), ("layer", link.LAYER), ("runtime", link.RUNTIME))]
    files.keep_port_file = lambda job: (job[0], job[1], "kept", None) if job[0] == "z" else None
    files.compile_port_file = lambda job: (job[0], job[1], "fallback" if job[0] == "a" else job[3], None)
    files.list_port_files = lambda: None
    files.compile_port()
    if [file for file, _ in files.port] != ["runtime", "layer", "a", "z", "cpp"] or files.how["a"] != "fallback":
        return failed("windows order: %s, %s" % (files.port, files.how))
    return passed("windows order: startup sources, build categories and object names")


def check_windows_headers(link, out):
    """Only the fallback command adds the stand-in include path, before the replacement's quoted includes."""
    files = link.WindowsFiles.__new__(link.WindowsFiles)
    files.out = out
    files.args = options_with(link, port_opt="2", define=["CHECK=1"], online_native=True)
    files.runtime = SimpleNamespace(WINDOWS_RUNTIME=["runtime.c"])
    files.probe = SimpleNamespace(WINDOWS_HOST_HEADERS="headers")
    files.command, files.c_commands = ["c++"], {"port": ["cc", "-O1"], "runtime": ["runtime-cc"]}
    source = "port/online/net.c"
    files.scratch = {source: "replacement.c"}
    with link.replaced(port_link_files=lambda: [source, "port/runtime/runtime.c", "port/a/b.cpp"]):
        job, runtime, cpp = files.port_jobs()
    flags = ["cc", "-O2", "-DCHECK=1", link.ONLINE_NATIVE_DEFINE]
    tail = ["-iquote", "port/online", "-c", "replacement.c", "-o", str(job[1])]
    if job[2] != flags + tail or files.with_stand_in_headers(job) != flags + ["-Iheaders"] + tail:
        return failed("windows headers: %s, %s" % (job[2], files.with_stand_in_headers(job)))
    if any(files.with_stand_in_headers(other) is not None for other in (runtime, cpp)):
        return failed("windows headers: retried the runtime or C++")
    return passed("windows headers: fallback flags and source replacements in order")


def check_left_out_rows(link, out):
    """Combine both links' rules and a failed Windows compile in one report, with the failure first."""
    folder = fresh(out / "left-out-rows")
    step = small_link(folder)
    windows = link.WindowsFiles.__new__(link.WindowsFiles)
    windows.out, windows.link, windows.how, windows.scratch = folder, step, {}, {}
    windows.runtime = SimpleNamespace(WINDOWS_START="entry.c", WINDOWS_START_LIBRARY={})
    windows.not_built = {"skip.c": "excluded", "bad.c": "does not compile"}
    windows.failed = {"bad.c": ("bad.c:2", "expected '('")}
    with link.replaced(files_left_out_by_rule=lambda used=(): [("test.c", link.LEFT_OUT_TEST)]):
        link.note_left_out(step)
        windows.list_port_files()
    if not link.say_left_out(step):
        return failed("left out rows: the failed Windows compile was ignored")
    lines = (folder / "port-left-out.tsv").read_text().splitlines()[1:]
    if [line.split("\t")[:2] for line in lines] != [["windows", "bad.c"], ["linux", "test.c"],
                                                     ["windows", "skip.c"], ["windows", "test.c"]] or \
            any(not line.endswith("\tno\t\t\t") for line in lines[1:]):
        return failed("left out rows: %s" % lines)
    return passed("left out rows: Linux and Windows omissions, failure first and empty diagnostics for rules")
