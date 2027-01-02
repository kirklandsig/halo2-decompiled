#!/usr/bin/env python3
"""Test the Mac port's plain C code on Linux.

    python3 port/macos/test/on_linux_test.py

Start at main() for the list of checks. The Python checks compile small C programs from the strings below
and files in port/macos/app and port/macos/host. HEADERS and CALLS stand in for Apple's headers and functions.

The programs test disc copying, the application launcher, pages, heap blocks, streams, player messages,
thread stacks, questions to the player, shutdown, language selection and the answers the game gets without a headset.
The sound check examines the file lists in port/macos/sound/build.py.
The loader check looks for names that the shared files in build_host.py's list ask for and the Mac lacks.
The keyboard check tests which lines of a key mapping apply to the Mac.

These checks cover the port's own code. They cannot test Apple's implementation.
They need clang and take a few seconds. They need no game data or window."""

import ast
import concurrent.futures
import os
import pathlib
import re
import shutil
import signal
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
MAC = ROOT / "port" / "macos"
OUT = ROOT / "build" / "port" / "macos-on-linux"

# what the files name of Apple's headers, no more; the first is put in front of each file
HEADERS = {
    "apple.h": """
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
int pthread_main_np(void);
uint64_t clock_gettime_nsec_np(clockid_t clock);
int pthread_cond_timedwait_relative_np(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *rest);
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP
#define MAP_ANON MAP_ANONYMOUS
""",
    "crt_externs.h": "char ***_NSGetArgv(void);\n",
    "mach-o/dyld.h": """
#include <stdint.h>
struct mach_header { uint32_t filetype; };
int _NSGetExecutablePath(char *path, uint32_t *size);
uint32_t _dyld_image_count(void);
const struct mach_header *_dyld_get_image_header(uint32_t number);
intptr_t _dyld_get_image_vmaddr_slide(uint32_t number);
""",
    "mach-o/loader.h": """
#define MH_EXECUTE 2
struct mach_header_64 { uint32_t filetype, ncmds; };
struct load_command { uint32_t cmd, cmdsize; };
struct segment_command_64 { uint32_t cmd, cmdsize; char segname[16]; uint64_t vmaddr, vmsize; };
#define LC_SEGMENT_64 0x19
""",
    "mach/mach.h": """
typedef int vm_prot_t;
typedef unsigned mach_port_t;
mach_port_t mach_task_self(void);
enum { KERN_SUCCESS, FALSE = 0, VM_FLAGS_FIXED = 0, VM_FLAGS_OVERWRITE = 0x4000, VM_INHERIT_NONE = 2 };
""",
    "mach/mach_vm.h": """
typedef uint64_t mach_vm_address_t;
int mach_vm_remap(mach_port_t task, mach_vm_address_t *to, uint64_t size, uint64_t mask, int flags, mach_port_t source,
    uint64_t from, int copy, vm_prot_t *now, vm_prot_t *most, int inherit);
""",
    "mach/mach_time.h": """
typedef struct { uint32_t numer, denom; } mach_timebase_info_data_t;
int mach_timebase_info(mach_timebase_info_data_t *base);
uint64_t mach_absolute_time(void);
""",
    "sys/event.h": """
struct kevent64_s { uint64_t ident; int16_t filter; uint16_t flags; uint32_t fflags; int64_t data; uint64_t udata, ext[2]; };
#define EV_SET64(to, a, b, c, d, e, f, g, h) (*(to) = (struct kevent64_s){a, b, c, d, (int64_t)(e), f, {g, h}})
enum { EVFILT_TIMER = -7, EV_ADD = 1, EV_ONESHOT = 0x10, EV_ERROR = 0x4000, NOTE_ABSOLUTE = 8, NOTE_MACHTIME = 0x100,
    NOTE_CRITICAL = 0x20, NOTE_LEEWAY = 0x10 };
int kqueue(void);
int kevent64(int queue, const struct kevent64_s *changes, int change_count, struct kevent64_s *events, int event_count,
    unsigned flags, const struct timespec *limit);
""",
    # the numbers of the two calls are the Mac's
    "sys/syscall.h": """
#define SYS_gettid 286
#define SYS_thread_selfid 372
int mac_syscall(int number);
#define syscall mac_syscall
""",
    "CoreFoundation/CoreFoundation.h": """
#include <stdbool.h>
extern const void *const kCFRunLoopDefaultMode;
int CFRunLoopRunInMode(const void *mode, double seconds, bool once);
/* a list of texts, NULL behind the last, and a text: none is ever given back here */
typedef const char *const *CFArrayRef;
typedef const char *CFStringRef;
enum { kCFStringEncodingUTF8 };
#define CFSTR(text) text
#define CFRelease(of) ((void)(of))
CFArrayRef CFLocaleCopyPreferredLanguages(void);
CFStringRef CFStringCreateByCombiningStrings(const void *how, CFArrayRef texts, CFStringRef between);
bool CFStringGetCString(CFStringRef text, char *to, long size, int encoding);
""",
}

