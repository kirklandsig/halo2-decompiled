#!/usr/bin/env python3
"""port/speed/test.py: checks port/speed's harness with no game data.

    python3 port/speed/test.py

Builds the sampler (port/speed/host/sampler.c) and a small 32-bit program
of its own, runs the program under the sampler and checks what it wrote;
then checks run.py's reading of a run (the windows between gamepad
presses, frames a second, the stages) on a run folder it makes itself,
and the command run.py gives port/play. Needs clang, nm and addr2line;
no game data, no Wine. Exit 0 when every check passes. Everything it
writes goes under build/speed/test/.
"""

import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import few  # noqa: E402
import run  # noqa: E402
import turns  # noqa: E402
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)

OUT = os.path.join(ROOT, "build", "speed", "test")

# the program the sampler is checked on: two functions of known work on the
# main thread (three parts to one), one in a thread that starts with every
# signal blocked (as the host Vulkan device's threads do), and a start that
# runs the program again once, as the port's start-up can
PROGRAM = r"""
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
volatile double sink;
__attribute__((noinline)) void speed_test_three(long n) { double x = 0; long i; for (i = 0; i < n; i++) x += i * 0.5; sink = x; }
__attribute__((noinline)) void speed_test_one(long n) { double x = 0; long i; for (i = 0; i < n; i++) x += i * 0.25; sink = x; }
__attribute__((noinline)) void speed_test_blocked(long n) { double x = 0; long i; for (i = 0; i < n; i++) x += i * 0.125; sink = x; }
static void *worker(void *argument) { (void)argument; speed_test_blocked(150000000); return NULL; }
int main(int argc, char **argv, char **envp)
{
	pthread_t thread;
	sigset_t all, old;
	if (argc < 2) {
		char *again[] = { argv[0], "again", NULL };
		speed_test_one(20000000);
		execve("/proc/self/exe", again, envp);
		return 3;
	}
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &old);
	pthread_create(&thread, NULL, worker, NULL);
	pthread_sigmask(SIG_SETMASK, &old, NULL);
	speed_test_three(300000000);
	speed_test_one(100000000);
	pthread_join(thread, NULL);
	return 0;
}
"""

# a program that ends as the port's run image does: a function given
# to exit after main began ends the process at once with _exit, before any
# destructor. Its own nanosleep stops the sampler's writer for good first, so the
# samples of the work after that reach the file at the end of the run or never
END_PROGRAM = r"""
#define _GNU_SOURCE
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static volatile int ending;
volatile double sink;
int nanosleep(struct timespec const *wait, struct timespec *left)
{
	while (ending)
		pause();
	return (int)syscall(SYS_nanosleep, wait, left);
}
__attribute__((noinline)) void speed_test_last(void)
{
	struct timespec now;
	double x = 0;
	long i;
	do {
		for (i = 0; i < 100000; i++)
			x += i * 0.5;
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
	} while (now.tv_sec == 0 && now.tv_nsec < 60000000);
	sink = x;
}
static void last(void)
{
	struct timespec wait = {0, 100000000};
	ending = 1;
	syscall(SYS_nanosleep, &wait, NULL);
	speed_test_last();
	_exit(7);
}
int main(void) { atexit(last); return 0; }
"""

results = []


def check(name, ok, detail=""):
    results.append((name, bool(ok)))
    print("%s: %s%s" % (name, "pass" if ok else "FAIL", (" (%s)" % detail) if detail else ""))


def have(tool):
    return shutil.which(tool) is not None


