"""port/window/demo_run_test.py: demo.py around a run, with stand-ins for the link and the game: how a run ended, whether the
window opens, the Windows program's run, the folder for a Windows PC, the kept drives, and the ways out."""

import fcntl
import functools
import json
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import time

from test_tools import environment, OUT, PLAY_LOG_WORDS, ROOT, run, STATE_SETTING, WINDOW


def said_line(p, start):
    """the first line of a program's words that begins so"""
    return next((line for line in p.stdout.splitlines() if line.startswith(start)), "")


# demo.py's word on how a run ended is tested with made-up reports in the
# words port/link.py writes (run.txt's first line: the run's notes with
# "; " between them), and end to end with a stand-in for the link in a
# made-up tree: it writes a run's log and report under the tag it is given
# (PORT_WINDOW_TEST_LINK=fault), or nothing at all (a link that failed
# before its run)
DEMO_END_FAULT = "the run stopped at signal 11 in void __cdecl made_up_step(void)+0x63 (src/made_up.cpp): a read at " \
                 "address 0x0 (through a null pointer)"
DEMO_END_HEAD = "image-run.elf linked, 1 bytes; stand-ins for 0 missing functions; 0 missing globals given " \
                "zero-filled stand-ins (globals.tsv), 0 left at address 0; "
DEMO_END_LOADER = "Physics library start-up values were not found. Set HALO2_PORT_XBE."
DEMO_END_LINK = """import os, pathlib, sys
tag = sys.argv[sys.argv.index("--tag") + 1]
out = pathlib.Path("build") / "port" / tag
if os.environ.get("PORT_WINDOW_TEST_LINK") == "fault":
    out.mkdir(parents=True, exist_ok=True)
    (out / "run.log").write_text(%r)
    (out / "run.txt").write_text(%r)
    sys.exit(0)
sys.exit(3)
"""
DEMO_END_TAIL = "; no missing global is at address 0 in this image; code addresses on the stack: made_up_caller+0x47"


def demo_end_notes(demo):
    """how a run ended, from the link's report: every kind of end, and reports that tell of none"""
    checks = []
    notes = {
        "a fault": (DEMO_END_HEAD + DEMO_END_FAULT + DEMO_END_TAIL + "\nsignal\t11\tmade_up_step\n", DEMO_END_FAULT),
        "a signal": (DEMO_END_HEAD + "the run ended by signal 2 (run.log); what it reached (progress.tsv): frames "
                     "presented 264", "the run ended by signal 2 (run.log)"),
        "Ctrl+C": (DEMO_END_HEAD + "the run was interrupted (Ctrl+C) after 91 s: at the interrupt it was in 0x1 "
                   "(outside the image's code); the main thread was waiting",
                   "the run was interrupted (Ctrl+C) after 91 s"),
        "the time limit": (DEMO_END_HEAD + "the run was still going after 5 s: at the time limit it was in 0x1 "
                           "(outside the image's code); 9 threads (run.txt)", "the run was still going after 5 s"),
        "the time limit with no place": (DEMO_END_HEAD + "the run was still going after 5 s (stopped; run.log); "
                                         "the run-time's own end", "the run was still going after 5 s"),
        "an exit": (DEMO_END_HEAD + "the run ended with exit 0 (run.log)", "the run ended with exit 0 (run.log)"),
        "a missing function": (DEMO_END_HEAD + "the run stopped at the first missing function: made_up (platform), "
                               "called from made_up_caller+0x47",
                               "the run stopped at the first missing function: made_up (platform), called from "
                               "made_up_caller+0x47"),
        "the Windows program": ("status\t5\tstill going after 300 s (the start-up ended it)\t304.2 s\t\ndesktop\tx\n",
                                "the Windows program ended with status 5: still going after 300 s (the start-up "
                                "ended it)"),
        # the link's own row of it: read before
        # the first line's notes, whole, whatever the first line says
        "the ended row": (DEMO_END_HEAD + "stand-ins asked\nthread\t1 (main)\tx\t\t\nended\tfault\t" +
                          DEMO_END_FAULT + "\t\t\n", DEMO_END_FAULT),
        "the ended row's whole note": (DEMO_END_HEAD + "the run ended by signal 6 (run.log); the port runtime "
                                       "refused made_up\nended\tsignal\tthe run ended by signal 6 (run.log); "
                                       "the port runtime refused made_up of 0x1, called from made_up_caller+0x47\t\t\n",
                                       "the run ended by signal 6 (run.log); the port runtime refused made_up of 0x1, "
                                       "called from made_up_caller+0x47"),
        "the time limit and its end row": (DEMO_END_HEAD + "the run was still going after 5 s: at the time limit it "
                                           "was in 0x1 (outside the image's code)\nend\ttime limit\tthen it ended "
                                           "through exit with the exit-time functions (exit 5, 1.1 s after the "
                                           "signal)\t\t\nended\ttime limit\tthe run was still going after 5 s: at "
                                           "the time limit it was in 0x1 (outside the image's code); then it ended "
                                           "through exit\t\t\n",
                                           "the run was still going after 5 s; then it ended through exit with the "
                                           "exit-time functions (exit 5, 1.1 s after the signal)"),
        "the time limit, its ended row first": (DEMO_END_HEAD + "the run was still going after 5 s (stopped; "
                                                "run.log)\nended\ttime limit\tthe run was still going after 5 s "
                                                "(stopped; run.log); then the handler ended it at once\t\t\nend\t"
                                                "time limit\tthen the handler ended it at once, with no exit-time "
                                                "function (exit 3)\t\t\n",
                                                "the run was still going after 5 s; then the handler ended it at once, "
                                                "with no exit-time function (exit 3)"),
        "an empty ended row": (DEMO_END_HEAD + "the run ended with exit 0 (run.log)\nended\texit\t\t\t\n",
                               "the run ended with exit 0 (run.log)"),
        "no run": (DEMO_END_HEAD + "not run", None),
        "nothing": ("", None),
        # only the first line's notes say it: a later row that quotes one does not
        "a later row": ("image-run.elf linked, 1 bytes\nsignal\t11\t" + DEMO_END_FAULT + "\n", None),
        # the first line is the link's notes, never a row
        "a first line made like the row": ("ended\tfault\t" + DEMO_END_FAULT + "\t\t\n", None),
        # a note that only holds the words is not the run's end
        "words inside a note": (DEMO_END_HEAD + "stand-ins asked; where the run stopped at signal 11 is not said", None),
    }
    wrong = [name for name, (text, want) in notes.items() if demo.run_end(text) != want]
    checks.append(("PASS" if not wrong else "FAIL", "demo",
                   "how a run ended, from the link's report: its ended row, whole, before the first line's own "
                   "note (an empty one passed over), for %d kinds of end (%s), a time limit's and an interrupt's "
                   "cut before where the game was with the end row's words after it, the Windows program's status "
                   "row, and none where the report does not say%s" % (
                       sum(1 for _, want in notes.values() if want), ", ".join(
                           name for name, (_, want) in notes.items() if want),
                       "; wrong: " + ", ".join(wrong) if wrong else "")))
    return checks


def demo_end_words(demo):
    """what demo.py adds to the link's note from the run's log: stop 9's hint, the window's close, the time limit"""
    checks = []
    closed = "port window: the window was closed; the program ends as at Ctrl+C (the interrupt signal)"
    with_loader = demo.run_end_lines(DEMO_END_FAULT, "port link: x\n%s\nport window: y\n" % DEMO_END_LOADER)
    alone = demo.run_end_lines(DEMO_END_FAULT, "port window: y\n")
    abort = demo.run_end_lines("the run stopped at signal 6 in made_up: the run stopped itself (abort, signal 6)",
                               DEMO_END_LOADER)
    missing = demo.run_end_lines("the run stopped at the first missing function: made_up (platform)", DEMO_END_LOADER)
    by_close = demo.run_end_lines("the run ended by signal 2 (run.log)", closed + "\n")
    by_signal = demo.run_end_lines("the run ended by signal 2 (run.log)", "port window: y\n")
    other_signal = demo.run_end_lines("the run ended by signal 15 (run.log)", closed + "\n")
    limit = demo.run_end_lines("the run was still going after 5 s", closed + "\n" + DEMO_END_LOADER)
    interrupt = demo.run_end_lines("the run was interrupted (Ctrl+C) after 91 s", DEMO_END_LOADER)
    checks.append(("PASS" if len(with_loader) == 2 and with_loader[0] == DEMO_END_FAULT and
                   "stop 9" in with_loader[1] and "--xbe" in with_loader[1] and
                   alone == [DEMO_END_FAULT] and len(abort) == 1 and len(missing) == 1 and
                   len(by_close) == 2 and "the window was closed" in by_close[1] and len(by_signal) == 1 and
                   len(other_signal) == 1 and len(limit) == 2 and "--seconds" in limit[1] and
                   interrupt == ["the run was interrupted (Ctrl+C) after 91 s"] and
                   demo.run_end_lines(None, DEMO_END_LOADER) == [] else "FAIL", "demo",
                   "what demo.py adds to the link's note: after a memory fault in a run whose loader found no "
                   "start-up values, stop 9 and --xbe (not without the loader's line, not after an abort or a "
                   "missing function); after the interrupt signal in a run whose window was closed, the close (not "
                   "without the window's line, not after another signal); at the time limit, --seconds; nothing "
                   "after Ctrl+C, and nothing where the report does not say how the run ended"))
    return checks