# Apple's calls, as far as the tests come to them
CALLS = r"""
#undef posix_spawn /* (the application's program has slow_spawn, below, under that name) */
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <unistd.h>
#include "mach-o/dyld.h"
#include "mach-o/loader.h"
#include "mach/mach.h"
#include "mach/mach_vm.h"
#include "mach/mach_time.h"
#include "sys/event.h"
#include "sys/syscall.h"
static struct mach_header_64 no_segments = { MH_EXECUTE, 0 };
static char *no_words[1], **words = no_words;
char ***_NSGetArgv(void) { return &words; }
int _NSGetExecutablePath(char *path, uint32_t *size)
{
    ssize_t length = readlink("/proc/self/exe", path, *size - 1);
    path[length < 0 ? 0 : length] = 0;
    return length < 0;
}
uint32_t _dyld_image_count(void) { return 1; }
const struct mach_header *_dyld_get_image_header(uint32_t number) { return (void *)&no_segments; }
intptr_t _dyld_get_image_vmaddr_slide(uint32_t number) { return 0; }
mach_port_t mach_task_self(void) { return 0; }
/* the second view of the console's memory, which no test here reads, is left out */
int mach_vm_remap(mach_port_t task, mach_vm_address_t *to, uint64_t size, uint64_t mask, int flags, mach_port_t source,
    uint64_t from, int copy, vm_prot_t *now, vm_prot_t *most, int inherit) { return KERN_SUCCESS; }
int mach_timebase_info(mach_timebase_info_data_t *base) { base->numer = base->denom = 1; return 0; }
uint64_t mach_absolute_time(void) { return clock_gettime_nsec_np(CLOCK_MONOTONIC); }
int kqueue(void) { return -1; }
int kevent64(int queue, const struct kevent64_s *changes, int change_count, struct kevent64_s *events, int event_count,
    unsigned flags, const struct timespec *limit) { return -1; }
int pthread_main_np(void) { return getpid() == gettid(); }
uint64_t clock_gettime_nsec_np(clockid_t clock)
{
    struct timespec now;
    clock_gettime(clock, &now);
    return now.tv_sec * 1000000000ull + now.tv_nsec;
}
int pthread_cond_timedwait_relative_np(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *rest)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += rest->tv_sec + (until.tv_nsec + rest->tv_nsec) / 1000000000;
    until.tv_nsec = (until.tv_nsec + rest->tv_nsec) % 1000000000;
    return pthread_cond_timedwait(cond, mutex, &until);
}
/* Return the thread ID for the Mac's SYS_thread_selfid.
   The Mac's SYS_gettid concerns user identities. It returns an error for a thread that assumes no other identity. */
int mac_syscall(int number) { return number == SYS_thread_selfid ? gettid() : -1; }
const void *const kCFRunLoopDefaultMode;
int CFRunLoopRunInMode(const void *mode, double seconds, _Bool once) { return 1; }
void port_mac_metal_inline(void) {}
/* a slow PC: the new program runs already when the one that started it goes on */
int slow_spawn(pid_t *made, const char *path, const posix_spawn_file_actions_t *files, const posix_spawnattr_t *how,
    char *const words[], char *const settings[])
{
    int status = posix_spawn(made, path, files, how, words, settings);
    usleep(300000);
    return status;
}
"""

HEAP = r"""
/* blocks of many sizes, taken and given back in no order, each with its number all through it; then sizes too large
   for the heap's part of the window */
#include <stdio.h>
#include "../../../port/macos/host/window.h"
enum { BLOCKS = 600, STEPS = 60000 };
static unsigned char *block[BLOCKS];
static size_t length[BLOCKS];
int main(void)
{
    unsigned seed = 1;
    for (int step = 0; step < STEPS; ++step) {
        seed = seed * 1103515245u + 12345u;
        int i = (seed >> 16) % BLOCKS;
        size_t size = (seed >> 8 & 255) < 8 ? seed >> 12 & 0x7ffff : seed >> 12 & 0x7ff;
        if (block[i]) {
            for (size_t at = 0; at < length[i]; at += 7)
                if (block[i][at] != (unsigned char)i)
                    return printf("a block was written over\n"), 1;
            window_free(block[i]);
            block[i] = NULL;
            continue;
        }
        block[i] = window_alloc(size, step & 1);
        if (!block[i] || (uintptr_t)block[i] & 15)
            return printf("no block of %zu\n", size), 1;
        for (size_t at = 0; (step & 1) && at < size; ++at)
            if (block[i][at])
                return printf("a block is not clear\n"), 1;
        memset(block[i], i, size);
        length[i] = size;
    }
    if (window_alloc(0xffffffffu, 0) || window_alloc(~(size_t)0, 0) || window_alloc(0x50000000u, 0))
        return printf("a block larger than the window\n"), 1;
    return !window_alloc(100, 0);
}
"""

THREADS = r"""
/* built as the port's files are, with compat.h in front. "stacks": threads that are waited for, one after another, more
   than the window has room for at once; each writes to its stack. "numbers": the numbers of two threads */
#include <sched.h>
#include <stdio.h>
#include <sys/syscall.h>
static void *work(void *given)
{
    volatile char room[200000];
    for (size_t i = 0; i < sizeof(room); i += 4096)
        room[i] = 1;
    return given;
}
static void *tell(void *to) { *(unsigned *)to = (unsigned)syscall(SYS_gettid); return NULL; }
static int stacks(void)
{
    pthread_t thread;
    void *result;
    for (long i = 0; i < 2500; ++i)
        if (pthread_create(&thread, NULL, work, (void *)i) || pthread_join(thread, &result) || result != (void *)i)
            return printf("no thread after %ld\n", i), 1;
    return pthread_create(&thread, NULL, work, NULL) || pthread_detach(thread);
}
static int numbers(void)
{
    pthread_t thread;
    unsigned here, there;
    tell(&here);
    if (pthread_create(&thread, NULL, tell, &there) || pthread_join(thread, NULL))
        return 1;
    return here == there ? printf("two threads have the number %#x\n", here), 1 : 0;
}
int main(int count, char **words) { return words[1][0] == 's' ? stacks() : numbers(); }
"""

