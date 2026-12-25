"""The sampler and the names given to what it saw; the graphics card that takes no time."""
import os
import re
import shutil
import subprocess

from measure import builds, folders, launch, run_files, stages, symbols
from tests.common import check, compiled, read, scratch

# two functions of known work on the main thread (three parts to one), one in a thread that starts with every signal
# blocked, as the host Vulkan device's threads do, and a start that runs the program again once, as the port's can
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
# a program that ends as the port's does: a function given to exit after main began ends the process at once with _exit,
# before any destructor. Its own nanosleep stops the sampler's writer for good first, so the samples of the work after
# that reach the file at the end of the run or never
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
FIXED_32 = ["--target=i686-linux-gnu", "-O1", "-g", "-no-pie", "-fno-pie"]     # a 32-bit program whose code stays where it is
KNOWN = {}                      # known_program's answer, made once


def known_program():
    """PROGRAM, built: (its path, {function: address}); None where it does not build."""
    if not KNOWN:
        program = compiled("speed_program", PROGRAM, *FIXED_32, "-lpthread")
        found = symbols.Symbols(program) if program else None
        KNOWN["it"] = (program, dict(zip(found.names, found.addresses))) if program else None
    return KNOWN["it"]


def sampled(program, name, *arguments, only=None):
    """PROGRAM run under the sampler, or as if it were to sample ONLY another program: (its result, the samples' file)."""
    folder = scratch(name)
    samples = os.path.join(folder, run_files.SAMPLES)
    env = dict(os.environ, HALO2_SPEED_EXE=only or os.path.basename(program),
               **launch.sampler(builds.build_sampler(folder), samples, 1000))
    p = subprocess.run([program, *arguments], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=600)
    return p, samples


def sampler():
    folder = scratch("sampler")
    try:
        preload = builds.build_sampler(folder)
    except SystemExit as e:
        check("the sampler builds for the 32-bit host (no warnings)", False, str(e)[:300])
        return
    check("the sampler builds for the 32-bit host (no warnings)",
          os.path.exists(os.path.join(folder, builds.LIB_32, builds.SAMPLER_LIBRARY)))
    p = subprocess.run(["/bin/true"], env=dict(os.environ, LD_PRELOAD=preload), capture_output=True, text=True)
    check("a 64-bit program under the run's LD_PRELOAD: no loader message", p.returncode == 0 and not p.stderr,
          p.stderr.strip()[:200])
    if not known_program():
        return
    program, _ = known_program()
    p, samples = sampled(program, "sampled")
    check("the program runs itself again under the sampler and ends well", p.returncode == 0,
          "exit %d %s" % (p.returncode, p.stdout.strip()[:200]))
    _, other = sampled(program, "not-sampled", "again", only=folders.PROGRAM)
    check("a program not named HALO2_SPEED_EXE is not sampled", not os.path.exists(other))
    try:
        run = run_files.KeptRun(os.path.dirname(samples), program)
    except (OSError, ValueError) as e:
        check("the samples file reads", False, str(e))
        return
    check("the samples file reads (the run after the restart)", run.samples and run.header["dropped"] == 0,
          "%d samples, %d dropped" % (len(run.samples), run.header["dropped"]))
    check("the map of code files names the program", any(m[3].endswith("speed_program") for m in run.maps),
          "%d code lines" % len(run.maps))
    check("the threads file has the program's threads", len(run.threads) >= 2, "%d threads" % len(run.threads))
    if os.path.exists("/proc/self/schedstat"):
        waits = [waited for t in run.threads.values() for _, _, waited in t["rows"]]
        check("the threads file has each thread's wait for a processor, where the host keeps it",
              waits and None not in waits, waits[:6])
    named, _ = run.names(run.samples)
    count, threads = {}, {}
    for _, thread, address in run.samples:
        function = named[address][1]
        count[function] = count.get(function, 0) + 1
        threads.setdefault(function, set()).add(thread)
    three, one, blocked = (count.get("speed_test_" + name, 0) for name in ("three", "one", "blocked"))
    check("samples split by function as the work (three parts to one)", one and 2.0 <= three / one <= 4.5,
          "%d and %d samples" % (three, one))
    check("a thread started with every signal blocked is sampled",
          blocked and threads["speed_test_blocked"].isdisjoint(threads.get("speed_test_three", ())), "%d samples" % blocked)
    check("the program's code is named by its source file",
          all(file.endswith("speed_program.c") for _, name, file in named.values() if name.startswith("speed_test_")))