def demo_end_reports(demo):
    """the reports it reads: the run's, and the Windows program's, each only when written since the run began"""
    checks = []
    out = OUT / "demo-reports"
    shutil.rmtree(out, ignore_errors=True)
    (out / "windows").mkdir(parents=True)
    began = time.time()
    for report in (out / "run.txt", out / "windows" / "run.txt"):
        report.write_text("x\n")
        os.utime(report, (began + 1, began + 1))
    both = demo.run_reports(out, began)
    os.utime(out / "run.txt", (began - 100, began - 100))
    windows_only = demo.run_reports(out, began)
    (out / "windows" / "run.txt").unlink()
    neither = demo.run_reports(out, began)
    shutil.rmtree(out)
    checks.append(("PASS" if both == [out / "run.txt", out / "windows" / "run.txt"] and
                   windows_only == [out / "windows" / "run.txt"] and neither == [] else "FAIL", "demo",
                   "demo.py reads the run's end from the link's report and the Windows program's, each only when "
                   "written since the run began"))
    return checks


def demo_end_run(log, env, data, fake):
    """end to end: the made-up tree's device calls the window, its link is the stand-in; first a run that ends in a
    fault with no start-up values, then a link that fails before any run (the first run's files are then old ones)"""
    checks = []
    (fake / "port" / "graphics" / "graphics_target.c").write_text(
        "void port_target_present(void)\n{\n\tport_window_present(0, 0, 0, 0, 0);\n}\n")
    stand = "port link: stand-in: g_484b38 points at a zero-filled record of 64 bytes (stop 8: the physics solver's " \
            "scratch block)"
    run_log = "\n".join(["port window: 640 x 480 (scale 1), video driver dummy", stand, DEMO_END_LOADER,
                         "port window: 100 frames shown"]) + "\n"
    (fake / "port" / "link.py").write_text(DEMO_END_LINK % (run_log, DEMO_END_HEAD + DEMO_END_FAULT + DEMO_END_TAIL + "\n"))
    command = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "1",
               "--tag", "made-up"]
    said = {}
    for mode in ("fault", "none"):
        p = subprocess.run(command, cwd=fake, capture_output=True, text=True, errors="replace",
                           env=dict(env, PORT_WINDOW_TEST_LINK=mode))
        log.append("$ (in %s, the stand-in link: %s) %s\n%s%s" % (fake, mode, " ".join(command), p.stdout, p.stderr))
        said[mode] = (p.returncode, p.stdout.splitlines())
        time.sleep(0.05)
    status, lines = said["fault"]
    head = "how the run ended (the link's report, %s):" % (fake / "build" / "port" / "made-up" / "run.txt")
    at = lines.index(head) if head in lines else -1
    level = lines.index("the first level's lines in the run's log:") if \
        "the first level's lines in the run's log:" in lines else -1
    status_none, lines_none = said["none"]
    checks.append(("PASS" if status == 0 and 0 <= level < at == len(lines) - 3 and
                   lines[at + 1] == "  " + DEMO_END_FAULT and "stop 9" in lines[at + 2] and "--xbe" in lines[at + 2] and
                   lines[at + 2].startswith("  ") and
                   status_none == 3 and not any("how the run ended" in line or "the window's own lines" in line
                                                for line in lines_none) else "FAIL", "demo",
                   "after a run that stops in a fault with no start-up values (a stand-in link in a made-up tree) "
                   "demo.py's last three lines say how it ended: the link's note, then stop 9 and --xbe; after a "
                   "link that fails before any run (status %d passed on) it says nothing of an older run's end" %
                   status_none))
    return checks


def demo_end(log, demo, env, data, fake):
    """after a run demo.py says how it ended, last of all: the link's own note of it, and what the run's log adds.
    fake: a made-up tree"""
    return demo_end_notes(demo) + demo_end_words(demo) + demo_end_reports(demo) + demo_end_run(log, env, data, fake)


# whether the window opens (README.md, "Whether the window
# opened"): the window library's name and setting (window_library.c), and a
# stand-in for the link in a made-up tree that starts a "game" (a copy of
# the system's sleep program, with the interrupt ignored, as port/link.py
# does) and writes the window's state file as the
# game's window would at its first frame: "none" (the game would go on 30 s
# with nothing to see), "open" (the game ends by itself after a second) or
# "partial" (a line with no end yet: not taken). At an interrupt the link
# ends the game and writes its report
WINDOW_LIBRARY_NAME = "libSDL2-2.0.so.0"
WINDOW_LIBRARY_SETTING = "HALO2_PORT_WINDOW_LIBRARY"
DEMO_STATE_LINK = '''import os, pathlib, shutil, signal, subprocess, sys
tag = sys.argv[sys.argv.index("--tag") + 1]
out = pathlib.Path("build") / "port" / tag
out.mkdir(parents=True, exist_ok=True)
shutil.copy(os.environ["PORT_WINDOW_TEST_SLEEP"], str(out / "game"))
mode, words = os.environ["PORT_WINDOW_TEST_STATE"], os.environ["PORT_WINDOW_TEST_WORDS"]
before = signal.signal(signal.SIGINT, signal.SIG_IGN)
game = subprocess.Popen([str(out / "game"), "30" if mode == "none" else "1"])
signal.signal(signal.SIGINT, before)
with open(os.environ["HALO2_PORT_WINDOW_STATE_FILE"], "w") as f:
    f.write({"none": "none: %s\\n", "open": "open: %s\\n", "partial": "none: %s"}[mode] % words)
try:
    game.wait()
    note = "the run ended with exit 0 (run.log)"
except KeyboardInterrupt:
    game.send_signal(signal.SIGTERM)
    game.wait()
    note = "the run was interrupted (Ctrl+C) after 1 s (stopped; run.log)"
(out / "run.log").write_text("port window: %s\\n" % ("no window (%s); the run goes on without one" % words
                                                      if mode != "open" else words))
(out / "run.txt").write_text(note + "\\n")
sys.exit(0)
'''
DEMO_STATE_NONE = "the window library %s is not there" % WINDOW_LIBRARY_NAME
DEMO_STATE_OPEN = "640 x 480 (scale 1), the window library 2.30.0, video driver dummy; keyboard and mouse map " \
                  "\"default\" (34 bindings) as a gamepad in port 0"


def made_up_elf(path, bits, machine):
    """a made-up library file: an ELF header's first 20 bytes and padding,
    of the class bits gives (32 or 64), little-endian, and the machine's
    number (3 x86, 62 x86-64, 40 ARM)"""
    path.parent.mkdir(parents=True, exist_ok=True)
    head = b"\x7fELF" + bytes([1 if bits == 32 else 2, 1, 1]) + bytes(9) + (3).to_bytes(2, "little") + \
        machine.to_bytes(2, "little")
    path.write_bytes(head + bytes(44))


def demo_library_files(base):
    """made-up files by the window library's name, one folder for each kind: 32-bit, 64-bit, another machine's, a text,
    a link to the 64-bit one, and none"""
    name = WINDOW_LIBRARY_NAME
    d32, d64, darm, dtext, dlink, dnone = (base / n for n in ("lib32", "lib64", "libarm", "libtext", "liblink",
                                                             "libnone"))
    made_up_elf(d32 / name, 32, 3)
    made_up_elf(d32 / "libother.so.1", 32, 3)
    made_up_elf(d64 / name, 64, 62)
    made_up_elf(darm / name, 32, 40)
    dtext.mkdir(parents=True, exist_ok=True)
    (dtext / name).write_text("INPUT(libSDL2.so)\n")
    dlink.mkdir(parents=True, exist_ok=True)
    if not (dlink / name).exists():
        os.symlink(str(d64 / name), str(dlink / name))
    dnone.mkdir(parents=True, exist_ok=True)
    return d32, d64, darm, dtext, dlink, dnone