QUESTION = r"""
/* a question to the player through a desktop's program; the status is the answer */
#include <assert.h>
#include <fcntl.h>
#include "../../../port/link/ask_player.h"
int port_mac_pipe2(int ends[2], int flags);
int main(void)
{
    const struct port_question question = {"Copy?", "Yes", "No", 1, "no", "or nothing"};
    int ends[2];
    assert(port_mac_pipe2(ends, O_CLOEXEC | O_NONBLOCK) == -1 && errno == EINVAL);
    return port_ask_yes_or_no(&question);
}
"""
# The desktop's program. It answers with WINDOW_ANSWER, or fails if it was handed an end of the pipe beside its output
WINDOW = """#!/bin/sh
for end in 3 4; do [ -e /proc/$$/fd/$end ] && exit 5; done
exit $WINDOW_ANSWER
"""

VOICE = r"""
/* the answers of voice_off.c by the words of online_host.h: no headset at a gamepad (0), and nobody is talking (-1; 0
   would be a pause within a word) */
#include <stdio.h>
#define PORT_ONLINE_NATIVE
#include "online_host.h"
int main(void)
{
    if (port_voice_headset(0) || port_voice_left(0) != -1)
        return printf("a headset or somebody's talk\n"), 1;
    return 0;
}
"""

LANGUAGE = r"""
/* the number of the language that the game is told, on a Mac set to the languages of the command line */
#include <stdio.h>
#include <CoreFoundation/CoreFoundation.h>
#include "runtime.h"
PORT_EXPORT(XGetLanguage, "_XGetLanguage@0");
static const char *const *languages;
CFArrayRef CFLocaleCopyPreferredLanguages(void) { return *languages ? languages : NULL; }
CFStringRef CFStringCreateByCombiningStrings(const void *how, CFArrayRef texts, CFStringRef between)
{
    static char all[1000];
    for (int i = 0; texts[i]; i++)
        strcat(strcat(all, i ? between : ""), texts[i]);
    return all;
}
bool CFStringGetCString(CFStringRef text, char *to, long size, int encoding) { return snprintf(to, size, "%s", text) < size; }
unsigned long port_setting_number(const char *name, unsigned long otherwise) { return otherwise; }
int main(int count, char **words)
{
    languages = (const char *const *)words + 1;
    return printf("%lu", (unsigned long)port_XGetLanguage()) < 0;
}
"""

END = r"""
/* Test shutdown with a pending save and test stopping the gamepad motors.
   "window" calls the close handler in stubs.c. "stop" sends zero motor speeds and returns.
   "detach" removes the pad and "shutdown" stops SDL before the request for zero speeds.
   "signal" waits for a signal that gamepad_mac.c handles once the game asks for its gamepads. */
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../../../port/runtime/host_input.h"
void port_host_interrupt(void);
void port_evdev_start(void);
void port_mac_gamepads_poll(void);
void port_files_finish(void) { usleep(100000); write(1, "saved\n", 6); }
int port_gamepad_claim_port(int port) { return port; }
int port_gamepad_claim(void) { return 0; }
void port_gamepad_device(int port) {}
void port_gamepad_disconnect(int port) { dprintf(1, "disconnect %d\n", port); }
static unsigned short speed = 9;
static void (*send_motors)(void);
void port_gamepad_rumble(int port, unsigned short *left, unsigned short *right) { *left = *right = speed; }
void port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8], short a, short b, short c,
    short d) {}
void port_gamepad_backend_calls(void (*before_read)(int port), void (*send_rumble)(void)) { send_motors = send_rumble; }
int main(int count, char **words)
{
    signal(SIGINT, SIG_DFL); /* (a shell starts what runs in the background with it ignored) */
    if (!strcmp(words[1], "window"))
        port_host_interrupt();
    port_evdev_start();
    if (strcmp(words[1], "signal")) {
        if (!send_motors)
            return 1;
        if (strcmp(words[1], "stop")) {
            setenv("TEST_PAD_LOSS", words[1], 1);
            port_mac_gamepads_poll();
        }
        speed = 0;
        send_motors();
        return 0;
    }
    write(1, "ready\n", 6);
    for (;;)
        pause();
}
"""

