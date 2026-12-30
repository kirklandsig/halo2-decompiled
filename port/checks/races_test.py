"""port/checks/races_test.py: the tests of the race detector (races.c) and of its reports (race_reports.py).

A small program whose threads share values in each way that the port and the game have (races_test.c): no report while all of
them are in order, and one for each pair of functions that is not. run.py --command does the same to a program that another
command builds. The calls by which the port's threads wait for each other are all followed: the detector has a function of its
own in front of each (races_linux.h, races_windows.h). Two more tests look at the detector's compiled entries and at the names
in races_left_out.txt. test.py runs all of this, and with --windows the program as a Windows one too."""

import argparse
import re
import subprocess
import sys

from testing import CHECKS, HOST_CC, OUT, ROOT, check, checked_words, load, must, run

# the pairs that races_test.c has in no order, and the variable of each
RACES = {"race_count and race_count_beside": "bare", "race_clear_block and race_last_byte": "block +0x3f",
         "race_look_at_file and race_read_file": "from_file +0x3", "race_announce and race_read_flag": "announced",
         # (from here on the one thread comes to the four bytes more than once before the other does)
         "race_read_all_four and race_write_last_of_four": "read_whole +0x3",
         "race_read_each_of_four and race_write_first_of_four": "read_by_bytes",
         "race_read_plain_first and race_store_after_atomic": "plain_then_atomic",
         "race_read_plain_last and race_store_after_plain": "atomic_then_plain",
         "race_read_then_empty_copy and race_write_after_copy": "read_alone +0x2",
         "race_read_after_copy and race_write_then_empty_copy": "written_alone",
         "race_read_written_again and race_write_first_again": "written_again"}
# the cases of "between" in races_test.c
BETWEEN = ("back_to_write", "back_to_read", "own_write", "own_read", "two_for_read", "two_for_write",
           "two_and_moved")
# what "each-instruction" there has in no order
EACH_INSTRUCTION = {"race_look_at_flag and race_set_flag", "race_write_after_flag and race_write_beside_flag"}
# and what is found in the library that the program loads
RACES_IN_LIBRARY = "a library"
# the C library's calls that hold a thread until another has done something
WAITS = re.compile(r"\b(pthread_(?:mutex_\w*lock|cond_\w*wait|join|once|rwlock_\w*lock|barrier_wait)|sem_\w*wait)\s*\(")
# the system's calls that start a thread or hold one on Windows
WINDOWS_WAITS = re.compile(r"\b(\w+SRWLock(?:Exclusive|Shared)|SleepConditionVariable\w+|InitOnce\w+|_beginthread(?:ex)?|"
                           r"\w*WaitFor\w+Objects?(?:Ex)?|\w+CriticalSection)\s*\(")
# pthread_join waits with this for a thread's very end, after it has taken the thread's result behind a lock. That lock is
# followed, and it keeps the order
WINDOWS_NOT_FOLLOWED = {"NtWaitForSingleObject"}
# The start of what races_test.c prints: counted (300 times by each thread, with a lock), handed and behind_atomic (as often,
# each thread in its turn), behind_taken (as often, with a lock taken by an exchange), the answer that was waited for,
# given[made] (added to by the second thread once), and 1 when the C library's block lay over the other thread's. The number
# after these depends on the reads in no order.
PRINTED = "600 600 600 600 42 1 1 "


def build_command(program):
    """The compiler's command that makes races_test.c into program, as the test of another folder would have it. The caller
    adds the detector's words. (Without -fms-volatile clang moves the write past the volatile flag.)"""
    return HOST_CC + ["-std=gnu99", "-fno-inline", "-Xclang", "-fms-volatile", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64",
                      "-no-pie", "-o", program, CHECKS / "races_test.c", "-lpthread"]


def shell_words(command):
    return " ".join(str(word) for word in command)


def run_races(checks, reports, words, log):
    """Runs the program that test_races builds with these words. Returns the finished run and what the detector found in it."""
    checks.clear_reports(OUT, "races_log*")
    p = run([OUT / "races"] + words, log, env={checks.RACES_SETTING: str(OUT / "races_log")}, timeout=60)
    return p, reports.race_findings(reports.read_logs(OUT.glob("races_log.*"))[0], reports.plain_function)