def demo_library_found(demo, d32, d64, darm, dtext, dlink, dnone):
    """the window library's 32-bit form looked for as the system's loader would, among made-up files, so that this
    reads the same on any host"""
    checks = []
    name = WINDOW_LIBRARY_NAME
    kinds = [demo.elf_kind(str(p)) for p in (d32 / name, d64 / name, darm / name, dtext / name, dnone / name)]
    checks.append(("PASS" if kinds == [demo.ELF_32_X86, demo.ELF_64_X86, demo.ELF_OTHER, None, None] else "FAIL",
                   "demo", "demo.py reads a library file's kind from its ELF header: 32-bit x86, 64-bit x86, "
                   "another machine's, and none for a text file or no file (%s)" % kinds))
    plain = {}
    cases = [
        ("the 32-bit file after a 64-bit one in the folders", plain, [], [d64, d32], str(d32 / name), None),
        ("the loader's cache first", plain, [str(d32 / name)], [d64], str(d32 / name), None),
        ("LD_LIBRARY_PATH first", {"LD_LIBRARY_PATH": "%s:%s" % (dnone, d32)}, [str(d64 / name)], [], str(d32 / name),
         None),
        ("only the 64-bit form, named with its path", plain, [str(d64 / name)], [dtext, dlink, d64], None,
         "on this host only in another form (64-bit x86: %s)" % (d64 / name)),
        ("only another machine's", plain, [], [darm], None, "another machine's: %s" % (darm / name)),
        ("none", plain, [], [dnone, dtext], None, "the window library %s is not on this host" % name),
        ("the setting names a 32-bit file", {WINDOW_LIBRARY_SETTING: str(d32 / name)}, [], [], str(d32 / name), None),
        ("the setting names a 64-bit file", {WINDOW_LIBRARY_SETTING: str(d64 / name)}, [], [d32], None,
         "is a 64-bit x86 library"),
        ("the setting names no file", {WINDOW_LIBRARY_SETTING: str(dnone / name)}, [], [d32], None,
         "is not there or is not a library"),
        ("the setting names another name, searched", {WINDOW_LIBRARY_SETTING: "libother.so.1"}, [], [d64, d32],
         str(d32 / "libother.so.1"), None),
        ("the setting asks for Windows's own calls", {WINDOW_LIBRARY_SETTING: "system"}, [], [d32], None,
         "which the Linux image does not have"),
    ]
    wrong = []
    for label, environment, cache, dirs, want, why in cases:
        found, said = demo.window_library(environment, cache=cache, dirs=[str(d) for d in dirs])
        if found != want or (why is None) != (said is None) or (why and why not in said):
            wrong.append("%s: %s, %s" % (label, found, said))
    checks.append(("PASS" if not wrong else "FAIL", "demo",
                   "demo.py finds the window library's 32-bit form as the system's loader would (LD_LIBRARY_PATH, "
                   "the loader's cache, the 32-bit folders; or HALO2_PORT_WINDOW_LIBRARY's file or name), passes "
                   "over a 64-bit one, another machine's and a text file, names a 64-bit one only once when a "
                   "link leads to it, and says why when there is none: %d cases%s" % (
                       len(cases), (" (wrong: " + "; ".join(wrong) + ")") if wrong else "")))
    listed = demo.loader_cache(name)
    checks.append(("PASS" if all(path.endswith("/" + name) for path in listed) else "FAIL", "demo",
                   "the loader's cache as ldconfig lists it on this host: %d files for %s (%s)" % (
                       len(listed), name, ", ".join("%s %s" % (p, demo.elf_kind(p)) for p in listed) or "none")))
    return checks


def demo_state_words(demo, base):
    """the window's state file, and what a player is told for each reason a window did not open"""
    checks = []
    state = base / "state.txt"
    read = []
    for text in ("none: %s\n" % DEMO_STATE_NONE, "open: %s\n" % DEMO_STATE_OPEN, "none: half a line", "maybe: x\n"):
        state.write_text(text)
        read.append(demo.window_state(state))
    state.unlink()
    read.append(demo.window_state(state))
    checks.append(("PASS" if read == [{"kind": "none", "words": DEMO_STATE_NONE},
                                      {"kind": "open", "words": DEMO_STATE_OPEN}, None, None, None] else "FAIL",
                   "demo", "demo.py reads the window's state file: \"none: \" or \"open: \" and the words, only once "
                   "the line is whole; another word, or no file, is nothing yet"))
    advice = [demo.no_window_advice(words) for words in (
        DEMO_STATE_NONE, "the window library %s lacks a call the window needs" % WINDOW_LIBRARY_NAME,
        "no display: the window library could not start its video (made up)",
        "the window library could not open a window (made up)", "made up")]
    checks.append(("PASS" if any("libsdl2-2.0-0:i386" in line for line in advice[0]) and advice[0] == advice[1] and any("desktop session" in line for line in advice[2]) and
                   any("its own words" in line for line in advice[3]) and advice[4] == [] else "FAIL", "demo",
                   "demo.py's word to a player on a window that did not open: what to install for a library that "
                   "is not there or lacks a call, a desktop session's terminal for no display, the library's own "
                   "words for a refused window, nothing for other words"))
    return checks


def demo_library_dry_run(log, demo, env, data, wrong):
    """the dry run's word on the library, in this tree: the file demo.py's search finds here, or none, and the window's
    state file; then with the setting naming WRONG, a 64-bit one"""
    checks = []
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    host = dict(env)
    host.pop(WINDOW_LIBRARY_SETTING, None)
    found, why = demo.window_library(host)
    p = run(dry, log, env=host)
    lines = p.stdout.splitlines()
    said = next((line for line in lines if line.startswith("  the window library: ")), "")
    state_path = ROOT / "build" / "port" / demo.TAG / demo.WINDOW_STATE_FILE
    checks.append(("PASS" if p.returncode == 0 and (
        said == "  the window library: %s (32-bit x86), loaded by the game at its first frame" % found if found else
        said == "  the window library: none found (%s): a run stops here, before the build" % why) and
        "  %s=%s" % (STATE_SETTING, state_path) in lines and
        any(line.startswith("  the window's state: written by the game at its first frame to %s" % state_path)
            for line in lines) else "FAIL", "demo",
                   "demo.py's dry run names the window library it found on this host (%s) and the window's state "
                   "file it would read while the run goes" % (found or "none: " + why)))
    p = run(dry, log, env=dict(env, **{WINDOW_LIBRARY_SETTING: str(wrong)}))
    checks.append(("PASS" if p.returncode == 0 and any(
        line.startswith("  the window library: none found (the file %s names, %s, is a 64-bit x86 library" %
                        (WINDOW_LIBRARY_SETTING, wrong)) and line.endswith("a run stops here, before the build")
        for line in p.stdout.splitlines()) else "FAIL", "demo",
                   "demo.py's dry run without the library's 32-bit form says a run would stop there (exit 0)"))
    return checks


def demo_without_library(log, env, data, fake, missing):
    """a run without the library: refused before anything is built or started. missing: a library's file that is not there"""
    checks = []
    fresh = "no-library-%d" % os.getpid()
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds",
                        "1", "--tag", fresh], cwd=fake, capture_output=True, text=True, errors="replace",
                       env=dict(env, **{WINDOW_LIBRARY_SETTING: str(missing)}))
    log.append("$ (in %s) demo.py --data ... --driver dummy --tag %s, %s=%s\n%s%s" % (
        fake, fresh, WINDOW_LIBRARY_SETTING, missing, p.stdout, p.stderr))
    checks.append(("PASS" if p.returncode == 2 and not p.stdout and "nothing was built or started" in p.stderr and
                   "libsdl2-2.0-0:i386" in p.stderr and not (fake / "build" / "port" / fresh).exists() else "FAIL",
                   "demo", "demo.py without the window library's 32-bit form refuses to run (exit %d), before the "
                   "link starts, and says what to install" % p.returncode))
    return checks


def demo_state_runs(log, demo, env, data, fake):
    """the state file read at once while the run goes, with stand-ins for the link and the game: a window that could not
    open ends the run as Ctrl+C does, with why and what to do last of all and status 4; an open one is said and the run
    goes on; a line not yet whole is not taken"""
    checks = []
    sleeper = shutil.which("sleep")
    if not sleeper:
        return [("FAIL", "demo", "the window's state while the run goes: no sleep program on this host to "
                                          "stand in for the game")]
    (fake / "port" / "link.py").write_text(DEMO_STATE_LINK)
    said = {}
    for mode, words in (("none", DEMO_STATE_NONE), ("open", DEMO_STATE_OPEN), ("partial", DEMO_STATE_NONE)):
        tag = "state-%s" % mode
        command = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "1",
                   "--tag", tag]
        began = time.time()
        p = subprocess.run(command, cwd=fake, capture_output=True, text=True, errors="replace", timeout=120,
                           env=dict(env, PORT_WINDOW_TEST_SLEEP=sleeper, PORT_WINDOW_TEST_STATE=mode,
                                    PORT_WINDOW_TEST_WORDS=words))
        log.append("$ (in %s, the stand-in link: %s) %s\n%s%s" % (fake, mode, " ".join(command), p.stdout, p.stderr))
        report = fake / "build" / "port" / tag / "run.txt"
        said[mode] = (p.returncode, p.stdout.splitlines(), time.time() - began,
                      report.read_text() if report.exists() else "")
    status, lines, took, report = said["none"]
    ended = "demo.py: ended the run, as at Ctrl+C, because the window could not open: " + DEMO_STATE_NONE
    at = lines.index(ended) if ended in lines else -1
    checks.append(("PASS" if status == 4 and took < 20 and
                   "demo.py: the window could not open (%s); ending the run, which would go on with nothing to see"
                   % DEMO_STATE_NONE in lines and any("the interrupt goes to the link" in line for line in lines) and
                   report.startswith("the run was interrupted") and 0 <= at and
                   lines[at + 1:] == demo.no_window_advice(DEMO_STATE_NONE) else "FAIL", "demo",
                   "a run whose window could not open (the stand-in game's state file): demo.py says so at once, "
                   "ends the run as Ctrl+C does (the link's report: interrupted; %.1f s of the game's 30), and last "
                   "of all says why with what to install; status %s" % (took, status)))
    status, lines, took, report = said["open"]
    checks.append(("PASS" if status == 0 and "demo.py: the window is open: " + DEMO_STATE_OPEN in lines and
                   not any(line.startswith("demo.py: ") and ("ending the run" in line or "could not open" in line)
                           for line in lines) and
                   report.startswith("the run ended with exit 0") else "FAIL", "demo",
                   "a run whose window opened: demo.py prints the window's opening line at once and the run goes on "
                   "to its own end (status %s)" % status))
    status, lines, took, report = said["partial"]
    checks.append(("PASS" if status == 0 and not any(line.startswith("demo.py: the window") for line in lines) and
                   report.startswith("the run ended with exit 0") else "FAIL", "demo",
                   "a state file whose line has no end yet is not taken: the run goes on (status %s)" % status))
    return checks