# the gamepad library with one pad in it, whose low motor says what it is told
SDL = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int pad;
int SDL_SetHint(const char *name, const char *value) { return 1; }
int SDL_InitSubSystem(uint32_t what) { return 0; }
uint32_t SDL_WasInit(uint32_t what)
{
    const char *loss = getenv("TEST_PAD_LOSS");
    return loss && !strcmp(loss, "shutdown") ? 0 : what;
}
const char *SDL_GetError(void) { return ""; }
int SDL_NumJoysticks(void) { return !getenv("TEST_PAD_LOSS"); }
int SDL_IsGameController(int index) { return 1; }
int32_t SDL_JoystickGetDeviceInstanceID(int index) { return 1; }
void *SDL_GameControllerOpen(int index) { return &pad; }
void SDL_GameControllerClose(void *of) { dprintf(1, "close\n"); }
int SDL_GameControllerGetAttached(void *of) { return !getenv("TEST_PAD_LOSS"); }
const char *SDL_GameControllerName(void *of) { return "made up"; }
uint16_t SDL_GameControllerGetVendor(void *of) { return 1; }
uint16_t SDL_GameControllerGetProduct(void *of) { return 1; }
void *SDL_GameControllerGetJoystick(void *of) { return of; }
int32_t SDL_JoystickInstanceID(void *of) { return 1; }
void SDL_GameControllerUpdate(void) {}
uint8_t SDL_GameControllerGetButton(void *of, int which) { return 0; }
int16_t SDL_GameControllerGetAxis(void *of, int which) { return 0; }
int SDL_GameControllerRumble(void *of, uint16_t low, uint16_t high, uint32_t ms) { return dprintf(1, "motors %d\n", low), 0; }
void SDL_FlushEvents(uint32_t from, uint32_t to) {}
void SDL_Delay(uint32_t ms) { dprintf(1, "delay %u\n", ms); }
"""

# window_map.c for a Mac, with the lines of a player's keys as the program's words
KEYS = """
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#define __APPLE__ 1
#include "%s"
int main(int count, char **words)
{
	int i;
	for (i = 1; i < count; i++)
	{
		struct port_window_piece line = {words[i], strlen(words[i])};
		printf("%%d ", port_window_is_for_keys(line));
	}
	return 0;
}
"""

CC = ["clang", "-std=gnu11", "-O1", "-g", "-w", "-isystem", str(OUT / "apple"), "-include", str(OUT / "apple" / "apple.h")]


def check(good, what, more=""):
    print("%s: %s%s" % ("ok" if good else "FAILED", what, "" if good or not more else " (%s)" % more))
    return 0 if good else 1


def build(name, texts, files=(), flags=()):
    """Compile the supplied C texts and files and return the executable's path.
    Write each text to a separate file. Resolve the supplied file names relative to port/macos."""
    sources = [str(MAC / file) for file in files]
    for number, text in enumerate(texts):
        source = OUT / ("%s_%d.c" % (name, number))
        source.write_text(text)
        sources.append(str(source))
    done = subprocess.run(CC + list(flags) + sources + ["-o", str(OUT / name), "-pthread", "-ldl"], cwd=OUT, capture_output=True,
                          text=True)
    if done.returncode:
        raise SystemExit("on_linux_test.py: %s does not build:\n%s" % (name, done.stderr[:3000]))
    return OUT / name


def run(program, *words, **more):
    return subprocess.run([str(program), *map(str, words)], capture_output=True, text=True, timeout=60, **more)


# ---- a disc image
SECTOR = 2048


def entry(left, right, sector, size, name, folder=False):
    """One entry of a directory, padded to a multiple of four bytes. Left and right are links in units of four bytes."""
    text = struct.pack("<HHIIBB", left, right, sector, size, 0x10 if folder else 0, len(name)) + name
    return text + b"\xff" * (-len(text) % 4)


def image(path, sectors, partition=0):
    """An image whose first directory is in sector 33; SECTORS: {number: its bytes}. A directory is one sector."""
    data = bytearray(partition + SECTOR * 40)
    for number, text in {32: b"MICROSOFT*XBOX*MEDIA" + struct.pack("<II", 33, SECTOR), **sectors}.items():
        text = text + b"\xff" * (SECTOR - len(text)) if number in (33, 36) else text
        data[partition + SECTOR * number:partition + SECTOR * number + len(text)] = text
    path.write_bytes(data)


def disc_images():
    xiso = build("xiso", (), ["app/xiso.c"], ["-Wall", "-Werror"])
    first_file = 34, 5, b"DEFAULT.XBE"
    second_link = len(entry(0, 0, *first_file)) // 4
    first = entry(0, second_link, *first_file)
    second = entry(0, 0, 36, SECTOR, b"MAPS", folder=True)
    good = {33: first + second, 34: b"hello", 35: b"abc", 36: entry(0, 0, 35, 3, b"one.map")}
    loops = {"left": entry(second_link, 0, 36, SECTOR, b"MAPS", folder=True),
             "right": entry(0, second_link, 36, SECTOR, b"MAPS", folder=True)}
    folder, bad = OUT / "disc", 0

    def copy(name):
        """Copy the disc image and return the exit status, combined output lines and extracted files.
        Clear the destination before each copy."""
        shutil.rmtree(folder, ignore_errors=True)
        with open(OUT / "xiso.log", "w") as log:
            status = subprocess.run([str(xiso), str(OUT / name), str(folder)], stdout=log, stderr=log, timeout=60).returncode
        files = {str(f.relative_to(folder)): f.read_bytes() for f in folder.rglob("*") if f.is_file()} if folder.exists() else {}
        return status, (OUT / "xiso.log").read_text().splitlines(), files

    for name, partition in (("partition.iso", 0), ("whole.iso", 0x2080000)):
        image(OUT / name, good, partition)
        status, lines, files = copy(name)
        bad += check(status == 0 and files == {"default.xbe": b"hello", "maps/one.map": b"abc"}, "a disc image is copied (%s)" % name,
                     "%s %s %s" % (status, lines, files))
        (OUT / name).unlink()
    for side, text in loops.items():
        image(OUT / "loop.iso", {**good, 33: first + text})
        status, lines, files = copy("loop.iso")
        bad += check(status == 1 and len(lines) <= 3 and "damaged" in lines[-1],
                     "a directory that comes back to itself on the %s is damaged, and copied once" % side, "%s %s" % (status, lines[-3:]))
    image(OUT / "cut.iso", good)
    (OUT / "cut.iso").write_bytes((OUT / "cut.iso").read_bytes()[:SECTOR * 34 + 2])
    status, lines, files = copy("cut.iso")
    return bad + check(status == 1 and lines and lines[-1] == "xiso: the image is cut short",
                       "the last line says what is wrong, after the files' names", "%s %s" % (status, lines))


# ---- the application's executable
# starts a program that ignores the end of its children from its start on, as what starts it may
IGNORES = "import os, signal, sys; signal.signal(signal.SIGCHLD, signal.SIG_IGN); os.execv(sys.argv[1], sys.argv[1:])"


def application():
    program = build("stub", (CALLS,), ["app/stub.c"], ["-Dposix_spawn=slow_spawn"])
    place = OUT / "App" / "Contents" / "MacOS"
    shutil.rmtree(OUT / "App", ignore_errors=True)
    place.mkdir(parents=True)
    (OUT / "App" / "Contents" / "Resources").mkdir()
    script = OUT / "App" / "Contents" / "Resources" / "launch.sh"
    program = str(shutil.copy(program, place / "stub"))
    script.write_text('trap "exit 9" TERM\ntrap "exit 10" INT\ntrap "exit 11" HUP\n'
                      'echo "$1"\n[ "$1" = wait ] || exit 7\nwhile :; do sleep 0.05; done\n')

    def started(words, quits=None):
        """(its status or timeout, its first line). With quits, told to quit after the launcher's first line."""
        p = subprocess.Popen(words, stdout=subprocess.PIPE, text=True, start_new_session=True)
        said = p.stdout.readline()
        if quits:
            p.send_signal(quits)
        try:
            return p.wait(10), said
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL)    # (with the launcher: they have a session of their own)
            p.wait()
            return "still running after 10 s", said

    cases = (("the launcher gets the words, and its status is the program's", started([program, "a word"]), (7, "a word\n")),
             ("a quit goes on to the launcher, one in its first moment too", started([program, "wait"], signal.SIGTERM), (9, "wait\n")),
             ("the launcher receives SIGINT", started([program, "wait"], signal.SIGINT), (10, "wait\n")),
             ("the launcher receives SIGHUP", started([program, "wait"], signal.SIGHUP), (11, "wait\n")),
             ("it ends with the launcher, whoever started it", started([sys.executable, "-c", IGNORES, program, "a word"]), (7, "a word\n")))
    return sum(check(found == want, what, str(found)) for what, found, want in cases)