def test_races(checks, reports, log):
    """The program finds nothing in what is in order, and each pair in no order, with the threads by the functions they began in."""
    program = OUT / "races"
    driver, link, _ = checked_words(checks.settings(threads=True))
    must(build_command(program) + driver + link + [checks.RACES, "-ldl"], log)
    for words, wanted in (([], {}), (["racing"], RACES)):
        p, found = run_races(checks, reports, words, log)
        got = {f["function"]: f["where"] for f in found}
        check(p.returncode == 0 and p.stdout.startswith(PRINTED) and got == wanted,
              "races: %s" % ("each pair of functions in no order is found, and the variable" if wanted else
                             "nothing is found where a lock, a flag or the end of a thread keeps the order"),
              "exit %d, %s %s" % (p.returncode, p.stdout.strip(), got))
    said = {thread for f in found for detail in f["details"] for thread in re.findall(r" by (the .*?)(?: after |$)", detail)}
    check(said == {"the main thread", "the thread of beside"}, "races: a report names the thread that began in a function by "
          "that function", str(said))


def test_at_once(checks, reports, log):
    """Each of 32 values that two threads come to at the same moment is found, whether both write it or one of them reads. Bytes
    side by side in the same four, one for each thread, are none, however fast the two are at them. Needs the program that
    test_races builds."""
    p, found = run_races(checks, reports, ["at-once"], log)
    told = [f["function"] for f in found if f["function"].startswith("touch_")]
    check(len(told) == 32, "races: each of 32 values that two threads come to at the same moment is found", "%d found" % len(told))
    others = [f["function"] for f in found if f["function"] not in told]
    check(p.returncode == 0 and not others, "races: two threads at bytes side by side, each at its own, are not taken for a race",
          "exit %d, %s" % (p.returncode, ", ".join(others)))


def test_between(checks, reports, log):
    """A thread comes back to the same four bytes in the same step of its own, at another byte, while the detector is in the
    middle of its look at the other thread's access there. Each such pair is found. So is the pair that the detector was
    writing a report of: without that report nobody was held in the middle. Needs the program that test_races builds."""
    p, found = run_races(checks, reports, ["between"], log)
    told = {f["function"] for f in found}
    wanted = {pair % (name, name) for name in BETWEEN
              for pair in ("race_before_%s and race_held_%s", "race_held_%s and race_meanwhile_%s")}
    check(p.returncode == 0 and told == wanted, "races: a thread that comes to another byte of the same four, while the "
          "detector looks at the other thread's access there, is found",
          "exit %d, not found: %s, too much: %s" % (p.returncode, sorted(wanted - told), sorted(told - wanted)))


def test_each_instruction(checks, reports, log):
    """A thread is held after each instruction of its access in turn, while another comes to the same four bytes twice. Only what
    is in no order is found: no mark is read half, and none that is newer is lost for an older one. Needs the program that
    test_races builds."""
    p, found = run_races(checks, reports, ["each-instruction"], log)
    told = {f["function"] for f in found}
    check(p.returncode == 0 and told == EACH_INSTRUCTION, "races: after whichever instruction of its look the detector is held, "
          "only what is in no order is found", "exit %d, not found: %s, too much: %s" % (
              p.returncode, sorted(EACH_INSTRUCTION - told), sorted(told - EACH_INSTRUCTION)))


def test_ending(checks, reports, log):
    """A thread that begins while another ends is not taken for that one: nothing is found. (A thread may still run something
    after its own function has returned, while the next one has begun.) Needs the program that test_races builds."""
    p, found = run_races(checks, reports, ["ending"], log)
    check(p.returncode == 0 and not found, "races: a thread that begins while another ends is not taken for that one",
          "exit %d, %s" % (p.returncode, [f["function"] for f in found]))


def test_no_room(checks, reports, log):
    """The same program with room for two places where threads meet: the summary has to say that there was too little. The
    program that test_races builds has the usual room, and its summary must not say so."""
    program, folder = OUT / "races_small", OUT / "races-small"
    driver, link, _ = checked_words(checks.settings(threads=True))
    must(build_command(program) + driver + link + ["-DRACES_MEETING_BITS=1", checks.RACES, "-ldl"], log)
    said = []
    for words in ([program], [OUT / "races"]):
        checks.clear_reports(folder)
        folder.mkdir(exist_ok=True)
        run(words, log, env={checks.RACES_SETTING: str(folder / "log")}, timeout=60)
        lines = []
        reports.report(folder, folder.glob("log.*"), say=lines.append)
        said.append(sum("than races.c has room for" in line for line in lines))
    check(said == [1, 0], "races: the summary says it when the detector had no room for something, and only then", str(said))