def demo_window_opens(log, demo, env, data, fake):
    """demo.py on whether the window opens, before the build and while the run goes. fake: the made-up tree, whose graphics
    device calls the window"""
    base = OUT / "demo-library-cases"
    d32, d64, darm, dtext, dlink, dnone = demo_library_files(base)
    checks = demo_library_found(demo, d32, d64, darm, dtext, dlink, dnone) + demo_state_words(demo, base)
    checks += demo_library_dry_run(log, demo, env, data, d64 / WINDOW_LIBRARY_NAME)
    checks += demo_without_library(log, env, data, fake, dnone / WINDOW_LIBRARY_NAME)
    checks += demo_state_runs(log, demo, env, data, fake)
    shutil.rmtree(base, ignore_errors=True)
    return checks


# the Windows program's run (the link's --windows-run after --).
# A stand-in for the link in a made-up tree goes through the programs its
# options name in the link's order, the Windows one first: for each it
# writes the window's state (a program named by PORT_WINDOW_TEST_SILENT
# writes none), and after the Windows one its report. With
# PORT_WINDOW_TEST_HOLD the Windows program goes on until the interrupt
# comes: a child of the link's that maps a file of the image's name in the
# link's windows/ folder, as a Wine process maps the program it runs
DEMO_WINDOWS_LINK = '''import os, pathlib, signal, subprocess, sys, time
args = sys.argv[1:]
out = pathlib.Path("build") / "port" / args[args.index("--tag") + 1]
(out / "windows").mkdir(parents=True, exist_ok=True)
state = pathlib.Path(os.environ["HALO2_PORT_WINDOW_STATE_FILE"])
silent = os.environ.get("PORT_WINDOW_TEST_SILENT", "")
image = out / "windows" / "image-run-msvcrt.exe"
image.write_bytes(bytes(4096))
root = args[args.index("--port-root") + 1] if "--port-root" in args else str(out / "windows" / "run" / "root")
for name in ("windows", "linux"):
    if ("--windows-run" if name == "windows" else "--run") not in args:
        continue
    if name == "windows" and os.environ.get("PORT_WINDOW_TEST_HOLD"):
        game = subprocess.Popen([sys.executable, "-c", os.environ["PORT_WINDOW_TEST_GAME"], str(image)],
                                stdout=subprocess.PIPE)
        game.stdout.readline()
    if name != silent:
        state.write_text("%s: %s's words\\n" % (os.environ.get("PORT_WINDOW_TEST_STATE", "open"), name))
    began = time.time()
    while state.exists() and "--run" in args and time.time() - began < 3:
        time.sleep(0.05)
    if name == "windows":
        if os.environ.get("PORT_WINDOW_TEST_HOLD"):
            try:
                game.wait(30)
                got = "no interrupt"
            except KeyboardInterrupt:
                got = "the interrupt; the program ended with %d" % game.wait(30)
            (out / "windows" / "run.txt").write_text("status\\t0\\t%s\\n" % got)
            break
        (out / "windows" / "run.txt").write_text("status\\t124\\tstill going after 1 s\\n")
        time.sleep(0.5)
sys.exit(0)
'''

# the program that maps the image's file: it says when it does, and ends
# with 7 at the interrupt
DEMO_WINDOWS_GAME = '''import mmap, signal, sys, time
signal.signal(signal.SIGINT, lambda number, frame: sys.exit(7))
with open(sys.argv[1], "rb") as f:
    held = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
print("mapped", flush=True)
time.sleep(30)
'''


def demo_windows_dry_run(log, demo, env, data):
    """what the dry run says runs, and what it hands the link"""
    checks = []
    kept = ROOT / "build" / "port" / "window-drives"
    state_path = ROOT / "build" / "port" / demo.TAG / demo.WINDOW_STATE_FILE
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    without = dict(env, **{WINDOW_LIBRARY_SETTING: str(OUT / "demo-no-such-library.so")})
    alone = run(dry + ["--", "--windows", "--windows-run", "45"], log, env=without)
    both = run(dry + ["--seconds", "5", "--", "--windows", "--windows-run=45"], log, env=env)
    plain = run(dry, log, env=env)
    lines, command = alone.stdout.splitlines(), {}
    for label, p in (("alone", alone), ("both", both), ("plain", plain)):
        command[label] = next((line for line in p.stdout.splitlines() if line.startswith("  command: ")), "")
    checks.append(("PASS" if alone.returncode == 0 and " --run " not in command["alone"] and
                   command["alone"].endswith(" --windows --windows-run 45") and
                   "--port-root %s --keep-run-files" % kept in command["alone"] and
                   "  %s=%s" % (STATE_SETTING, state_path) in lines and
                   "  what runs: the Windows program under Wine, for 45 s; the Linux program is built and not run "
                   "(--seconds N runs it after)" in lines and
                   any(line.startswith("  the window library: the Windows program's own") for line in lines) and
                   any(line.startswith("  what draws the game: the Windows program asks its own system's Vulkan "
                                       "loader") for line in lines) and
                   not any("run folder" in line or "stops here" in line for line in lines) else "FAIL", "demo",
                   "demo.py's dry run with the link's --windows-run after --: the Windows program alone runs (the "
                   "link given no --run), on the kept drives, its window's state watched, with no word on the "
                   "Linux program's window library or graphics device (a host without the library too)"))
    checks.append(("PASS" if both.returncode == 0 and " --run 5 --windows --windows-run=45" in command["both"] and
                   "  what runs: the Windows program under Wine, for 45 s; then the Linux program, for 5 s (--seconds)"
                   in both.stdout.splitlines() and
                   "  note: the two programs use the same drives, one after the other" in both.stdout.splitlines() and
                   plain.returncode == 0 and " --run 3600" in command["plain"] and "what runs:" not in plain.stdout
                   else "FAIL", "demo",
                   "with --seconds the Linux program runs after it on the same drives, and the dry run says so; a run "
                   "with no --windows-run is as before (the Linux program, 3600 s)"))
    seconds = [demo.windows_run_asked(words) for words in (
        [], ["--windows"], ["--windows-run"], ["--windows-run", "90"], ["--windows-run=12.5"],
        ["--windows-run", "--sample", "5"], ["--windows-run-other", "3"])]
    checks.append(("PASS" if seconds == [None, None, 30.0, 90.0, 12.5, 30.0, None] else "FAIL", "demo",
                   "demo.py reads the seconds --windows-run asks for as the link does, its 30 with no number (%s)" %
                   seconds))
    return checks


def demo_windows_state(log, fake, base, more):
    """each program's window said in its turn. base: demo.py's command; more: its environment with the stand-in game"""
    checks = []
    said = {}
    for label, words, settings in (
            ("both", ["--seconds", "1", "--", "--windows", "--windows-run", "1"], {}),
            ("silent", ["--seconds", "1", "--", "--windows", "--windows-run", "1"],
             {"PORT_WINDOW_TEST_SILENT": "windows"}),
            ("alone", ["--", "--windows", "--windows-run", "1"], {})):
        words = base + ["--tag", "windows-" + label] + words
        p = subprocess.run(words, cwd=fake, capture_output=True, text=True, errors="replace", timeout=120,
                           env=dict(more, **settings))
        log.append("$ (in %s, the stand-in link: %s) %s\n%s%s" % (fake, label, " ".join(words), p.stdout, p.stderr))
        said[label] = (p.returncode, [line for line in p.stdout.splitlines() if line.startswith("demo.py: the ") and
                                      "window" in line and "drives" not in line])
    first = "demo.py: the Windows program's window is open: windows's words"
    second = "demo.py: the window is open: linux's words"
    checks.append(("PASS" if said == {"both": (0, [first, second]), "silent": (0, [second]), "alone": (0, [first])}
                   else "FAIL", "demo",
                   "while the link runs the Windows program and then the Linux one demo.py prints each window's "
                   "opening line in its turn, tells the Linux one's apart when the Windows program's window never "
                   "said (its report is written by then), and prints the Windows one's alone (%s)" % said))
    return checks


def demo_windows_stopped(log, demo, fake, base, hold):
    """Ctrl+C while the Windows program runs, and a Windows program whose window could not open"""
    checks = []
    words = base + ["--tag", "windows-stopped", "--", "--windows", "--windows-run", "30"]
    child = subprocess.Popen(words, cwd=fake, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                             errors="replace", env=hold)
    began = time.time()
    told = []
    while time.time() - began < 60:
        line = child.stdout.readline()
        told.append(line)
        if not line or line.startswith("demo.py: the Windows program's window is open"):
            break
    child.send_signal(signal.SIGINT)
    out, err = child.communicate(timeout=120)
    log.append("$ (in %s, the stand-in link, interrupted) %s\n%s%s%s" % (fake, " ".join(words), "".join(told), out, err))
    report = fake / "build" / "port" / "windows-stopped" / "windows" / "run.txt"
    checks.append(("PASS" if child.returncode == 0 and "the interrupt goes to the link and the Windows program" in out
                   and "stopping the link" not in out and time.time() - began < 25 and report.exists() and
                   report.read_text() == "status\t0\tthe interrupt; the program ended with 7\n" else "FAIL", "demo",
                   "Ctrl+C while the Windows program runs: the link and the program both get the interrupt, the "
                   "program ends by its own way out and the link writes its report (%.1f s)" % (time.time() - began)))
    words = base + ["--tag", "windows-no-window", "--seconds", "1", "--", "--windows", "--windows-run", "30"]
    p = subprocess.run(words, cwd=fake, capture_output=True, text=True, errors="replace", timeout=120,
                       env=dict(hold, PORT_WINDOW_TEST_STATE="none"))
    log.append("$ (in %s, the stand-in link, no window) %s\n%s%s" % (fake, " ".join(words), p.stdout, p.stderr))
    lines = p.stdout.splitlines()
    checks.append(("PASS" if p.returncode == demo.NO_WINDOW_STATUS and
                   "demo.py: the Windows program's window could not open (windows's words); ending the run, which would "
                   "go on with nothing to see" in lines and "linux's words" not in p.stdout and
                   lines[-1:] == demo.no_window_advice("windows's words", "windows") and
                   "--windows-desktop" in lines[-1] else "FAIL", "demo",
                   "a Windows program whose window could not open: the run ended as at Ctrl+C with the Linux program "
                   "not run, and last of all what its window needs under Wine; status %d" % p.returncode))
    return checks


