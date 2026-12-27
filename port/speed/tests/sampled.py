"""Test the sampler, the names it finds for addresses and the stand-in Vulkan libraries.
Start with sampler for the sampling tests and quiet_card for the Vulkan tests.
The C programs below give the sampler known work and exercise the stand-in card.
quiet_card_windows checks the Windows library's exports without running it."""
import os
import re
import shutil
import subprocess

from measure import builds, folders, launch, run_files, stages, symbols
from tests.common import check, compiled, read, scratch

# Restart once, then run two main-thread loops with a 3:1 iteration ratio.
# The worker inherits a mask blocking every signal, like the host Vulkan device's threads.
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
# The replacement nanosleep blocks the sampler's writer before speed_test_last runs.
# Only the sampler's _exit wrapper can save those last samples.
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
# What the Vulkan path asks a card before it opens it, in the backend's words
# (port_vk_ordered_ask in port/graphics/vulkan/device.h), and one texture, one
# depth and one stencil given to it. The log has the bytes at the end.
CARD_PROGRAM = r"""
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include "graphics/vulkan_api.h"
static VkImage image_of(void *card, uint32_t format)
{
	VkResult (*make)(VkDevice, const VkImageCreateInfo *, const void *, VkImage *) =
		(VkResult (*)(VkDevice, const VkImageCreateInfo *, const void *, VkImage *))dlsym(card, "vkCreateImage");
	VkImageCreateInfo info;
	VkImage image = 0;
	memset(&info, 0, sizeof(info));
	info.format = format;
	info.extent.width = 64;
	info.extent.height = 32;
	info.extent.depth = info.mipLevels = info.arrayLayers = 1;
	make(NULL, &info, NULL, &image);
	return image;
}
static void give(void *card, VkImage image, VkFlags part)
{
	void (*copy)(VkCommandBuffer, VkBuffer, VkImage, uint32_t, uint32_t, const VkBufferImageCopy *) =
		(void (*)(VkCommandBuffer, VkBuffer, VkImage, uint32_t, uint32_t, const VkBufferImageCopy *))dlsym(card,
			"vkCmdCopyBufferToImage");
	VkBufferImageCopy region;
	memset(&region, 0, sizeof(region));
	region.imageSubresource.aspectMask = part;
	region.imageSubresource.layerCount = 1;
	region.imageExtent.width = 64;
	region.imageExtent.height = 32;
	region.imageExtent.depth = 1;
	copy(NULL, 0, image, 0, 1, &region);
}
int main(int argc, char **argv)
{
	void *card = dlopen(argv[argc - 1], RTLD_NOW);
	VkResult (*version_of)(uint32_t *);
	void (*features_of)(VkPhysicalDevice, port_vk_physical_device_features2 *);
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT reads;
	port_vk_physical_device_features2 features;
	VkImage depth;
	uint32_t version = 0;
	if (!card)
		return 2;
	version_of = (VkResult (*)(uint32_t *))dlsym(card, "vkEnumerateInstanceVersion");
	features_of = (void (*)(VkPhysicalDevice, port_vk_physical_device_features2 *))dlsym(card, "vkGetPhysicalDeviceFeatures2");
	memset(&features, 0, sizeof(features));
	memset(&reads, 0, sizeof(reads));
	features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
	features.pNext = &reads;
	reads.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT;
	if (version_of && features_of && version_of(&version) == VK_SUCCESS && version >= VK_API_VERSION_1_1)
		features_of(NULL, &features);
	printf("ordered %u %u\n", (unsigned)reads.rasterizationOrderColorAttachmentAccess,
		(unsigned)reads.rasterizationOrderDepthAttachmentAccess);
	give(card, image_of(card, VK_FORMAT_R32G32B32A32_SINT), VK_IMAGE_ASPECT_COLOR_BIT);
	depth = image_of(card, VK_FORMAT_D24_UNORM_S8_UINT);
	give(card, depth, VK_IMAGE_ASPECT_DEPTH_BIT);
	give(card, depth, VK_IMAGE_ASPECT_STENCIL_BIT);
	return 0;
}
"""
FIXED_32 = ["--target=i686-linux-gnu", "-O1", "-g", "-no-pie", "-fno-pie"]     # Fixed addresses for symbol lookup.
KNOWN = {}                      # known_program's answer, made once


def known_program():
    """PROGRAM, built: (its path, {function: address}); None where it does not build."""
    if not KNOWN:
        program = compiled("speed_program", PROGRAM, *FIXED_32, "-lpthread")
        found = symbols.Symbols(program) if program else None
        KNOWN["it"] = (program, dict(zip(found.names, found.addresses))) if program else None
    return KNOWN["it"]


def sampled(program, name, *arguments, only=None):
    """Run PROGRAM with the sampler loaded. ONLY selects the executable name the sampler accepts.
    Clear NAME's scratch folder first. Return the process result and the expected sample file path."""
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
    if not known_program():
        return
    program, _ = known_program()
    p, samples = sampled(program, "sampled")
    check("the program runs itself again under the sampler and ends well", p.returncode == 0,
          "exit %d %s" % (p.returncode, p.stdout.strip()[:200]))
    _, other = sampled(program, "not-sampled", "again", only=folders.PROGRAM)
    check("a program not named HALO2_SPEED_EXE is not sampled", not os.path.exists(other))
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


def vulkan_calls():
    """Every call the Vulkan path requires of its loader, by the path's own list."""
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
    program = compiled("speed_card", CARD_PROGRAM, *FIXED_32, "-I" + os.path.join(folders.ROOT, "port"), "-ldl")
    if not program:
        return
    log = os.path.join(folder, "calls.tsv")
    said = [subprocess.run([program, os.path.join(folder, "libvulkan.so.1")], env=dict(os.environ, QUIET_LOG=log, **more),
                           capture_output=True, text=True).stdout.strip() for more in ({}, {"QUIET_ORDER": "1"})]
    check("the quiet card: no ordered reads, and with QUIET_ORDER the way the Vulkan path asks for them",
          said == ["ordered 0 0", "ordered 1 1"], said)
    # a texel of the texture has 16 bytes, a depth 4 and a stencil 1
    given = re.search(r"^bytes copied to images\t(\d+)$", read(log), re.M)
    check("the quiet card's log: the bytes of a texture, a depth and a stencil",
          given and int(given.group(1)) == 64 * 32 * (16 + 4 + 1), given and given.group(1))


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