def test_races_command(words, wanted, log):
    """run.py --threads --command, on the same program and a library that it loads, which stands in front of the C library as a
    test's stand-in does (LD_PRELOAD). The program's times have 32 bits, as those of some tests do, and it is gone before its
    reports are read, as a test's is that builds the next one at its place."""
    program = OUT / ("races_other_" + words)
    library = program.with_suffix(".so")
    own_calls = ["-DRACES_TEST_OWN_CALLS"] + ["-Wl,--wrap=pthread_" + name for name in ("create", "join", "mutex_lock")]
    short_times = [word for word in build_command(program) if word != "-D_TIME_BITS=64"]
    build = "%s && %s" % (shell_words(short_times + own_calls), shell_words(
        build_command(library) + ["-shared", "-fPIC", "-DRACES_TEST_LIBRARY"]))
    p = run([sys.executable, CHECKS / "run.py", "--threads", "--command", "--name", "test/races-" + words, "--", "sh", "-c",
             "%s && LD_PRELOAD=%s %s %s %s && rm %s" % (build, library, program, words, library, program)], log, timeout=100)
    found = set(re.findall(r"^  NEW threads race at \S+(?: \+\w+)? in (.+?): ", p.stdout, re.M))
    check((p.returncode, found) == (1 if wanted else 0, set(wanted)), "races: --command, in a program that another command "
          "builds, runs and deletes and in a library that it loads, finds %s" % (
              "each pair in no order" if wanted else "nothing where all is in order"),
          "exit %d, %s" % (p.returncode, found))


def test_races_refused(log):
    """What run.py --threads does not take for a clean run, or does not begin."""
    p = run([sys.executable, CHECKS / "run.py", "--threads", "--command", "--name", "test/races-none", "--", "true"], log,
            timeout=100)
    check(p.returncode == 1 and "nothing was looked at" in p.stdout, "races: a command that starts no program with the "
          "detector in it does not pass for a clean one", "exit %d" % p.returncode)
    p = run([sys.executable, CHECKS / "run.py", "--threads", "--address", "--dry-run"], log, timeout=60)
    check(p.returncode == 2 and "--threads goes by itself" in p.stderr, "races: the detector is refused beside another checker")


def test_waits_followed(checks):
    """Each call by which a thread of the port's waits for another is one that races_linux.h follows. A wait that it does not
    know would look like no order at all. A wait that ends at a given time has a second name in the C library, for a program
    with times of 64 bits, so it has to stand in RACES_OVER_BOTH."""
    header = checks.RACES_SYSTEMS["linux"].read_text()
    known = set(re.findall(r"^RACES_OVER_BOTH\((pthread_\w+),", header, re.M))
    known |= {name for name in re.findall(r"^RACES_OVER\((pthread_\w+),", header, re.M) if not re.search("time|clock", name)}
    called = {}
    for folder in ("compat", "graphics", "library", "link", "online", "runtime", "sound", "window"):
        for source in (ROOT / "port" / folder).rglob("*"):
            if source.suffix in (".c", ".cpp", ".h") and "windows" not in source.name and "not_x86" not in source.parts:
                for name in WAITS.findall(source.read_text(errors="replace")):
                    called.setdefault(name, source.relative_to(ROOT))
    lacking = ["%s (%s)" % row for row in sorted(called.items()) if row[0] not in known]
    check(len(called) > 5 and not lacking, "races: each call by which the port's threads wait for each other is followed",
          ", ".join(lacking))


def test_windows_waits_followed(checks):
    """The same of the calls that the port's threads on Windows are made of."""
    known = set(re.findall(r"^(?:RACES_SYSTEM\([^,]+, |RACES_OWN uintptr_t __cdecl )(\w+)",
                           checks.RACES_SYSTEMS["windows"].read_text(), re.M))
    called = {name for source in (ROOT / "port" / "runtime").glob("host_windows*.c")
              for name in WINDOWS_WAITS.findall(source.read_text())}
    check(len(called) > 6 and called <= known | WINDOWS_NOT_FOLLOWED, "races: each call that the port's threads on Windows are "
          "made of is followed", ", ".join(sorted(called - known - WINDOWS_NOT_FOLLOWED)))