def demo_windows_outlived(log, demo, env, fake, base, more):
    """a game that outlived its demo.py: its settings name the drives and it maps the image's file; found, and a run on its
    drives refused"""
    checks = []
    fake_kept = fake / "build" / "port" / "window-drives"
    fake_kept.mkdir(parents=True, exist_ok=True)
    image = OUT / "demo-image" / "image-run-msvcrt.exe"
    image.parent.mkdir(parents=True, exist_ok=True)
    image.write_bytes(bytes(4096))
    other = image.with_name("notes.exe")
    other.write_bytes(bytes(4096))
    forms = [("Linux's", image, str(fake_kept)), ("Wine's", image, "Z:" + str(fake_kept).replace("/", "\\")),
             ("another folder's", image, str(fake_kept) + "-other"), ("not a game", other, str(fake_kept))]
    found = []
    refused = held = None
    for label, file, root in forms:
        game = subprocess.Popen([sys.executable, "-c", DEMO_WINDOWS_GAME, str(file)], stdout=subprocess.PIPE,
                                env=dict(env, HALO2_PORT_ROOT=root))
        game.stdout.readline()
        found.append(demo.games_on(fake_kept) == [game.pid])
        if label == "Wine's":
            refused = subprocess.run(base + ["--tag", "windows-refused", "--", "--windows", "--windows-run", "1"],
                                     cwd=fake, capture_output=True, text=True, errors="replace", env=more, timeout=60)
            held = subprocess.run(base + ["--dry-run"], cwd=fake, capture_output=True, text=True, errors="replace",
                                  env=more, timeout=60)
            log.append("$ (in %s, a game on the drives) demo.py ...\n%s%s%s" % (fake, refused.stdout, refused.stderr,
                                                                               held.stdout))
            told = "a game of an earlier run still runs on the console's drives in %s (process %d)" % (fake_kept,
                                                                                                     game.pid)
        game.send_signal(signal.SIGINT)
        game.communicate(timeout=30)
    checks.append(("PASS" if found == [True, True, False, False] and demo.games_on(fake_kept) == [] and
                   refused.returncode == 2 and not refused.stdout and told in refused.stderr and
                   not (fake / "build" / "port" / "windows-refused").exists() and held.returncode == 0 and
                   "in use by another run now, so a run would stop here" in held.stdout else "FAIL", "demo",
                   "a game still running on the kept drives with no demo.py holding them (found by its settings, on "
                   "Linux or as a Wine path, and the image it runs; not one on another folder, nor another program) "
                   "has a new run refused before the link starts (exit 2), and the dry run says so (%s)" % found))
    shutil.rmtree(image.parent, ignore_errors=True)
    shutil.rmtree(fake_kept, ignore_errors=True)
    return checks


def demo_windows_run(log, demo, env, data, fake):
    """demo.py in a run of the Windows program (README.md "The Windows program under Wine"), with a stand-in for the link.
    fake: the made-up tree, whose graphics device calls the window"""
    checks = demo_windows_dry_run(log, demo, env, data)
    (fake / "port" / "link.py").write_text(DEMO_WINDOWS_LINK)
    fake_kept = fake / "build" / "port" / "window-drives"
    shutil.rmtree(fake_kept, ignore_errors=True)
    base = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy"]
    more = dict(env, PORT_WINDOW_TEST_GAME=DEMO_WINDOWS_GAME)
    checks += demo_windows_state(log, fake, base, more)
    checks += demo_windows_stopped(log, demo, fake, base, dict(more, PORT_WINDOW_TEST_HOLD="1"))
    return checks + demo_windows_outlived(log, demo, env, fake, base, more)


# a stand-in for the link that makes the Windows program (or none, where
# PORT_WINDOW_TEST_SILENT says so) and keeps the words it was given
DEMO_FOLDER_LINK = '''import os, pathlib, sys
args = sys.argv[1:]
out = pathlib.Path("build") / "port" / args[args.index("--tag") + 1] / "windows"
out.mkdir(parents=True, exist_ok=True)
(out / "words.txt").write_text(" ".join(args))
if not os.environ.get("PORT_WINDOW_TEST_SILENT"):
    (out / "image-msvcrt.exe").write_bytes(b"made up")
sys.exit(int(os.environ.get("PORT_WINDOW_TEST_STATUS", "0")))
'''

# and the check of the PC in the same tree: its two files, or the status asked for
DEMO_FOLDER_CHECK = '''import os, pathlib, sys
if os.environ.get("PORT_WINDOW_TEST_CHECK"):
    sys.exit(int(os.environ["PORT_WINDOW_TEST_CHECK"]))
for name in ("check-pc.exe", "by-hand.txt"):
    (pathlib.Path(sys.argv[1]) / name).write_text("made up")
'''

# and port/link/player_folder.py's, which makes the folder in a tree that has
# it: it keeps the words it was given
DEMO_FOLDER_MAKER = '''import json, os, pathlib, sys
pathlib.Path("maker.json").write_text(json.dumps(sys.argv[1:]))
sys.exit(int(os.environ.get("PORT_WINDOW_TEST_MAKER", "0")))
'''


def demo_folder_made(demo, fake, folder, make):
    """the Windows program put in the folder with a start file and a guide in Windows's line ends, demo.py's options in the
    start file, the folder's other files left alone. Gives the checks, and the words of the dry run and of the run"""
    dry = make("folder-dry", ["--windows-folder", str(folder / "dry"), "--dry-run"])
    # (the sound's and the title's settings here are for the PC this runs on)
    p = make("folder-made", ["--windows-folder", str(folder), "--walk", "0.4", "--fullscreen", "--card", "50% Card"],
             {"HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_QUEUE_MS": "300", "HALO2_PORT_WINDOW_TITLE_RATE": "1"})
    start = (folder / demo.WINDOWS_START).read_bytes() if (folder / demo.WINDOWS_START).exists() else b""
    guide = (folder / demo.WINDOWS_GUIDE).read_bytes() if (folder / demo.WINDOWS_GUIDE).exists() else b""
    made = fake / "build" / "port" / "folder-made" / "windows" / "words.txt"
    words = made.read_text() if made.exists() else ""
    wanted = [b'if not defined %s set "%s=%s"\r\n' % (name, name, value) for name, value in (
        (b"HALO2_PORT_GRAPHICS", b"vulkan"), (b"HALO2_PORT_SOUND_OUTPUT", b"auto"),
        (b"HALO2_PORT_VULKAN_DEVICE", b"50%% Card"), (b"HALO2_PORT_WINDOW_FULLSCREEN", b"1"),
        (b"HALO2_PORT_WINDOW_SCALE", b"auto"), (b"HALO2_PORT_WINDOW_TITLE_RATE", b"0"),
        (b"HALO2_PORT_WINDOW_WALK", b"0.4"))]
    image = folder / demo.WINDOWS_PROGRAM
    checks = [("PASS" if p.returncode == 0 and image.exists() and image.read_bytes() == b"made up" and
                   all(line in start for line in wanted) and b"HALO2_PORT_SOUND_QUEUE_MS=300" not in start and
                   b"@" not in start.replace(b"@echo off", b"") and b"@" not in guide and all(text.count(b"\n") == text.count(b"\r\n") > 20 for text in (start, guide))
                   and all(word.encode() in guide for keys, _, element, does in demo.CONTROLS for word in
                       (keys, element, does.split(" (--walk")[0])) and
                   "\r\n".join(demo.OPENING_SCENE).encode() in guide and
                   words.endswith("--windows --windows-library msvcrt") and "--run" not in words and
                   (folder / "drives" / "kept.txt").read_text() == "a saved game" and
                   "%s is ready" % folder in p.stdout and dry.returncode == 0 and
                   not (folder / "dry").exists() and not (fake / "build" / "port" / "folder-dry").exists()
                   else "FAIL", "demo",
                   "demo.py --windows-folder: the Windows program with a start file holding the options given, the "
                   "sound on and no frame rate in the title whatever this PC's own settings are, and a "
                   "guide with the controls and how an opening scene is skipped, in Windows's line ends, the drives "
                   "kept there left alone; the dry run "
                   "makes nothing (exit %d)" % p.returncode)]
    return checks, dry.stdout, p.stdout