def test_sampler():
    lib_dir = os.path.join(OUT, "sampler")
    shutil.rmtree(lib_dir, ignore_errors=True)
    try:
        preload = run.build_sampler(lib_dir)
    except SystemExit as e:
        check("the sampler builds for the 32-bit host (no warnings)", False, str(e)[:300])
        return
    check("the sampler builds for the 32-bit host (no warnings)",
          os.path.exists(os.path.join(lib_dir, run.LIB_32, "sampler.so")))
    # the 64-bit programs a run starts load the empty stand-in quietly
    p = subprocess.run(["/bin/true"], env=dict(os.environ, LD_PRELOAD=preload), stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, universal_newlines=True)
    check("a 64-bit program under the run's LD_PRELOAD: no loader message", p.returncode == 0 and not p.stderr,
          p.stderr.strip()[:200])
    src = os.path.join(OUT, "speed_program.c")
    exe = os.path.join(OUT, "speed_program")
    with open(src, "w") as f:
        f.write(PROGRAM)
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-O1", "-g", "-no-pie", "-fno-pie", "-o", exe, src,
                        "-lpthread"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    if p.returncode != 0:
        check("the test program builds", False, p.stdout[-300:])
        return
    samples = os.path.join(OUT, "samples.bin")
    for suffix in ("", ".maps", ".threads"):
        if os.path.exists(samples + suffix):
            os.unlink(samples + suffix)
    env = dict(os.environ, LD_PRELOAD=preload, HALO2_SPEED_SAMPLES=samples, HALO2_SPEED_EXE="speed_program",
               HALO2_SPEED_INTERVAL_US="1000")
    p = subprocess.run([exe], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True,
                       timeout=600)
    check("the program runs itself again under the sampler and ends well", p.returncode == 0,
          "exit %d %s" % (p.returncode, p.stdout.strip()[:200]))
    # a program of another name is left alone
    other = os.path.join(OUT, "samples-other.bin")
    if os.path.exists(other):
        os.unlink(other)
    subprocess.run(["/bin/true"], env=dict(env, HALO2_SPEED_SAMPLES=other))
    subprocess.run([exe, "again"], env=dict(env, HALO2_SPEED_SAMPLES=other, HALO2_SPEED_EXE="image-run.elf"),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    check("a program not named HALO2_SPEED_EXE is not sampled", not os.path.exists(other))
    try:
        header, rows = run.read_samples(samples)
    except (OSError, ValueError) as e:
        check("the samples file reads", False, str(e))
        return
    check("the samples file reads (the run after the restart)", rows and header["dropped"] == 0,
          "%d samples, %d dropped" % (len(rows), header["dropped"]))
    maps = run.read_maps(samples + ".maps")
    check("the map of code files names the program", any(m[3].endswith("speed_program") for m in maps),
          "%d code lines" % len(maps))
    threads = run.read_threads(samples + ".threads")
    check("the threads file has the program's threads", len(threads) >= 2, "%d threads" % len(threads))
    if os.path.exists("/proc/self/schedstat"):
        waits = [r[2] for t in threads.values() for r in t["rows"]]
        check("the threads file has each thread's wait for a processor, where the host keeps it",
              waits and all(w is not None and w >= 0 for w in waits), str(waits[:6]))
    namer = run.Namer(maps, exe)
    names = namer.name_all(a for _, _, a in rows)
    count = {}
    by_thread = {}
    for ms, tid, a in rows:
        fn = names[a][1]
        count[fn] = count.get(fn, 0) + 1
        by_thread.setdefault(fn, set()).add(tid)
    three, one, blocked = (count.get("speed_test_three", 0), count.get("speed_test_one", 0),
                           count.get("speed_test_blocked", 0))
    check("samples split by function as the work (three parts to one)", one and 2.0 <= three / float(one) <= 4.5,
          "%d and %d samples" % (three, one))
    check("a thread started with every signal blocked is sampled", blocked > 0 and
          by_thread.get("speed_test_blocked", set()).isdisjoint(by_thread.get("speed_test_three", set())),
          "%d samples" % blocked)
    stage = names[rows[0][2]][0] if rows else ""
    check("the program's code is named by its source file", all(
        names[a][2].endswith("speed_program.c") for _, _, a in rows if names[a][1].startswith("speed_test_")),
        stage)


def write_samples(path, rows, pid):
    with open(path, "wb") as f:
        f.write(struct.pack("<16I", run.MAGIC, 2000, len(rows), 0, 65536, pid, 0, 0, *([0] * 8)))
        for ms, tid, a in rows:
            f.write(run.SAMPLE.pack(ms, tid, a, 0))


def test_analysis():
    d = os.path.join(OUT, "run")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    exe = os.path.join(OUT, "speed_program")
    syms = run.Symbols(exe) if os.path.exists(exe) else None
    three = one = 0
    if syms:
        for a, n in zip(syms.addresses, syms.names):
            if n == "speed_test_three":
                three = a
            elif n == "speed_test_one":
                one = a
    pid = 1000
    # 0-10 s: 100 samples in speed_test_three on the main thread; 10-30 s: 50
    # in speed_test_one on the main thread and 50 on thread 1001
    rows = [(i * 100, pid, three + 4) for i in range(100)]
    rows += [(10000 + i * 400, pid, one + 4) for i in range(50)]
    rows += [(10000 + i * 400, 1001, one + 4) for i in range(50)]
    write_samples(os.path.join(d, "samples.bin"), rows, pid)
    with open(os.path.join(d, "samples.bin.maps"), "w") as f:
        f.write("08048000-08100000 r-xp 00000000 00:00 0 %s\n" % exe)
    with open(os.path.join(d, "samples.bin.threads"), "w") as f:
        f.write("milliseconds\tthread\tuser ticks\tsystem ticks\tname\n")
        f.write("0\t1000\t0\t0\tgame\n0\t1002\t0\t0\tllvmpipe-0\n")
        f.write("30000\t1000\t300\t0\tgame\n30000\t1002\t1500\t0\tllvmpipe-0\n")
    with open(os.path.join(d, "progress.tsv"), "w") as f:
        f.write("seconds\tframes presented\tclears\timmediate primitives\tdraw calls\tmixer frame\n")
        for s in range(0, 31):
            frames = s * 10 if s <= 10 else 100 + (s - 10)
            f.write("%d.00\t%d\t0\t0\t%d\t0\n" % (s, frames, frames * 3))
    pad = [{"what": "a script: 2 lines"}, {"what": "start-button down", "run second": 10.0, "note": "title screen: start"},
           {"what": "start-button up", "run second": 13.0, "note": "title screen: start"}]
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump({"settings": {"script": "title.txt", "graphics": "software", "seconds": 30},
                   "summary": {"gamepad": pad}}, f)
    text = run.analyse(d, exe if os.path.exists(exe) else None, top=5)
    with open(os.path.join(d, "speed.json")) as f:
        data = json.load(f)
    w = data["windows"]
    check("windows: one a press, releases left out", len(w) == 2 and w[0]["window"].startswith("title screen")
          and w[1]["window"] == "after the last press", [x["window"] for x in w])
    check("frames a second in each window", len(w) == 2 and abs(w[0]["fps"] - 10.0) < 0.01 and
          abs(w[1]["fps"] - 1.0) < 0.01, [round(x["fps"], 2) for x in w])
    check("draw calls a frame", len(w) == 2 and abs(w[0]["draws per frame"] - 3.0) < 0.01)
    check("the main thread's busy share (samples of 2 ms)", len(w) == 2 and abs(w[0]["main busy"] - 0.02) < 0.001
          and abs(w[1]["main busy"] - 0.005) < 0.001, [round(x["main busy"], 4) for x in w])
    check("the host device's threads from their processor time", len(w) == 2 and
          abs(w[0]["device"] + w[1]["device"] - 0.5) < 0.6 and abs(w[1]["device"] * 20 + w[0]["device"] * 10 - 15.0) < 0.01,
          [round(x["device"], 3) for x in w])
    if syms:
        check("the table names the functions", "speed_test_three" in text and "speed_test_one" in text)
    check("the table has its sections", all(h in text for h in (
        "## Frames a second at each screen", "## Processor time by thread", "## Processor time by stage",
        "## Functions")))
    check("the threads busy table: the whole run, each group's processors and shares",
          "## Threads busy, 0 to 30 s" in text and
          "| main thread | 1 (1) | 0.10 | 10% | 10% | 10% | - |" in text and
          "| host device threads (llvmpipe) | 1 (1) | 0.50 | 50% | 50% | 50% | - |" in text,
          text.split("## Threads busy")[-1][:400] if "## Threads busy" in text else "no section")
    # the stages by source file and library
    check("stages by source file", run.stage_of_file("/x/port/graphics/graphics_pixel.c").startswith(
        "software pixel stage") and run.stage_of_file("src/foo.cpp") == "game code (src)" and
        run.stage_of_file("/usr/include/stdio.h") is None)
    check("stages by library", run.stage_of_library("/usr/lib/i386-linux-gnu/libvulkan_lvp.so") ==
          "host Vulkan device (llvmpipe)" and run.stage_of_library("/lib/i386-linux-gnu/libm.so.6") ==
          "host maths library")


def test_by_time():
    """The frames a second by time, an image run's counts from
    the device's notes (stream draws, triangles), and the processor time
    tables of a part of the run (--span)."""
    check("slices: every 30 s, the last one shorter; none for 0",
          run.slices(65, 30) == [("0-30 s", 0.0, 30), ("30-60 s", 30.0, 60), ("60-65 s", 60.0, 65)] and
          run.slices(65, 0) == [], run.slices(65, 30))
    notes = "backend\theadless\nframe\t12\nsize\t640 x 480\ntriangles\t500\ndraws from vertex streams\t40\n" \
            "triangles the cull mode dropped\t9\n"
    check("the notes' counts: the frame, the stream draws, the triangles (not the other triangle lines)",
          run.note_counts(notes) == (12, 40, 500) and run.note_counts("frame\t3\n") == (3, 0, 0) and
          run.note_counts("size\t1 x 1\n") is None, str(run.note_counts(notes)))
    d = os.path.join(OUT, "by-time")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    pid = 1000
    # 0-20 s: 100 samples on the main thread (speed_test_three's place);
    # 20-40 s: 100 on thread 1001 (speed_test_one's): addresses with no
    # program are named all the same, so the span is told by the threads
    rows = [(i * 200, pid, 0x10) for i in range(100)] + [(20000 + i * 200, 1001, 0x20) for i in range(100)]
    write_samples(os.path.join(d, "samples.bin"), rows, pid)
    with open(os.path.join(d, "samples.bin.maps"), "w") as f:
        f.write("")
    with open(os.path.join(d, "progress.tsv"), "w") as f:
        f.write("seconds\tframes presented\tdraw calls\ttriangles\n")
        for sec in range(0, 41):
            frames = sec * 2 if sec <= 20 else 40 + (sec - 20)
            f.write("%d.00\t%d\t%d\t%d\n" % (sec, frames, frames * 5, frames * 100))
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump({"settings": {"script": "campaign.txt", "graphics": "vulkan", "seconds": 40},
                   "summary": {"gamepad": []}}, f)
    check("frames_at reads an image run's triangles column", run.frames_at(run.read_tsv(
        os.path.join(d, "progress.tsv")))[2] == (2.0, 4, 20, 400))
    text = run.analyse(d, None, top=5, every=10)
    with open(os.path.join(d, "speed.json")) as f:
        data = json.load(f)
    sl = data.get("slices", [])
    check("frames a second by time: a row every 10 s, the triangles and draws a frame",
          "## Frames a second by time" in text and len(sl) == 4 and abs(sl[0]["fps"] - 2.0) < 0.01 and
          abs(sl[3]["fps"] - 1.0) < 0.01 and abs(sl[0]["triangles per frame"] - 100) < 0.01 and
          abs(sl[2]["draws per frame"] - 5) < 0.01, [(round(x["fps"], 2), x["triangles per frame"]) for x in sl])
    check("the whole run's window has its triangles a frame", abs(data["windows"][0]["triangles per frame"] - 100)
          < 0.01)
    part = run.analyse(d, None, top=5, every=10, span=(20, 40))
    check("--span: the tables of that part alone, into their own file, speed.json kept",
          "of 20 to 40 s of the run alone (100 samples)" in part and "| thread ? | 100 |" in part and
          "| main thread |" not in part.split("## Processor time by thread")[1] and
          os.path.exists(os.path.join(d, "table-20-40.md")) and json.load(open(os.path.join(d, "speed.json"))) == data,
          part.split("## Processor time by thread")[1][:200])
    shutil.rmtree(d, ignore_errors=True)


def test_command():
    class A:
        pass
    a = A()
    a.play, a.name, a.tag, a.seconds, a.graphics, a.port_opt = "play.py", "x", None, 60.0, "software", "3"
    a.interval_us, a.script, a.no_data, a.data, a.stand_in, a.env = 2000, "title", False, "/data", ["g_1"], ["A=1"]
    a.link_arg, a.define, a.notes, a.play_option = [], [], True, ["--drive", "--difficulty=easy"]
    a.game_opt = "2"
    cmd = run.play_command(a, "/s/$LIB/sampler.so", "/r/samples.bin")
    joined = " ".join(cmd)
    check("port/play's command: no file trace, the sampler, the script, stand-ins and settings",
          "--no-trace" in cmd and "LD_PRELOAD=/s/$LIB/sampler.so" in cmd and "HALO2_SPEED_SAMPLES=/r/samples.bin" in cmd
          and "--script title" in joined and "--stand-in g_1" in joined and "--graphics software" in joined
          and "--data /data" in joined and "A=1" in cmd and "HALO2_PORT_FRAME_FILE=/r/frame.bmp" in cmd, joined)
    check("port/play's command: its own words as they are given", "--drive --difficulty=easy" in joined, joined)
    a.graphics, a.game_opt = "quiet", "0"
    quiet = " ".join(run.play_command(a, "/s/$LIB/sampler.so", "/r/samples.bin"))
    check("port/play's command: the game's files optimised as a player's build, or not; the quiet card a Vulkan run",
          "--link-arg=--game-opt=2" in joined and "--game-opt" not in quiet and "--graphics vulkan" in quiet, quiet)


def test_quiet_card():
    """The card that takes no time and draws nothing (host/quiet_card.c):
    it builds as run.py builds it, and has every call the Vulkan path asks
    its loader for, under the names the path's own list gives."""
    out = os.path.join(OUT, "quiet-test")
    shutil.rmtree(out, ignore_errors=True)
    try:
        folder = run.build_quiet_card(out)
    except SystemExit as e:
        check("the quiet card builds", False, str(e)[-300:])
        return
    p = subprocess.run(["nm", "-D", "--defined-only", os.path.join(folder, "libvulkan.so.1")], capture_output=True,
                       text=True)
    there = set(line.split()[-1] for line in p.stdout.splitlines() if line.strip())
    with open(os.path.join(ROOT, "port", "graphics", "vulkan_api.h")) as f:
        text = f.read()
    calls = set(re.findall(r"^\s*X\((vk\w+),", text, re.M))
    missing = sorted(calls - there)
    check("the quiet card builds, and has every call the Vulkan path asks its loader for", len(calls) > 80 and not missing,
          "%d calls; not there: %s" % (len(calls), missing[:8]))
    shutil.rmtree(out, ignore_errors=True)


def test_quiet_card_windows():
    """The same card for the Windows program: a library with the loader's
    name there and every call under its plain name, made with LLVM's tools
    alone; nothing runs it here."""
    if not have(run.llvm_tool("lld-link")) or not have(run.llvm_tool("llvm-dlltool")) or \
            not have(run.llvm_tool("llvm-readobj")):
        print("speed test: no lld-link or llvm-dlltool here: the quiet card for Windows is not built")
        return
    out = os.path.join(OUT, "quiet-windows-test")
    shutil.rmtree(out, ignore_errors=True)
    try:
        folder = run.build_quiet_card(out, windows=True)
    except SystemExit as e:
        check("the quiet card builds for Windows", False, str(e)[-300:])
        return
    p = subprocess.run([run.llvm_tool("llvm-readobj"), "--coff-exports", os.path.join(folder, "vulkan-1.dll")],
                       capture_output=True, text=True)
    there = set(re.findall(r"^\s*Name: (vk\w+)$", p.stdout, re.M))
    with open(os.path.join(ROOT, "port", "graphics", "vulkan_api.h")) as f:
        calls = set(re.findall(r"^\s*X\((vk\w+),", f.read(), re.M))
    check("the quiet card builds for Windows, with every call under its plain name", len(calls) > 80 and
          not calls - there, "%d calls; not there: %s" % (len(calls), sorted(calls - there)[:8]))
    shutil.rmtree(out, ignore_errors=True)


def test_bytes():
    """A texture's level straight to the bytes a card's image takes
    (graphics_pixel.c's port_sampler_bytes) against the numbers
    port_sampler_decode gives, for every kind of texel, and the texels four
    together: the C test host/bytes_test.c, which takes the pixel stage in
    whole; once with the stage's own check of each level too."""
    failed, ended = host_test("bytes", "bytes_test.c", [], [
        (["2500", "0"], {}), (["2500", "1"], {}), (["2500", "2"], {}),
        (["300", "3"], {"HALO2_PORT_PIXEL_DECODE": "check"})])
    if failed:
        check("a level as bytes: the test builds", False, failed)
        return
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    check("a level as bytes: each over its divisor is the texel's value to the bit, nothing past the level is written, "
          "and four together are the texel and its neighbours",
          all(code == 0 for code, _ in ended) and all(len(w) == 5 and w[4] == 0 for w in words), str(ended))
    check("a level as bytes: every kind of texel, millions of texels, and what has no such bytes refused",
          all(len(w) == 5 and w[2] == 14 and w[1] > 300000 and w[3] == 3 * w[0] for w in words), str(words))


def test_few():
    """few.py on a made-up run: the choice of processors, the settings of a
    Linux and a Windows program, the times' file and what its table says."""
    text = "cpu  9 9 9 9\ncpu0 100 0 100 700 100 0 0 0\ncpu1 0 0 0 1000 0 0 0 0\nintr 5\n"
    hz = float(os.sysconf("SC_CLK_TCK"))
    check("few.py: a processor's time at work and in all", few.processor_times(text) ==
          {0: (200 / hz, 1000 / hz), 1: (0.0, 1000 / hz)}, str(few.processor_times(text)))
    before = {c: (0.0, 0.0) for c in range(8)}
    after = {c: (w, 2.0) for c, w in enumerate((0.0, 1.5, 0.1, 2.0, 0.3, 0.2, 0.4, 0.1))}
    nodes = [[0, 1, 2, 3], [4, 5, 6, 7]]
    check("few.py: the quietest processors, all beside one memory",
          few.quietest(before, after, 2, range(8), nodes) == [0, 2] and
          few.quietest(before, after, 3, range(8), nodes) == [4, 5, 7] and
          few.quietest(before, after, 2, [1, 3, 4, 6], nodes) == [4, 6] and
          few.quietest(before, after, 5, range(8), nodes) == [0, 2, 4, 5, 7],
          str([few.quietest(before, after, n, range(8), nodes) for n in (2, 3, 5)]))
    # a program that is none of those a process started is found by its command
    base = os.path.join(OUT, "few-process")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    program = os.path.join(base, "game.exe")
    shutil.copy(shutil.which("sleep"), program)
    busy = os.path.join(base, "busy")
    os.makedirs(busy)
    with open(os.path.join(busy, "busy.c"), "w") as f:
        f.write("int main(int c, char **v) { volatile unsigned long n = 0; (void)v; while (c == 2 || n < 1000) n++; for (;;) "
                "__builtin_ia32_pause(); }\n")
    going = [subprocess.Popen([program, "20"])]
    try:
        found = None
        for _ in range(100):
            found = few.game_process(2 ** 22 + 1, program)
            if found:
                break
            time.sleep(0.05)
        check("few.py: the game's process, started some other way", found == going[0].pid and
              few.game_process(2 ** 22 + 1, program + "x") is None, "%s, not %s" % (found, going[0].pid))
        # and of two with the name, the one that works (a copy that a second
        # name leads to, so both commands name the same program)
        if have("clang"):
            os.unlink(program)
            subprocess.run(["clang", "-O1", "-o", program, os.path.join(busy, "busy.c")], check=True)
            going.append(subprocess.Popen([program]))
            time.sleep(0.5)
            found = few.game_process(going[0].pid, program)
            check("few.py: of two processes with the game's name, the one that works", found == going[1].pid,
                  "%s, not %s" % (found, going[1].pid))
    finally:
        for p in going:
            p.kill()
            p.wait()
    shutil.rmtree(base, ignore_errors=True)
    try:
        few.quietest(before, after, 3, [0, 1], nodes)
        check("few.py: more processors than there are is an error", False)
    except ValueError:
        check("few.py: more processors than there are is an error", True)

    # --plain: the frames counted in the program's memory
    plain = os.path.join(OUT, "few-plain")
    shutil.rmtree(plain, ignore_errors=True)
    os.makedirs(plain)
    looks = [{"seconds": float(t), "frames": 30.0 * t, "ran": 0.6 * t, "waited": 0.0, "busy": 1.5 * t, "main": 0.3 * t, "memory": 100.0,
              "addresses": 200.0, "load": 7.0} for t in range(1, 21)]
    with open(os.path.join(plain, "looks.tsv"), "w") as f:
        f.write("\t".join(looks[0]) + "\n" + "".join("\t".join("%g" % v for v in k.values()) + "\n" for k in looks))
    text = few.analyse(plain, [few.parse_window("the end:15-20")], 10)
    try:
        few.analyse(plain, [few.parse_window("a scene:=700")])
        refused = False
    except SystemExit:
        refused = True
    check("few.py: a run without times: the frames a second and the processor time a frame from its looks, no scene by its draws",
          "| the end | 15 to 20 | 30.0 | 10.0 ms | 20.0 ms | 0.6, 0.9 | 7 |" in text and "| 10 s | 10 to 20 | 30.0 | 10.0 ms |" in text and
          refused, text)
    if have("clang") and have("nm"):
        exe = os.path.join(plain, "count")
        with open(exe + ".c", "w") as f:
            f.write("#include <unistd.h>\nunsigned port_graphics[1024]; int main(void) { int i; for (i = 0; i < 1024; i++) "
                    "port_graphics[i] = 5000 + i; usleep(9000000); return 0; }\n")
        subprocess.run(["clang", "-O1", "-no-pie", "-o", exe, exe + ".c"], check=True)
        place = turns.swaps_offset()
        with open(os.path.join(plain, "game.map"), "w") as f:
            f.write(" Address         Publics by Value              Rva+Base               Lib:Object\n"
                    " 0003:000bc3f8       _port_graphics_on             0000000000a5b3f8     a.obj\n"
                    " 0003:000bc3fc       _port_graphics             0000000000a5b3fc     port__graphics__graphics_device.obj\n")
        going = subprocess.Popen([exe])
        try:
            time.sleep(0.5)
            got = few.counted(going.pid, few.frame_counter(exe))
            none = few.counted(going.pid, 16)
        finally:
            going.kill()
            going.wait()
        check("few.py: the frames counted in the memory of a program, its place by its symbols or a Windows one's link map",
              got == 5000 + place // 4 and none is None and few.counted(going.pid, few.frame_counter(exe)) is None and
              few.frame_counter(os.path.join(plain, "game.exe")) == 0xa5b3fc + place, str((got, none, place)))
    shutil.rmtree(plain, ignore_errors=True)

    places = os.path.join(OUT, "few-processors")
    shutil.rmtree(places, ignore_errors=True)
    first, kept = few.hold(places, 2, [0, 1, 2, 3], lambda free: free[:2])
    second, more = few.hold(places, 2, [0, 1, 2, 3], lambda free: free[:2])
    third, none = few.hold(places, 2, [0, 1, 2, 3], lambda free: free[:2])
    for f in list(kept.values()) + list(more.values()):
        f.close()
    fourth, last = few.hold(places, 2, [0, 1, 2, 3], lambda free: free[:2])
    for f in last.values():
        f.close()
    check("few.py: two runs begun together get processors of their own, and an ended run's are free again",
          (first, second, third, fourth) == ([0, 1], [2, 3], [0, 1], [0, 1]) and not none, str((first, second, third, fourth)))

    class Arguments:
        root, data, xbe, script, graphics, seconds, env = None, "/d/data", "/d/x", "title", "quiet", 60, ["A=b=c"]
        wine_prefix, processors = "/w/prefix", 4
    linux = few.environment(Arguments, "/r/one", False, {"DISPLAY": ":0", "HALO2_PORT_RASTER_HALF": "1", "HOME": "/h"})
    windows = few.environment(Arguments, "/r/one", True, {"DISPLAY": ":0", "HOME": "/h"})
    check("few.py: --plain asks the device for no times", "HALO2_PORT_GRAPHICS_TIMES" in linux and "HALO2_PORT_GRAPHICS_TIMES" not in
          few.environment(type("Plain", (Arguments,), {"plain": True}), "/r/one", False, {}))
    check("few.py: a run's settings: no display, none of the caller's own, the Vulkan path for the quiet card",
          "DISPLAY" not in linux and "HALO2_PORT_RASTER_HALF" not in linux and linux["HALO2_PORT_GRAPHICS"] == "vulkan" and
          linux["HALO2_PORT_GRAPHICS_TIMES"] == "/r/one/times.tsv" and linux["A"] == "b=c" and "WINEPREFIX" not in linux,
          str(sorted(linux.items())))
    check("few.py: the Windows program's: paths on drive Z:, its Wine folder, the card's library its own, a time of its own",
          windows["HALO2_PORT_DRIVE_D"] == "Z:\\d\\data" and windows["WINEPREFIX"] == "/w/prefix" and
          "vulkan-1=n" in windows["WINEDLLOVERRIDES"] and windows["HALO2_PORT_WINDOWS_SECONDS"] == "60" and
          windows["HALO2_PORT_RASTER_THREADS"] == "4" and "HALO2_PORT_RASTER_THREADS" not in linux and
          "DISPLAY" not in windows, str(sorted(windows.items())))
    Arguments.root = "/r/kept"
    kept = few.environment(Arguments, "/r/one", False, {"HOME": "/h"})
    check("few.py: a run on a kept folder asks to keep its map copies, and no other does",
          (kept["HALO2_PORT_ROOT"], kept.get("HALO2_PORT_KEEP_COPIES")) == ("/r/kept", "1") and
          "HALO2_PORT_KEEP_COPIES" not in linux, str(sorted(kept.items())))
    Arguments.root = None

    folder = os.path.join(OUT, "few-test")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    # ten seconds at 30 a second, then two seconds of 50 ms frames; the last line is cut short
    rows = [(33333, 13333)] * 300 + [(50000, 0)] * 40
    with open(os.path.join(folder, "times.tsv"), "w") as f:
        f.write("frame\tus\tgame\traster\tpace\twaits\tdraws\ttriangles\n")
        for i, (us, pace) in enumerate(rows):
            f.write("%d\t%d\t%d\t%d\t%d\t0\t%d\t9\n" % (i + 1, us, 2000, us - pace - 2000, pace, 700 if i < 300 else 100))
        f.write("341\t50")
    with open(os.path.join(folder, "looks.tsv"), "w") as f:
        f.write("seconds\tframes\tran\twaited\tbusy\tmain\tmemory\taddresses\tload\n")
        for s in range(3, 16):
            t = s - 3.0
            done = int(t * 30) if t <= 10 else 300 + int((t - 10) * 20)
            # its own two processors' worth; others take one more in the sixth and the seventh second
            f.write("%.3f\t%d\t%.3f\t0\t%.3f\t%.3f\t100\t400\t%d\n" % (
                s, min(done, 340), 2 * t, 2 * t + max(0.0, min(t - 5, 2.0)), t, 40 + s))
    parts, got = few.read_times(os.path.join(folder, "times.tsv"))
    looks = few.read_looks(os.path.join(folder, "looks.tsv"))
    few.set_times(got, looks)
    check("few.py: the times' file: its parts, every whole line, each frame's second of the run",
          parts == ["game", "raster", "pace"] and len(got) == 340 and abs(got[299]["at"] - 13.0) < 0.05 and
          abs(got[-1]["at"] - 15.0) < 0.05, "%s %d %s" % (parts, len(got), [r["at"] for r in (got[0], got[299], got[-1])]))
    steady = few.summary(parts, few.of_window(got, few.parse_window("steady:=700")), looks, "steady")
    slow = few.summary(parts, few.of_window(got, few.parse_window("slow:13.02-16")), looks, "slow")
    check("few.py: a steady scene: 30 frames a second, none late, its work without the wait for the blank",
          steady["frames"] == 300 and abs(steady["fps"] - 30) < 0.01 and steady["late"] == 0 and
          abs(steady["work"] - 20.0) < 0.01 and [p for _, p in steady["parts"]] == ["raster", "game"] and
          abs(steady["got"][0] - 2.0) < 0.01, str(steady))
    check("few.py: a slow one: 20 a second, all late, its longest part first",
          abs(slow["fps"] - 20) < 0.01 and slow["late"] == 1.0 and slow["parts"][0] == (48.0, "raster"), str(slow))
    quiet = few.quiet_frames(got, looks, 0.2)
    check("few.py: only the frames of seconds in which other programs left the processors alone",
          len(quiet) in range(278, 283) and not [r for r in quiet if 8.05 < r["at"] < 9.95], str(len(quiet)))
    table = few.analyse(folder, [few.parse_window("slow:13.02-16")], by=5)
    check("few.py: the table: a line for every five seconds and one for the window",
          len([x for x in table.splitlines() if x.startswith("| ")]) == 2 + 3 + 1 and "| slow | 13 to 15 |" in table, table)
    bad = 0
    for text in ("slow", "slow:9-3", ":1-2", "a:=x"):
        try:
            few.parse_window(text)
        except ValueError:
            bad += 1
    check("few.py: a window that is none is an error", bad == 4)
    shutil.rmtree(folder, ignore_errors=True)


def test_compare():
    """--compare on two made-up kept runs: processor time a frame from the
    sampled threads (the host device's counted among them, not twice), and
    the compiled shaders' time a frame over the whole run."""
    base = os.path.join(OUT, "compare")
    shutil.rmtree(base, ignore_errors=True)
    for name, busy, others, device, frames, shaders in (("a", 0.5, 1.5, 1.0, 10, 500), ("b", 0.5, 0.5, 0.5, 20, 250)):
        os.makedirs(os.path.join(base, name))
        data = {"header": {"interval_us": 2000}, "settings": {}, "groups": [], "stages": [],
                "windows": [{"window": "after the last press", "from": 0.0, "to": 10.0, "frames": frames,
                             "fps": frames / 10.0, "main busy": busy, "others": others, "device": device,
                             "draws per frame": 0.0, "main stages": {}}],
                "functions": [["host device threads (llvmpipe)", "(anonymous)", run.JIT, shaders],
                              ["main thread", "f", "a stage", 7]]}
        with open(os.path.join(base, name, "speed.json"), "w") as f:
            json.dump(data, f)
    text = run.compare(["a", "b"], base)
    check("--compare: processor-seconds a frame, the host device's among them, not twice",
          "| after the last press | a | 10 | 1.00 | 2.00 | 1.00 |" in text and
          "| after the last press | b | 20 | 2.00 | 0.50 | 0.25 |" in text, text)
    check("--compare: the compiled shaders' processor-seconds a frame",
          "a: the host device's compiled shaders 0.100 processor-seconds a frame" in text and
          "b: the host device's compiled shaders 0.025 processor-seconds a frame" in text, text)
    shutil.rmtree(base, ignore_errors=True)


def test_plan_check():
    """The pixel plan's check read from a made-up run log: the last counts
    (a periodic line, then the one at the end), the differences reported,
    and none for a run without the check."""
    base = os.path.join(OUT, "plan-check")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write("graphics: pixel plan check: 1 draws, 10 pixels shaded both ways, 0 different (colour 0, level of detail 0, "
                "alpha test and blend 0); 9 pixels' bytes compared, 0 different\n"
                "graphics: pixel plan check: a colour differs: plan 00000000 00000000 00000000 00000000, interpreter "
                "3f800000 00000000 00000000 00000000 (program 1, stages 1, modes 1 0 0 0)\n"
                "other output\n"
                "graphics: pixel plan check: at the end, 501 draws, 7000 pixels shaded both ways, 3 different (colour 1, "
                "level of detail 2, alpha test and blend 0); 6500 pixels' bytes compared, 4 different\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("graphics: other lines only\n")
    got = run.plan_check(os.path.join(base, "with"))
    check("the pixel plan's check: the last counts and the differences reported",
          got == {"draws": 501, "shaded": 7000, "different": 3, "colour": 1, "level of detail": 2,
                  "alpha test and blend": 0, "bytes compared": 6500, "bytes different": 4, "reported": 1}, str(got))
    check("the pixel plan's check: none in a run without it", run.plan_check(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_code_check():
    """The combiners' machine code's check read from a made-up
    run log (the last counts, a periodic line then the one at the end),
    none for a run without it, and its section in a table."""
    base = os.path.join(OUT, "code-check")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write("graphics: pixel code check: 1 draws with code (0 left to the combiners), 40 spans run both ways, "
                "0 different\n"
                "other output\n"
                "graphics: pixel code check: at the end, 812 draws with code (3 left to the combiners), 90000 spans run "
                "both ways, 2 different\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("graphics: pixel plan check: 1 draws, 10 pixels shaded both ways, 0 different (colour 0, level of "
                "detail 0, alpha test and blend 0); 9 pixels' bytes compared, 0 different\n")
    got = run.code_check(os.path.join(base, "with"))
    check("the machine code's check: the last counts",
          got == {"draws": 812, "left": 3, "spans": 90000, "different": 2}, str(got))
    check("the machine code's check: none in a run without it", run.code_check(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_span_levels():
    """The spans' levels of detail at once read from a made-up
    run log (the last counts, a periodic line then the one at the end),
    none for a run without them, and their section in a table."""
    base = os.path.join(OUT, "span-levels")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write("graphics: pixel span levels: 40 spans worked out at once, 0 of them redone pixel by pixel\n"
                "other output\n"
                "graphics: pixel span levels: at the end, 7000 spans worked out at once, 3 of them redone pixel by "
                "pixel\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("graphics: pixel code check: 1 draws with code (0 left to the combiners), 40 spans run both ways, "
                "0 different\n")
    got = run.span_levels(os.path.join(base, "with"))
    check("the spans' levels at once: the last counts", got == {"spans": 7000, "redone": 3}, str(got))
    check("the spans' levels at once: none in a run without them", run.span_levels(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_wide_check():
    """The check of the pixels side by side read from a made-up
    run log in the stage's own wording (the last counts, a described
    difference), and none for a run without it."""
    base = os.path.join(OUT, "wide-check")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write("graphics: raster wide check: 65536 bands drawn both ways, 0 different, 1000 pixels written\n"
                "graphics: raster wide check: band 3 of 64, 2 triangles, differs in colour (modes 1 0 0 0, kinds 1 0 0 "
                "0, depth 1, blend 0 1 0, alpha test 0, reads 7, written 5 5)\n"
                "other output\n"
                "graphics: raster wide check: at the end, 70000 bands drawn both ways, 1 different, 5000000000 pixels "
                "written\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("graphics: other lines only\n")
    got = run.wide_check(os.path.join(base, "with"))
    check("the check of the pixels side by side: the last counts and the differences reported",
          got == {"bands": 70000, "different": 1, "pixels": 5000000000, "reported": 1}, str(got))
    check("the check of the pixels side by side: none in a run without it",
          run.wide_check(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_setup_check():
    """The triangles' setup check read from a made-up run log
    in the stage's own wording (the last counts of each of its two lines,
    a periodic line then the one at the end), none for a run without it."""
    base = os.path.join(OUT, "setup-check")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write("graphics: raster setup check: 600 steps (0 different), 100 texture planes (0 different, 1 redone one "
                "at a time), 90 level-of-detail planes (0 different, 2 redone one at a time)\n"
                "graphics: triangle levels check: 100 triangles' levels worked out both ways, 0 different; 250 "
                "stages' logarithms left out\n"
                "other output\n"
                "graphics: raster setup check: at the end, 6000 steps (1 different), 1000 texture planes (2 "
                "different, 3 redone one at a time), 900 level-of-detail planes (4 different, 5 redone one at a "
                "time)\n"
                "graphics: triangle levels check: at the end, 1000 triangles' levels worked out both ways, 6 "
                "different; 2500 stages' logarithms left out\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("graphics: pixel span levels: 40 spans worked out at once, 0 of them redone pixel by pixel\n")
    got = run.setup_check(os.path.join(base, "with"))
    check("the triangles' setup check: the last counts of both lines",
          got == {"steps": 6000, "steps different": 1, "texture planes": 1000, "texture planes different": 2,
                  "texture planes redone": 3, "lod planes": 900, "lod planes different": 4, "lod planes redone": 5,
                  "levels": 1000, "levels different": 6, "logarithms left out": 2500}, str(got))
    check("the triangles' setup check: none in a run without it", run.setup_check(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_band_check():
    """The band walk's check read from a made-up run log in
    the stage's own wording (the last counts printed, a periodic line then
    the one at the end), none for a run without it."""
    base = os.path.join(OUT, "band-check")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write("graphics: raster band check: 10 triangles (0 different), 20 bands' row tests (0 different), 30 "
                "pixels' depth and stencil tests (0 different), 40 rows trimmed (50 columns left out), 60 columns "
                "inside trimmed rows (0 not kept by the edges), 70 triangles' part planes (0 different)\n"
                "other output\n"
                "graphics: raster band check: at the end, 100 triangles (1 different), 200 bands' row tests (2 "
                "different), 300 pixels' depth and stencil tests (3 different), 400 rows trimmed (500 columns left "
                "out), 600 columns inside trimmed rows (4 not kept by the edges), 700 triangles' part planes (5 "
                "different)\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("graphics: raster setup check: 600 steps (0 different), 100 texture planes (0 different, 1 redone one "
                "at a time), 90 level-of-detail planes (0 different, 2 redone one at a time)\n")
    got = run.band_check(os.path.join(base, "with"))
    check("the band walk's check: the last counts printed",
          got == {"triangles": 100, "triangles different": 1, "row tests": 200, "row tests different": 2,
                  "pixel tests": 300, "pixel tests different": 3, "rows trimmed": 400, "columns trimmed": 500,
                  "columns inside": 600, "columns inside not kept": 4, "part planes": 700,
                  "part planes different": 5}, str(got))
    check("the band walk's check: none in a run without it", run.band_check(os.path.join(base, "without")) is None)
    # the bands' bits at the line's end, where the run's image has them
    with open(os.path.join(base, "with", "run.out"), "a") as f:
        f.write("graphics: raster band check: at the end, 101 triangles (1 different), 200 bands' row tests (2 "
                "different), 300 pixels' depth and stencil tests (3 different), 400 rows trimmed (500 columns left "
                "out), 600 columns inside trimmed rows (4 not kept by the edges), 700 triangles' part planes (5 "
                "different), 800 bands' bits (6 different)\n")
    got = run.band_check(os.path.join(base, "with")) or {}
    check("the band walk's check: the bands' bits",
          got.get("triangles") == 101 and got.get("part planes different") == 5 and got.get("bands' bits") == 800 and
          got.get("bands' bits different") == 6, str(got))
    shutil.rmtree(base, ignore_errors=True)


def test_places():
    """The corners' places (graphics_raster.c's
    port_assemble_places) against the assembly, the device's cuts and its
    cull on random draws, the C test host/places_test.c linked with the
    raster stage alone (the functions it reaches)."""
    base = os.path.join(OUT, "places")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    cc = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign", "-msse2", "-mfpmath=sse", "-w",
          "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-ffunction-sections", "-fdata-sections",
          "-I" + os.path.join(ROOT, "port", "platform")]
    parts = [(os.path.join(HERE, "host", "places_test.c"), os.path.join(base, "places_test.o")),
             (os.path.join(ROOT, "port", "graphics", "graphics_raster.c"), os.path.join(base, "graphics_raster.o"))]
    exe = os.path.join(base, "places_test")
    log = ""
    for source, out in parts:
        p = subprocess.run(cc + ["-c", source, "-o", out], capture_output=True, text=True)
        log += p.stderr
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-no-pie", "-Wl,--gc-sections"] + [o for _, o in parts] +
                       ["-lpthread", "-lm", "-o", exe], capture_output=True, text=True)
    log += p.stderr
    if not os.path.exists(exe):
        check("the corners' places: the test builds", False, log[-300:])
        return
    p = subprocess.run([exe, "200000"], capture_output=True, text=True)
    line = p.stdout.strip()
    words = line.split()
    check("the corners' places: the assembly's triangles, cuts and cull, draw by draw",
          p.returncode == 0 and line.startswith("places: 200000 draws, ") and line.endswith(", 0 wrong") and
          int(words[3]) > 50000, line)
    shutil.rmtree(base, ignore_errors=True)


def test_named():
    """A draw made from its different vertices (graphics_raster.c's
    port_assemble_named) against the device's whole way with the list
    written out, and that way with the triangles before the near plane left
    out as the list is put together against it with all of them, on random
    draws, cuts among them, and four faults put in on purpose, each of
    which must be told: the C test host/named_test.c, linked with the raster
    stage alone."""
    failed, ended = host_test("named", "named_test.c", ["graphics_raster.c"],
                              [(["200000", str(fault)], {}) for fault in range(5)])
    if failed:
        check("the different vertices: the test builds", False, failed)
        return
    code, line = ended[0]
    words = [int(x) for x in line.replace(",", "").split() if x.isdigit()]
    # draws, given, with a cut, triangles, past a side, refused, left out before the near plane, wrong
    check("the different vertices: the same triangles, cuts, counts and order as the list written out, draw by draw",
          code == 0 and len(words) == 8 and words[0] == 200000 and words[1] > 150000 and words[2] > 20000 and
          words[4] > 100000 and words[7] == 0, line)
    check("the triangles before the near plane: left out as the list is put together, the same list and counts",
          code == 0 and len(words) == 8 and words[6] > 50000, line)
    check("the different vertices: each fault put in on purpose is told",
          all(code != 0 and line.startswith("named: 200000 draws, ") and not line.endswith(", 0 wrong")
              for code, line in ended[1:]), str(ended[1:]))


def test_kill():
    """Draws that leave a pixel out where a texel's alpha is 0, side by
    side (graphics_pixel.c's port_plan_kill_of) against a pixel at a time, on
    random draws of every kind of texture, and two faults put in on purpose:
    the C test host/kill_test.c, which takes the pixel stage in whole and
    links with the raster stage."""
    forms = [("as set", {}, "0", "0"), ("other draws", {}, "3", "0"),
             ("four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "4"}, "0", "0"),
             ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}, "0", "0"),
             ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}, "0", "0"),
             ("by halves, each band both ways", {"HALO2_PORT_PIXEL_WIDE": "checkhalves"}, "0", "0"),
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}, "0", "0"),
             ("no level kept", {"HALO2_PORT_PIXEL_KEPT": "0"}, "0", "0"),
             ("turned off", {"HALO2_PORT_PIXEL_KILL": "0"}, "0", "0"),
             ("a stage forgotten", {}, "0", "1"), ("a stage more", {}, "0", "2")]
    failed, ended = host_test("kill", "kill_test.c", ["graphics_raster.c"],
                              [(["2000", row, fault], environment) for _, environment, row, fault in forms])
    if failed:
        check("the pixels an alpha of 0 leaves out: the test builds", False, failed)
        return
    # draws, side by side, pixels shaded, wrong
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    bad = ["%s: %s" % (form[0], line) for form, (code, line), w in zip(forms[:9], ended, words)
           if code != 0 or len(w) != 4 or w[0] != 2000 or w[3]]
    check("the pixels an alpha of 0 leaves out: colour, depth and counts as a pixel at a time, in nine forms", not bad,
          "; ".join(bad))
    check("the pixels an alpha of 0 leaves out: most draws side by side, none with the setting off, over a million pixels",
          all(len(w) == 4 for w in words) and all(w[1] > 1000 and w[2] > 1000000 for w in words[:8]) and
          words[8][1] == 0, str(words))
    check("the pixels an alpha of 0 leaves out: each fault put in on purpose is told",
          all(len(w) == 4 and w[3] > 20 for w in words[9:]), str(ended[9:]))


def test_dark():
    """Draws that leave a pixel as it was where a texel, two of them or a
    corner's colour is 0 (graphics_pixel.c's port_pixel_plan_dark) against
    the same draws with every span worked out, on random programs, blends and
    textures, and four faults put in on purpose: the C test
    host/dark_test.c, which takes the pixel stage in whole and links with
    the raster stage. Its bands drawn both ways also hold the stages that go
    a pixel at a time against the walk that always does."""
    forms = [("as set", {}, "0", "0"), ("other draws", {}, "3", "0"),
             ("four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "4"}, "0", "0"),
             ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}, "0", "0"),
             ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}, "0", "0"),
             ("by halves, each band both ways", {"HALO2_PORT_PIXEL_WIDE": "checkhalves"}, "0", "0"),
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}, "0", "0"),
             ("no machine code", {"HALO2_PORT_PIXEL_CODE": "0"}, "0", "0"),
             ("turned off", {"HALO2_PORT_PIXEL_DARK": "0"}, "0", "0"),
             ("the alpha forgotten", {}, "0", "1"), ("another blend", {}, "0", "2"),
             ("any program", {}, "0", "3"), ("one of two", {}, "0", "4")]
    failed, ended = host_test("dark", "dark_test.c", ["graphics_raster.c"],
                              [(["3000", row, fault], environment) for _, environment, row, fault in forms])
    if failed:
        check("the pixels a draw leaves as they were: the test builds", False, failed)
        return
    # draws, with such a texel, pixels shaded, left as they were, wrong
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    bad = ["%s: %s" % (form[0], line) for form, (code, line), w in zip(forms[:9], ended, words)
           if code != 0 or len(w) != 5 or w[0] != 3000 or w[4]]
    check("the pixels a draw leaves as they were: colour, depth and counts as with every span worked out, in nine forms",
          not bad, "; ".join(bad))
    check("the pixels a draw leaves as they were: hundreds of such draws, none with the setting off",
          all(len(w) == 5 for w in words) and all(w[1] > 500 and w[3] > 500000 for w in words[:8]) and words[8][1] == 0,
          str(words))
    check("the pixels a draw leaves as they were: each fault put in on purpose is told",
          all(len(w) == 5 and w[4] > 2 for w in words[9:]), str(ended[9:]))


def test_colours():
    """The colour program's code for eight pixels, written in AVX2's steps
    and in SSE4.1's (graphics_pixel.c's port_mix_make), against the plan's
    own steps on random programs and registers: the C test
    host/program_test.c, which takes the pixel stage in whole."""
    forms = [("as the processor has it", "0", {}), ("other programs", "3", {}),
             ("SSE4.1's steps", "0", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
             ("SSE4.1's steps, other programs", "5", {"HALO2_PORT_PIXEL_WIDE": "halves"})]
    failed, ended = host_test("program", "program_test.c", ["graphics_raster.c"],
                              [(["40000", row], environment) for _, row, environment in forms])
    if failed:
        check("the colour programs' code: the test builds", False, failed)
        return
    if ended[0][1].startswith("program: 0 programs"):
        return   # (a processor without SSE4.1 has none)
    # programs, choosing by the highest bit, by the lowest, lanes, wrong
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    bad = ["%s: %s" % (form[0], line) for form, (code, line), w in zip(forms, ended, words)
           if code != 0 or len(w) != 5 or w[4]]
    check("the colour programs' code: every lane as the plan's own steps give it, in four runs", not bad, "; ".join(bad))
    check("the colour programs' code: tens of thousands, many that choose between two sums",
          all(len(w) == 5 and w[0] > 30000 and w[1] > 10000 and w[2] > 10000 for w in words), str(words))


def test_levels():
    """The bound that gives a triangle's stage level 0 on a whole
    band (graphics_pixel.c's port_pixel_plan_near) against the level at
    each pixel, every case at the bound's edge: the C test
    host/levels_test.c, which takes the pixel stage in whole."""
    base = os.path.join(OUT, "levels")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    exe = os.path.join(base, "levels_test")
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign", "-msse2",
                        "-mfpmath=sse", "-w", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-ffunction-sections",
                        "-fdata-sections", "-I" + os.path.join(ROOT, "port", "platform"), "-no-pie",
                        "-Wl,--gc-sections", os.path.join(HERE, "host", "levels_test.c"), "-lpthread", "-lm",
                        "-o", exe], capture_output=True, text=True)
    if not os.path.exists(exe):
        check("the levels' bound: the test builds", False, p.stderr[-300:])
        return
    # a cube map's stage too, side by side
    cubes = subprocess.Popen([exe, "40000", "cubes"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    halves = [subprocess.Popen([exe, "40000"] + more, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                               env=dict(os.environ, HALO2_PORT_PIXEL_WIDE="halves")) for more in ([], ["cubes"])]
    p = subprocess.run([exe, "40000"], capture_output=True, text=True)
    line = p.stdout.strip()
    words = line.split()
    check("the levels' bound: level 0 at every pixel, each case at the bound's edge",
          p.returncode == 0 and line.startswith("levels: 40000 cases, ") and line.endswith(", 0 wrong") and
          int(words[3]) > 30000 and int(words[7]) > 25000, line)
    line = cubes.communicate()[0].strip()
    words = line.split()
    check("the levels' bound: a cube map's stage, each case at the bound's edge",
          cubes.returncode == 0 and line.startswith("levels: 40000 cases, ") and line.endswith(", 0 wrong") and
          int(words[3]) > 30000 and int(words[7]) > 2500, line)
    lines = [(p.communicate()[0].strip(), p.returncode) for p in halves]
    check("the levels' bound: the same with the eight done by halves",
          all(code == 0 and line.startswith("levels: 40000 cases, ") and line.endswith(", 0 wrong") for line, code in lines),
          str(lines))
    shutil.rmtree(base, ignore_errors=True)


def host_test(name, source, stages, runs, words=()):
    """A host C test of the stage files: SOURCE compiled as the port is
    (32-bit, -O1), linked with STAGES (names of graphics/ files, none for a
    test that takes one in whole), all at once and with the compiler's WORDS,
    then each of RUNS (the arguments and the environment of one run) side by
    side; the built program's error text, or None, and each run's (exit code,
    last line)."""
    base = os.path.join(OUT, name + "".join(words).replace("=", "-"))
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    cc = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign", "-msse2", "-mfpmath=sse", "-w",
          "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-ffunction-sections", "-fdata-sections",
          "-I" + os.path.join(ROOT, "port", "platform")] + list(words)
    sources = [os.path.join(HERE, "host", source)] + [os.path.join(ROOT, "port", "graphics", x) for x in stages]
    objects = [os.path.join(base, os.path.basename(x)[:-2] + ".o") for x in sources]
    exe = os.path.join(base, name)
    steps = [subprocess.Popen(cc + ["-c", x, "-o", o], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
             for x, o in zip(sources, objects)]
    log = "".join(p.communicate()[1] for p in steps)
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-no-pie", "-Wl,--gc-sections"] + objects +
                       ["-lpthread", "-lm", "-o", exe], capture_output=True, text=True)
    if not os.path.exists(exe):
        shutil.rmtree(base, ignore_errors=True)
        return (log + p.stderr)[-300:] or "no program", []
    going = [subprocess.Popen([exe] + arguments, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                              env=dict(os.environ, **environment)) for arguments, environment in runs]
    ended = []
    for p in going:
        lines = [x for x in p.communicate()[0].splitlines() if x.startswith(name + ":")]
        ended.append((p.returncode, lines[-1] if lines else ""))
    shutil.rmtree(base, ignore_errors=True)
    return None, ended


def test_reads(halves=False):
    """A stage's eight reads of one level at once
    (graphics_pixel.c's port_wide8_flat) against the reads that take any
    lanes, on random textures some of whose bytes change between draws;
    volumes with their borders against the plain read of each pixel;
    and the levels kept worked out, which must have the memory's
    bytes at every draw: the C test host/reads_test.c, which takes the
    pixel stage in whole, in four parts of their own random draws. With
    HALVES the eight are done with registers of four."""
    failed, ended = host_test("reads", "reads_test.c", [], [
        (["5000", str(k)], {"HALO2_PORT_PIXEL_WIDE": "halves"} if halves else {}) for k in range(4)],
        ["-DTEST_HALVES"] if halves else [])
    how = " by halves" if halves else ""
    if failed:
        check("the eight reads at once" + how + ": the test builds", False, failed)
        return
    lines = [line for _, line in ended]
    here = lines[0] != "reads: no eight lanes here"
    # draws, spans, in blocks, swizzled, in rows, of cube maps, of kept levels, worked out again, stale, of volumes, past a border, wrong
    numbers = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for line in lines] if here else []
    total = [sum(x) for x in zip(*numbers)] if here else []
    check("the eight reads at once" + how + ": the same bits and counts as the reads that take any lanes",
          all(code == 0 for code, _ in ended) and (not here or (total[0] == 20000 and total[-1] == 0)), str(lines))
    check("the eight reads at once" + how + ": blocks, swizzled texels, rows and cube maps each taken often",
          not here or min(total[2:6]) > 3000, str(total))
    check("the eight reads at once" + how + ": volumes in every address mode, many of their pixels past a border",
          not here or (len(total) == 12 and total[9] > 100000 and total[10] > 500000), str(total))
    check("the kept levels" + how + ": read often, worked out again when their bytes changed, never stale",
          not here or (total[6] > 50000 and total[7] > 200 and total[8] == 0), str(total))


def test_stipple():
    """The stipple pattern's holes in the software path: every
    pixel of random draws against the same draw without the pattern, drawn
    at once and queued, in each form of the band walk: the C test
    host/stipple_test.c, linked with the two stage files alone."""
    forms = [("eight or four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "1"}),
             ("four", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
             ("one", {"HALO2_PORT_PIXEL_WIDE": "0"}),
             ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}),
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}), ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"})]
    failed, ended = host_test("stipple", "stipple_test.c", ["graphics_raster.c", "graphics_pixel.c"],
                              [(["400"], environment) for _, environment in forms])
    if failed:
        check("the stipple pattern: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("stipple: 100 draws at once, ") or not line.endswith("; 0 wrong")]
    check("the stipple pattern: a hole keeps the target, the depth and the stencil, every other pixel is "
          "the draw's, in seven forms", not bad, "; ".join(bad))
    words = [int(x) for x in ended[0][1].replace(",", "").replace(";", "").split() if x.isdigit()]
    check("the stipple pattern: pixels and holes many, at once and queued",
          len(words) == 7 and min(words[1:3] + words[4:6]) > 50000, ended[0][1])


def test_half():
    """The setting that works out every second row of a scene: a
    draw with a depth test on a large target leaves the even rows as the
    whole draw does and each odd one as the row above it, every other draw
    is whole, and the forms the setting does not reach draw every row; a
    draw made at once answers the pixels it wrote, both rows': the C test
    host/half_test.c, which takes the raster stage in whole. Its
    second value, every second column of those rows too, each pixel in two
    columns of two rows."""
    forms = [("eight or four columns at a time", [], {"HALO2_PORT_PIXEL_WIDE": "1"}),
             ("four", [], {"HALO2_PORT_PIXEL_WIDE": "4"}), ("one thread", [], {"HALO2_PORT_RASTER_THREADS": "1"}),
             ("no queue", ["count"], {"HALO2_PORT_RASTER_QUEUE": "0"}), ("one", ["whole"], {"HALO2_PORT_PIXEL_WIDE": "0"}),
             ("each band both ways", ["whole"], {"HALO2_PORT_PIXEL_WIDE": "check"}),
             ("the band's check", ["whole"], {"HALO2_PORT_RASTER_BAND": "check"}),
             ("columns too", ["columns"], {}), ("columns too, four at a time", ["columns"], {"HALO2_PORT_PIXEL_WIDE": "4"}),
             ("columns too, no queue", ["count", "columns"], {"HALO2_PORT_RASTER_QUEUE": "0"}),
             ("columns too, each band both ways", ["whole", "columns"], {"HALO2_PORT_PIXEL_WIDE": "check"}),
             ("eight by halves", [], {"HALO2_PORT_PIXEL_WIDE": "halves"}), ("columns too, by halves", ["columns"], {"HALO2_PORT_PIXEL_WIDE": "halves"})]
    failed, ended = host_test("half", "half_test.c", ["graphics_pixel.c"],
                              [(["240"] + more, environment) for _, more, environment in forms])
    if failed:
        check("every second row: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("half: 240 draws, ") or not line.endswith(", 0 wrong")]
    check("every second row: the even rows as they were, each odd one as the row above, other draws whole, "
          "in eight forms; every second column too, in five", not bad, "; ".join(bad))
    halves = [int(line.split()[3]) if line.startswith("half: ") else -1 for _, line in ended]
    check("every second row: many draws where the setting reaches, none where it does not",
          min(halves[:4] + halves[7:10] + halves[11:]) > 100 and halves[4:7] + halves[10:11] == [0, 0, 0, 0], str(halves))


def test_water():
    """The water's texture mode and its texture of pairs of
    bytes in the software path, against the rule worked out in double and
    in another way, each draw keeping the numbers it was queued with: the
    C test host/water_test.c, which takes the pixel stage in whole and
    links with the raster stage, in seven forms."""
    forms = [("eight or four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "1"}),
             ("four", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
             ("one", {"HALO2_PORT_PIXEL_WIDE": "0"}),
             ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}),
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}), ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"})]
    failed, ended = host_test("water", "water_test.c", ["graphics_raster.c"],
                              [(["300"], environment) for _, environment in forms])
    if failed:
        check("the water: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("water: 300 draws, ") or not line.endswith(", 0 wrong")]
    check("the water: texture mode 6 and the pairs of bytes, every pixel by the rule, in seven forms",
          not bad, "; ".join(bad))
    words = [int(x) for x in ended[0][1].replace(",", "").split() if x.isdigit()]
    check("the water: signed pairs, and stages fed by one of the same mode, both many",
          len(words) == 7 and min(words[3], words[4]) > 300000, ended[0][1])


def test_shadow():
    """The reads of the lights' depth maps through the shadow compare
    against the rule worked out in double and in another way, and the wild
    places the rule says nothing of the same in every way of drawing: the C
    test host/shadow_test.c, in eight forms that must print one line."""
    forms = [("eight or four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "1"}),
             ("four", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
             ("one", {"HALO2_PORT_PIXEL_WIDE": "0"}),
             ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}),
             ("no plan", {"HALO2_PORT_PIXEL_PLAN": "0"}), ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"}),
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"})]
    failed, ended = host_test("shadow", "shadow_test.c", ["graphics_raster.c"],
                              [(["400"], environment) for _, environment in forms])
    if failed:
        check("the lights' depth maps: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("shadow: 400 draws, ") or " 0 wrong, " not in line]
    check("the lights' depth maps: every compare, filter and edge, every pixel by the rule, in eight forms",
          not bad, "; ".join(bad))
    check("the lights' depth maps: the same bits and the same number of reads in every form, wild places too",
          len(set(line for _, line in ended)) == 1, "; ".join(sorted(set(line for _, line in ended))))
    words = [int(x) for x in ended[0][1].replace(",", "").split() if x.isdigit()]
    check("the lights' depth maps: many pixels partly lit, and many past an edge with a border",
          len(words) >= 6 and words[3] > 200000 and words[4] > 200000, ended[0][1])


def test_spread():
    """A texture read several times along a pixel's longer side
    (the anisotropic filter the maps' materials ask for) and the alpha
    state of a stage of mode 6, against the rule worked out in double and
    in another way, over whole triangles and meshes of small ones: the C
    test host/spread_test.c, in ten forms that must give the same bits.
    One read a pixel (the setting for a comparison) must not pass."""
    forms = [("eight or four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "1"}),
             ("four", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
             ("one", {"HALO2_PORT_PIXEL_WIDE": "0"}),
             ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}),
             ("no plan", {"HALO2_PORT_PIXEL_PLAN": "0"}), ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"}),
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}),
             ("the levels' planes both ways", {"HALO2_PORT_RASTER_SETUP": "check"}),
             ("a read after another", {"HALO2_PORT_PIXEL_SPREAD_TOGETHER": "0"}),
             ("one read", {"HALO2_PORT_PIXEL_SPREAD": "0"})]
    failed, ended = host_test("spread", "spread_test.c", ["graphics_raster.c"],
                              [(["210"], environment) for _, environment in forms])
    if failed:
        check("several reads a pixel: the test builds", False, failed)
        return
    single = ended.pop()
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("spread: 210 draws, ") or " 0 wrong, " not in line]
    check("several reads a pixel and a moved stage's alpha state: every pixel by the rule, in ten forms",
          not bad, "; ".join(bad))
    check("several reads a pixel: the same bits in every form", len(set(line for _, line in ended)) == 1)
    words = [int(x) for x in ended[0][1].replace(",", "").split() if x.isdigit()]
    check("several reads a pixel: many of them, and many pixels the alpha state leaves out",
          len(words) >= 6 and words[3] > 500000 and words[4] > 40000, ended[0][1])
    check("several reads a pixel: one read each is told apart", single[0] != 0 and single[1].startswith("spread: "),
          single[1])


def test_hidden():
    """The hidden blocks of a triangle left out before its rows
    are walked: scenes of draws on one memory, with every depth function,
    depth writes on and off, the stencil, and the depth set by hand between
    two draws, against the same scenes with the short way off, and with its
    check: the C test host/hidden_test.c, in eight forms (one pixel at a
    time has no short way)."""
    forms = [("eight or four columns at a time", {}), ("four", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
            
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}), ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"}),
             ("every second row", {"HALO2_PORT_RASTER_HALF": "1"}),
             ("every second row and column", {"HALO2_PORT_RASTER_HALF": "2"}),
             ("one column", {"HALO2_PORT_PIXEL_WIDE": "0"})]
    failed, ended = host_test("hidden", "hidden_test.c", ["graphics_pixel.c"],
                              [(["300"], environment) for _, environment in forms])
    if failed:
        check("hidden blocks: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("hidden: 300 scenes, ") or not line.endswith(", 0 wrong")]
    check("hidden blocks of a triangle left out: the same colours, depths and stencils in eight forms",
          not bad, "; ".join(bad))
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    check("hidden blocks: thousands of triangles made smaller or left out, each of their pixels through the test itself",
          all(len(w) == 5 and w[2] > 3000 and w[3] > 1000000 for w in words[:-1]) and words[-1][2] == 0, ended[0][1])


def test_joined():
    """Small draws of one state joined in the drawing queue:
    rows of small draws with one thing changed or something come between
    now and then (a clear, a copy, new texels, a wait), against the same
    with every draw apart: the C test host/joined_test.c, in nine forms
    (without the queue, and under its check, nothing is joined)."""
    forms = [("as set", {}), ("four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
            
             ("one column", {"HALO2_PORT_PIXEL_WIDE": "0"}), ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}),
             ("every second row", {"HALO2_PORT_RASTER_HALF": "1"}), ("clears at once", {"HALO2_PORT_RASTER_CLEAR": "0"}),
             ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"}), ("the queue's check", {"HALO2_PORT_RASTER_QUEUE": "check"})]
    failed, ended = host_test("joined", "joined_test.c", ["graphics_pixel.c"],
                              [(["60"], environment) for _, environment in forms])
    if failed:
        check("small draws joined: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("joined: 60 scenes, 24000 draws, ") or not line.endswith(", 0 wrong")]
    check("small draws joined in the queue: the same colours, depths and copies as apart, in nine forms",
          not bad, "; ".join(bad))
    joined = [int(line.split(", ")[2].split()[0]) if line.count(", ") > 2 else -1 for _, line in ended]
    check("small draws: over half of them joined, the same ones each time; none without the queue or under its check",
          min(joined[:7]) > 12000 and len(set(joined[:6])) == 1 and joined[7:] == [0, 0], str(joined))


def test_list():
    """Draws that wait for an earlier one, handed to their bands all the
    same: rows of draws, clears, copies and the game's own writes over
    pictures that overlap in one memory, drawn at once and through the queue
    with the waiting bands and with the hand-over that waits: the C test
    host/list_test.c, under eleven forms of the threads' settings."""
    forms = [("two threads", "20", {"HALO2_PORT_RASTER_THREADS": "2"}),
             ("three, asleep at once", "20", {"HALO2_PORT_RASTER_THREADS": "3", "HALO2_PORT_RASTER_PIPE_SPIN": "0"}),
             ("four", "20", {"HALO2_PORT_RASTER_THREADS": "4"}),
             ("eight, a draw a band", "20", {"HALO2_PORT_RASTER_THREADS": "8", "HALO2_PORT_RASTER_PIPE_TAKE": "1"}),
             ("a count that changes", "20", {"HALO2_PORT_RASTER_FOLLOW": "shake"}),
             ("eight draws in flight", "20", {"HALO2_PORT_RASTER_THREADS": "6", "HALO2_PORT_RASTER_FLIGHT": "8"}),
             ("128 in flight", "20", {"HALO2_PORT_RASTER_THREADS": "6", "HALO2_PORT_RASTER_FLIGHT": "128"}),
             ("bands held back", "4", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_DELAY": "4"}),
             ("none set up ahead", "20", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_AHEAD": "0"}),
             ("whole draws waited for", "20", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_PASSES": "0"}),
             ("the bands' check", "20", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_PIPE": "check"})]
    failed, ended = host_test("list", "list_test.c", ["graphics_pixel.c"],
                              [([scenes], environment) for _, scenes, environment in forms])
    if failed:
        check("the bands that wait: the test builds", False, failed)
        return
    # scenes, draws, behind an earlier one, behind some rows, opened, sleeps, called, the second thread's waits, wrong
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    bad = ["%s: %s" % (form[0], line) for form, (code, line), w in zip(forms, ended, words)
           if code != 0 or len(w) != 9 or w[0] != int(form[1]) or w[8]]
    check("the bands that wait: the same memory, copies and all, as with each draw at once, in eleven forms", not bad,
          "; ".join(bad))
    check("the bands that wait: draws behind an earlier one and behind some rows in every form, and bands opened after",
          all(len(w) == 9 and w[2] > 10 * w[0] and w[4] > 50 * w[0] and w[7] > w[0] for w in words) and
          [len(w) == 9 and w[3] == 0 for w in words] == [False] * 9 + [True] * 2, str(words))


def test_list():
    """Draws that wait for an earlier one, handed to their bands all the
    same: rows of draws, clears, copies and the game's own writes over
    pictures that overlap in one memory, drawn at once and through the queue
    with the waiting bands and with the hand-over that waits: the C test
    host/list_test.c, under eleven forms of the threads' settings."""
    forms = [("two threads", "20", {"HALO2_PORT_RASTER_THREADS": "2"}),
             ("three, asleep at once", "20", {"HALO2_PORT_RASTER_THREADS": "3", "HALO2_PORT_RASTER_PIPE_SPIN": "0"}),
             ("four", "20", {"HALO2_PORT_RASTER_THREADS": "4"}),
             ("eight, a draw a band", "20", {"HALO2_PORT_RASTER_THREADS": "8", "HALO2_PORT_RASTER_PIPE_TAKE": "1"}),
             ("a count that changes", "20", {"HALO2_PORT_RASTER_FOLLOW": "shake"}),
             ("eight draws in flight", "20", {"HALO2_PORT_RASTER_THREADS": "6", "HALO2_PORT_RASTER_FLIGHT": "8"}),
             ("128 in flight", "20", {"HALO2_PORT_RASTER_THREADS": "6", "HALO2_PORT_RASTER_FLIGHT": "128"}),
             ("bands held back", "4", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_DELAY": "4"}),
             ("none set up ahead", "20", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_AHEAD": "0"}),
             ("whole draws waited for", "20", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_PASSES": "0"}),
             ("the bands' check", "20", {"HALO2_PORT_RASTER_THREADS": "4", "HALO2_PORT_RASTER_PIPE": "check"})]
    failed, ended = host_test("list", "list_test.c", ["graphics_pixel.c"],
                              [([scenes], environment) for _, scenes, environment in forms])
    if failed:
        check("the bands that wait: the test builds", False, failed)
        return
    # scenes, draws, behind an earlier one, behind some rows, opened, sleeps, called, the second thread's waits, wrong
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    bad = ["%s: %s" % (form[0], line) for form, (code, line), w in zip(forms, ended, words)
           if code != 0 or len(w) != 9 or w[0] != int(form[1]) or w[8]]
    check("the bands that wait: the same memory, copies and all, as with each draw at once, in eleven forms", not bad,
          "; ".join(bad))
    check("the bands that wait: draws behind an earlier one and behind some rows in every form, and bands opened after",
          all(len(w) == 9 and w[2] > 10 * w[0] and w[4] > 50 * w[0] and w[7] > w[0] for w in words) and
          [len(w) == 9 and w[3] == 0 for w in words] == [False] * 9 + [True] * 2, str(words))


def test_still():
    """Triangles of one colour, worked out once: panels,
    triangles and slivers under every blend, mask, alpha test and rounding,
    some with a part that differs, against every pixel's own colour: the C
    test host/still_test.c, in ten forms, whose pixels are the same ones
    (one column at a time has no short way)."""
    forms = [("as set", {}), ("four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
             ("by halves, each band both ways", {"HALO2_PORT_PIXEL_WIDE": "checkhalves"}),
            
             ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}), ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"}),
             ("no level kept", {"HALO2_PORT_PIXEL_KEPT": "0"}), ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}),
             ("every second row", {"HALO2_PORT_RASTER_HALF": "1"}), ("one column", {"HALO2_PORT_PIXEL_WIDE": "0"})]
    failed, ended = host_test("still", "still_test.c", ["graphics_pixel.c"],
                              [(["60"], environment) for _, environment in forms])
    if failed:
        check("one colour a triangle: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("still: 60 scenes, 2400 draws, ") or not line.endswith(", 0 wrong")]
    sums = set(line.split("sum ")[-1].split(",")[0] for _, line in ended)
    check("one colour a triangle: the same colours and depths as each pixel's own, in ten forms",
          not bad and len(sums) == 1, "; ".join(bad) or str(sums))
    runs = [[int(x) for x in line.replace(",", "").split() if x.isdigit()][2:4] for _, line in ended]
    check("one colour a triangle: over a hundred thousand pixels in runs and as many groups another way, but one column at a time",
          all(len(r) == 2 and r[0] > 100000 and r[1] > 100000 for r in runs[:-1]) and runs[-1] == [0, 0], str(runs))


def test_even():
    """A pass whose stages step a texel a pixel reads straight
    from the textures' rows, one that steps another power of two, or anything
    else, from rows weighed along themselves once, a pass with a moved read does so with its
    other pictures, a stage whose texture is one colour is a number, and
    places millions of texels away are read with the others of their span:
    every pixel as the way without any of these draws it, on random passes
    and meshes: the C test host/even_test.c, which takes the pixel stage in
    whole and links with the raster stage, in ten forms."""
    forms = [("as set", {}), ("other draws", {}), ("four columns at a time", {"HALO2_PORT_PIXEL_WIDE": "4"}), ("eight by halves", {"HALO2_PORT_PIXEL_WIDE": "halves"}),
             ("by halves, each band both ways", {"HALO2_PORT_PIXEL_WIDE": "checkhalves"}),
            
             ("each band both ways", {"HALO2_PORT_PIXEL_WIDE": "check"}), ("one thread", {"HALO2_PORT_RASTER_THREADS": "1"}),
             ("no queue", {"HALO2_PORT_RASTER_QUEUE": "0"}), ("no level kept", {"HALO2_PORT_PIXEL_KEPT": "0"}),
             ("both turned off", {"HALO2_PORT_PIXEL_EVEN": "0", "HALO2_PORT_PIXEL_ALIKE": "0"})]
    failed, ended = host_test("even", "even_test.c", ["graphics_raster.c"],
                              [(["10000", str(2 * int(k == 1))], environment) for k, (_, environment) in enumerate(forms)])
    if failed:
        check("the simple reads: the test builds", False, failed)
        return
    bad = ["%s: %s" % (name, line) for (name, _), (code, line) in zip(forms, ended)
           if code != 0 or not line.startswith("even: 10000 draws, ") or not line.endswith(", 0 wrong")]
    check("the simple reads: by rows, of one colour and far away, every pixel as its own reads give it, in ten forms",
          not bad, "; ".join(bad))
    # draws, by rows, of these larger or smaller, off the grid, with a moved read, of one colour, far away, pixels, wrong
    words = [[int(x) for x in line.replace(",", "").split() if x.isdigit()] for _, line in ended]
    if bad:
        return
    eight = "sse4_1" in open("/proc/cpuinfo").read().split()
    check("the simple reads: each way taken often, and none where it is turned off",
          (not eight or min(words[0][1], words[1][1], words[3][1]) > 150 and min(words[0][2], words[1][2], words[3][2]) > 100 and
           min(words[0][3], words[1][3], words[3][3]) > 150 and min(words[0][4], words[1][4], words[3][4]) > 70) and
          min(words[0][5], words[1][5], words[2][5], words[3][5]) > 150 and
          min(words[0][6], words[1][6]) > 100 and words[9][1:6] == [0, 0, 0, 0, 0], str(words))


def test_queue_counts():
    """The draw queue's counts read from a made-up run log in
    the stage's own wording (the last line printed), none for a run
    without them."""
    base = os.path.join(OUT, "queue-counts")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write("raster queue: 10 draws queued, 4096 waits, 3 of them for queued draws, 2 draws waited for a slot; "
                "check: 40 stages compared, 0 changed, 5 passed over (fed by a queued draw)\n"
                "other output\n"
                "raster queue: 900 draws queued, 8192 waits, 70 of them for queued draws, 60 draws waited for a slot; "
                "check: 500 stages compared, 1 changed, 9 passed over (fed by a queued draw)\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("graphics: raster band check: 1 triangles (0 different)\n")
    got = run.queue_counts(os.path.join(base, "with"))
    check("the draw queue's counts: the last line printed",
          got == {"draws queued": 900, "waits": 8192, "waits for queued draws": 70, "waits for a slot": 60,
                  "stages compared": 500, "stages changed": 1, "stages passed over": 9}, str(got))
    check("the draw queue's counts: none in a run without them",
          run.queue_counts(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_pipe_counts():
    """The band pipeline's counts read from a made-up run log in
    the stage's own wording (the last line printed; the check's counts
    only when its line is there), none for a run without them."""
    base = os.path.join(OUT, "pipe-counts")
    shutil.rmtree(base, ignore_errors=True)
    for name in ("with", "checked", "without"):
        os.makedirs(os.path.join(base, name))
    pipe = ("raster pipe: %d draws handed to 64 bands (16 threads), %d of them with nothing to draw; %d waited for "
            "earlier draws whose memory they met; %d bands' draws drawn; check: 0 queued draws whose "
            "fog colour the game changed while they waited\n")
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write(pipe % (10, 1, 3, 40) + "other output\n" + pipe % (900, 7, 30, 5000))
    with open(os.path.join(base, "checked", "run.out"), "w") as f:
        f.write(pipe % (900, 7, 30, 5000) +
                "raster pipe check: 50 stages compared, 0 changed while drawn, 4 passed over (over the draw's own "
                "target); waits by what was met: 1 writes laid out another way, 2 reads of what the draw writes, 27 "
                "writes of what the draw reads\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("raster queue: 10 draws queued, 4096 waits, 3 of them for queued draws, 2 draws waited for a slot; "
                "check: 0 stages compared, 0 changed, 0 passed over (fed by a queued draw)\n")
    got = run.pipe_counts(os.path.join(base, "with"))
    check("the band pipeline's counts: the last line printed, no check's keys without its line",
          got == {"draws handed over": 900, "bands": 64, "threads": 16, "draws with nothing to draw": 7,
                  "waits for earlier draws": 30, "bands' draws": 5000,
                  "fog colour changed while queued": 0}, str(got))
    got = run.pipe_counts(os.path.join(base, "checked"))
    check("the band pipeline's check counts: stages and the waits by what was met",
          got is not None and got.get("stages compared") == 50 and got.get("stages changed") == 0 and
          got.get("stages passed over") == 4 and got.get("met: writes laid out another way") == 1 and
          got.get("met: reads of what the draw writes") == 2 and got.get("met: writes of what the draw reads") == 27,
          str(got))
    check("the band pipeline's counts: none in a run without them",
          run.pipe_counts(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_ahead_counts():
    """The set-up ahead's, the queued calls' and the threads'
    counts read from a made-up run log in the stage's own wording (the
    last line of each printed; a run with the first line alone gives its
    keys alone), none for a run without them."""
    base = os.path.join(OUT, "ahead-counts")
    shutil.rmtree(base, ignore_errors=True)
    for name in ("with", "ahead-only", "without"):
        os.makedirs(os.path.join(base, name))
    ahead = "raster pipe ahead: %d of %d draws set up by another thread than the queue's\n"
    calls = ("raster queue calls: %d clears queued, %d copies; %d waits for some memory alone, %d of them for queued "
             "draws on it, %d queued draws left undrawn by them\n")
    stacks = "raster threads: %d started, %d of them with a fault stack of the runtime's\n"
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write(ahead % (3, 10) + calls % (1, 0, 5, 1, 7) + stacks % (17, 17) + "other output\n" +
                ahead % (760, 1000) + calls % (40, 12, 900, 30, 2500) + stacks % (17, 16))
    with open(os.path.join(base, "ahead-only", "run.out"), "w") as f:
        f.write(ahead % (1, 4))
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("raster queue: 10 draws queued, 4096 waits, 3 of them for queued draws, 2 draws waited for a slot; "
                "check: 0 stages compared, 0 changed, 0 passed over (fed by a queued draw)\n")
    got = run.ahead_counts(os.path.join(base, "with"))
    check("the set-up ahead's counts: the last line printed",
          got is not None and got.get("draws set up by another thread") == 760 and
          got.get("draws handed over") == 1000, str(got))
    check("the queued calls' counts: clears, copies and the waits for some memory alone",
          got is not None and got.get("clears queued") == 40 and got.get("copies queued") == 12 and
          got.get("waits for some memory alone") == 900 and got.get("of them for queued draws on it") == 30 and
          got.get("queued draws left undrawn by them") == 2500, str(got))
    check("the stage's threads: started, and those with the runtime's fault stack",
          got is not None and got.get("threads started") == 17 and got.get("threads with a fault stack") == 16,
          str(got))
    got = run.ahead_counts(os.path.join(base, "ahead-only"))
    check("the set-up ahead's counts: a run with that line alone gives its two keys alone",
          got == {"draws set up by another thread": 1, "draws handed over": 4}, str(got))
    check("the set-up ahead's counts: none in a run without them",
          run.ahead_counts(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_follow_counts():
    """The drawing threads at work read from a made-up run log
    in the stage's own wording (the last line's counts, and the count at
    work line by line), its table section, none for a run without the
    line."""
    base = os.path.join(OUT, "follow-counts")
    shutil.rmtree(base, ignore_errors=True)
    for name in ("with", "without"):
        os.makedirs(os.path.join(base, name))
    follow = ("raster pipe follow: mode %d, %d of %d drawing threads at work (%d at least, %d at most, %d hundredths "
              "on average); %d looks: %d put more to work, %d fewer, %d none, %d found the threads asleep; the "
              "threads were awake %d ms and %d ms of that without a processor\n")
    flight = "raster pipe flight: %d draws in flight at most, %d in the queue at most\n"
    for name in ("no-flight",):
        os.makedirs(os.path.join(base, name))
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write(follow % (1, 16, 32, 16, 16, 1600, 0, 0, 0, 0, 0, 0, 0) + flight % (256, 512) + "other output\n" +
                follow % (1, 24, 32, 16, 28, 2150, 40, 9, 3, 28, 5, 200000, 9000) + flight % (256, 512) +
                follow % (1, 30, 32, 16, 32, 2475, 90, 15, 4, 71, 6, 500000, 20000) + flight % (256, 512))
    with open(os.path.join(base, "no-flight", "run.out"), "w") as f:
        f.write(follow % (0, 16, 16, 16, 16, 1600, 0, 0, 0, 0, 0, 0, 0))
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("raster threads: 17 started, 17 of them with a fault stack of the runtime's\n")
    got = run.follow_counts(os.path.join(base, "with"))
    check("the threads at work: the last line's counts",
          got is not None and got.get("mode") == 1 and got.get("threads at work") == 30 and
          got.get("threads started") == 32 and got.get("least at work") == 16 and got.get("most at work") == 32 and
          got.get("mean at work in hundredths") == 2475 and got.get("looks") == 90 and
          got.get("looks that put more to work") == 15 and got.get("looks that put fewer to work") == 4 and
          got.get("looks that changed nothing") == 71 and got.get("looks that found the threads asleep") == 6 and
          got.get("ms awake") == 500000 and got.get("ms awake without a processor") == 20000, str(got))
    check("the threads at work: the count at each line the run printed, in order",
          got is not None and got.get("at work, line by line") == [16, 24, 30], str(got))
    lines = run.follow_lines(got) if got else []
    check("the threads at work: the table section has the mean, the share without a processor and the count's path",
          "| Mean at work | 24.75 |" in lines and
          "The drawing threads had no processor 4.0% of the time they were awake." in lines and
          any(line.endswith("first to last: 16 24 30.") for line in lines), "\n".join(lines))
    many = dict(got or {})
    many["at work, line by line"] = list(range(100))
    lines = run.follow_lines(many) if got else []
    check("the threads at work: a long path is thinned to 40 lines or fewer and says so",
          any("(34 of 100 lines): 0 3 6 " in line for line in lines), "\n".join(lines[-3:]))
    check("the draws in flight: the number in flight and in the queue at most, in the counts and the "
          "table section",
          got is not None and got.get("draws in flight at most") == 256 and
          got.get("draws in the queue at most") == 512 and "| Draws in flight at most | 256 |" in lines and
          "| Draws in the queue at most | 512 |" in lines, str(got))
    alone = run.follow_counts(os.path.join(base, "no-flight"))
    check("the draws in flight: a run with the threads' line alone has no such keys, and its section no such rows",
          alone is not None and "draws in flight at most" not in alone and alone.get("threads at work") == 16 and
          not any("in flight at most |" in line for line in run.follow_lines(alone)), str(alone))
    check("the threads at work: none in a run without the line",
          run.follow_counts(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_code_stage():
    """Samples in the mapping graphics_pixel.c names for its
    machine code are the software pixel stage's, apart from
    other anonymous code (the host device's compiled shaders)."""
    namer = run.Namer([(0x1000, 0x2000, 0, run.CODE_MAP), (0x3000, 0x4000, 0, ""), (0x5000, 0x6000, 0, run.VERTEX_MAP)])
    got = namer.name_all([0x1800, 0x3800, 0x5800])
    check("the machine codes' mappings: each its own stage; other anonymous code the host device's",
          got[0x1800][0] == run.CODE and got[0x3800][0] == run.JIT and got[0x5800][0] == run.VERTEX and
          run.owner_of(run.VERTEX) == run.owner_of("vertex stage (graphics_program.c)") and
          run.owner_of(run.CODE) == "port, the drawing (graphics_pixel.c, graphics_raster.c)" and
          run.owner_of(run.JIT) == "host: the Vulkan device (llvmpipe)", str(got))
    # a library's code that it names to nobody, behind a function it does name
    library = os.path.join(OUT, "names.so")
    os.makedirs(OUT, exist_ok=True)
    p = subprocess.run(["clang", "-shared", "-fPIC", "-O1", "-o", library, "-xc", "-"], text=True, capture_output=True, input=(
        "int speed_named(int a) { return a * 3 + 1; }\n"
        "static __attribute__((noinline, used)) int speed_unnamed(int a) { return a * 5 + 2; }\n"
        "int speed_last(int a) { return speed_unnamed(a); }\n"))
    every = dict(zip(*(lambda t: (t.names, t.addresses))(run.Symbols(library))))
    given = run.Symbols(library, dynamic=True)
    check("a library's code without a name is not given the name before it",
          p.returncode == 0 and {"speed_named", "speed_unnamed"} <= set(every) and
          given.function(every["speed_named"] + 1)[1] == "speed_named" and
          given.function(every["speed_unnamed"] + 1)[1] == "(no name in names.so)", str(every))


def test_compare_span():
    """--compare with --span: each run's frames, frames a second
    and processor-seconds a frame over the slices wholly inside the part
    (a slice across its start or end left out)."""
    base = os.path.join(OUT, "compare-span")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "a"))
    slices = [{"window": "%d-%d s" % (a, a + 30), "from": float(a), "to": float(a + 30), "frames": n, "fps": n / 30.0,
               "main busy": busy, "others": others, "device": 0.0, "draws per frame": 0.0, "main stages": {}}
              for a, n, busy, others in ((0, 300, 0.5, 0.5), (30, 60, 0.5, 1.5), (60, 90, 1.0, 2.0), (90, 30, 0.2, 0.2))]
    data = {"header": {"interval_us": 2000}, "settings": {}, "groups": [], "stages": [], "functions": [],
            "windows": [{"window": "after the last press", "from": 0.0, "to": 120.0, "frames": 480, "fps": 4.0,
                         "main busy": 0.5, "others": 1.0, "device": 0.0, "draws per frame": 0.0, "main stages": {}}],
            "slices": slices}
    with open(os.path.join(base, "a", "speed.json"), "w") as f:
        json.dump(data, f)
    text = run.compare(["a"], base, (30.0, 90.0))
    got = run.span_summary(data, (40.0, 120.0))
    check("--compare --span: the part's frames, frames a second and processor-seconds a frame",
          "30 to 90 s" in text and "| a | 150 | 2.50 | 150.0 | 1.000 |" in text, text)
    check("--compare --span: a slice across the part's start left out",
          got["frames"] == 120 and abs(got["seconds"] - 60.0) < 1e-9 and abs(got["processor"] - 102.0) < 1e-9, str(got))
    shutil.rmtree(base, ignore_errors=True)


def test_census():
    """The draws' census read from a made-up census file (two shapes and a
    line cut short), its table section and its groups; none for a run
    without it."""
    base = os.path.join(OUT, "census")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "with"))
    os.makedirs(os.path.join(base, "without"))
    with open(os.path.join(base, "with", "census.tsv"), "w") as f:
        f.write("# draws' census: header\n"
                "# drawing threads: shared draws 40, drawn alone for their triangles' box 25, threads woken 280, "
                "the drawing thread's wall ms in the bands it took 1500.5 and waiting for the others 750.0, "
                "its processor ms in the draws drawn alone for their box 2250.0\n"
                "300.0\t75.00%\t2\t4\t614400\t600000\t590000\t0\t0\t10000\t0\t0\t500\t310.0\t"
                "target 640x480 mask ffffffff program 1 stages 8 t0 mode 1 kind 1 filter 022 layout 02\n"
                "100.0\t25.00%\t10\t200\t3072000\t100000\t90000\t5000\t0\t0\t200\t100\t1000\t120.0\t"
                "target 640x480 mask ffffffff program 1 stages 4 t0 mode 3 kind 13 filter 222 layout 14 depth 2 "
                "function 515 write 1\n"
                "50.0\t1.00%\t1\n")
    rows = run.read_census(os.path.join(base, "with"))
    check("the census: each shape's counts, a line cut short left out",
          rows is not None and len(rows) == 2 and rows[0]["processor ms"] == 300.0 and rows[0]["shaded"] == 600000 and
          rows[1]["through 1/w"] == 200 and rows[1]["depth out"] == 5000 and rows[1]["shape"].endswith("write 1"),
          str(rows)[:300])
    groups = run.census_groups(rows or [])
    check("the census by stages and weighing, the costliest first",
          [g[0] for g in groups] == [("8 stages", "flat"), ("4 stages", "through 1/w")] and
          groups[0][1]["shaded"] == 600000, str(groups)[:300])
    text = "\n".join(run.census_lines(rows or []))
    check("the census's table section (totals, ns a shaded pixel)",
          "## Draws by shape" in text and "2 shapes, 0.4 processor-seconds, 12 draws, 700000 pixels shaded (571 ns" in text
          and "| 8 stages | flat | 0.30 | 75.0% |" in text, text[:300])
    threads = run.census_threads(os.path.join(base, "with"))
    check("the census's drawing threads line: draws shared and alone, threads woken, the wall times",
          threads == {"shared": 40, "alone for the box": 25, "woken": 280, "own bands ms": 1500.5,
                      "waiting ms": 750.0, "alone ms": 2250.0}, str(threads))
    text = "\n".join(run.census_threads_lines(threads or {"shared": 0, "alone for the box": 0, "woken": 0,
                                                          "own bands ms": 0.0, "waiting ms": 0.0}))
    check("the drawing threads' line in the table (7.0 woken a draw, seconds)",
          "40 draws shared, 25 drawn by the drawing thread alone" in text and "(7.0 a draw)" in text and
          "the bands it took 1.5 s, waiting for the other threads after them 0.8 s" in text and
          "drew alone for their box: 2.2 s" in text, text)
    with open(os.path.join(base, "without", "census.tsv"), "w") as f:
        f.write("# drawing threads: shared draws 9, drawn alone for their triangles' box 8, bands woken 7, "
                "the drawing thread's wall ms in its own bands 6.0 and waiting for the others 5.0\n")
    early = run.census_threads(os.path.join(base, "without"))
    check("the drawing threads line as the round's first images wrote it (no processor time of the draws alone)",
          early == {"shared": 9, "alone for the box": 8, "woken": 7, "own bands ms": 6.0, "waiting ms": 5.0,
                    "alone ms": None}, str(early))
    os.remove(os.path.join(base, "without", "census.tsv"))
    check("the census: none in a run without it", run.read_census(os.path.join(base, "without")) is None)
    check("the census's drawing threads line: none in a run without it",
          run.census_threads(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_lines():
    """The samples by source line (run.py --lines) on a made-up
    samples file at the test program's two functions: each function's
    line named in its own source, the functions named alone, a span, and
    samples outside the image's code left out."""
    exe = os.path.join(OUT, "speed_program")
    if not os.path.exists(exe) or not have("addr2line"):
        print("lines: skipped (no test program)")
        return
    syms = run.Symbols(exe)
    three = one = 0
    for a, n in zip(syms.addresses, syms.names):
        if n == "speed_test_three":
            three = a
        elif n == "speed_test_one":
            one = a
    d = os.path.join(OUT, "lines")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    pid = 1000
    # 0-10 s: 60 samples in speed_test_three; 10-20 s: 30 in speed_test_one
    # and 10 in a library outside the image
    rows = [(i * 100, pid, three + 4) for i in range(60)]
    rows += [(10000 + i * 300, pid, one + 4) for i in range(30)]
    rows += [(10000 + i * 900, pid, 0xef000010) for i in range(10)]
    write_samples(os.path.join(d, "samples.bin"), rows, pid)
    with open(os.path.join(d, "samples.bin.maps"), "w") as f:
        f.write("08048000-08100000 r-xp 00000000 00:00 0 %s\n" % exe)
        f.write("ef000000-ef100000 r-xp 00000000 00:00 0 /lib/libc.so.6\n")
    text = run.line_table(d, exe)
    rows_of = [l for l in text.splitlines() if l.startswith("| `speed_test_")]
    check("lines: each function's samples on a line of its own source",
          any("speed_test_three` | speed_program.c:" in l and "| 60 |" in l for l in rows_of) and
          any("speed_test_one` | speed_program.c:" in l and "| 30 |" in l for l in rows_of), rows_of)
    check("lines: samples outside the image's code are counted in all, not named",
          "in the image's code: 90" in text and "Samples: 100" in text and "libc" not in text)
    # a program without its lines, and the file the link keeps them in beside it
    if have("strip"):
        bare = os.path.join(d, "bare")
        subprocess.run(["strip", "--strip-debug", "-o", bare, exe], check=True)
        alone = run.Symbols(bare)
        alone.place([three])
        kept = os.path.join(d, "kept")
        shutil.copy(exe, bare + ".debug")
        run.keep_program(bare, kept)
        found = run.Symbols(kept)
        found.place([three])
        check("lines: a program that keeps its lines in a file of their own, copied with it",
              alone.files[three].startswith("??") and os.path.basename(found.files[three]) == "speed_program.c" and
              os.access(kept, os.X_OK), str((alone.files, found.files)))
    text = run.line_table(d, exe, span=(10.0, 20.0), functions=("speed_test_one",))
    check("lines: a span and a function named alone", "Samples from 10 to 20 s: 40" in text and
          "speed_test_three" not in text and "| `speed_test_one` | 30 | 75.0% |" in text and
          os.path.exists(os.path.join(d, "lines-10-20.md")))
    # one thread alone (main: the process's own id), with the
    # thread's samples by owner and every code address named; the other
    # thread's samples left out
    rows += [(5000 + i * 100, pid + 1, three + 4) for i in range(20)]
    write_samples(os.path.join(d, "samples.bin"), rows, pid)
    text = run.line_table(d, exe, thread="main")
    ok = ("Samples of the main thread: 100" in text and "in the image's code: 90" in text and
          "## The thread's samples by owner" in text and
          "| host: the C and maths libraries | 10 | 10.0% |" in text and
          "| `speed_test_three` | 60 | 60.0% |" in text.split("## Functions")[1] and
          os.path.exists(os.path.join(d, "lines-main.md")))
    check("lines: the main thread alone, by owner and by function over all its code", ok,
          "" if ok else text.split("## Functions")[0][-600:])
    text = run.line_table(d, exe, thread=str(pid + 1))
    check("lines: another thread by its id", "Samples of the %d thread: 20" % (pid + 1) in text and
          os.path.exists(os.path.join(d, "lines-%d.md" % (pid + 1))))
    check("owners: the game's code, each port folder's files, the host",
          run.owner_of("game code (src)") == "the game (src/, include/)" and
          run.owner_of("image, no source line") == "the game (src/, include/)" and
          run.owner_of("software raster stage (graphics_raster.c)").startswith("port, the drawing") and
          run.owner_of("vertex stage (graphics_program.c)").startswith("port, the graphics device") and
          run.owner_of("host maths library").startswith("host:") and
          run.owner_of("something new").startswith("other"))


def test_turns():
    """Turns.py's own parts, no game run: a form's words, the
    order of the turns, the means and errors, each form against the first
    one's turn of the same round, the table, an image's symbols and the
    frame count's place in its structure."""
    ok = (turns.parse_form("rows:port_a=1, port_b=-1") == ("rows", None, {"port_a": 1, "port_b": -1}) and
          turns.parse_form("start@build/x.elf:") == ("start", "build/x.elf", {}))
    bad = 0
    for text in ("rows", ":port_a=1", "rows:port_a"):
        try:
            turns.parse_form(text)
        except ValueError:
            bad += 1
    check("turns: a form's name, image and settings, and three that are none", ok and bad == 3)
    check("turns: every round each form once, every other round the other way round",
          turns.order_of(3, 3) == [0, 1, 2, 2, 1, 0, 0, 1, 2] and turns.order_of(1, 2) == [0, 0])
    some = [{"at": a, "round": r, "draws": d} for a, r, d in ((1, 0, 697), (2, 0, 700), (3, 1, 697), (4, 1, 400), (5, 2, 690))]
    check("turns: a window of the run by its seconds, and by a scene's draws a frame",
          turns.parse_window("a menu:12-30.5") == ("a menu", 12.0, 30.5) and
          turns.parse_window("the scene:697") == ("the scene", None, 697.0) and
          [t["at"] for t in turns.in_window(some, ("", 2.0, 4.0))] == [2, 3] and
          [t["at"] for t in turns.in_window(some, ("", None, 697.0))] == [1, 2, 5])
    held = [turns.own_processors(range(10), 4, k) for k in range(2)]
    near = [turns.own_processors(range(10), 4, k, [[0, 1, 2, 3, 4], [5, 6, 7, 8, 9]]) for k in range(2)]
    try:
        turns.own_processors(range(10), 4, 2)
        room = True
    except ValueError:
        room = False
    check("turns: a run's own processors, the last ones first, beside one memory, and no more than there are",
          held == [{6, 7, 8, 9}, {2, 3, 4, 5}] and near == [{6, 7, 8, 9}, {1, 2, 3, 4}] and not room and
          turns.own_processors(range(10), None, 1) is None and
          turns.own_processors(range(10), 8, 0, [[0, 1, 2, 3, 4], [5, 6, 7, 8, 9]]) == set(range(2, 10)), str(held + near))
    m, e = turns.mean_error([1.0, 2.0, 3.0, 4.0])
    check("turns: a mean and its standard error, none for one value",
          m == 2.5 and abs(e - 0.6454972) < 1e-6 and turns.mean_error([5.0]) == (5.0, None) and
          turns.mean_error([]) == (None, None))
    # the load doubles in the second round: each form against its own round's first
    took = [(0, 0, 100.0), (1, 0, 80.0), (1, 1, 160.0), (0, 1, 200.0)]
    rows = turns.summarise(["start", "end"], [{"form": f, "round": r, "work": w, "fps": 10.0, "got": 2.0, "draws": 697.0}
                                              for f, r, w in took], 4)
    check("turns: a form against the first of the same round, whatever the load between rounds",
          [r["turns"] for r in rows] == [2, 2] and rows[0]["less"] is None and abs(rows[1]["less"] - 0.2) < 1e-12 and
          rows[1]["less_error"] < 1e-12 and rows[1]["work"] == 120.0 and abs(rows[1]["most"] - 4000 / 120.0) < 1e-9,
          str(rows))
    t = turns.turn_of(1, 3, (10.0, 0xfffffffe, 1000, 5.0), (12.0, 18, 14940, 9.0))
    check("turns: a turn between two frames' ends, its frame count come round",
          (t["form"], t["round"], t["work"], t["fps"], t["got"], t["draws"]) == (1, 3, 200.0, 10.0, 2.0, 697.0), str(t))
    text = turns.table(rows).splitlines()
    check("turns: the table, a row a form", len(text) == 4 and text[2].startswith("| start | 2 | 150.0 | 50.0 | - | - | 10.0 |") and
          text[3] == "| end | 2 | 120.0 | 40.0 | 20.0% | 0.0 | 10.0 | 2.00 | 33.3 | 697 |", text[-1])
    if not have("clang") or not have("nm"):
        return
    base = os.path.join(OUT, "turns")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    with open(os.path.join(base, "a.c"), "w") as f:
        f.write("static int port_own = 3; int port_all = 4; int main(void) { return port_own + port_all; }\n")
    exe = os.path.join(base, "a")
    subprocess.run(["clang", "-O0", "-o", exe, os.path.join(base, "a.c")], check=True)
    at = turns.symbols(exe, {"port_own", "port_all"})
    try:
        turns.symbols(exe, {"port_none"})
        missing = False
    except ValueError:
        missing = True
    check("turns: an image's numbers by name, local ones too, and a name it has not",
          len(at) == 2 and at["port_own"] != at["port_all"] and missing, str(at))
    # a program without its names, and the file the link keeps them in beside it
    bare = exe + "-bare"
    subprocess.run(["clang", "-O0", "-s", "-o", bare, os.path.join(base, "a.c")], check=True)
    shutil.copy(exe, bare + ".debug")
    check("turns: the names of a program that keeps them in a file of their own",
          turns.symbols(bare, {"port_own", "port_all"}) == at, bare)
    # a program that starts itself again, as the port does for its layout
    with open(os.path.join(base, "b.c"), "w") as f:
        f.write("#include <unistd.h>\nint port_own = 3;\nint main(int c, char **v) { char *w[] = { v[0], \"again\", 0 }; "
                "usleep(300000); if (c == 1) execv(\"/proc/self/exe\", w); port_own = 5; usleep(3000000); return 0; }\n")
    exe = os.path.join(base, "b")
    subprocess.run(["clang", "-O0", "-no-pie", "-o", exe, os.path.join(base, "b.c")], check=True)
    r = turns.Run.__new__(turns.Run)
    r.folder, r.at, r.mem = base, turns.symbols(exe, {"port_own"}), None
    r.proc = subprocess.Popen([exe])
    got = [r.read("port_own")]
    time.sleep(1.5)
    got.append(r.read("port_own"))
    r.set({"port_own": 7})
    got.append(r.read("port_own"))
    r.proc.kill()
    r.proc.wait()
    try:
        r.read("port_own")
        gone = False
    except (RuntimeError, OSError):
        gone = True
    check("turns: the numbers of a run that starts itself again, read and written; none of one that ended",
          got == [3, 5, 7] and gone, str(got))
    card = os.path.join(base, "card")
    quiet = turns.drawing("quiet", card, {"A": "1"}, {"LD_LIBRARY_PATH": "/before"})
    folders = quiet["LD_LIBRARY_PATH"].split(os.pathsep)
    check("turns: the way of drawing: none asked for, the host's card, and the card that takes no time before any other",
          turns.drawing("software", card, {"A": "1"}, {}) == {"A": "1"} and
          turns.drawing("vulkan", card, {}, {}) == {"HALO2_PORT_GRAPHICS": "vulkan"} and
          (quiet["HALO2_PORT_GRAPHICS"], quiet["A"], folders[1:]) == ("vulkan", "1", ["/before"]) and
          os.path.exists(os.path.join(folders[0], "libvulkan.so.1")), str(quiet))
    place = turns.swaps_offset()
    check("turns: the frame count's place in its structure", place > 0 and place % 4 == 0, str(place))
    shutil.rmtree(base, ignore_errors=True)


def test_threads_busy():
    """Each thread's busy share from the sampler's thread rows (a
    thread's processor ticks every two seconds), over a part of the run,
    and the shares grouped as the processor time tables group the threads,
    the threads at work (busy above 1%) apart from the idle ones."""
    threads = {
        1000: {"name": "image-run.elf", "rows": [(0, 0), (2000, 100), (4000, 200)]},     # the main thread, 50%
        1001: {"name": "image-run.elf", "rows": [(0, 0), (2000, 40), (4000, 80)]},       # 20%, no wait count
        1002: {"name": "image-run.elf", "rows": [(0, 0), (2000, 60), (4000, 140)]},      # 30%, 40% in 2-4 s
        1003: {"name": "image-run.elf", "rows": [(0, 0), (4000, 0)]},                    # idle
        1004: {"name": "llvmpipe-0", "rows": [(0, 0), (2000, 200), (4000, 400)]},        # a full processor
        1005: {"name": "image-run.elf", "rows": [(4000, 0)]},                            # one row: left out
    }
    busy = run.threads_busy(threads, 0, 4, 100)
    got = [(t, round(b, 3)) for t, _, b, _ in busy]
    check("threads busy: each thread's share, the busiest first, one-row threads left out",
          got == [(1004, 1.0), (1000, 0.5), (1002, 0.35), (1001, 0.2), (1003, 0.0)], str(got))
    late = dict((t, round(b, 3)) for t, _, b, _ in run.threads_busy(threads, 2, 4, 100))
    check("threads busy: a part of the run alone", late.get(1002) == 0.4 and late.get(1000) == 0.5, str(late))
    rows = run.busy_rows(busy, 1000)
    want = [("host device threads (llvmpipe)", 1, 1, 1.0, 1.0, 1.0, 1.0),
            ("thread image-run.elf", 2, 3, 0.55, 0.2, 0.275, 0.35),
            ("main thread", 1, 1, 0.5, 0.5, 0.5, 0.5)]
    ok = len(rows) == 3 and all(r[0] == w[0] and r[1:3] == w[1:3] and
                                all(abs(x - y) < 1e-9 for x, y in zip(r[3:7], w[3:])) for r, w in zip(rows, want))
    check("threads busy: grouped (main, the port's threads by name, the host device's), idle ones apart", ok, str(rows))
    # the wait for a processor (the sampler's sixth column, in
    # milliseconds): its share of the seconds covered, each group's mean
    # over its threads at work, none where one of them has no count
    waited = {
        2000: {"name": "image-run.elf", "rows": [(0, 0, 0), (2000, 100, 1000), (4000, 200, 2000)]},  # main: 50% waits
        2001: {"name": "image-run.elf", "rows": [(0, 0, 100), (2000, 60, 600), (4000, 120, 1300)]},  # 30% waits
        2002: {"name": "image-run.elf", "rows": [(0, 0, 0), (2000, 20, 200), (4000, 40, 300)]},      # 7.5% waits
        2003: {"name": "image-run.elf", "rows": [(0, 0, 0), (4000, 0, 0)]},                          # idle: left out
    }
    w = dict((t, None if x is None else round(x, 4)) for t, _, _, x in run.threads_busy(waited, 0, 4, 100))
    check("threads busy: each thread's wait for a processor over the seconds covered",
          w == {2000: 0.5, 2001: 0.3, 2002: 0.075, 2003: 0.0}, str(w))
    g = dict((r[0], r[7]) for r in run.busy_rows(run.threads_busy(waited, 0, 4, 100), 2000))
    check("threads busy: each group's mean wait over its threads at work",
          abs(g.get("main thread", 0) - 0.5) < 1e-9 and abs(g.get("thread image-run.elf", 0) - 0.1875) < 1e-9, str(g))
    g = dict((r[0], r[7]) for r in rows)
    check("threads busy: no wait where a thread at work has no count (a sampler without the count)",
          g.get("thread image-run.elf", 0) is None and g.get("main thread", 0) is None, str(g))


def test_cull_counts():
    """The cull at the assembly, read from a
    made-up run log in the stage's own wording (the last line's counts,
    the check's own last line), the table section, none for a run without
    the lines."""
    base = os.path.join(OUT, "cull-counts")
    shutil.rmtree(base, ignore_errors=True)
    for name in ("with", "check", "without"):
        os.makedirs(os.path.join(base, name))
    cull = ("raster cull: mode %d, %d triangles left out at the assembly; check: %d compared at the cull, %d of them "
            "not dropped as they were\n")
    check_line = ("graphics: raster cull check: %s%d triangles the assembly would leave out, %d of them not dropped "
                  "by the cull as they were\n")
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write(cull % (1, 100, 0, 0) + "other output\n" + cull % (1, 5000, 0, 0))
    with open(os.path.join(base, "check", "run.out"), "w") as f:
        f.write(cull % (2, 0, 700, 0) + check_line % ("", 300, 1) + check_line % ("at the end, ", 800, 2))
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("raster threads: 17 started, 17 of them with a fault stack of the runtime's\n")
    got = run.cull_counts(os.path.join(base, "with"))
    check("the cull at the assembly: the last line's counts",
          got is not None and got.get("mode") == 1 and got.get("triangles left out at the assembly") == 5000 and
          got.get("triangles compared at the cull") == 0 and got.get("triangles not dropped as they were") == 0 and
          "check: triangles the assembly would leave out" not in got, str(got))
    lines = run.cull_lines(got) if got else []
    check("the cull at the assembly: the table section has the mode's counts and no check rows",
          "| Triangles left out at the assembly | 5000 |" in lines and "| Mode | 1 |" in lines and
          not any(line.startswith("| Check: ") for line in lines), "\n".join(lines))
    got = run.cull_counts(os.path.join(base, "check"))
    check("the cull's check: the check's own last line beside the notes' counts",
          got is not None and got.get("mode") == 2 and got.get("triangles compared at the cull") == 700 and
          got.get("check: triangles the assembly would leave out") == 800 and
          got.get("check: of them not dropped by the cull as they were") == 2 and
          "| Check: of them not dropped by the cull as they were | 2 |" in run.cull_lines(got), str(got))
    check("the cull at the assembly: none in a run without the lines",
          run.cull_counts(os.path.join(base, "without")) is None)
    shutil.rmtree(base, ignore_errors=True)


def test_order_counts():
    """The device's steps in the queue's order, read from a
    made-up run log in the stage's own wording (the last line's counts,
    a line that starts within another program's output too), the table
    section, none for a run without the line."""
    base = os.path.join(OUT, "order-counts")
    shutil.rmtree(base, ignore_errors=True)
    for name in ("with", "without", "through"):
        os.makedirs(os.path.join(base, name))
    line = ("raster visibility: %d tests' draws queued with their counts to come, %d waits for their counts; check: %d "
            "counts compared, %d different; %d swizzled targets' rows queued\n")
    # the passes' line with its count of the draws weighed through 1/w
    with open(os.path.join(base, "through", "run.out"), "w") as f:
        f.write(line % (12, 0, 0, 0, 7))
        f.write("raster passes: 500 draws whose bands wait for rows alone, 90 times a band was found waiting; "
                "120 of the draws with a triangle weighed through 1/w\n")
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write(line % (10, 1, 0, 0, 5) + "half a line " + line % (7806, 3, 400, 2, 5120))
        f.write("raster passes: 31689 draws whose bands wait for rows alone, 907 times a band was found waiting\n")
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("raster threads: 17 started, 17 of them with a fault stack of the runtime's\n")
    got = run.order_counts(os.path.join(base, "with"))
    check("the device's steps in the queue's order: the last line's counts",
          got == {"visibility tests' draws queued": 7806, "waits for their counts": 3, "check: counts compared": 400,
                  "check: counts different": 2, "swizzled targets' rows queued": 5120,
                  "draws whose bands wait for rows alone": 31689, "times a band was found waiting": 907}, str(got))
    lines = run.order_lines(got) if got else []
    check("the device's steps in the queue's order: the table section",
          "| Visibility tests' draws queued | 7806 |" in lines and "| Check: counts different | 2 |" in lines and
          "| Swizzled targets' rows queued | 5120 |" in lines and
          "| Draws whose bands wait for rows alone | 31689 |" in lines, "\n".join(lines))
    check("the device's steps in the queue's order: none in a run without the line",
          run.order_counts(os.path.join(base, "without")) is None)
    got = run.order_counts(os.path.join(base, "through"))
    lines = run.order_lines(got) if got else []
    check("the passes' line: the draws with a triangle weighed through 1/w, counted and in the table",
          got is not None and got.get("of those draws, with a triangle weighed through 1/w") == 120 and
          got.get("draws whose bands wait for rows alone") == 500 and
          "| Of those draws, with a triangle weighed through 1/w | 120 |" in lines, str(got))
    shutil.rmtree(base, ignore_errors=True)


def test_wait_counts():
    """The waits' wall time, read from a made-up run log in the
    stage's own wording: every line in order, the table over the whole run
    and over a span (the lines inside it, their differences), none for a
    run without the lines; and the counts of the bands that wait."""
    base = os.path.join(OUT, "wait-counts")
    shutil.rmtree(base, ignore_errors=True)
    for name in ("with", "without"):
        os.makedirs(os.path.join(base, name))
    line = ("raster waits: %d ms since the queue began; the device's thread waited %d ms for every queued draw, %d ms "
            "for some memory's draws, %d ms for a free slot\n")
    waiting = ("raster list: mode 1, %d times a band was left waiting, 60 opened by the end of what it waited for; 50 "
               "times a drawing thread slept, 40 were called\n")
    with open(os.path.join(base, "with", "run.out"), "w") as f:
        f.write(line % (10000, 100, 10, 200) + waiting % 7 + "other output\n" + line % (50000, 1100, 30, 4200) +
                waiting % 70 + line % (90000, 2100, 50, 8200))
    with open(os.path.join(base, "without", "run.out"), "w") as f:
        f.write("raster threads: 17 started, 17 of them with a fault stack of the runtime's\n")
    rows = run.wait_counts(os.path.join(base, "with"))
    check("the waits: every line, in order",
          len(rows) == 3 and rows[0]["ms since the queue began"] == 10000 and
          rows[2]["the device's thread: every queued draw"] == 2100 and
          rows[1]["the device's thread: a free slot"] == 4200, str(rows))
    whole = run.wait_lines(rows)
    check("the waits: over the run, the last line's sums and their shares of its time",
          "| The device's thread: a free slot | 8200 | 9.1% |" in whole and
          "| The device's thread: every queued draw | 2100 | 2.3% |" in whole, "\n".join(whole))
    part = run.wait_lines(rows, (40.0, 100.0))
    check("the waits: over a span, the differences between its first and last lines",
          "| The device's thread: every queued draw | 1000 | 2.5% |" in part and
          "| The device's thread: a free slot | 4000 | 10.0% |" in part and
          any("at 50.0 s since the queue began to the one at 90.0 s" in l for l in part), "\n".join(part))
    check("the waits: none in a run without the lines",
          run.wait_counts(os.path.join(base, "without")) == [] and run.wait_lines([]) == [])
    got = run.list_counts(os.path.join(base, "with")) or {}
    check("the bands that wait: the last line's counts, and none in a run without them",
          got == {"mode": 1, "times a band was left waiting": 70, "bands opened by the end of what they waited for": 60,
                  "times a drawing thread slept": 50, "drawing threads called": 40} and
          run.list_counts(os.path.join(base, "without")) is None, str(got))
    # the line goes on: the waits a depth buffer only tested, and writes in
    # the same rows, spared or shortened
    more = "; a depth buffer only tested, read: %d waits spared, %d shortened"
    rows_more = "; writes in the same rows, alike: %d waits spared, %d shortened"
    for tail, name in (((), "a depth buffer's alone"), (((11, 2), (511, 12)), "both kinds")):
        with open(os.path.join(base, "with", "run.out"), "w") as f:
            f.write(line[:-1] % (10000, 100, 10, 200) + more % (7, 1) + (rows_more % tail[0] if tail else "") + "\n" +
                    line[:-1] % (50000, 1100, 30, 4200) + more % (37, 4) + (rows_more % tail[1] if tail else "") + "\n")
        rows = run.wait_counts(os.path.join(base, "with"))
        later = run.wait_lines(rows, (5.0, 60.0))
        check("the waits: the waits spared, over a span, " + name,
              len(rows) == 2 and rows[1]["spared"] == 37 and
              any("spared a wait: 30; let wait for an earlier draw: 3." in l for l in later) and
              any("the same rows" in l and "spared a wait: 500; let wait for an earlier draw: 10." in l
                  for l in later) == bool(tail) and any("the same rows" in l for l in later) == bool(tail),
              "\n".join(later))
    shutil.rmtree(base, ignore_errors=True)


def test_scene():
    """The frames of a scene told by their draw calls: a made-up
    run whose middle part has 7 draw calls a frame and whose ends have 3;
    the scene's frames, its main thread's milliseconds a frame, the other
    threads' processor time a frame, the table and the side-by-side form."""
    d = os.path.join(OUT, "scene")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    pid = 2000
    # 0-10 s and 20-30 s: 3 draws a frame, 4 frames a second; 10-20 s: 7
    # draws a frame, 2 frames a second. Samples (2000 us each): the main
    # thread one every 100 ms all through, another thread one every 50 ms
    rows = [(i * 100, pid, 0x10) for i in range(300)] + [(i * 50 + 1, 2001, 0x20) for i in range(600)]
    write_samples(os.path.join(d, "samples.bin"), rows, pid)
    with open(os.path.join(d, "samples.bin.maps"), "w") as f:
        f.write("")
    with open(os.path.join(d, "progress.tsv"), "w") as f:
        f.write("seconds\tframes presented\tdraw calls\ttriangles\n")
        frames = draws = 0
        for sec in range(0, 31):
            f.write("%d.00\t%d\t%d\t%d\n" % (sec, frames, draws, frames * 10))
            if 10 <= sec < 20:
                frames += 2
                draws += 14
            else:
                frames += 4
                draws += 12
    scene = run.scene_summary(d, None, 7)
    check("the scene's frames: the windows of about 7 draw calls a frame alone, wherever they are",
          scene is not None and scene["windows"] == 5 and scene["first"] == 10 and scene["last"] == 20 and
          scene["frames"] == 20 and abs(scene["fps"] - 2.0) < 1e-9, str(scene))
    check("the scene: the main thread's milliseconds a frame and the other threads' processor time a frame",
          scene is not None and abs(scene["main ms a frame"] - 100 * 2.0 / 20) < 1e-6 and
          abs(scene["others processor-seconds a frame"] - 200 * 0.002 / 20) < 1e-9 and
          abs(sum(ms for _, ms in scene["owners"]) - scene["main ms a frame"]) < 1e-6 and
          abs(sum(ms for _, _, ms in scene["functions"]) - scene["main ms a frame"]) < 1e-6, str(scene))
    other = run.scene_summary(d, None, 3)
    check("the scene: another draw count picks the other windows", other is not None and other["windows"] == 10 and
          other["frames"] == 80 and abs(other["main ms a frame"] - 200 * 2.0 / 80) < 1e-6, str(other))
    check("the scene: none where no window has about that many draw calls",
          run.scene_summary(d, None, 50) is None)
    lines = run.scene_lines("made-up", scene) if scene else []
    check("the scene: the table names the frames and has the owners' and the functions' rows",
          any("20 frames in 10 s, 2.00 frames a second" in line and "10.00 ms a frame" in line for line in lines) and
          "## The main thread by owner" in lines and "## The main thread's functions (the 30 largest)" in lines,
          "\n".join(lines[:6]))
    both = run.scene_compare([("a", scene), ("b", other)]) if scene and other else []
    check("the scenes side by side: a column a run, the frames a second and the main thread's milliseconds a frame",
          "| | a | b |" in both and "| Frames a second | 2.00 | 4.00 |" in both and
          "| Main thread, ms a frame | 10.00 | 5.00 |" in both, "\n".join(both[:8]))
    shutil.rmtree(d, ignore_errors=True)


def test_slowest():
    """The slowest places of a made-up run: 40 s of which 10 to 20 have half
    the frames for the same samples, 20 to 30 have two frames in all, and
    30 to 40 have a few samples of the main thread alone."""
    d = os.path.join(OUT, "slowest")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    pid = 3000
    rows = [(i * 100, pid, 0x10) for i in range(400)] + [(i * 50 + 1, 3001, 0x20) for i in range(600)]
    write_samples(os.path.join(d, "samples.bin"), rows, pid)
    with open(os.path.join(d, "samples.bin.maps"), "w") as f:
        f.write("")
    with open(os.path.join(d, "progress.tsv"), "w") as f:
        f.write("seconds\tframes presented\tdraw calls\ttriangles\n")
        frames = 0
        for sec in range(0, 41):
            f.write("%d.00\t%d\t%d\t%d\n" % (sec, frames, frames * 5, frames * 100))
            frames += 4 if sec < 10 or sec >= 30 else 2 if sec < 20 else 1 if sec in (20, 21) else 0
    got = run.slowest(d, None, 10)
    # a window's samples: 100 of the main thread and 200 of the other, 2 ms each
    check("the slowest places: the dearest frames first, a window of two frames left out",
          [r["from"] for r in got] == [10, 0, 30] and abs(got[0]["work"] - 300 * 2 / 20.0) < 1e-6 and
          abs(got[1]["work"] - 300 * 2 / 40.0) < 1e-6 and abs(got[2]["work"] - 100 * 2 / 40.0) < 1e-6, str(got))
    check("the slowest places: the main thread's part, frames a second, draws and triangles, the functions' sum",
          len(got) == 3 and abs(got[0]["main"] - 10.0) < 1e-6 and got[0]["fps"] == 2.0 and got[0]["draws"] == 5.0 and
          got[0]["triangles"] == 100.0 and abs(sum(ms for _, ms in got[0]["functions"]) - got[0]["work"]) < 1e-6, str(got))
    check("the slowest places: no more of them than asked", [r["from"] for r in run.slowest(d, None, 1)] == [10])
    lines = run.slowest_lines("made-up", got)
    check("the slowest places: a row a place", len(lines) == 8 and lines[4].startswith("| 10-20 | 30.0 | 10.0 | 2.0 | 5 | 100 | "),
          "\n".join(lines))
    shutil.rmtree(d, ignore_errors=True)


def test_sampler_end():
    """the last samples of a program that ends itself with _exit from an exit-time function"""
    src, exe = os.path.join(OUT, "speed_end.c"), os.path.join(OUT, "speed_end")
    with open(src, "w") as f:
        f.write(END_PROGRAM)
    p = subprocess.run(["clang", "--target=i686-linux-gnu", "-O1", "-g", "-no-pie", "-fno-pie", "-rdynamic", "-o",
                        exe, src], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    if p.returncode != 0:
        check("the ending test program builds", False, p.stdout[-300:])
        return
    samples = os.path.join(OUT, "samples-end.bin")
    if os.path.exists(samples):
        os.unlink(samples)
    lib_dir = os.path.join(OUT, "sampler-end")
    shutil.rmtree(lib_dir, ignore_errors=True)
    env = dict(os.environ, LD_PRELOAD=run.build_sampler(lib_dir), HALO2_SPEED_SAMPLES=samples,
               HALO2_SPEED_EXE="speed_end", HALO2_SPEED_INTERVAL_US="1000")
    p = subprocess.run([exe], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True,
                       timeout=120)
    check("a program that ends itself with _exit under the sampler keeps its status", p.returncode == 7,
          "exit %d %s" % (p.returncode, p.stdout.strip()[:200]))
    try:
        rows = run.read_samples(samples)[1]
        names = run.Namer(run.read_maps(samples + ".maps"), exe).name_all(a for _, _, a in rows)
    except (OSError, ValueError) as e:
        check("its last samples reach the file", False, str(e))
        return
    last = sum(1 for _, _, a in rows if names[a][1] == "speed_test_last")
    check("its last samples reach the file", last >= 5, "%d of %d samples" % (last, len(rows)))


def graphics_with(settings):
    """port/graphics/test.py with SETTINGS (NAME=VALUE, the drawing's) in
    every program it runs: by itself it takes a caller's settings away, so
    that nobody's own change its frames. Its answer"""
    given = dict(x.partition("=")[::2] for x in settings)
    wrong = [n for n in given if not n.startswith(("HALO2_PORT_PIXEL_", "HALO2_PORT_RASTER_"))]
    if wrong:
        raise SystemExit("speed test: no setting of the drawing's: %s" % ", ".join(wrong))
    folder = os.path.join(ROOT, "port", "graphics")
    sys.path.insert(0, folder)
    spec = importlib.util.spec_from_file_location("graphics_test", os.path.join(folder, "test.py"))
    suite = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(suite)
    plain = test_settings.without
    test_settings.without = lambda *a, **k: dict(plain(*a, **k), **given)
    suite.KEPT_SETTINGS = tuple(suite.KEPT_SETTINGS) + tuple(given)
    os.environ.update(given)
    sys.argv = ["test.py"]
    return suite.main()


def main():
    if sys.argv[1:2] == ["--graphics"]:
        return graphics_with(sys.argv[2:])
    os.makedirs(OUT, exist_ok=True)
    test_settings.own(os.path.join(OUT, "root"))
    missing = [t for t in ("clang", "nm", "addr2line") if not have(t)]
    if missing:
        print("speed test: missing %s; the sampler's checks are skipped" % ", ".join(missing))
    else:
        test_sampler()
        test_sampler_end()
        test_places()
        test_named()
        test_kill()
        test_dark()
        test_colours()
        test_quiet_card()
        test_quiet_card_windows()
        test_bytes()
        test_levels()
        test_reads()
        test_reads(True)
        test_stipple()
        test_water()
        test_shadow()
        test_spread()
        test_hidden()
        test_joined()
        test_list()
        test_still()
        test_even()
        test_half()
    test_analysis()
    test_by_time()
    test_command()
    test_compare()
    test_plan_check()
    test_code_check()
    test_wide_check()
    test_span_levels()
    test_setup_check()
    test_band_check()
    test_queue_counts()
    test_pipe_counts()
    test_ahead_counts()
    test_follow_counts()
    test_cull_counts()
    test_order_counts()
    test_wait_counts()
    test_scene()
    test_slowest()
    test_code_stage()
    test_compare_span()
    test_census()
    test_lines()
    test_threads_busy()
    test_turns()
    test_few()
    failed = [n for n, ok in results if not ok]
    print("speed test: %d checks, %d pass, %d fail" % (len(results), len(results) - len(failed), len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