def last_samples():
    """The last samples of a program that ends itself with _exit from an exit-time function."""
    program = compiled("speed_end", END_PROGRAM, *FIXED_32, "-rdynamic")
    if not program:
        return
    p, samples = sampled(program, "sampled-end")
    check("a program that ends itself with _exit under the sampler keeps its status", p.returncode == 7,
          "exit %d %s" % (p.returncode, p.stdout.strip()[:200]))
    try:
        run = run_files.KeptRun(os.path.dirname(samples), program)
    except (OSError, ValueError) as e:
        check("its last samples reach the file", False, str(e))
        return
    named, _ = run.names(run.samples)
    last = sum(1 for _, _, address in run.samples if named[address][1] == "speed_test_last")
    check("its last samples reach the file", last >= 5, "%d of %d samples" % (last, len(run.samples)))


def code_without_a_file():
    """The mappings the port names for its machine code are stages of their own, apart from other anonymous code; and a
    library's code that it names to nobody is not given the name of the function before it."""
    named = symbols.Namer([(0x1000, 0x2000, 0, stages.PIXEL_CODE_MAP), (0x3000, 0x4000, 0, ""),
                           (0x5000, 0x6000, 0, stages.VERTEX_CODE_MAP)]).name_all([0x1800, 0x3800, 0x5800])
    pixels, shaders, vertices = (named[address][0] for address in (0x1800, 0x3800, 0x5800))
    check("the machine codes' mappings: each its own stage; other anonymous code the host device's",
          (pixels, shaders, vertices) == (stages.PIXEL_CODE, stages.JIT, stages.VERTEX_CODE) and
          stages.owner_of(vertices) == stages.owner_of("vertex stage (graphics_program.c)") and
          stages.owner_of(pixels) == "port, the drawing (the raster and the pixel stage)" and
          stages.owner_of(shaders) == "host: the Vulkan device (llvmpipe)", named)
    library = compiled("names.so", (
        "int speed_named(int a) { return a * 3 + 1; }\n"
        "static __attribute__((noinline, used)) int speed_unnamed(int a) { return a * 5 + 2; }\n"
        "int speed_last(int a) { return speed_unnamed(a); }\n"), "-shared", "-fPIC", "-O1")
    if library:
        every, given = symbols.Symbols(library), symbols.Symbols(library, dynamic=True)
        at = dict(zip(every.names, every.addresses))
        check("a library's code without a name is not given the name before it",
              given.function(at["speed_named"] + 1)[1] == "speed_named" and
              given.function(at["speed_unnamed"] + 1)[1] == "(no name in names.so)", at)


def vulkan_calls():
    """Every call the Vulkan path asks its loader for, by the path's own list."""
    return set(re.findall(r"^\s*X\((vk\w+),", read(os.path.join(folders.ROOT, "port", "graphics", "vulkan_api.h")), re.M))


def quiet_card():
    """The card that takes no time and draws nothing builds, and has every call the Vulkan path needs."""
    try:
        folder = builds.build_quiet_card(scratch("quiet-card"))
    except SystemExit as e:
        check("the quiet card builds", False, str(e)[-300:])
        return
    said = subprocess.run(["nm", "-D", "--defined-only", os.path.join(folder, "libvulkan.so.1")], capture_output=True,
                          text=True).stdout
    calls = vulkan_calls()
    missing = sorted(calls - set(line.split()[-1] for line in said.splitlines() if line.strip()))
    check("the quiet card builds, and has every call the Vulkan path asks its loader for", len(calls) > 80 and not missing,
          "%d calls; not there: %s" % (len(calls), missing[:8]))


def quiet_card_windows():
    """The same card for the Windows program, made with LLVM's tools alone; nothing runs it here."""
    if not all(shutil.which(builds.llvm_tool(name)) for name in ("lld-link", "llvm-dlltool", "llvm-readobj")):
        print("speed test: no lld-link or llvm-dlltool here: the quiet card for Windows is not built")
        return
    folder = scratch("quiet-card-windows")
    try:
        builds.build_quiet_card_windows(folder)
    except SystemExit as e:
        check("the quiet card builds for Windows", False, str(e)[-300:])
        return
    said = subprocess.run([builds.llvm_tool("llvm-readobj"), "--coff-exports", os.path.join(folder, "vulkan-1.dll")],
                          capture_output=True, text=True).stdout
    calls = vulkan_calls()
    missing = sorted(calls - set(re.findall(r"^\s*Name: (vk\w+)$", said, re.M)))
    check("the quiet card builds for Windows, with every call under its plain name", len(calls) > 80 and not missing,
          "%d calls; not there: %s" % (len(calls), missing[:8]))