def demo_folder_guide(demo, folder, make, start, guide):
    """what the guide says of the copy's three parts, the films, the sound, a game that was not let start, and where the
    report goes"""
    checks = []
    silent = make("folder-silent", ["--windows-folder", str(folder / "silent"), "--no-sound", "--title-rate"])
    quiet, words = [(folder / "silent" / name).read_text() if (folder / "silent" / name).exists() else "" for name in
                    (demo.WINDOWS_START, demo.WINDOWS_GUIDE)]
    said = " ".join(guide.decode("ascii").split())
    told = [part for part in ("maps the folder with", demo.XBE_NAME + " the game's executable", "bink the folder with",
                              "no decoder for the game's films", "The sound is on, as on the console",
                              "type set HALO2_PORT_SOUND_OUTPUT=off in", '"Status 5" means that the game was not allowed to',
                              "allow %s there" % demo.WINDOWS_PROGRAM, "double-click make-report.cmd", demo.HELP_PAGE,
                              "drop report.txt onto the box") if part not in said]
    page = demo.HELP_PAGE in (ROOT / "port" / "README.md").read_text() and ("Where to send it: " + demo.HELP_PAGE).encode() in start
    checks.append(("PASS" if not told and page and silent.returncode == 0 and
                   'if not defined HALO2_PORT_SOUND_OUTPUT set "HALO2_PORT_SOUND_OUTPUT=off"' in quiet and
                   'if not defined HALO2_PORT_WINDOW_TITLE_RATE set "HALO2_PORT_WINDOW_TITLE_RATE=1"' in quiet and
                   "made without the sound" in words and "The sound is on" not in words else "FAIL", "demo",
                   "demo.py --windows-folder: the guide names the three parts of the player's copy, says what plays the "
                   "films, how to be without the sound, what status 5 means and where the report goes, the page that "
                   "port/README.md links; --no-sound makes a silent folder whose guide says so%s" % (
                       " (not there: %s)" % "; ".join(told) if told else "")))
    return checks


def demo_folder_launcher(demo, folder, start):
    """RecompLauncher's file: beside the start file, which it starts, with the folder it puts the player's copy in and the
    drives' folder given in the variables the start file reads; under it nothing waits for a key"""
    checks = []
    kept = folder / demo.WINDOWS_LAUNCHER.name
    launcher = json.loads(kept.read_text(encoding="utf-8")) if kept.exists() else {}
    begin, game = launcher.get("start", {}), (launcher.get("inputs") or [{}])[0]
    drives = begin.get("env", {}).get("HALO2_PORT_ROOT", "")
    waits = [line for line in start.split(b"\r\n") if re.search(rb"\bpause\b", line) and not line.startswith(b"rem")]
    checks.append(("PASS" if begin.get("program") == [demo.WINDOWS_START] and (folder / demo.WINDOWS_START).exists() and
                   begin["env"].get("HALO2_PORT_DRIVE_D") == "{install}/" + game.get("into", "") and
                   all(b"%" + name.encode() + b"%" in start or b"if not defined " + name.encode() in start
                       for name in begin["env"]) and
                   drives.startswith("{data}/") and launcher.get("saves", [""])[0] == drives + "/u" and
                   all(place.startswith(drives + "/") for place in launcher["saves"]) and
                   len(waits) == 3 and set(waits) == {b"if not defined RECOMPLAUNCHER pause"} else "FAIL", "demo",
                   "demo.py --windows-folder: RecompLauncher's file beside the start file, which reads the folders it "
                   "gives and waits for no key under it"))
    return checks


def demo_folder_pc_check(demo, folder, make, guide, said):
    """the check of the PC: beside the start file in every folder, the guide's first step, and a folder without it is a
    failed one. said: the words of the run that made the folder"""
    checks = []
    unchecked = make("folder-unchecked", ["--windows-folder", str(folder / "unchecked")],
                     {"PORT_WINDOW_TEST_CHECK": "4"})
    first, play = guide.find(b"check-pc.exe"), guide.find(b"play.cmd")
    checks.append(("PASS" if all((folder / name).read_bytes() == b"made up" for name in ("check-pc.exe", "by-hand.txt")
                                 if (folder / name).exists()) and
                   (folder / "check-pc.exe").exists() and (folder / "by-hand.txt").exists() and
                   0 < first < play and said.find("start check-pc.exe first") > 0 and
                   unchecked.returncode == 1 and "ended with status 4" in unchecked.stderr and
                   (folder / "unchecked" / demo.WINDOWS_START).exists() else "FAIL", "demo",
                   "demo.py --windows-folder: check-pc.exe and by-hand.txt beside the start file, check-pc.exe the "
                   "guide's first step (byte %d, play.cmd at %d); where they cannot be made, status %d and the reason, "
                   "the game's own files there" % (first, play, unchecked.returncode)))
    return checks


def demo_folder_log_words(demo, start):
    """the words the start file looks for in the game's log are the ones the game writes there"""
    checks = []
    there = [(name, file) for name, file, came in PLAY_LOG_WORDS if (ROOT / came).exists()]
    lacking = [name for name, file in there if getattr(demo, name) not in (ROOT / file).read_text(errors="replace") or
               getattr(demo, name).strip().encode() not in start]
    checks.append(("PASS" if not lacking else "FAIL", "demo",
                   "the start file looks in the game's log for words the game writes there: %d of %d looked up%s%s" % (
                       len(there), len(PLAY_LOG_WORDS),
                       "".join(", %s in %s" % one for one in there),
                       "; not there: " + ", ".join(lacking) if lacking else "")))
    return checks


def demo_folder_refused(demo, fake, folder, make):
    """nothing put there when the link fails or makes no program; options that mean nothing there refused"""
    checks = []
    failed = make("folder-failed", ["--windows-folder", str(folder / "failed")], {"PORT_WINDOW_TEST_STATUS": "3"})
    none = make("folder-none", ["--windows-folder", str(folder / "none")], {"PORT_WINDOW_TEST_SILENT": "1"})
    refused = [make("folder-refused", words) for words in (
        ["--windows-folder", str(folder / "no"), "--driver", "dummy"], ["--windows-folder", ""],
        ["--windows-folder", str(folder / "no"), "--sound", "pulse"],
        ["--windows-folder", str(folder / "no"), "--card", 'a "card"'],
        ["--windows-folder", str(folder / demo.WINDOWS_PROGRAM)],
        ["--windows-folder", str(folder / "no"), "--", "--windows", "--windows-run", "5"])]
    checks.append(("PASS" if failed.returncode == 3 and "nothing was put in" in failed.stderr and
                   none.returncode == 1 and "made no Windows program" in none.stderr and
                   [p.returncode for p in refused] == [2] * 6 and
                   not any((folder / name).exists() for name in ("failed", "none", "no")) and
                   not (fake / "build" / "port" / "folder-refused").exists() else "FAIL", "demo",
                   "demo.py --windows-folder puts nothing there when the link fails (its status) or makes no Windows "
                   "program (1), and refuses what means nothing there before the build (%s)" % [
                       p.returncode for p in refused]))
    return checks


def demo_folder_films(demo, fake, folder, make, decoder, said):
    """the films' decoder: its four files, as the build script leaves them, go beside the program when their folder is named;
    a folder that lacks one, or has two of a library, is refused before the build. said: the words of the runs without it"""
    checks = []
    shutil.rmtree(decoder, ignore_errors=True)
    decoder.mkdir(parents=True)
    names = ("avcodec-62.dll", "avutil-60.dll") + demo.FILM_DECODER_TEXTS
    for name in names:
        (decoder / name).write_bytes(b"made up: " + name.encode())
    films = make("folder-films", ["--windows-folder", str(folder / "films"), "--film-decoder", str(decoder)])
    carried = all((folder / "films" / name).exists() and
                  (folder / "films" / name).read_bytes() == b"made up: " + name.encode() for name in names)
    (decoder / "avcodec-61.dll").write_bytes(b"another")
    twice = make("folder-refused", ["--windows-folder", str(folder / "no"), "--film-decoder", str(decoder)])
    (decoder / "avcodec-61.dll").unlink()
    (decoder / demo.FILM_DECODER_TEXTS[0]).unlink()
    lacking = make("folder-refused", ["--windows-folder", str(folder / "no"), "--film-decoder", str(decoder)])
    alone = make("folder-refused", ["--film-decoder", str(decoder), "--dry-run"])
    checks.append(("PASS" if films.returncode == 0 and carried and "their decoder goes beside the program" in films.stdout
                   and all("passed over on the Windows PC" in words for words in said) and
                   not any((folder / name).exists() for name in names) and
                   [q.returncode for q in (twice, lacking, alone)] == [2] * 3 and "more than one file" in twice.stderr and
                   demo.FILM_DECODER_TEXTS[0] in lacking.stderr and "--windows-folder" in alone.stderr and
                   not (folder / "no").exists() and not (fake / "build" / "port" / "folder-refused").exists() and
                   b"The films play from the folder bink" in (folder / "films" / demo.WINDOWS_GUIDE).read_bytes()
                   else "FAIL", "demo",
                   "demo.py --windows-folder --film-decoder DIR: the films' decoder (two libraries, their licence text "
                   "and their note) beside the program, and the guide says that they play; without it the folder has "
                   "none and the output says the films are passed over; a folder with two of a library or without a text, and the option without "
                   "--windows-folder, refused before the build (%s)" % [q.returncode for q in (twice, lacking, alone)]))
    (decoder / demo.FILM_DECODER_TEXTS[0]).write_bytes(b"made up")
    return checks


