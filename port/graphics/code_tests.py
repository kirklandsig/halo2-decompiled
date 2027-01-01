"""Test how the port saves compiled pipelines and reuses them on the next start.
Start with run_code_test. CodeRuns.store checks the host driver's cache folder.
The other tests use a simulated driver's Vulkan pipeline cache.
The port implements these paths in graphics_code.c and vulkan/driver_code.h."""

import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import time

from card_tests import watch_library_path, watch_lines
from graphics_tools import (
    GRAPHICS, LINK, LINK_LIBS, OUT, ROOT, RUNTIME_CC, SOFTWARE_VULKAN_DEVICE, WATCH_FILE, build_test, build_watch,
    no_card_limit, run)

CODE_FILE = "driver-code.bin"
CODE_FOLDER = "driver-code"
FAILURE_SUBMISSION = "6"        # submission on which the simulated device hangs or is lost
CODE_MS = 40                    # how long the stand-in's driver compiles a pipeline
CODE_HEAD = 32                  # bytes in the simulated driver's cache header
FILE_HEADER_ALLOWANCE = 100     # room for the port's header around the driver cache
CODE_MOST = CODE_HEAD + 12 * 256    # the "few" build allows the header and 12 pipeline records

# Each build gives the test, the compiler options and the source files to rebuild with those options.
# "soon" and "again" shorten the delay before saving. "again" also tests device loss and recovery.
# "once" keeps the usual delay, so the device is lost before the first save.
BOTH = ("graphics_vulkan", "graphics_code")
PROGRAMS = {"plain": ("levels_test", [], ()),
            "soon": ("levels_test", ["-DPORT_VK_CODE_REST=100"], BOTH),
            "few": ("levels_test", ["-DPORT_CODE_BYTES=%du" % CODE_MOST], BOTH),
            "again": ("watch_test", ["-DPORT_VK_CODE_REST=100"], BOTH),
            "once": ("watch_test", [], ())}


def build_program(name, objs, log):
    """Build one variant from PROGRAMS and return its executable path or None on failure.
    Recompile the listed device files with the variant's options and replace their
    objects in the link. The test's own object must already exist."""
    test, options, files = PROGRAMS[name]
    for n in files:
        source, made = (GRAPHICS / (n + ".c")).relative_to(ROOT), OUT / ("code_%s_%s.o" % (name, n))
        if run(RUNTIME_CC + options + ["-c", str(source), "-o", str(made)], log).returncode:
            return None
    # Substitute the rebuilt objects in the original link order.
    parts = [str(OUT / ("code_%s_%s" % (name, pathlib.Path(o).name)))
             if pathlib.Path(o).stem in files else str(o) for o in objs]
    exe = OUT / ("code_" + name)
    # compile_and_link_test would print errors at once. These builds go side by side: what the compiler says of each goes into
    # the log, and run_code_test reports once, when all are through, if one of them failed.
    p = run(LINK + [str(OUT / (test + ".o"))] + parts + LINK_LIBS + ["-o", str(exe)], log)
    return exe if p.returncode == 0 else None


def recovery_args(*, losses, reopenings, backend_active, pause_ms):
    """Arguments for watch_test.cpp's again_part, including the expected final backend state."""
    return "again", losses, reopenings, int(backend_active), pause_ms


class DriverCounts(list):
    """The numbers of the watch's CODE line, with names for the four that the tests read. A line that breaks off has
    fewer: the names of those that are missing read as 0. CodeRuns.go() reports such a line unless until is set,
    since the test may then stop the run at any point."""

    def number(self, index):
        return self[index] if index < len(self) else 0

    compiled = property(lambda self: self.number(0))
    hits = property(lambda self: self.number(1))
    initial_bytes = property(lambda self: self.number(2))   # bytes given to the first device
    requests = property(lambda self: self.number(3))        # requests for cache data