# ---- the window
def heap():
    # (an index past a table's end stops the program)
    program = build("heap", (HEAP, CALLS), ["host/window.c"], ["-fsanitize=bounds", "-fsanitize-trap=bounds", "-include", "string.h"])
    bad = 0
    for name, setting in (("the heap", "1"), ("the older heap", "0")):
        done = run(program, env={"HALO2_PORT_MACOS_HEAP": setting})
        bad += check(done.returncode == 0, "%s keeps its blocks apart and refuses what the window cannot hold" % name,
                     "%s %s" % (done.returncode, done.stdout))
    return bad


HOST_CALLS = r"""
#include <assert.h>
#include <stdio.h>
#include "../../../port/macos/host/window.h"

void *port_mac_realloc(void *block, size_t size);
void port_host_player_say(const char *, const char *);
void port_host_player_note(const char *, const char *);
void port_player_say_end(const char *, const char *);
void port_files_finish(void) {}

static int fail_mapping;
void *__real_mmap(void *, size_t, int, int, int, off_t);
void *__wrap_mmap(void *at, size_t size, int prot, int flags, int fd, off_t offset)
{
    return fail_mapping ? MAP_FAILED : __real_mmap(at, size, prot, flags, fd, offset);
}

/* Refused mappings must leave the address free. Overlapping requests must leave the first user's bytes alone. */
static void pages(void)
{
    const unsigned PHYSICAL = 0x80000000u, PAGE = 0x4000, FIRST = 0x30000000u;
    const unsigned unaligned = PHYSICAL + 1, last = PAGE - 1;
    assert(!window_pages(0, 0));
    fail_mapping = 1;
    assert(!window_pages(1, 0));
    unsigned char *p = window_pages(PAGE, unaligned);
    assert(p && (uint32_t)(uintptr_t)p == unaligned);
    p[0] = p[last] = 42;
    assert(!window_pages(1, unaligned + last) && p[last] == 42);
    assert(window_release(p));
    assert(window_pages(PAGE, unaligned) == p && !p[0] && !p[last]);
    assert(window_release(p));
    fail_mapping = 0;
    p = window_pages(1, 0);
    assert(p && (uint32_t)(uintptr_t)p == FIRST && !*p);
    assert(window_release(p) && !window_release(p));
}

/* Resize through both a four-byte game address and a host pointer. Failure must preserve the original block. */
static void blocks(void)
{
    unsigned char *p = window_alloc(0, 1);
    assert(p && !((uintptr_t)p & 15));
    window_free(p);
    p = port_mac_realloc(NULL, 17);
    assert(p);
    memset(p, 42, 17);
    p = port_mac_realloc((void *)(uintptr_t)(uint32_t)(uintptr_t)p, 64);
    assert(p && p[0] == 42 && p[16] == 42);
    assert(!port_mac_realloc(p, SIZE_MAX) && p[16] == 42);
    p = port_mac_realloc(p, 1);
    assert(p && p[0] == 42);
    window_free(p);
}

/* Use real streams and stand in for the three port calls that wrap them. */
FILE *port_fopen(const char *name, const char *mode) { return fopen(name, mode); }
int port_fseek(FILE *file, int offset, int from) { return fseek(file, offset, from); }
int port_values_fscanf(FILE *file, const char *format, unsigned values) { return fgetc(file); }
int host_port_fopen(const char *, const char *);
int host_port_fseek(int, int, int);
int host_port_values_fscanf(int, const char *, unsigned);
int host_fclose(int);
int host_fflush(int);
int host_ftell(int);
char *host_fgets(char *, int, int);
unsigned host_fread(void *, unsigned, unsigned, int);
unsigned host_fwrite(const void *, unsigned, unsigned, int);

static void streams(void)
{
    char line[8];
    int n = host_port_fopen("stream.bin", "w+b");
    assert(n && host_fwrite("a\nbc", 1, 4, n) == 4);
    assert(!host_fflush(n) && !host_fflush(0) && host_ftell(n) == 4);
    assert(!host_port_fseek(n, 0, SEEK_SET));
    assert(host_fgets(line, sizeof line, n) == line && !strcmp(line, "a\n"));
    assert(host_port_values_fscanf(n, "", 0) == 'b');
    assert(host_fread(line, 1, 1, n) == 1 && line[0] == 'c');
    assert(!host_fgets(line, sizeof line, n) && !host_fclose(n));
    int invalid[] = {-1, 0, n, 64, 65};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        int bad = invalid[i];
        assert(host_fflush(bad) == (bad ? -1 : 0) && host_ftell(bad) == -1);
        assert(host_port_fseek(bad, 0, SEEK_SET) == -1 && host_port_values_fscanf(bad, "", 0) == -1);
        assert(!host_fread(line, 1, 1, bad) && !host_fwrite(line, 1, 1, bad));
        assert(!host_fgets(line, sizeof line, bad) && host_fclose(bad) == -1);
    }
}

int main(void)
{
    pages();
    blocks();
    streams();
    port_host_player_say("one ", "line");
    port_host_player_note("two ", "lines");
    port_player_say_end("end", "");
    return 0;
}
"""


