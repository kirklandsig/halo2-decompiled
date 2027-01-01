"""Test the sampler and the names it finds for code addresses.
Start with sampler, which samples a program with known loops on two threads."""
import functools
import os
import subprocess

from measure import builds, folders, launch, run_files, stages, symbols
from tests.common import check, compiled, scratch

# Restart once, then run two main-thread loops with a 3:1 iteration ratio.
# Start the thread with a full signal mask. The sampler's pthread_create wrapper unblocks SIGPROF before calling worker.
PROGRAM = r"""
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
volatile double sink;
__attribute__((noinline)) void speed_test_three(long n)
{
	double x = 0;
	long i;
	for (i = 0; i < n; i++)
		x += i * 0.5;
	sink = x;
}

__attribute__((noinline)) void speed_test_one(long n)
{
	double x = 0;
	long i;
	for (i = 0; i < n; i++)
		x += i * 0.25;
	sink = x;
}

__attribute__((noinline)) void speed_test_blocked(long n)
{
	double x = 0;
	long i;
	for (i = 0; i < n; i++)
		x += i * 0.125;
	sink = x;
}

static void *worker(void *argument)
{
	(void)argument;
	speed_test_blocked(150000000);
	return NULL;
}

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
# The exit handler calls _exit before destructors run, as the port does.
# Give the sampler's writer time to block in nanosleep before speed_test_last runs.
# While it is blocked, only the sampler's _exit wrapper can save those last samples.
END_PROGRAM = r"""
#define _GNU_SOURCE
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
enum { NS_PER_MS = 1000000, MAIN_CPU_TARGET_NS = 60 * NS_PER_MS, WRITER_DELAY_NS = 100 * NS_PER_MS };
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
	} while (now.tv_sec == 0 && now.tv_nsec < MAIN_CPU_TARGET_NS);
	sink = x;
}
static void last(void)
{
	struct timespec wait = {0, WRITER_DELAY_NS};
	ending = 1;
	/* Give the writer time to enter the replacement nanosleep above. */
	syscall(SYS_nanosleep, &wait, NULL);
	speed_test_last();
	_exit(7);
}
int main(void)
{
	atexit(last);
	return 0;
}
"""
# Test that a full disk leaves the last complete map of the program's code in place.
# The first map closes normally. Starting with the second map, fclose reports a
# write error, as the C library can do when it closes a file on a full disk.
# Hold the sampler's thread where it waits for its next look, then end the program.
# Ending it in the middle of a later look could leave that map's temporary file.
FULL_PROGRAM = r"""
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static int maps_closed;
static int failed_map_finished;
static __thread int writes_maps;
int nanosleep(struct timespec const *wait, struct timespec *left)
{
	if (writes_maps && maps_closed >= 2)
		__sync_fetch_and_add(&failed_map_finished, 1);
	while (writes_maps && maps_closed >= 2)
		pause();
	return (int)syscall(SYS_nanosleep, wait, left);
}
int fclose(FILE *file)
{
	int (*real)(FILE *) = (int (*)(FILE *))dlsym(RTLD_NEXT, "fclose");
	char link[64], path[4096];
	ssize_t length;
	snprintf(link, sizeof link, "/proc/self/fd/%d", fileno(file));
	length = readlink(link, path, sizeof path - 1);
	path[length > 0 ? length : 0] = 0;
	if (!strstr(path, ".maps.tmp"))
		return real(file);
	writes_maps = 1;
	if (__sync_fetch_and_add(&maps_closed, 1) == 0)
		return real(file);
	if (ftruncate(fileno(file), 0) == 0)
		real(file);
	return EOF;
}
int main(void)
{
	const struct timespec moment = {0, 1000000};
	int left = 300000; /* for a sampler that never looks again */
	while (__sync_fetch_and_add(&failed_map_finished, 0) == 0 && left--)
		nanosleep(&moment, NULL);
	return left < 0;
}
"""
FIXED_32 = ["--target=i686-linux-gnu", "-O1", "-g", "-no-pie", "-fno-pie"]     # Fixed addresses for symbol lookup.


@functools.lru_cache(maxsize=1)
def known_program():
    """PROGRAM, built: (its path, {function: address}); None where it does not build."""
    program = compiled("speed_program", PROGRAM, *FIXED_32, "-lpthread")
    if not program:
        return None
    found = symbols.Symbols(program)
    return program, dict(zip(found.names, found.addresses))


def sample_sites():
    """Give the table tests the program, its {function: address}, an address in speed_test_three, one in speed_test_one
    and a made-up executable mapping for the program. None where the program does not build."""
    known = known_program()
    if not known:
        return None
    program, at = known
    mapping = "08048000-08100000 r-xp 00000000 00:00 0 %s\n" % program
    return program, at, at["speed_test_three"] + 4, at["speed_test_one"] + 4, mapping


def sampled(program, name, *arguments, only=None):
    """Run PROGRAM with the sampler loaded. ONLY selects the executable name the sampler accepts.
    Request a sample every 1000 us of processor time. Clear NAME's scratch folder first.
    Return the process result and the expected sample file path."""
    folder = scratch(name)
    samples = os.path.join(folder, run_files.SAMPLES)
    env = dict(os.environ, HALO2_SPEED_EXE=only or os.path.basename(program),
               **launch.sampler(builds.build_sampler(folder), samples, 1000))
    p = subprocess.run([program, *arguments], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True, timeout=600)
    return p, samples


def read_test_run(samples, program, description):
    """Open the sampled run or record the failed check and return None."""
    try:
        return run_files.KeptRun(os.path.dirname(samples), program)
    except (OSError, ValueError) as e:
        check(description, False, str(e))
        return None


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
    known = known_program()
    if not known:
        return
    program, _ = known
    p, samples = sampled(program, "sampled")
    check("the program runs itself again under the sampler and ends well", p.returncode == 0,
          "exit %d %s" % (p.returncode, p.stdout.strip()[:200]))
    control, other = sampled(program, "not-sampled", "again", only=folders.PROGRAM)
    check("a program not named HALO2_SPEED_EXE is not sampled", control.returncode == 0 and not os.path.exists(other),
          "exit %d" % control.returncode)
    run = read_test_run(samples, program, "the samples file reads")
    if run is None:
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
          blocked and threads["speed_test_blocked"].isdisjoint(threads.get("speed_test_three", ())),
          "%d samples" % blocked)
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
    run = read_test_run(samples, program, "its last samples reach the file")
    if run is None:
        return
    named, _ = run.names(run.samples)
    last = sum(1 for _, _, address in run.samples if named[address][1] == "speed_test_last")
    check("its last samples reach the file", last >= 5, "%d of %d samples" % (last, len(run.samples)))


def full_disk():
    """A map of the code that the disk has no room for leaves the last whole one in its place."""
    program = compiled("speed_full", FULL_PROGRAM, *FIXED_32, "-rdynamic", "-ldl")
    if not program:
        return
    p, samples = sampled(program, "sampled-full")
    maps = run_files.read_maps(samples + ".maps")
    check("a map that the full disk cut short does not replace the whole one", p.returncode == 0 and
          any(m[3].endswith("speed_full") for m in maps) and not os.path.exists(samples + ".maps.tmp"),
          "exit %d, %d code lines" % (p.returncode, len(maps)))


def code_without_a_file():
    """Check that generated pixel code, vertex code and anonymous shaders get distinct stages.
    Check that an unexported library function falls outside the preceding exported symbol."""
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