def demo_folder_handed_on(demo, fake, folder, make, decoder):
    """a tree with the maker of the folder to hand on: that one makes it, from the same build, with every setting and the
    films' decoder named"""
    checks = []
    maker = fake / "port" / "link" / demo.PLAYER_FOLDER.name
    maker.parent.mkdir(exist_ok=True)
    maker.write_text(DEMO_FOLDER_MAKER)
    runs = []
    for extra, status in ((["--no-sound"], "0"), (["--film-decoder", str(decoder)], "3")):
        q = make("folder-maker", ["--windows-folder", str(folder / "handed")] + extra, {"PORT_WINDOW_TEST_MAKER": status})
        given = json.loads((fake / "maker.json").read_text()) if (fake / "maker.json").exists() else []
        sets = {given[i + 1] for i, word in enumerate(given) if word == "--set"}
        runs.append(given[:4] == ["--built", "folder-maker", "--windows", str(folder / "handed")] and
                    q.returncode == int(status) and "HALO2_PORT_WINDOW_TITLE_RATE=0" in sets and
                    ("HALO2_PORT_SOUND_OUTPUT=off" if status == "0" else "HALO2_PORT_SOUND_OUTPUT=auto") in sets and
                    (given[-2:] == ["--film-decoder", str(decoder)]) == (status == "3") and
                    "--online-native" in (fake / "build" / "port" / "folder-maker" / "windows" / "words.txt").read_text())
        (fake / "maker.json").unlink(missing_ok=True)
    checks.append(("PASS" if runs == [True, True] and not (folder / "handed").exists() else "FAIL", "demo",
                   "demo.py --windows-folder in a tree with port/link/player_folder.py: that one makes the folder from the "
                   "build with networking, is given every setting (silence too) and the films' decoder, and its status is "
                   "demo.py's (%s)" % runs))
    shutil.rmtree(maker.parent, ignore_errors=True)
    return checks


def demo_windows_folder(log, demo, env, fake):
    """demo.py --windows-folder (README.md "On a Windows PC"), with a stand-in for the link. What the start file does is
    tested under Wine (wine_test.py, play)"""
    (fake / "port" / "link.py").write_text(DEMO_FOLDER_LINK)
    (fake / "port" / "runtime").mkdir(exist_ok=True)
    (fake / "port" / "runtime" / "pc_check.py").write_text(DEMO_FOLDER_CHECK)
    shutil.copy(ROOT / "recomplauncher.json", fake / "recomplauncher.json")
    folder = OUT / "demo-windows-pc"
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "drives").mkdir(parents=True)
    (folder / "drives" / "kept.txt").write_text("a saved game")

    def make(tag, words, settings=()):
        words = [sys.executable, "port/window/demo.py", "--tag", tag] + words
        p = subprocess.run(words, cwd=fake, capture_output=True, text=True, errors="replace",
                           env=dict(env, **dict(settings)), timeout=60)
        log.append("$ (in %s, the stand-in link) %s\n%s%s" % (fake, " ".join(words), p.stdout, p.stderr))
        return p

    checks, dry, said = demo_folder_made(demo, fake, folder, make)
    start, guide = [(folder / name).read_bytes() if (folder / name).exists() else b"" for name in
                    (demo.WINDOWS_START, demo.WINDOWS_GUIDE)]
    checks += demo_folder_guide(demo, folder, make, start, guide) + demo_folder_launcher(demo, folder, start)
    checks += demo_folder_pc_check(demo, folder, make, guide, said) + demo_folder_log_words(demo, start)
    checks += demo_folder_refused(demo, fake, folder, make)
    decoder = OUT / "demo-film-decoder"
    checks += demo_folder_films(demo, fake, folder, make, decoder, (said, dry))
    checks += demo_folder_handed_on(demo, fake, folder, make, decoder)
    shutil.rmtree(decoder, ignore_errors=True)
    shutil.rmtree(folder, ignore_errors=True)
    return checks


# demo.py keeps the console's drives between runs. A stand-in
# for the link in a made-up tree (it takes --port-root and
# --keep-run-files as port/link.py does) writes as the game would: a line
# more in a file of drive z each run, and a sparse file of a megabyte on
# drive u (the cache partitions' kind); it counts the drives' files it
# found before the run in its report, holds the run PORT_WINDOW_TEST_HOLD
# seconds, and empties a folder of its own after the run unless asked to
# keep it
DEMO_DRIVES_LINK = '''import os, pathlib, shutil, sys, time
args = sys.argv[1:]
tag = args[args.index("--tag") + 1]
out = pathlib.Path("build") / "port" / tag
out.mkdir(parents=True, exist_ok=True)
root = pathlib.Path(args[args.index("--port-root") + 1]) if "--port-root" in args else out / "run" / "root"
keep = "--keep-run-files" in args
before = sum(1 for p in root.rglob("*") if p.is_file()) if root.is_dir() else 0
(root / "z").mkdir(parents=True, exist_ok=True)
with open(str(root / "z" / "runs.txt"), "a") as f:
    f.write("a run\\n")
(root / "u").mkdir(parents=True, exist_ok=True)
with open(str(root / "u" / "cache.bin"), "wb") as f:
    f.truncate(1 << 20)
time.sleep(float(os.environ.get("PORT_WINDOW_TEST_HOLD", "0")))
(out / "run.log").write_text("port window: made up\\n")
(out / "run.txt").write_text("the run ended with exit 0 (run.log); %d files on the drives before the run; root %s\\n" %
                             (before, root))
if not keep:
    shutil.rmtree(str(root))
sys.exit(0)
'''


def demo_drives_counted(demo):
    """what a folder of drives holds, in counts (made-up drives)"""
    checks = []
    made = OUT / "demo-drives-count"
    shutil.rmtree(made, ignore_errors=True)
    (made / "z" / "deep").mkdir(parents=True)
    (made / "u").mkdir()
    (made / "z" / "a.txt").write_text("x" * 5000)
    (made / "z" / "deep" / "b.txt").write_text("y")
    with open(str(made / "u" / "sparse.bin"), "wb") as f:
        f.truncate(3 << 20)
    (made / "loose.txt").write_text("not a drive")
    os.symlink(str(made / "z"), str(made / "elsewhere"))
    summary = demo.drives_summary(made)
    disk = sum(os.lstat(str(p)).st_blocks * 512 for p in (made / "z" / "a.txt", made / "z" / "deep" / "b.txt",
                                                        made / "u" / "sparse.bin"))
    words = demo.drives_text(summary)
    checks.append(("PASS" if summary == (2, 3, 5001 + (3 << 20), disk) and
                   words.startswith("2 drives, 3 files: ") and "3.0 MB in size" in words and
                   demo.drives_summary(made / "no-such") is None and
                   demo.drives_text(None).startswith("none yet") and
                   demo.drives_text((0, 0, 0, 0)).startswith("none yet") else "FAIL", "demo",
                   "demo.py counts the drives' folders (not a loose file or a link), their files and bytes, and the "
                   "bytes on disk apart (a sparse file of 3 MB holds %d): %s" % (
                       os.lstat(str(made / "u" / "sparse.bin")).st_blocks * 512, words)))
    shutil.rmtree(made, ignore_errors=True)
    return checks


def demo_drives_dry_run(log, demo, env, data):
    """the dry run in this tree: the default folder, --root, --fresh"""
    checks = []
    kept = ROOT / "build" / "port" / "window-drives"
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    p = run(dry, log, env=env)
    lines = p.stdout.splitlines()
    command = next((line for line in lines if line.startswith("  command: ")), "")
    said = next((line for line in lines if line.startswith("  the console's drives: ")), "")
    checks.append(("PASS" if p.returncode == 0 and "--port-root %s --keep-run-files" % kept in command and
                   said.startswith("  the console's drives: kept between runs in build/port/window-drives (") and
                   "--fresh for a blank console, --root DIR for another folder" in said and
                   demo.KEPT_DRIVES == kept else "FAIL", "demo",
                   "demo.py's dry run: the console's drives kept between runs in build/port/window-drives (the link "
                   "given --port-root and --keep-run-files), and the line says so"))
    other = OUT / "demo-drives-other"
    pr = run(dry + ["--root", str(other)], log, env=env)
    pf = run(dry + ["--fresh"], log, env=env)
    pb = run(dry + ["--fresh", "--root", str(other)], log, env=env)
    fresh_lines = pf.stdout.splitlines()
    checks.append(("PASS" if pr.returncode == 0 and "--port-root %s --keep-run-files" % other in pr.stdout and
                   "  the console's drives: kept between runs in %s (none yet" % os.path.relpath(str(other), str(ROOT))
                   in pr.stdout and
                   pf.returncode == 0 and "--port-root" not in pf.stdout and "--keep-run-files" not in pf.stdout and
                   "  the console's drives: fresh: a blank console in the link's run folder, emptied after the run "
                   "(--fresh)" in fresh_lines and pb.returncode == 2 and "do not go together" in pb.stderr and
                   not other.exists() else "FAIL", "demo",
                   "demo.py --root DIR keeps the drives there, --fresh gives the link no folder (its own fresh one, "
                   "emptied), the two together are refused; a dry run makes no folder"))
    return checks


def demo_drives_run(log, env, data, fake, tag, more=(), hold=0, wait=True):
    """a run with the stand-in link in the made-up tree: its status, its words, and the link's report; or, with no WAIT, the
    process"""
    command = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "5",
               "--tag", tag] + list(more)
    child = subprocess.Popen(command, cwd=fake, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                             errors="replace", env=dict(env, PORT_WINDOW_TEST_HOLD=str(hold)))
    if not wait:
        return child
    out, err = child.communicate(timeout=120)
    log.append("$ (in %s, the stand-in link) %s\n%s%s" % (fake, " ".join(command), out, err))
    report = fake / "build" / "port" / tag / "run.txt"
    return child.returncode, out.splitlines(), err, report.read_text() if report.exists() else ""