def test_left_out(checks):
    """Each file and function that races_left_out.txt names is still there under that name. One that has got another name would
    be looked at again, without a word."""
    text = "\n".join(path.read_text(errors="replace") for path in (ROOT / "port").glob("*/*.[ch]"))
    gone = []
    for line in checks.RACES_LEFT_OUT.read_text().splitlines():
        kind, _, name = line.partition(":")
        if kind == "src" and not any(ROOT.glob(name.lstrip("*"))) or kind == "fun" and not re.search(r"\b%s\(" % name, text):
            gone.append(name)
    check(not gone, "races: each file and function that is not looked at is there under its name", ", ".join(gone))


def test_entries(checks, log):
    """No entry of the detector ends in a jump to another function, in the code for either system. Clang makes such a jump
    where it can. An entry gives back every register, and it would do that before the jump: the arguments of the other
    function would be lost."""
    jumps = []
    for system, target in (("Linux", "i686-linux-gnu"), ("Windows", "i686-pc-windows-msvc")):
        code = must(["clang", "--target=" + target, "-O3", "-msse2", "-w", *checks.RACES_WORDS, "-S", "-o", "-", checks.RACES], log)
        entries = re.findall(r"^_*(__tsan_\w+):(.*?)(?=^(?!L)\w+:|\Z)", code, re.M | re.S)
        jumps += ["%s: %s" % (system, name) for name, body in entries
                  if not name.startswith("__tsan_mem") and re.search(r"^\s+jmp\s+(?!\.?L)[\w\"]", body, re.M)]
        check(len(entries) > 80, "races: the detector's entries are found in its code for " + system, str(len(entries)))
    check(not jumps, "races: each entry of the detector comes back to its caller itself", ", ".join(jumps[:6]))


def windows_program(checks, library):
    """races_test.c as a Windows program over the port's own threads, with the detector in it and in them."""
    sys.path[:0] = [str(ROOT / "port" / "runtime")]
    lists = load("port_runtime_test", ROOT / "port" / "runtime" / "test.py")
    import windows_tests
    lists.WINDOWS_CC = [*lists.WINDOWS_CC, *checks.RACES_WORDS, "-w"]
    windows_tests.tools.OUT = OUT / "races-windows"
    windows_tests.tools.OUT.mkdir(exist_ok=True)
    build = windows_tests.WindowsBuild(argparse.Namespace(windows_library=library, windows_dlls=None), lists)
    own = [build.host_object("../checks/races_test.c", ["-std=gnu99", "-fno-inline", "-Xclang", "-fms-volatile",
                                                        "-Iport/runtime/windows"], "races_test"),
           build.host_object("../checks/races.c", [], "races")]
    # (races.c has some of the C library's names itself, as in the game's program)
    return build.link(own + build.host_layer + build.start_files(), build.out / "races.exe", ["/FORCE:MULTIPLE"])


def test_races_windows(checks, reports, library, log):
    """The same program under Wine, linked with one of the two C libraries that the port's programs have there: memory and files
    have to go through that one alone."""
    from winplay import wine
    program = windows_program(checks, library)
    prefix = wine.default_prefix()
    problem = wine.prefix_problem(prefix) or wine.ensure_prefix("wine", prefix, str(OUT / "prefix.log"))
    if problem:
        raise RuntimeError(problem)
    # (what a file's bytes are read by is a function of the port's there)
    racing = {pair.replace("race_read_file", "read"): where for pair, where in RACES.items()}
    for words, wanted in (([], {}), (["racing"], racing)):
        checks.clear_reports(program.parent)
        p = subprocess.run(["wine", program] + words, cwd=program.parent, capture_output=True, text=True, timeout=120,
                           env=dict(wine.wine_environment(prefix), WINEDEBUG="-all", HALO2_PORT_ROOT="Z:%s" % (OUT / "root"),
                                    **{checks.RACES_SETTING: "Z:%s" % (program.parent / "log")}), preexec_fn=wine.no_randomisation)
        log.write("%s %s\n%s%s\n" % (program, words, p.stdout, p.stderr))
        found = reports.race_findings(reports.read_logs(program.parent.glob("log.*"))[0], reports.plain_function)
        got = {f["function"]: f["where"] for f in found}
        what = "the same are found" if wanted else \
            "nothing is found in what is in order, nor in the port's own threads and waits"
        check(p.returncode == 0 and p.stdout.startswith(PRINTED) and got == wanted,
              "races, on Windows with %s: %s" % (library, what), "exit %d, %s %s" % (p.returncode, p.stdout.strip(), got))
