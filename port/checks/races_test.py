"""port/checks/races_test.py: the race detector (races.c) and its reports (race_reports.py). A small program whose threads
share values in each way that the port and the game have (races_test.c): no report while all of them are in order, and one
for each pair of functions that is not. run.py --command does the same to a program that another command builds. And the
calls by which the port's threads wait for each other are all followed. test.py runs it."""

import re
import sys

from testing import CHECKS, HOST_CC, OUT, ROOT, check, checked_words, must, run

# the pairs that races_test.c has in no order, and the variable of each
RACES = {"race_count and race_count_beside": "bare", "race_clear_block and race_last_byte": "block +0x3f",
         "race_look_at_file and race_read_file": "from_file +0x3", "race_announce and race_read_flag": "announced"}
# the C library's calls that hold a thread until another has done something
WAITS = re.compile(r"\b(pthread_(?:mutex_\w*lock|cond_\w*wait|join|once|rwlock_\w*lock|barrier_wait)|sem_\w*wait)\s*\(")
# port/library's header of the C library for the game, and what only a Mac has
NOT_CALLED = {"pthread_cond_timedwait_relative_np"}


def build_command(program):
    """The program's own command, as a folder's test would have it. (Without -fms-volatile clang moves the write behind the
    volatile flag in front of it.)"""
    return HOST_CC + ["-std=gnu99", "-fno-inline", "-Xclang", "-fms-volatile", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64",
                      "-no-pie", "-o", program, CHECKS / "races_test.c", "-lpthread"]


def shell_words(command):
    return " ".join(str(word) for word in command)


def test_races(checks, reports, log):
    program = OUT / "races"
    driver, link, _ = checked_words(checks.settings(threads=True))
    must(build_command(program) + driver + link + [checks.RACES, "-ldl"], log)
    for words, wanted in (([], {}), (["racing"], RACES)):
        for old in OUT.glob("races_log.*"):
            old.unlink()
        p = run([program] + words, log, env={checks.RACES_SETTING: str(OUT / "races_log")}, timeout=60)
        found = reports.race_findings(reports.read_logs(OUT.glob("races_log.*"))[0], reports.plain_function)
        got = {f["function"]: f["where"] for f in found}
        check(p.returncode == 0 and p.stdout.startswith("600 600 600 42 1 ") and got == wanted,
              "races: %s" % ("each pair of functions in no order is found, and the variable" if wanted else
                             "nothing is found where a lock, a flag or the end of a thread keeps the order"),
              "exit %d, %s %s" % (p.returncode, p.stdout.strip(), got))
    said = {thread for f in found for detail in f["details"] for thread in re.findall(r" by (the .*?)(?: after |$)", detail)}
    check(said == {"the main thread", "the thread of beside"}, "races: a report names the thread that began in a function by "
          "that function", str(said))


def test_no_room(checks, reports, log):
    """The same program with room for two places where threads meet: the summary has to say that there was too little."""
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


def test_races_command(log):
    """run.py --threads --command, on the same program and a library that it loads, which stands in front of the C library as a
    test's stand-in does (LD_PRELOAD). The program's times have 32 bits, as those of some tests do, and it is gone before its
    reports are read, as a test's is that builds the next one at its place."""
    program, library = OUT / "races_other", OUT / "races_other.so"
    own_calls = ["-DRACES_TEST_OWN_CALLS"] + ["-Wl,--wrap=pthread_" + name for name in ("create", "join", "mutex_lock")]
    short_times = [word for word in build_command(program) if word != "-D_TIME_BITS=64"]
    build = "%s && %s" % (shell_words(short_times + own_calls), shell_words(
        build_command(library) + ["-shared", "-fPIC", "-DRACES_TEST_LIBRARY"]))
    found = {}
    for words in ("in-order", "racing"):
        p = run([sys.executable, CHECKS / "run.py", "--threads", "--command", "--name", "test/races-command", "--", "sh", "-c",
                 "%s && LD_PRELOAD=%s %s %s %s && rm %s" % (build, library, program, words, library, program)], log,
                timeout=100)
        found[words] = (p.returncode, set(re.findall(r"^  NEW threads race at \S+(?: \+\w+)? in (.+?): ", p.stdout, re.M)))
    check(found == {"in-order": (0, set()), "racing": (1, set(RACES) | {"a library"})}, "races: --command finds them in a "
          "program that another command builds, runs and deletes, and in a library that it loads", str(found))
    p = run([sys.executable, CHECKS / "run.py", "--threads", "--command", "--name", "test/races-none", "--", "true"], log,
            timeout=100)
    check(p.returncode == 1 and "nothing was looked at" in p.stdout, "races: a command that starts no program with the "
          "detector in it does not pass for a clean one", "exit %d" % p.returncode)
    p = run([sys.executable, CHECKS / "run.py", "--threads", "--address", "--dry-run"], log, timeout=60)
    check(p.returncode == 2 and "--threads goes by itself" in p.stderr, "races: the detector is refused beside another checker")


def test_waits_followed(checks):
    """A wait that races.c does not know would look like no order at all. One with an end has a second name in the C library,
    for a program with times of 64 bits."""
    source = checks.RACES.read_text()
    known = set(re.findall(r"^RACES_OVER_BOTH\((pthread_\w+),", source, re.M))
    known |= {name for name in re.findall(r"^RACES_OVER\((pthread_\w+),", source, re.M) if not re.search("time|clock", name)}
    called = {}
    for folder in ("compat", "graphics", "library", "link", "online", "runtime", "sound", "window"):
        for source in (ROOT / "port" / folder).rglob("*"):
            if source.suffix in (".c", ".cpp", ".h") and "windows" not in source.name and "not_x86" not in source.parts:
                for name in WAITS.findall(source.read_text(errors="replace")):
                    called.setdefault(name, source.relative_to(ROOT))
    lacking = ["%s (%s)" % row for row in sorted(called.items()) if row[0] not in known | NOT_CALLED]
    check(len(called) > 5 and not lacking, "races: each call by which the port's threads wait for each other is followed",
          ", ".join(lacking))