def host_calls():
    """Check page and block lifetimes, numbered streams and messages through the Mac wrappers."""
    program = build("host_calls", (HOST_CALLS, CALLS), ["host/" + f for f in ("window.c", "compat.c", "crt.c", "stubs.c")],
                    ["-Wl,--wrap=mmap"])
    bad = 0
    for setting in ("1", "0"):
        done = run(program, cwd=OUT, env=dict(os.environ, HALO2_PORT_MACOS_HEAP=setting))
        bad += check((done.returncode, done.stderr) == (0, "one line\ntwo lines\nend\n"),
                     "pages, realloc, streams and player messages with HALO2_PORT_MACOS_HEAP=" + setting, done.stderr)
    return bad


def threads():
    # threads.c alone has compat.h in front, as the port's files have
    ported = OUT / "threads_ported.o"
    (OUT / "threads.c").write_text(THREADS)
    subprocess.run(CC + ["-include", str(MAC / "host" / "compat.h"), "-c", str(OUT / "threads.c"), "-o", str(ported)], check=True)
    program = build("threads", (CALLS,), ["host/window.c", "host/compat.c"], [str(ported)])
    bad = 0
    for word, what in (("stacks", "2,500 threads one after another: a stack is given back"), ("numbers", "each thread has a number of its own")):
        done = run(program, word)
        bad += check(done.returncode == 0, what, "%s %s" % (done.returncode, done.stdout))
    return bad