class CodeRuns:
    """The programs' runs, in chains that go side by side: each chain is a method with a root folder of its own, and what
    is wrong goes into a list."""

    def __init__(self, folder, programs):
        self.folder, self.programs = folder, programs
        self.wrong, self.runs = [], []
        self.cache_errors = []  # Cache expectations apply only when Vulkan is available.

    def environment(self, root, log, settings):
        """a run's variables; log: the stand-in's report, None for a run on the host's own driver"""
        env = dict((n, v) for n, v in os.environ.items() if not n.startswith(("HALO2_PORT_", "WATCH_", "MESA_", "XDG_")))
        env.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0", HALO2_PORT_ROOT=str(root))
        env.setdefault("LP_NUM_THREADS", "2")
        # (the store of the host's own driver, where the port names none)
        env["XDG_CACHE_HOME"] = str(self.folder / "store")
        if log is not None:
            env.update(WATCH_LOG=str(log), WATCH_CODE=str(CODE_MS), MESA_SHADER_CACHE_MAX_SIZE="1G")
            env["LD_LIBRARY_PATH"] = watch_library_path(self.folder, env)
        if "WATCH_CARDS" not in settings:       # (else one of the made-up cards)
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        env.update(settings)
        return no_card_limit(env)

    @staticmethod
    def finish(p, until):
        """Wait for a started program and return its exit status.
        Kill it and return "killed" once the file UNTIL exists, or "timeout" after 240 seconds."""
        began = time.monotonic()
        while p.poll() is None and time.monotonic() - began < 240:
            if until is not None and until.exists():
                p.kill()
                return "killed"
            time.sleep(0.005)
        if p.poll() is None:
            p.kill()
            return "timeout"
        return p.wait()

    def go(self, root, name, program="plain", words=("levels", 2), watch=True, until=None, **settings):
        """Run one program and record failures, ignoring exit status when until is set.
        Return its picture hashes, output lines, status and elapsed seconds.
        The driver counts in "code" default to zero without a CODE report."""
        log = self.folder / ("%s.log" % name)
        log.unlink(missing_ok=True)
        began = time.monotonic()
        with open(self.folder / ("%s.out" % name), "w+", errors="replace") as out:
            with subprocess.Popen([str(self.programs[program])] + [str(w) for w in words], cwd=ROOT, stdout=out,
                                  stderr=subprocess.STDOUT, env=self.environment(root, log if watch else None, settings)) as p:
                status = self.finish(p, until)
            out.seek(0)
            lines = out.read().splitlines()
        took = time.monotonic() - began
        found = watch_lines(log)
        code_line = next((line for line in found if line.startswith("CODE ")), None)
        code = DriverCounts(map(int, re.findall(r"\d+", code_line))) if code_line else DriverCounts([0] * 4)
        if status != 0 and until is None:
            self.wrong.append("%s: ended with %s" % (name, status))
        if len(code) < 4 and until is None:
            self.wrong.append("%s: the CODE line breaks off after %s" % (name, code))
        self.wrong.extend("%s: %s" % (name, line) for line in found if line.startswith("REPORT "))
        self.wrong.extend("%s: %s" % (name, line) for line in lines if line.startswith("FAIL"))
        self.runs.append(name)
        return {"hashes": [line for line in lines if line.startswith("hash ")], "code": code, "took": took, "lines": lines,
                "status": status}

    def root(self, name, make=True):
        """Return the root path for this test. Remove the old folder even when make is false.
        Create a new folder only when make is true."""
        path = self.folder / ("root-" + name)
        shutil.rmtree(path, ignore_errors=True)
        if make:
            path.mkdir(parents=True)
        return path

    def check(self, good, what):
        if not good:
            self.wrong.append(what)
            self.cache_errors.append(what)

    def first_of(self, name, got):
        """Check that a first start compiled pipelines and gave its first device no saved code."""
        self.check(got["code"].compiled > 0 and got["code"].initial_bytes == 0,
                   "%s: a first start that compiled nothing or was given code: %s" % (name, got["code"]))

    def second_of(self, name, got, first):
        """Check that a second start compiled nothing, reused the saved code and drew the first start's picture."""
        code = got["code"]
        self.check(code.compiled == 0 and code.hits >= first["code"].compiled and code.initial_bytes > CODE_HEAD,
                   "%s: a second start that compiled what the first had: %s after %s" % (name, code, first["code"]))
        self.check(got["hashes"] and got["hashes"] == first["hashes"], "%s: another picture" % name)

    def turns(self):
        """Check three pairs of starts, deleting the cache before each pair.
        Return the number of pipelines compiled on the first start of the last pair
        and two lists of times in seconds, one for first starts and one for second starts."""
        times, home = ([], []), self.root("turns")
        for turn in range(3):
            (home / CODE_FILE).unlink(missing_ok=True)
            first = self.go(home, "first-%d" % turn)
            second = self.go(home, "second-%d" % turn)
            self.first_of("turns", first)
            self.second_of("turns", second, first)
            times[0].append(first["took"])
            times[1].append(second["took"])
        self.check(sorted(os.listdir(home)) == [CODE_FILE], "turns: left in the port's folder: %s" % os.listdir(home))
        return first["code"].compiled, times

    def off(self):
        """Check that HALO2_PORT_DRIVER_CODE=0 saves no code and supplies none from an empty folder.
        Check too that the port does not create a root folder that is missing."""
        home = self.root("off")
        counts = [self.go(home, "off-%d" % n, HALO2_PORT_DRIVER_CODE="0")["code"] for n in range(2)]
        self.check(all(c.compiled > 0 and not c.initial_bytes and not c.requests for c in counts) and not os.listdir(home),
                   "off: code kept all the same: %s, %s" % (counts, os.listdir(home)))
        nowhere = self.root("nowhere", make=False)
        got = self.go(nowhere, "nowhere")
        self.check(got["code"].compiled > 0 and not nowhere.exists(), "nowhere: a folder made for the code")

    def damaged(self):
        """Check that rebuilding each damaged file preserves the picture and gives no graphics message about code.
        Check the last rebuild for reusable code."""
        home = self.root("damaged")
        first = self.go(home, "whole")
        kept = (home / CODE_FILE).read_bytes() if (home / CODE_FILE).exists() else b""
        self.check(kept, "damaged: no file after the first start")
        if not kept:
            return
        half = len(kept) // 2
        for name, bytes_ in (("turned", kept[:half] + bytes([kept[half] ^ 1]) + kept[half + 1:]), ("cut", kept[:half]),
                             ("other", b"something else"), ("empty", b"")):
            (home / CODE_FILE).write_bytes(bytes_)
            got = self.go(home, "damaged-" + name)
            told = [line for line in got["lines"] if line.startswith("graphics:") and "code" in line]
            self.first_of("damaged-" + name, got)
            self.check(got["hashes"] == first["hashes"], "damaged-%s: another picture" % name)
            self.check(not told, "damaged-%s: a word to the player: %s" % (name, told))
        self.second_of("damaged", self.go(home, "mended"), first)

    def cards(self):
        """Check that a card gets no code saved for another card.
        A second start on the same card must reuse that card's own code."""
        home = self.root("cards")
        self.first_of("cards", self.go(home, "card", WATCH_CARDS="discrete"))
        other = self.go(home, "card-other", WATCH_CARDS="second")
        self.first_of("cards, another one", other)
        self.second_of("cards", self.go(home, "card-again", WATCH_CARDS="second"), other)

    def killed(self):
        """Check that the cache file is whole when the program is killed right after writing it.
        The next start must find pipelines in the file."""
        home = self.root("killed")
        got = self.go(home, "killed", "soon", until=home / CODE_FILE)
        self.check(got["status"] == "killed", "killed: no code written while the program ran")
        code = self.go(home, "killed-next")["code"]
        self.check(code.hits > 0 and code.initial_bytes > CODE_HEAD, "killed: nothing of it found: %s" % code)

    def most(self):
        """Check that a pipeline cache that outgrows its size limit is discarded and started anew.
        The second run loads and deletes the first run's cache. The third starts empty and saves a new one."""
        home = self.root("most")
        for turn, name in enumerate(("most-first", "most-second", "most-third")):
            got = self.go(home, name, "few")
            size = (home / CODE_FILE).stat().st_size if (home / CODE_FILE).exists() else 0
            self.check(size <= CODE_MOST + FILE_HEADER_ALLOWANCE, "%s: a file of %d bytes" % (name, size))
            self.check((got["code"].initial_bytes > 0) == (turn == 1) and (size > 0) == (turn != 1),
                       "%s: not begun anew when it was too much: %s, %d bytes" % (name, got["code"], size))

    def slow(self):
        """Check that a first start compiles pipelines and leaves a cache file
        even when the driver takes 1.5 seconds to return the cache data."""
        home = self.root("slow")
        self.first_of("slow", self.go(home, "slow", WATCH_SLOW="vkGetPipelineCacheData:1500"))
        self.check((home / CODE_FILE).exists(), "slow: nothing written")

    def lost(self):
        """Check that the first device receives saved code before a loss or hang, then test recovery.
        In the last case, start empty so the driver compiles and the cache writer asks for its bytes.
        Ask the driver to delay that call by 60 seconds. The program must finish in under 40.
        Pause 50 ms per frame while the device is lost or another card is in use, to allow retries."""
        recovered = recovery_args(losses=1, reopenings=1, backend_active=True, pause_ms=50)
        stopped = recovery_args(losses=1, reopenings=0, backend_active=False, pause_ms=50)
        hang = {"WATCH_HANG": FAILURE_SUBMISSION, "HALO2_PORT_VULKAN_WAIT": "3"}
        for name, words, settings in (("lost", recovered, {"WATCH_LOST": FAILURE_SUBMISSION}),
                                      ("hangs", recovered, hang),
                                      ("hangs-asked", stopped, dict(hang, WATCH_SLOW="vkGetPipelineCacheData:60000"))):
            home, hang_during_save = self.root(name), name == "hangs-asked"
            if not hang_during_save:
                self.go(home, name + "-before", "again", ("again",), WATCH_CARDS="discrete")
                self.check((home / CODE_FILE).exists(), "%s: no code written before" % name)
            got = self.go(home, name, "again", words, WATCH_CARDS="discrete", **settings)
            self.check(got["code"].compiled > 0 and got["took"] < 40
                       if hang_during_save else got["code"].initial_bytes > CODE_HEAD,
                       "%s: %s, %.0f s" % (
                           name, "nothing compiled, or the driver waited for" if hang_during_save
                           else "no code given to the first device", got["took"]))
            # Only the stalled cache writer should leave a thread in the driver.
            self.check(any("keeps a thread of the port" in line for line in got["lines"]) == hang_during_save,
                       "%s: the log on a thread left in the driver: %s" % (name, got["lines"][:6]))

    def lost_last(self):
        """Check that the port saves no cache file when it loses the device before the first save.
        The port does not reopen the device. The simulated driver reports an error
        if the port asks the lost device for cache data."""
        home = self.root("lost-last")
        words = recovery_args(losses=1, reopenings=0, backend_active=False, pause_ms=0)
        got = self.go(home, "lost-last", "once", words, WATCH_CARDS="discrete", WATCH_LOST=FAILURE_SUBMISSION,
                      HALO2_PORT_VULKAN_AGAIN="0")
        self.check(got["code"].compiled > 0, "lost-last: nothing compiled")
        self.check(not (home / CODE_FILE).exists(), "lost-last: a lost device's code kept")

    def store(self):
        """Test the host driver's cache folder, including damaged files and the player's settings.
        Return the number of files other than the index after the first run, or None if Vulkan is unavailable."""
        home = self.root("store")
        place = home / CODE_FOLDER

        def files():
            return sorted(p for p in place.rglob("*") if p.is_file() and p.name != "index")
        first = self.go(home, "store-first", watch=False)
        if "backend vulkan" not in "\n".join(first["lines"]):
            if "backend headless" not in first["lines"] or "done 0" not in first["lines"]:
                self.wrong.append("store-first: no completed fallback")
            return None
        first_files = files()
        self.check(first_files, "store: the driver put nothing into the folder")
        second = self.go(home, "store-second", watch=False)
        # The host driver reports no compilation count. We can compare only cache paths and picture hashes.
        second_files = files()
        self.check(second_files == first_files,
                   "store: the cache file paths changed on the second start (before %d, after %d)" %
                   (len(first_files), len(second_files)))
        self.check(first["hashes"], "store: no picture hashes on the first start")
        self.check(second["hashes"] == first["hashes"], "store: the picture hashes changed on the second start")
        # A driver may have replaced files on the second start. Damage the files it left behind.
        for k, path in enumerate(second_files):
            bytes_ = path.read_bytes()
            path.write_bytes(bytes_[:len(bytes_) // 2] if k % 3 == 0 else b"x" * len(bytes_) if k % 3 == 1 else
                             bytes_[:-9] + b"damaged!!")
        got = self.go(home, "store-damaged", watch=False)
        self.check(got["hashes"] == first["hashes"], "store: another picture from a damaged folder")
        for name, words in (("off", {"HALO2_PORT_DRIVER_CODE": "0"}), ("own", {"MESA_SHADER_CACHE_DIR": str(self.folder / "mine")})):
            away = self.root("store-" + name)
            self.go(away, "store-" + name, watch=False, **words)
            self.check(not (away / CODE_FOLDER).exists(), "store: a folder made with the word %s" % words)
        self.check((self.folder / "mine").exists(), "store: the player's own folder was not used")
        return len(first_files)


def run_code_test(objs, log, report):
    """Test two ways to keep compiled pipelines between runs. The simulated driver uses a Vulkan cache object.
    The host driver uses its own folder. Check reuse, picture hashes and recovery from unusable caches.
    Return 0 on success or when the host cannot run Vulkan, 1 on failure."""
    folder = build_watch("code", log, report)
    if folder is None:
        return 1
    tests = sorted(set(test for test, _, _ in PROGRAMS.values()))
    programs = {}
    if all(build_test(test + ".cpp", objs, log) for test in tests):
        with concurrent.futures.ThreadPoolExecutor(len(PROGRAMS)) as pool:
            programs = dict(zip(PROGRAMS, pool.map(lambda name: build_program(name, objs, log), PROGRAMS)))
    if not programs or not all(programs.values()):
        report.append("the driver's code kept: did not build")
        return 1
    code = CodeRuns(folder, programs)
    chains = (code.store, code.off, code.damaged, code.cards, code.killed, code.most, code.slow, code.lost, code.lost_last)
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        futures = [pool.submit(chain) for chain in chains]
        # Only store returns a count. Check every other chain for exceptions too.
        kept = futures[0].result()
        for future in futures[1:]:
            future.result()
    if kept is None:
        failed = [line for line in code.wrong if line not in code.cache_errors]
        if failed:
            report.extend("  FAIL code: %s" % line for line in failed)
            return 1
        report.append("the driver's code kept: NOT RUN: no Vulkan here")
        return 0
    # (alone: the times are reported side by side)
    compiled, times = code.turns()
    first, second = (", ".join("%.1f" % t for t in some) for some in times)
    report.append("the driver's code kept from start to start (levels_test.cpp, watch_test.cpp, %s): %d runs, %d wrong; a driver "
                  "that takes %d ms a pipeline compiled %d at a first start and none at the second: %s s, then %s; the driver on "
                  "the processor kept %d files" % (WATCH_FILE, len(code.runs), len(code.wrong), CODE_MS, compiled, first, second,
                                                   kept))
    report.extend("  FAIL code: %s" % line for line in code.wrong)
    return 1 if code.wrong else 0
