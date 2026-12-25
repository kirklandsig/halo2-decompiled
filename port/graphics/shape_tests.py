"""Pipelines made ahead of their draws: the shapes kept from run to run, a level's shapes, those of the game's own passes,
and the driver's finished code."""

import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import time

import test_settings
from graphics_tools import (
    GRAPHICS, LINK, LINK_LIBS, OUT, ROOT, RUNTIME_CC, SOFTWARE_VULKAN_DEVICE, WATCH_FILE, build_test, build_watch,
    run, run_built)

LEVELS_SHAPES = 59               # the ways of a level's 24 materials
# the driver's code kept (graphics_code.c): how long the stand-in's driver compiles a pipeline, the head of an object's
# bytes, and a file's most in the build that holds few codes
CODE_FILE = "driver-code.bin"
CODE_FOLDER = "driver-code"
CODE_MS = 40
CODE_HEAD = 32
CODE_MOST = CODE_HEAD + 12 * 256


# the shapes kept from run to run: the test that draws with the most of them, and the fewest pipelines its draws need
SHAPES_TEST = "pixel_test.cpp"
SHAPES_AT_LEAST = 60
LEVELS_TEST = "levels_test.cpp"
LEVELS = 7
LEVELS_DRAWN = 28       # the ways of a level's 24 materials that it draws (of LEVELS_SHAPES, above)
LEVELS_OWN = 49         # the shapes its draws come to: with a small bitmap, one level alone, and with the whole one
LEVELS_ROOM = 96        # pipelines kept, less than two levels have
LEVELS_PLACES = 24      # a list cut short: fewer than a level's shapes,
LEVELS_FEW = 8          # and than those its first frame draws with
LEVELS_AGAIN, LEVELS_KEPT = 10, 20     # materials drawn before their level comes again, and the room then
LEVELS_SETTLED = 3      # from this many levels on the memory stays
LEVELS_GROWN = 100      # MB: less than one level's pipelines take
LEVELS_RUNS = (("damage", ["damage", 4000], None), ("headless", ["levels", LEVELS], None),
               ("ahead", ["levels", LEVELS], {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("short", ["levels", 4], {"HALO2_PORT_LEVEL_SHAPES": "0.02", "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}),
               ("off", ["levels", LEVELS], {"HALO2_PORT_LEVEL_SHAPES": "0", "HALO2_PORT_VULKAN_PIPELINES": "0"}),
               ("young", ["levels", 2], {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % LEVELS_ROOM}),
               ("quiet", ["quiet"], {"HALO2_PORT_VULKAN_PIPELINES": "1,0"}),
               ("trails-headless", ["trails"], None), ("trails", ["trails"], {"HALO2_PORT_OWN_SHAPES": "0"}),
               ("few", ["few"], {"HALO2_PORT_VULKAN_PIPELINES": "20,0"}),
               # (less room than a level's shapes, some of which it drew before: just now, or longer ago than a use counts)
               ("kept", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 1], {"HALO2_PORT_VULKAN_PIPELINES": "%d,1" % LEVELS_KEPT,
                                                                 "HALO2_PORT_OWN_SHAPES": "0"}),
               ("stayed", ["kept", LEVELS_AGAIN, LEVELS_KEPT, 40], {"HALO2_PORT_VULKAN_PIPELINES": "%d,1" % LEVELS_KEPT,
                                                                    "HALO2_PORT_OWN_SHAPES": "0"}),
               # open shapes alone, as where the processor draws
               ("open", ["levels", LEVELS], {"HALO2_PORT_VULKAN_OPEN_SHAPES": "1",
                                             "HALO2_PORT_VULKAN_PIPELINES": "%d,0" % LEVELS_ROOM}))

# the game's own passes (own_test.cpp): the shapes no material names made before their draws, on a computer's first
# start and later
OWN_TEST = "own_test.cpp"
OWN_PASSES = 137        # all of them, and those drawn on more maps than one
OWN_USUAL = 38
# (a room as large as the list: own_test.cpp's presents fill it with other pipelines, and what no draw uses goes at once)
OWN_RUNS = (("headless", 1, None), ("first", 0, {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_USUAL}),
            ("every", 1, {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}),
            # (every pipeline kept: else those unused for 20 seconds go, which is no longer than this test on a busy PC)
            ("seed", "1 few", {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": "0"}),
            ("check", 1, {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": "0", "HALO2_PORT_GRAPHICS_CHECK": "1"}),
            ("off", 1, {"HALO2_PORT_OWN_SHAPES": "0"}),
            # (a level's shapes not wanted: these have a setting of their own)
            ("alone", 1, {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_LEVEL_SHAPES": "0"}))
OWN_ROOM = 173          # room for all of them, and for some of the file's OWN_FILED
OWN_FILED = 147


def run_code_test(objs, log, report):
    """the driver's finished code kept from one start to the next (graphics_code.c, graphics_vulkan.c): levels_test.cpp
    and watch_test.cpp on a stand-in for a driver that compiles and keeps its code in the interface's object, and on the
    driver that draws on the processor, which keeps a folder of its own. Each chain of runs has a root of its own.
    Returns 0 when each second start finds what the first compiled and draws the same, and what is damaged, foreign, too
    much or not wanted costs nothing but the compiling"""
    folder = build_watch("code", log, report)
    if folder is None:
        return 1
    # (a build that writes soon after a pipeline, and one whose file holds few codes)
    def build(job):
        name, test, flags, files = job
        for n in files:
            if run(RUNTIME_CC + flags + ["-c", str((GRAPHICS / (n + ".c")).relative_to(ROOT)), "-o",
                                         str(OUT / ("%s_%s.o" % (name, n)))], log).returncode:
                return None
        parts = [str(OUT / ("%s_%s" % (name, pathlib.Path(o).name))) if pathlib.Path(o).stem in files else str(o) for o in objs]
        exe = OUT / name
        p = run(LINK + [str(OUT / (test + ".o"))] + parts + LINK_LIBS + ["-o", str(exe)], log)
        return exe if p.returncode == 0 else None
    if any(build_test(test + ".cpp", objs, log) is None for test in ("levels_test", "watch_test")):
        report.append("the driver's code kept: did not build")
        return 1
    both = ["graphics_vulkan", "graphics_code"]
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        plain, soon, few = pool.map(build, (("code_plain", "levels_test", [], []),
                                            ("code_soon", "levels_test", ["-DPORT_VK_CODE_REST=100"], both),
                                            ("code_few", "levels_test", ["-DPORT_CODE_BYTES=%du" % CODE_MOST], both)))
        again = build(("code_again", "watch_test", ["-DPORT_VK_CODE_REST=100"], both))
    if not (plain and soon and few and again):
        report.append("the driver's code kept: did not build")
        return 1

    wrong, runs = [], []

    def go(root, name, exe=plain, words=("levels", 2), watch=True, until=None, **more):
        """one run: its picture lines, the watch's faults, and compiled, found, bytes given, times asked"""
        env = dict((n, v) for n, v in os.environ.items() if not n.startswith(("HALO2_PORT_", "WATCH_", "MESA_", "XDG_")))
        env.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0", HALO2_PORT_ROOT=str(root))
        env.setdefault("LP_NUM_THREADS", "2")
        # (the store of the host's own driver, where the port names none)
        env["XDG_CACHE_HOME"] = str(folder / "store")
        kept = folder / ("%s.log" % name)
        kept.unlink(missing_ok=True)
        if watch:
            env.update(WATCH_LOG=str(kept), WATCH_CODE=str(CODE_MS), MESA_SHADER_CACHE_MAX_SIZE="1G")
            env["LD_LIBRARY_PATH"] = str(folder) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
        env.update(more)
        if "WATCH_CARDS" not in more:
            env["HALO2_PORT_VULKAN_DEVICE"] = os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)
        began, status = time.monotonic(), None
        with open(folder / ("%s.out" % name), "w+", errors="replace") as out, \
                subprocess.Popen([str(exe)] + [str(w) for w in words], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT, env=env) as p:
            while p.poll() is None and time.monotonic() - began < 240:
                if until is not None and until.exists():
                    p.kill()
                    status = "killed"
                    break
                time.sleep(0.005)
            if p.poll() is None:
                p.kill()
                status = status or "timeout"
            status = status or p.wait()
            out.seek(0)
            lines = out.read().splitlines()
        took = time.monotonic() - began
        found = kept.read_text(errors="replace").splitlines() if kept.exists() else []
        code = next(([int(n) for n in re.findall(r"\d+", line)] for line in found if line.startswith("CODE ")), [0, 0, 0, 0])
        if status != 0 and until is None:
            wrong.append("%s: ended with %s" % (name, status))
        wrong.extend("%s: %s" % (name, line) for line in found if line.startswith("REPORT "))
        wrong.extend("%s: %s" % (name, line) for line in lines if line.startswith("FAIL"))
        runs.append(name)
        return {"hashes": [line for line in lines if line.startswith("hash ")], "code": code, "took": took, "lines": lines,
                "status": status}

    def root(name, make=True):
        path = folder / ("root-" + name)
        shutil.rmtree(path, ignore_errors=True)
        if make:
            path.mkdir(parents=True)
        return path

    def check(good, what):
        if not good:
            wrong.append(what)

    def first_of(name, got):
        check(got["code"][0] > 0 and got["code"][2] == 0, "%s: a first start that compiled nothing or was given code: %s" % (
            name, got["code"]))

    def second_of(name, got, first):
        """nothing compiled, and the picture the same"""
        check(got["code"][0] == 0 and got["code"][1] >= first["code"][0] and got["code"][2] > CODE_HEAD,
              "%s: a second start that compiled what the first had: %s after %s" % (name, got["code"], first["code"]))
        check(got["hashes"] and got["hashes"] == first["hashes"], "%s: another picture" % name)

    def turns():
        """first and second starts in turns: the time each took"""
        times, home = ([], []), root("turns")
        for turn in range(3):
            (home / CODE_FILE).unlink(missing_ok=True)
            first = go(home, "first-%d" % turn)
            second = go(home, "second-%d" % turn)
            first_of("turns", first)
            second_of("turns", second, first)
            times[0].append(first["took"])
            times[1].append(second["took"])
        check(sorted(os.listdir(home)) == [CODE_FILE], "turns: left in the port's folder: %s" % os.listdir(home))
        return first["code"][0], times

    def off():
        home = root("off")
        got = [go(home, "off-%d" % n, HALO2_PORT_DRIVER_CODE="0") for n in range(2)]
        check(all(g["code"][0] > 0 and not g["code"][2] and not g["code"][3] for g in got) and not os.listdir(home),
              "off: code kept all the same: %s, %s" % ([g["code"] for g in got], os.listdir(home)))
        nowhere = root("nowhere", make=False)
        got = go(nowhere, "nowhere")
        check(got["code"][0] > 0 and not nowhere.exists(), "nowhere: a folder made for the code")

    def damaged():
        home = root("damaged")
        first = go(home, "whole")
        kept = (home / CODE_FILE).read_bytes() if (home / CODE_FILE).exists() else b""
        check(kept, "damaged: no file after the first start")
        if not kept:
            return
        half = len(kept) // 2
        for name, bytes_ in (("turned", kept[:half] + bytes([kept[half] ^ 1]) + kept[half + 1:]), ("cut", kept[:half]),
                             ("other", b"something else"), ("empty", b"")):
            (home / CODE_FILE).write_bytes(bytes_)
            got = go(home, "damaged-" + name)
            first_of("damaged-" + name, got)
            check(got["hashes"] == first["hashes"], "damaged-%s: another picture" % name)
            check(not any("code" in line for line in got["lines"] if line.startswith("graphics:")), "damaged-%s: a word to "
                  "the player: %s" % (name, [line for line in got["lines"] if line.startswith("graphics:")]))
        second_of("damaged", go(home, "mended"), first)

    def cards():
        home = root("cards")
        first = go(home, "card", WATCH_CARDS="discrete")
        first_of("cards", first)
        other = go(home, "card-other", WATCH_CARDS="second")
        first_of("cards, another one", other)
        second_of("cards", go(home, "card-again", WATCH_CARDS="second"), other)

    def killed():
        """stopped by force once its code was written: what is there is whole"""
        home = root("killed")
        got = go(home, "killed", soon, until=home / CODE_FILE)
        check(got["status"] == "killed", "killed: no code written while the program ran")
        got = go(home, "killed-next")
        check(got["code"][1] > 0 and got["code"][2] > CODE_HEAD, "killed: nothing of it found: %s" % got["code"])

    def most():
        home = root("most")
        for turn, name in enumerate(("most-first", "most-second", "most-third")):
            got = go(home, name, few)
            size = (home / CODE_FILE).stat().st_size if (home / CODE_FILE).exists() else 0
            check(size <= CODE_MOST + 100, "%s: a file of %d bytes" % (name, size))
            check((got["code"][2] > 0) == (turn == 1) and (size > 0) == (turn != 1), "%s: not begun anew when it was too much: "
                  "%s, %d bytes" % (name, got["code"], size))

    def slow():
        """the driver takes long over its bytes: the program's end waits for them, no frame does"""
        home = root("slow")
        first_of("slow", go(home, "slow", WATCH_SLOW="vkGetPipelineCacheData:1500"))
        check((home / CODE_FILE).exists(), "slow: nothing written")

    def lost():
        # (the last: the device stops answering while the driver is asked for its bytes, and that thread stays with it. It is
        # a first start, as nothing is asked of a driver that compiled nothing. Each rests a frame while there is no device:
        # without that the frames can be over before the card is asked for again)
        for name, words, setting in (("lost", "1 1 1 50", {"WATCH_LOST": "6"}),
                                     ("hangs", "1 1 1 50", {"WATCH_HANG": "6", "HALO2_PORT_VULKAN_WAIT": "3"}),
                                     ("hangs-asked", "1 0 0 50", {"WATCH_HANG": "6", "HALO2_PORT_VULKAN_WAIT": "3",
                                                                  "WATCH_SLOW": "vkGetPipelineCacheData:60000"})):
            home, asked = root(name), name == "hangs-asked"
            if not asked:
                go(home, name + "-before", again, ("again",), WATCH_CARDS="discrete")
                check((home / CODE_FILE).exists(), "%s: no code written before" % name)
            got = go(home, name, again, ["again"] + words.split(), WATCH_CARDS="discrete", **setting)
            check(got["code"][0] > 0 and got["took"] < 40 if asked else got["code"][2] > CODE_HEAD, "%s: %s, %.0f s" % (
                  name, "nothing compiled, or the driver waited for" if asked else "no code given to the first device",
                  got["took"]))
            # (the log says it when a thread was in the driver, so when the driver was asked)
            check(any("keeps a thread of the port" in line for line in got["lines"]) == asked,
                  "%s: the log on a thread left in the driver: %s" % (name, got["lines"][:6]))

    def store():
        """the driver on the processor: its own folder in the port's"""
        home, place = root("store"), root("store") / CODE_FOLDER
        files = lambda: sorted(p for p in place.rglob("*") if p.is_file() and p.name != "index")   # noqa: E731
        first = go(home, "store-first", watch=False)
        if "backend vulkan" not in "\n".join(first["lines"]):
            return False
        there = files()
        check(there, "store: the driver put nothing into the folder")
        second = go(home, "store-second", watch=False)
        check(files() == there and second["hashes"] == first["hashes"], "store: a second start compiled again (%d files, then "
              "%d), or drew another picture" % (len(there), len(files())))
        for k, path in enumerate(there):
            bytes_ = path.read_bytes()
            path.write_bytes(bytes_[:len(bytes_) // 2] if k % 3 == 0 else b"x" * len(bytes_) if k % 3 == 1 else
                             bytes_[:-9] + b"damaged!!")
        got = go(home, "store-damaged", watch=False)
        check(got["hashes"] == first["hashes"], "store: another picture from a damaged folder")
        for name, words in (("off", {"HALO2_PORT_DRIVER_CODE": "0"}), ("own", {"MESA_SHADER_CACHE_DIR": str(folder / "mine")})):
            away = root("store-" + name)
            go(away, "store-" + name, watch=False, **words)
            check(not (away / CODE_FOLDER).exists(), "store: a folder made with the word %s" % words)
        check((folder / "mine").exists(), "store: the player's own folder was not used")
        return len(there)
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        others = [pool.submit(chain) for chain in (store, off, damaged, cards, killed, most, slow, lost)]
        for other in others:
            other.result()
    kept = others[0].result()
    if kept is False:
        report.append("the driver's code kept: NOT RUN: no Vulkan here")
        return 0
    # (alone: the times are compared)
    codes, times = turns()
    report.append("the driver's code kept from start to start (levels_test.cpp, watch_test.cpp, %s): %d runs, %d wrong; a driver "
                  "that takes %d ms a pipeline compiled %d at a first start and none at the second: %s s, then %s; the driver on "
                  "the processor kept %d files" % (WATCH_FILE, len(runs), len(wrong), CODE_MS, codes,
                                                   ", ".join("%.1f" % t for t in times[0]), ", ".join("%.1f" % t for t in times[1]),
                                                   kept))
    report.extend("  FAIL code: %s" % line for line in wrong)
    return 1 if wrong else 0


def run_shapes_test(objs, log, report):
    """SHAPES_TEST on Vulkan with the shapes kept from run to run (graphics_shapes.c): once with no list
    yet, then twice at once on the list that run left, one waiting for the whole list before its first draw and one
    drawing while it is made. Every run's checks pass and its drawn frames are the first's; the first run's draws
    make every pipeline, one more than the others' draws need, which comes first, so that no shape has the same
    number in the others; the waiting run's draws make none and take all but that one; the other's take, or make,
    each"""
    exe = build_test(SHAPES_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % SHAPES_TEST)
        return 1
    lists = dict((tag, OUT / ("shapes-%s.bin" % tag)) for tag in ("first", "waits", "draws"))
    for path in lists.values():
        if path.exists():
            path.unlink()
    clean = test_settings.fresh()
    clean.update(HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_RASTER_THREADS="4",
                 HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE),
                 # (the whole list made, none of it given back: more shapes than the software device keeps)
                 HALO2_PORT_VULKAN_PIPELINES="0",
                 # (nor the game's own passes, one of which has a shape of this test's)
                 HALO2_PORT_OWN_SHAPES="0")

    def kept(tag):
        env = dict(clean, **{"first": {"PIXEL_TEST_SHAPE_FIRST": "1"}, "waits": {"HALO2_PORT_SHAPES_WAIT": "1"},
                             "draws": {}}[tag])
        result = run_built(exe, log, env, "vulkan-shapes-" + tag, lists[tag])
        lines = result["output"].splitlines()
        counts = next(([int(n) for n in line.split()[1:]] for line in lines if line.startswith("shapes ")), [0] * 5)
        checks = [state for checks in result["calls"].values() for state, _ in checks]
        fine = result["status"] == 0 and result["done"] and checks and all(state == "PASS" for state in checks)
        return {"counts": counts, "fine": fine, "drawn": [line for line in lines if line.startswith("drawn ")],
                "vulkan": any(line.startswith("backend vulkan") for line in lines), "checks": len(checks)}

    runs = {"first": kept("first")}
    if not runs["first"]["vulkan"]:
        report.append("the shapes kept from run to run (%s): NOT RUN: no Vulkan here" % SHAPES_TEST)
        return 0
    if not lists["first"].exists():
        report.append("the shapes kept from run to run (%s): the first run left no list" % SHAPES_TEST)
        return 1
    for tag in ("waits", "draws"):
        shutil.copy(lists["first"], lists[tag])
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        runs.update(zip(("waits", "draws"), pool.map(kept, ("waits", "draws"))))
    first, waits, draws = (runs[tag]["counts"] for tag in ("first", "waits", "draws"))
    good = all(r["fine"] and r["drawn"] and r["drawn"] == runs["first"]["drawn"] for r in runs.values()) and \
        first[:4] == [0, 0, 0, 0] and first[4] >= SHAPES_AT_LEAST and waits == [first[4]] * 2 + [first[4] - 1, 0, 0] and \
        draws[0] == first[4] and draws[2] + draws[4] == first[4] - 1
    report.append("the shapes kept from run to run (%s, vulkan): %s: the first run made %d at its draws; on its list, "
                  "waited for: %d made ahead, %d taken, %d made at a draw; drawing at once: %d taken (%d waited for), %d "
                  "made at a draw; every run's %d checks and %d drawn frames %s" % (
                      SHAPES_TEST, "passes" if good else "FAILS", first[4], waits[1], waits[2], waits[4], draws[2],
                      draws[3], draws[4], runs["first"]["checks"], len(runs["first"]["drawn"]),
                      "the same" if all(r["fine"] and r["drawn"] == runs["first"]["drawn"] for r in runs.values())
                      else "NOT the same or not all passing"))
    for path in lists.values():
        if path.exists():
            path.unlink()
    return 0 if good else 1


def run_levels(exe, tag, words, settings):
    """one run of levels_test.cpp with these words, on the backend with these settings, or on the headless device (None):
    its status, its lines, and the numbers of some of them"""
    env = test_settings.fresh()
    env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
    env.setdefault("LP_NUM_THREADS", "2")
    if settings is not None:
        env.update(HALO2_PORT_VULKAN_OPEN_SHAPES="0")        # (as on a card)
        env.update(settings, HALO2_PORT_GRAPHICS="vulkan",
                   HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
    try:
        p = subprocess.run([str(exe)] + [str(w) for w in words], cwd=ROOT, capture_output=True, text=True,
                           errors="replace", timeout=300, env=env)
        output, status = p.stdout, p.returncode
    except subprocess.TimeoutExpired:
        output, status = "", "timeout"
    (OUT / ("levels-%s.out" % tag)).write_text(output)
    lines = output.splitlines()

    def numbers(word):
        return [[int(n) for n in line.split()[2:]] for line in lines if line.startswith(word + " ")]
    return {"status": status, "lines": lines, "level": numbers("level"), "kept": numbers("kept"),
            "memory": [n[0] for n in numbers("memory")], "hash": [line for line in lines if line.startswith("hash ")]}


def run_levels_with_lists(exe):
    """the runs of levels_test.cpp that read the list of shapes another one left, each chain of them beside the others:
    {name: result}"""
    def on_list(kept, **settings):
        return dict({"HALO2_PORT_SHAPES": str(kept), "HALO2_PORT_OWN_SHAPES": "0"},
                    **{"HALO2_PORT_" + name: value for name, value in settings.items()})
    room = "%d,0" % LEVELS_ROOM

    def second_start(kept):
        """the first level's shapes come from the list of a run with it alone, are given back while the others are there,
        and are wanted once more at the end"""
        got = {"listing": run_levels(exe, "listing", ["levels", 1], on_list(kept))}
        # (and read by a start that makes the open shapes alone: none of the list's is one of its draws')
        other_kind = kept.with_suffix(".settled")
        if kept.exists():
            shutil.copy(kept, other_kind)
        got["settled"] = run_levels(exe, "settled", ["levels", 1], on_list(other_kind, VULKAN_OPEN_SHAPES="1", SHAPES_WAIT="1"))
        other_kind.unlink(missing_ok=True)
        got["listed"] = run_levels(exe, "listed", ["levels", LEVELS], on_list(kept, VULKAN_PIPELINES=room))
        return got

    def half_a_list(kept):
        """a list with only one of the two forms its materials are drawn in"""
        return {"half": run_levels(exe, "half", ["levels", 1, "whole"], on_list(kept)),
                "halved": run_levels(exe, "halved", ["levels", 3], on_list(kept, VULKAN_PIPELINES=room))}

    def longer_than_the_room(kept):
        """a list longer than the room, with the level it begins with at the list's end"""
        return {"filling": run_levels(exe, "filling", ["levels", 3], on_list(kept)),
                "behind": run_levels(exe, "behind", ["levels", 1, "small", 2],
                                     on_list(kept, SHAPES_WAIT="1", VULKAN_PIPELINES=room))}

    def half_a_level(kept):
        """a level half of which the list knows, with places for no more shapes than that half: twice each if its open ones
        came before what the list does not know"""
        few = on_list(kept, LEVEL_SHAPES_MOST=str(LEVELS_PLACES))
        run_levels(exe, "knowing", ["part", LEVELS_PLACES // 2], few)
        got = {"known": run_levels(exe, "known", ["part"], few),
               "unknown": run_levels(exe, "unknown", ["part"], dict(few, HALO2_PORT_SHAPES="0"))}
        # (and what the list knows of a level is made past the most of its shapes: the run before drew all of it, and no
        # more than those few of the list are made at the start)
        got["filed"] = run_levels(exe, "filed", ["part"], on_list(kept, LEVEL_SHAPES_MOST=str(LEVELS_FEW),
                                                                  VULKAN_PIPELINES="%d,600" % LEVELS_FEW))
        return got

    def with_its_list(chain):
        kept = OUT / ("levels-%s.shapes" % chain.__name__)
        kept.unlink(missing_ok=True)
        got = chain(kept)
        kept.unlink(missing_ok=True)
        return got
    chains = (second_start, half_a_list, longer_than_the_room, half_a_level)
    with concurrent.futures.ThreadPoolExecutor(len(chains)) as pool:
        return {name: result for got in pool.map(with_its_list, chains) for name, result in got.items()}


# columns of "level": levels, passes told of, there already, put on the list, made, made in time, taken, made at a
# draw, milliseconds waited, drawn with an open one at first, of them at the end, and after the first frames; of
# "kept": given back drawn, given back undrawn, made again, there drawn, there ahead
def check_levels_made(got, check):
    """the shapes made ahead are all a level's draws want, whichever are made: every one, too few in the time given, none,
    or open ones alone"""
    ahead, short, off, young = (got[name] for name in ("ahead", "short", "off", "young"))
    check(len(ahead["level"]) == LEVELS + 1 and all(
        l[1] == l[3] == l[4] == l[5] == LEVELS_SHAPES and l[6] == LEVELS_DRAWN and l[7] == 0 and l[9] >= LEVELS_OWN and
        l[10] == 0 for l in ahead["level"][:-1]),
          "ahead: a level's shapes not all made before its first frame, or not all its draws found one: %s" % ahead["level"])
    # (the first level come again: beside those, every shape its draws came to when it was there, each made before its draw)
    check([l[1:8] + l[9:11] for l in ahead["level"][-1:]] == [[LEVELS_SHAPES, 0] + [LEVELS_SHAPES + LEVELS_OWN] * 3 + [LEVELS_OWN, 0, 0, 0]],
          "ahead: a level come again without what it drew before: %s" % ahead["level"][-1:])
    check(ahead["kept"] and all(k[3] + k[4] <= LEVELS_ROOM + LEVELS_OWN for k in ahead["kept"]) and
          sum(ahead["kept"][-1][:2]) >= (LEVELS - 2) * (LEVELS_SHAPES + LEVELS_OWN) and ahead["kept"][-1][2] > 0,
          "ahead: the pipelines past the room of %d not given back, or none made again: %s" % (LEVELS_ROOM, ahead["kept"][-1:]))
    # (one pipeline for a material, whatever its bitmaps' states, and no second start of a draw with another)
    check(len(got["open"]["level"]) == LEVELS + 1 and all(
        l[1] == l[3] == l[4] == LEVELS_SHAPES and l[6] == LEVELS_DRAWN and l[7] == l[9] == l[10] == 0 for l in got["open"]["level"]),
          "open: more than one pipeline for a material, or one made at a draw: %s" % got["open"]["level"])
    settled = [line.split()[1:] for line in got["settled"]["lines"] if line.startswith("list ")]
    check(settled == [[str(LEVELS_OWN), "0"]], "settled: of a list of settled shapes (on it, made at the start) some were made "
          "though the open ones are alone: %s" % settled)
    check(short["level"] and any(l[5] < l[1] for l in short["level"]), "short: the time given was enough for every level")
    check(short["level"] and all(l[10] == 0 for l in short["level"]), "short: a draw's own pipeline never came")
    check(off["level"] and all(l[0] == l[4] == l[9] == 0 for l in off["level"]) and off["kept"][-1][:2] == [0, 0],
          "off: something made ahead or given back")
    check(young["kept"] and young["kept"][-1][:2] == [0, 0], "young: a pipeline given back before its time: %s" % young["kept"][-1:])


def check_levels_listed(got, want, check):
    """what a list left by another run does for a level. WANT: the headless device's pictures"""
    check(len(got["listed"]["level"]) == LEVELS + 1 and all(l[7] == l[10] == 0 for l in got["listed"]["level"]),
          "listed: a shape of the list made at a draw: %s" % got["listed"]["level"])
    # (what the list knows of a level is made for it once more, so no draw needs an open one)
    check(len(got["listed"]["level"]) == LEVELS + 1 and got["listed"]["level"][-1][9] == 0,
          "listed: the level the list knows drawn with other shapes: %s" % got["listed"]["level"][-1:])
    # (and a form the list does not have finds the pass's open shape made)
    check(len(got["halved"]["level"]) == 4 and all(l[7] == l[10] == 0 for l in got["halved"]["level"]) and
          got["halved"]["level"][0][9] > 0,
          "halved: a form of a known pass that the list does not have made at a draw: %s" % got["halved"]["level"])
    # columns of "list": the shapes on the file's list, and those made at the start: the room's. The level drawn then has
    # all its shapes behind those: made when it comes, none at a draw and none stood in for
    behind = got["behind"]
    long_list = [[int(n) for n in line.split()[1:]] for line in behind["lines"] if line.startswith("list ")]
    check(long_list == [[3 * LEVELS_OWN, LEVELS_ROOM]], "behind: the list, or what the start made of it: %s" % long_list)
    check(len(behind["level"]) == 2 and all(l[7] == l[9] == l[10] == 0 for l in behind["level"]),
          "behind: shapes past the room on the list not made when their level came: %s" % behind["level"])
    check([line.split()[2:] for line in behind["hash"]] == [want[2].split()[2:]] * 2, "behind: not the headless device's pictures")
    # columns of "part": the shapes on the level's list, those it has no places for, pipelines made at the first frame's draws
    parts = [[[int(n) for n in line.split()[1:]] for line in got[name]["lines"] if line.startswith("part ")]
             for name in ("known", "unknown")]
    check(all(parts) and all(p[0][0] == LEVELS_PLACES for p in parts) and parts[0][0][2] <= parts[1][0][2],
          "known: more made at the draws of a level that the list half knows than with no list: %s, %s" % tuple(parts))
    # columns of "kept": the pipelines there once the room's rule had its say, made at the draws of what was drawn before
    for name in ("kept", "stayed"):
        again = [[int(n) for n in line.split()[1:]] for line in got[name]["lines"] if line.startswith("kept ")]
        check(again and again[0][0] <= LEVELS_KEPT and again[0][1] == 0,
              "%s: what the level drew before went for the room's sake, and shapes never drawn stayed: %s" % (name, again))
    filed = [[int(n) for n in line.split()[1:]] for line in got["filed"]["lines"] if line.startswith("part ")]
    check(filed and filed[0][0] > LEVELS_FEW and filed[0][2] == 0,
          "filed: what the list knows of a level made at its draws, past the most of its shapes: %s" % filed)


def check_levels_other(got, check):
    """the pipelines given back while nothing is drawn, a trail's shapes, and room for few"""
    # columns of "quiet": pipelines there before the presents alone, after them, given back in them, a state sent last
    # that names one of those
    quiet = [[int(n) for n in line.split()[1:]] for line in got["quiet"]["lines"] if line.startswith("quiet ")]
    check(len(quiet) == 2 and all(q[0] > 20 and q[1] <= 1 and q[3] == 0 for q in quiet),
          "quiet: the pipelines did not go, or the state sent last names one that did: %s" % quiet)
    # (what leaves a trail is no material, and is found among the level's tags all the same)
    trails = [line for line in got["trails"]["lines"] if line.startswith("trails ")]
    check(trails and trails[0].startswith("trails 0 made at a draw, ") and " 0 drawn" not in trails[0],
          "trails: a trail's shape not made before its draw: %s" % trails)
    check(len(got["trails"]["hash"]) == 2 and got["trails"]["hash"] == got["trails-headless"]["hash"],
          "trails: not the headless device's pictures: %s, %s" % (got["trails"]["hash"], got["trails-headless"]["hash"]))
    # columns of "few": made ahead for the level, of them there after presents alone with room for 20, and those though a
    # likelier one went
    few = [line.split()[1:] for line in got["few"]["lines"] if line.startswith("few ")]
    check(few == [[str(LEVELS_SHAPES), "20", "0"]], "few: not the least likely shapes given back: %s" % few)


def levels_memory(got, check):
    """the megabytes the program took from the level LEVELS_SETTLED on, with pipelines given back and with every one kept"""
    ahead, off = got["ahead"], got["off"]
    # (not the last, which has twice the pipelines)
    grown = max(ahead["memory"][LEVELS_SETTLED:-1], default=9999) - (ahead["memory"] + [0] * 3)[LEVELS_SETTLED - 1]
    grown_off = off["memory"][LEVELS - 1] - off["memory"][LEVELS_SETTLED - 1] if len(off["memory"]) > LEVELS else 0
    check(grown <= LEVELS_GROWN, "ahead: %d MB more after the last levels than after level %d" % (grown, LEVELS_SETTLED))
    check(grown_off > 2 * LEVELS_GROWN, "off: only %d MB more, so the memory says nothing" % grown_off)
    return grown, grown_off


def run_levels_test(objs, log, report):
    """levels_test.cpp in each of LEVELS_RUNS and with lists of shapes, at the same time: levels one after another with
    materials of their own. Returns 0 when every run draws the same pictures; when the shapes made ahead are all a level's
    draws want; when the pipelines not used for long go, and the program's memory then stays level from the third level
    on; and when a level's tables can be damaged anywhere without harm"""
    exe = build_test(LEVELS_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % LEVELS_TEST)
        return 1
    with concurrent.futures.ThreadPoolExecutor(len(LEVELS_RUNS) + 1) as pool:
        listed = pool.submit(run_levels_with_lists, exe)
        got = dict(zip([job[0] for job in LEVELS_RUNS], pool.map(lambda job: run_levels(exe, *job), LEVELS_RUNS)))
        got.update(listed.result())
    wrong = []

    def check(good, what):
        if not good:
            wrong.append(what)
    for name, result in got.items():
        check(result["status"] == 0, "%s: ended with %s" % (name, result["status"]))
        wrong.extend("%s: %s" % (name, line) for line in result["lines"] if line.startswith("FAIL "))
    want = got["headless"]["hash"]
    check(len(want) == LEVELS + 1 and len(set(line.split()[2] for line in want)) == LEVELS, "the levels' pictures differ")
    if not any(line.startswith("backend vulkan") for line in got["ahead"]["lines"]):
        report.append("levels one after another (%s): the walk through a level's materials %s; the rest NOT RUN: no Vulkan "
                      "here" % (LEVELS_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    for name in ("ahead", "short", "off", "young", "listed", "halved", "filling", "open", "settled"):
        have = got[name]["hash"]
        check(have and have[:-1] == want[:len(have) - 1], "%s: not the headless device's pictures" % name)
    check_levels_made(got, check)
    check_levels_listed(got, want, check)
    check_levels_other(got, check)
    grown, grown_off = levels_memory(got, check)
    report.append("levels one after another (%s): %d runs, %d wrong; %d levels, each with %d shapes made before its first "
                  "frame; %d of them drawn, for %d shapes of the draws, none made at a draw; %d MB more from level %d to the "
                  "last with %d pipelines kept, %d MB with every one kept" % (
                      LEVELS_TEST, len(got), len(wrong), LEVELS, LEVELS_SHAPES, LEVELS_DRAWN, LEVELS_OWN, grown,
                      LEVELS_SETTLED, LEVELS_ROOM, grown_off))
    report.extend("  FAIL levels: %s" % line for line in wrong[:20])
    return 1 if wrong else 0


def run_own_test(objs, log, report):
    """own_test.cpp in each of OWN_RUNS, at the same time, and two more with the list "seed" left. Returns 0
    when each of the game's own passes draws the software path's picture, with a pipeline made ahead and none made at its
    draw, also when a level comes after every pipeline was given back; and when a run that is told to make none makes them
    at the draws, so that the counts say something"""
    exe = build_test(OWN_TEST, objs, log)
    if exe is None:
        report.append("%s: did not build" % OWN_TEST)
        return 1

    def one(job):
        tag, rank, settings = job[:3]
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_SHAPES="0")
        env.setdefault("LP_NUM_THREADS", "2")
        shapes = OUT / ("own-%s.shapes" % tag)
        if settings is not None:
            shapes.unlink(missing_ok=True)
            if len(job) > 3:
                shutil.copy(OUT / ("own-%s.shapes" % job[3]), shapes)
            # (a level waits for all of its shapes, however busy the PC is)
            env.update({"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SHAPES": str(shapes), "HALO2_PORT_SHAPES_WAIT": "1",
                        "HALO2_PORT_LEVEL_SHAPES": "60",
                        "HALO2_PORT_VULKAN_DEVICE": os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE)}, **settings)
        try:
            p = subprocess.run([str(exe)] + str(rank).split(), cwd=ROOT, capture_output=True, text=True, errors="replace",
                               timeout=300, env=env)
            output, status = p.stdout, p.returncode
        except subprocess.TimeoutExpired:
            output, status = "", "timeout"
        (OUT / ("own-%s.out" % tag)).write_text(output)
        lines = output.splitlines()
        own = [[int(n) for n in line.split()[1:]] for line in lines if line.startswith("own ")]
        return {"status": status, "lines": lines, "own": own[0] if own else [0] * 5,
                "pictures": [line.split()[2] for line in lines if line.startswith("pass ")]}
    # (a list of other shapes, more than some runs below have room for: three levels of levels_test.cpp)
    filler, full = build_test(LEVELS_TEST, objs, log), OUT / "own-full.shapes"
    full.unlink(missing_ok=True)

    def fill():
        env = test_settings.fresh()
        env.update(HALO2_PORT_RASTER_THREADS="2", HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_SHAPES=str(full),
                   HALO2_PORT_OWN_SHAPES="0", HALO2_PORT_VULKAN_OPEN_SHAPES="0", LP_NUM_THREADS="2",
                   HALO2_PORT_VULKAN_DEVICE=os.environ.get("HALO2_PORT_VULKAN_DEVICE", SOFTWARE_VULKAN_DEVICE))
        subprocess.run([str(filler), "levels", "3"], cwd=ROOT, capture_output=True, timeout=300, env=env)
    with concurrent.futures.ThreadPoolExecutor(len(OWN_RUNS) + 1) as pool:
        filled = pool.submit(fill) if filler else None
        got = dict(zip([job[0] for job in OWN_RUNS], pool.map(one, OWN_RUNS)))
    if filled:
        filled.result()
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        jobs = [("later", 1, {"HALO2_PORT_OWN_SHAPES": "2", "HALO2_PORT_VULKAN_PIPELINES": str(3 * OWN_PASSES)}, "seed"),
                ("late", 1, {"HALO2_PORT_VULKAN_PIPELINES": "%d,0" % OWN_PASSES, "HALO2_PORT_OWN_SHAPES": "2"}, "seed")]
        if full.exists():
            jobs += [("behind", 1, {"HALO2_PORT_VULKAN_PIPELINES": "%d,600" % OWN_ROOM, "HALO2_PORT_OWN_SHAPES": "2",
                                    "HALO2_PORT_VULKAN_OPEN_SHAPES": "0"}, "full"),
                     ("turn", "1 turn", {"HALO2_PORT_VULKAN_PIPELINES": "0", "HALO2_PORT_OWN_SHAPES": "2",
                                         "HALO2_PORT_VULKAN_OPEN_SHAPES": "0",
                                         "HALO2_PORT_SHAPES_WAIT": "0"}, "full")]
        got.update(zip([job[0] for job in jobs], pool.map(one, jobs)))
    for tag in ("first", "every", "seed", "off", "alone", "check", "later", "late", "behind", "turn", "full"):
        (OUT / ("own-%s.shapes" % tag)).unlink(missing_ok=True)
    wrong = []

    def check(good, what):
        if not good:
            wrong.append(what)
    for name, result in got.items():
        check(result["status"] == 0, "%s: ended with %s" % (name, result["status"]))
        wrong.extend("%s: %s" % (name, line) for line in result["lines"] if line.startswith("FAIL "))
    want = got["headless"]["pictures"]
    check(len(want) == OWN_PASSES and len(set(want)) == OWN_PASSES, "headless: %d pictures, %d different, not %d" % (
        len(want), len(set(want)), OWN_PASSES))
    if not any(line.startswith("backend vulkan") for line in got["every"]["lines"]):
        report.append("the game's own passes (%s): the table %s; the rest NOT RUN: no Vulkan here" % (
            OWN_TEST, "FAILS" if wrong else "passes"))
        return 1 if wrong else 0
    for name, result in got.items():
        check(result["pictures"] == want[:len(result["pictures"])], "%s: not the headless device's pictures" % name)
    # columns of "own": passes, their shapes put on the list, made, taken by a draw, pipelines made at a draw
    check(got["first"]["own"] == [OWN_USUAL] * 4 + [0], "first: a usual pass's shape not made ahead: %s" % got["first"]["own"])
    check(got["every"]["own"] == [OWN_PASSES] * 4 + [0], "every: a pass's shape not made ahead: %s" % got["every"]["own"])
    # and of "again", drawn once more after a level has come: the passes a level has, pipelines given back before the first
    # draws and after them, pipelines made at the second draws: those of the menus' passes alone, and at the third: none.
    # "late" has them from the list "seed" left, which fills its room: those go before the first draws
    for name, passes in (("first", OWN_USUAL), ("every", OWN_PASSES), ("late", OWN_PASSES)):
        again = ([[int(n) for n in line.split()[1:]] for line in got[name]["lines"] if line.startswith("again ")] or [[0] * 5])[0]
        check((again[1] == 0) == (name != "late") and again[2] >= passes and 0 < again[0] and
              0 < again[3] <= passes - again[0] and again[4] == 0,
              "%s: the game's own given back before a draw, kept after it, or not made again for a level: %s" % (name, again))
    # ("still": what was there when a level came stays for the next seconds, but for the menus' passes)
    for name, passes in (("first", OWN_USUAL), ("every", OWN_PASSES)):
        levels = [int(line.split()[1]) for line in got[name]["lines"] if line.startswith("again ")]
        still = [int(line.split()[1]) for line in got[name]["lines"] if line.startswith("still ")]
        check(len(still) == 1 and levels and still[0] <= passes - levels[0],
              "%s: pipelines that were there when a level came went before its draws: %s" % (name, still))
    # (nothing given back: a level's arrival costs a draw nothing, also one whose own pipeline was just being made)
    for name in ("seed", "check", "later"):
        check(any(line.startswith("again ") and line.split()[4:] == ["0", "0"] for line in got[name]["lines"]),
              "%s: a pipeline made at a draw after a level came: %s" % (
                  name, [line for line in got[name]["lines"] if line.startswith("again ")]))
    check(got["check"]["own"][0] == OWN_PASSES and got["check"]["own"][4] == 0, "check: a pipeline made at a draw")
    check(got["off"]["own"] == [OWN_PASSES, 0, 0, 0, OWN_PASSES], "off: not every shape made at its draw: %s" % got["off"]["own"])
    check(got["alone"]["own"] == [OWN_PASSES] * 4 + [0], "alone: a pass's shape not made ahead as a level's are off: %s" %
          got["alone"]["own"])
    # (a file with more shapes than there is room for leaves the game's own their places, and their turn before its own)
    check("behind" in got and got["behind"]["own"] == [OWN_PASSES] * 4 + [0],
          "behind: a pass's shape not made ahead with a file that fills the room: %s" % got.get("behind", {}).get("own"))
    turn = [[int(n) for n in line.split()[1:]] for line in got["turn"]["lines"] if line.startswith("turn ")] if "turn" in got else []
    check(turn and turn[0][:3] == [OWN_PASSES, OWN_PASSES, OWN_FILED] and turn[0][3] < OWN_FILED // 2,
          "turn: the game's own passes made after the file's: %s" % turn)
    # (what the list has by its draw's own shape is not taken from the game's)
    check(got["later"]["own"][4] == 0 and got["later"]["own"][1] < OWN_PASSES, "later: a shape of the list made again: %s" %
          got["later"]["own"])
    report.append("the game's own passes (%s): %d runs, %d wrong; %d passes, each drawn as the software path draws it with a "
                  "pipeline made before its draw; %d of them made with the default on the processor" % (
                      OWN_TEST, len(got), len(wrong), OWN_PASSES, OWN_USUAL))
    for line in wrong[:20]:
        report.append("  FAIL own: %s" % line)
    return 1 if wrong else 0