def loader_names():
    """Build the loader's shared files on Linux, without those of graphics and sound, and check the names they ask for.
    None of the listed system calls newer than the loader's oldest macOS may appear. Each of the port's own names must be defined in
    these files or stand in the Mac's own, in graphics or in sound: build_host.py leaves out port/runtime/player.c and others."""
    newer = {"strchrnul": "15.4", "pipe2": "27.0"}  # the macOS that has the call first; the loader is for macOS 15
    sys.path.insert(0, str(ROOT / "port"))
    from linker.common import load_file
    host = load_file(MAC / "build_host.py", "build_host")
    shared = host.port_files()
    files = [f for f in shared if not f.startswith(("port/graphics/", "port/sound/"))]
    objects = OUT / "loader"
    objects.mkdir()

    def names(file):
        made = objects / (file.replace("/", "__") + ".o")
        command = CC + ["-O0", "-U__linux__", "-DPORT_LOW_LINK", "-fms-extensions", "-Dst_mtimespec=st_mtim", "-Iport/platform",
                        "-Iport/runtime", "-include", "port/macos/host/compat.h", *host.flags_for(file), "-c", file, "-o", str(made)]
        done = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        if done.returncode:
            raise SystemExit("on_linux_test.py: %s does not build:\n%s" % (file, done.stderr[:2000]))
        listed = [line.split() for line in subprocess.run(["nm", str(made)], capture_output=True, text=True).stdout.splitlines()]
        return {w[-1] for w in listed if len(w) == 3 and w[1] in "TDBRCVW"}, {w[-1] for w in listed if len(w) == 2}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        symbols = list(pool.map(names, files))
    defined, asked = (set().union(*sets) for sets in zip(*symbols))
    bad = check(not asked & newer.keys(), "the loader's shared files ask for no listed call that macOS 15 lacks",
                ", ".join("%s: macOS %s" % (name, newer[name]) for name in sorted(asked & newer.keys())))
    others = [ROOT / f for f in shared if f not in files] + list((MAC / "host").glob("*.c"))
    known = set(re.findall(r"\w+", "\n".join(path.read_text() for path in others)))
    known.update(re.findall(r"-Wl,-U,_(\w+)", (MAC / "build_host.py").read_text()))
    lacks = sorted(name for name in asked - defined - known if name.startswith("port_"))
    return bad + check(not lacks, "the loader's %d shared files outside graphics and sound: the port's names they ask for are all there"
                       % len(files), ", ".join(lacks))


def question():
    """port/link/ask_player.c with the Mac's calls in the place of Linux's still asks the player."""
    ported = OUT / "ask_player_ported.o"
    subprocess.run(CC + ["-include", str(MAC / "host" / "compat.h"), "-c", str(ROOT / "port/link/ask_player.c"), "-o", str(ported)], check=True)
    program = build("question", (QUESTION, CALLS), ["host/window.c", "host/compat.c"], [str(ported)])
    window = OUT / "desktop" / "zenity"
    window.parent.mkdir()
    window.write_text(WINDOW)
    window.chmod(0o755)
    # KDE's own program is looked for first, in every folder of PATH, and is not there
    desktop = {"PATH": "/none:%s" % window.parent, "DISPLAY": ":0", "XDG_CURRENT_DESKTOP": "KDE"}
    bad = 0
    for answer, want in (("0", 1), ("1", 0)):
        done = run(program, stdin=subprocess.DEVNULL, env=dict(desktop, WINDOW_ANSWER=answer))
        bad += check(done.returncode == want, "a window's answer %s arrives, and its program gets one end of the pipe" % answer, str(done))
    return bad


# ---- without a headset
def voice():
    done = run(build("voice", (VOICE,), ["host/voice_off.c"], ["-I" + str(ROOT / "port" / "online")]))
    return check(done.returncode == 0, "no headset: no voice", "%s %s" % (done.returncode, done.stdout))


# ---- the player's language
def language():
    # console.c as build_host.py builds it, and of it no more than the one call (--gc-sections)
    port = ROOT / "port"
    program = build("language", (LANGUAGE,), ["host/language.c", "../runtime/console.c"],
                    ["-D__APPLE__", "-ffunction-sections", "-Wl,--gc-sections", "-I%s" % (port / "platform"), "-I%s" % (port / "runtime"),
                     "-I%s" % (port / "compat" / "not_x86"), "-include", str(port / "compat" / "not_x86" / "x86_names.h")])
    german, chinese, english, french = "3", "8", "1", "4"
    cases = (("from the Finder the game speaks the Mac's language", {}, ("de-DE", "en-DE"), german),
             ("the first of the Mac's languages that the game has", {}, ("nl-NL", "zh-Hans-NL", "de-NL"), chinese),
             ("English when the game has none of them", {}, ("nl-NL", "sv-NL"), english),
             ("English when the Mac names none", {}, (), english),
             ("a terminal's locale goes before the Mac's language", {"LANG": "fr_FR.UTF-8"}, ("de-DE",), french))
    bad = 0
    for what, settings, languages, want in cases:
        done = run(program, *languages, env=settings)
        bad += check((done.returncode, done.stdout) == (0, want), what, "%s %r" % (done.returncode, done.stdout))
    return bad