def demo_drives_kept(start, fake, kept):
    """the second run finds what the first left; a fresh one starts on blank drives and leaves the kept ones alone.
    start: demo_drives_run in FAKE; kept: the folder of the drives there"""
    checks = []
    runs = kept / "z" / "runs.txt"
    first = start("drives-1")
    second = start("drives-2")
    after_line = "demo.py: the console's drives, kept for the next run in build/port/window-drives: "
    checks.append(("PASS" if first[0] == 0 and "0 files on the drives before the run; root %s" % kept in first[3]
                   and any(line.startswith("  the console's drives: kept between runs in build/port/window-drives "
                                           "(none yet: a blank console") for line in first[1]) and
                   any(line.startswith(after_line + "2 drives, 2 files: ") for line in first[1]) and
                   second[0] == 0 and "2 files on the drives before the run" in second[3] and
                   any(line.startswith("  the console's drives: kept between runs in build/port/window-drives "
                                       "(2 drives, 2 files: ") for line in second[1]) and
                   runs.exists() and runs.read_text().count("a run") == 2 else "FAIL", "demo",
                   "two runs: the second finds what the first wrote on the drives (the stand-in link: 2 files before "
                   "it, its file of drive z two lines long), the start's line and the line after each run say what "
                   "the folder holds"))
    third = start("drives-3", ["--fresh"])
    checks.append(("PASS" if third[0] == 0 and "0 files on the drives before the run" in third[3] and
                   not any(line.startswith(after_line) for line in third[1]) and
                   runs.read_text().count("a run") == 2 and
                   not (fake / "build" / "port" / "drives-3" / "run" / "root").exists() else "FAIL", "demo",
                   "--fresh: the run starts on blank drives of the link's own, emptied after it, and the kept "
                   "folder is left as it was"))
    return checks


def demo_drives_held(log, env, data, fake, start, kept):
    """a run on the folder while another holds it: refused before the link starts; first this test's own hold of the lock,
    then a demo run's"""
    checks = []
    runs = kept / "z" / "runs.txt"
    fd = os.open(str(kept), os.O_RDONLY)
    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    refused = start("drives-refused")
    dry_held = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy",
                               "--dry-run"], cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    os.close(fd)
    holding = start("drives-holding", hold=3, wait=False)
    began = time.time()
    while time.time() - began < 30 and not (fake / "build" / "port" / "drives-holding" / "run.txt").exists() and \
            runs.read_text().count("a run") < 3:
        time.sleep(0.1)
    during = start("drives-during")
    out, err = holding.communicate(timeout=120)
    log.append("$ (in %s, the stand-in link holding 3 s) demo.py ... --tag drives-holding\n%s%s" % (fake, out, err))
    checks.append(("PASS" if refused[0] == 2 and not refused[1] and "in use by another run of demo.py" in refused[2]
                   and not (fake / "build" / "port" / "drives-refused").exists() and dry_held.returncode == 0 and
                   "in use by another run now, so a run would stop here" in dry_held.stdout and
                   during[0] == 2 and "in use by another run of demo.py" in during[2] and
                   not (fake / "build" / "port" / "drives-during").exists() and holding.returncode == 0 and
                   runs.read_text().count("a run") == 3 else "FAIL", "demo",
                   "a run on the kept drives while their lock is held (by this test; by a demo.py run whose game "
                   "goes on 3 s) is refused before the link starts (exit 2, why on the standard error), the dry run "
                   "says a run would stop there, and the run that holds it goes on to its end"))
    return checks


def demo_kept_drives(log, demo, env, data, fake):
    """demo.py keeps the console's drives between runs (README.md "Kept between runs"): the link told to use
    build/port/window-drives and keep its files, or --root's folder, or (--fresh) its own fresh folder. fake: the made-up
    tree, whose graphics device calls the window"""
    checks = demo_drives_counted(demo) + demo_drives_dry_run(log, demo, env, data)
    (fake / "port" / "link.py").write_text(DEMO_DRIVES_LINK)
    kept = fake / "build" / "port" / "window-drives"
    shutil.rmtree(kept, ignore_errors=True)
    start = functools.partial(demo_drives_run, log, env, data, fake)
    checks += demo_drives_kept(start, fake, kept) + demo_drives_held(log, env, data, fake, start, kept)
    shutil.rmtree(kept, ignore_errors=True)
    return checks


# demo.py's ways out are tested with stand-ins, so nothing is built and no
# game runs: a "link" that starts a "game" from its output folder (a copy of
# the system's sleep program) and waits for it as an older port/link.py did
# (1), or as it does now (2: the game started with the
# interrupt ignored, and the link itself ends the run at an interrupt as at
# its time limit, with the signal the time limit sends), or that only waits
# (the build, 0), and a driver that calls demo.py's run_link
DEMO_LINK = '''import signal, subprocess, sys, time
out, game, result = sys.argv[1:4]
if game == "2":
    before = signal.signal(signal.SIGINT, signal.SIG_IGN)
    child = subprocess.Popen([out + "/game", "30"])
    signal.signal(signal.SIGINT, before)
    open(result + ".started", "w").write("game")
    try:
        status = child.wait()
        open(result, "w").write("the game ended with status %d by itself" % status)
    except KeyboardInterrupt:
        child.send_signal(signal.SIGTERM)
        status = child.wait()
        open(result, "w").write("the link ended the run as at its time limit: the game ended with status %d" % status)
    sys.exit(0)
if game == "1":
    child = subprocess.Popen([out + "/game", "30"])
    open(result + ".started", "w").write("game")
    status = child.wait()
    open(result, "w").write("the game ended with status %d and the link went on" % status)
    sys.exit(0)
try:
    open(result + ".started", "w").write("build")
    time.sleep(30)
except KeyboardInterrupt:
    open(result, "w").write("the link was interrupted")
    sys.exit(7)
'''
DEMO_DRIVER = '''import importlib.util, os, pathlib, sys
window, link, out, game, result = sys.argv[1:6]
spec = importlib.util.spec_from_file_location("port_window_demo", window + "/demo.py")
demo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(demo)
status = demo.run_link([sys.executable, link, out, game, result], window, dict(os.environ), pathlib.Path(out))
print("link status %d" % status)
'''


def demo_ways_out(log):
    """an interrupt to demo.py's process group (as the terminal's Ctrl+C
    reaches it; the link is in a session of its own): with a game running
    it goes to the game and the link ends its run as usual, or, where the
    game ignores the interrupt, to the link, which ends the run itself;
    with no game it stops the link"""
    checks = []
    work = OUT / "demo-ways"
    shutil.rmtree(work, ignore_errors=True)
    out = work / "out"
    out.mkdir(parents=True)
    sleeper = shutil.which("sleep")
    if not sleeper:
        return [("FAIL", "demo", "the ways out: no sleep program on this host to stand in for the game")]
    shutil.copy(sleeper, out / "game")
    (work / "link.py").write_text(DEMO_LINK)
    (work / "drive.py").write_text(DEMO_DRIVER)
    said = {}
    for label, game in (("game", "1"), ("build", "0"), ("link", "2")):
        result = work / (label + ".txt")
        cmd = [sys.executable, str(work / "drive.py"), str(WINDOW), str(work / "link.py"), str(out), game, str(result)]
        driver = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  stdin=subprocess.DEVNULL, start_new_session=True)
        limit = time.time() + 20
        while not pathlib.Path(str(result) + ".started").exists() and time.time() < limit and driver.poll() is None:
            time.sleep(0.05)
        time.sleep(0.3)
        if driver.poll() is None:
            # to the driver's whole process group, as a terminal's Ctrl+C
            # goes to its foreground group: the link must not be in it
            os.killpg(driver.pid, signal.SIGINT)
        try:
            text = driver.communicate(timeout=40)[0]
        except subprocess.TimeoutExpired:
            os.killpg(driver.pid, signal.SIGKILL)
            text = driver.communicate()[0] + "\n(the driver did not end)"
        log.append("$ " + " ".join(cmd) + "\n" + text)
        said[label] = (text, result.read_text() if result.exists() else "")
    text, result = said["game"]
    checks.append(("PASS" if result == "the game ended with status %d and the link went on" % -signal.SIGINT and
                   "link status 0" in text and "ending the run" in text else "FAIL", "demo",
                   "an interrupt to demo.py goes to the running game alone: the game ends by the interrupt signal and "
                   "the link goes on to its own end"))
    text, result = said["build"]
    checks.append(("PASS" if result == "the link was interrupted" and "link status 7" in text and
                   "stopping the link" in text else "FAIL", "demo",
                   "an interrupt to demo.py with no game running yet stops the link"))
    text, result = said["link"]
    checks.append(("PASS" if result == "the link ended the run as at its time limit: the game ended with status %d" %
                   -signal.SIGTERM and "link status 0" in text and "the interrupt goes to the link" in text else
                   "FAIL", "demo",
                   "with a link that starts the game with the interrupt ignored and ends the run itself (port/link.py's "
                   "way), an interrupt to demo.py goes to the link, which ends the run as at its "
                   "time limit and goes on to its own end"))
    shutil.rmtree(work, ignore_errors=True)
    return checks