# ---- the end
def ends():
    program = build("end", (END, CALLS), ["host/gamepad_mac.c", "host/stubs.c"], ["-Wno-everything"])
    (OUT / "sdl.c").write_text(SDL)
    library = OUT / "sdl.so"
    subprocess.run(["clang", "-shared", "-fPIC", "-w", str(OUT / "sdl.c"), "-o", str(library)], check=True)
    done = run(program, "window")
    bad = check((done.returncode, done.stdout) == (0, "saved\n"), "the window's close waits for a save", str(done))
    with_pad = {"HALO2_PORT_WINDOW_LIBRARY": str(library)}
    done = run(program, "stop", env=with_pad)
    bad += check((done.returncode, done.stdout) == (0, "motors 9\nmotors 0\ndelay 50\n"),
                 "stopping the motors allows 50 ms for the command to reach the pad", str(done))
    for loss, expected in (("detach", "close\ndisconnect 0\n"), ("shutdown", "disconnect 0\n")):
        done = run(program, loss, env=with_pad)
        bad += check((done.returncode, done.stdout) == (0, "motors 9\n" + expected) and
                     ("gamepad 1 is gone" in done.stderr) == (loss == "detach"),
                     "forget the controller on " + loss, str(done))
    cases = (("with a gamepad", with_pad, "motors 9\nready\nsaved\nmotors 0\ndelay 50\n"),
             ("with the gamepads off", {"HALO2_PORT_GAMEPADS": "0"}, "ready\nsaved\n"),
             ("without the gamepads' library", {"HALO2_PORT_WINDOW_LIBRARY": "/none"}, "ready\nsaved\n"))
    for name, settings, want in cases:
        for number in (signal.SIGTERM, signal.SIGINT):
            p = subprocess.Popen([str(program), "signal"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=settings)
            said = p.stdout.readline()
            while said and not said.endswith("ready\n") and len(said) < 1000:
                said += p.stdout.readline()
            p.send_signal(number)
            try:
                said += p.communicate(timeout=30)[0]
            except subprocess.TimeoutExpired:
                p.kill()
                said += p.communicate()[0]
            bad += check(p.returncode == -number and said == want, "%s waits for a save, %s" % (signal.Signals(number).name, name),
                         "%s %r" % (p.returncode, said))
    return bad


def keyboard_lines():
    """port/window/window_map.c, built as for a Mac: which lines of a player's keys are for this system."""
    program = build("keys", [KEYS % (ROOT / "port" / "window" / "window_map.c")], flags=["-Wno-everything", "-Wl,--gc-sections", "-ffunction-sections"])
    lines = {"a:k": "1", "a:k, platform:Mac": "1", "a:k, Platform : mac": "1", "a:k, platform:Linux": "0", "a:k, platform:Windows": "0"}
    got = dict(zip(lines, run(program, *lines).stdout.split()))
    return check(got == lines, "keys: a line with platform:Mac is for this system, one with another word is not", got)


def sound_lists():
    """Check the four sound file lists from port/macos/sound/build.py for missing dependencies.
    Compile the listed port/sound files and read their symbols with nm. Each unresolved sound_ name
    must have a definition in the same list or appear in the Mac's own sound sources."""
    tree = ast.parse((MAC / "sound" / "build.py").read_text())
    device = next(ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign) and ast.unparse(n.targets[0]) == "DEVICE")
    lists = {"the device": {name + ".c" for name in device}, "the device with Linux's outputs": {name + ".c" for name in device} | {
        "alsa.c", "pulse.c"}}
    functions = {f.name: f for f in tree.body if isinstance(f, ast.FunctionDef)}
    for title, builders in (("outputs", ("outputs", "build_output_stand_in")), ("coreaudio", ("build_coreaudio_driver",))):
        lists[title] = {n.value for builder in builders for n in ast.walk(functions[builder])
                        if isinstance(n, ast.Constant) and str(n.value).endswith(".c")}
    sound, objects = ROOT / "port" / "sound", OUT / "sound"
    objects.mkdir()
    mac_source_text = "\n".join(path.read_text() for path in sorted((MAC / "sound").glob("*.c")))

    def names(path):
        """Compile the file and return two sets of symbols.
        The first contains external definitions. The second contains unresolved names that start with sound_."""
        made = objects / (path.stem + ".o")
        done = subprocess.run(["clang", "-std=gnu99", "-O1", "-w", "-fms-extensions", "-ffunction-sections", "-I" + str(ROOT / "port" / "platform"), "-I" + str(sound),
                               "-c", str(path), "-o", str(made)], capture_output=True, text=True)
        if done.returncode:
            raise SystemExit("on_linux_test.py: %s does not build:\n%s" % (path.name, done.stderr[:2000]))
        listed = [line.split() for line in subprocess.run(["nm", str(made)], capture_output=True, text=True).stdout.splitlines()]
        return {w[-1] for w in listed if w[-2] in "TDBRCVW"}, {w[-1] for w in listed if w[-2] == "U" and w[-1].startswith("sound_")}
    files = {name: sound / name for name in set().union(*lists.values()) if (sound / name).exists()}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        symbols_by_file = dict(zip(files, pool.map(names, files.values())))
    bad = 0
    for title, listed in lists.items():
        compiled = listed & symbols_by_file.keys()
        defined_symbols = set().union(*(symbols_by_file[name][0] for name in compiled))
        lacks = sorted({(ask, name) for name in compiled for ask in symbols_by_file[name][1]
                        if ask not in defined_symbols and ask not in mac_source_text})
        bad += check(not lacks, "sound, %s: %d files, and all that they ask of each other" % (title, len(listed)),
                     ", ".join("%s of %s" % one for one in lacks))
    return bad


def main():
    if not shutil.which("clang"):
        raise SystemExit("on_linux_test.py: clang is not there")
    shutil.rmtree(OUT, ignore_errors=True)
    for name, text in HEADERS.items():
        path = OUT / "apple" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("#pragma once\n" + text)
    parts = disc_images, application, heap, host_calls, threads, loader_names, question, voice, language, ends, keyboard_lines, sound_lists
    with concurrent.futures.ThreadPoolExecutor(len(parts)) as pool:
        bad = sum(pool.map(lambda part: part(), parts))
    print("%d failed" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
