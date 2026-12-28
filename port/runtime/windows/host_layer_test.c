/* port/runtime/windows/host_layer_test.c tests the C and POSIX calls that
   host_windows.h provides for the port's host code on Windows.

   Start at main at the end of this file for the order of the tests.
   test_files groups the file tests. test_strict_system groups the extra
   file tests that simulate Windows behavior under Wine. With
   HALO2_PORT_TEST_MODE set to "message", the regular Windows build runs
   only test_message, which checks the system's own message window.

   It is plain host C, as the graphics and sound devices' files are, and
   includes the same headers they do: on Linux those are the system's, so
   the run there shows that each check asks for what C and POSIX really do;
   on Windows this folder comes first on the include path, so each
   header is the stand-in that leads to host_windows.h, and the same checks
   run on the host layer (port/runtime/test.py builds and runs both; the
   Windows one under Wine). Each check prints "PASS <call> <what>" or
   "FAIL <call> <what>". HALO2_PORT_ROOT names a folder the test may write
   in, with test.py's files of known times in its times folder.

   For Windows this one file is also a small library of its own: built
   with PORT_HOST_LAYER_LIBRARY (test.py links that as
   port_host_layer_library.dll, beside the test program) it holds a
   standard call exported under its plain name, as a Windows library's
   calls usually are, and a word in which its entry point keeps the error
   mode of the thread that loaded it, and a stand-in for one of the
   system's wave calls (waveOutOpen), through which the test checks the
   host layer's wave loader (host_wave.h) with a library that has only
   that call. The test loads it with dlopen by its file name.

   The Windows program is built twice. The second one, with
   PORT_STRICT_SYSTEM, has the host layer built over strict_system.c: a
   Windows that refuses what the real one refuses and Wine lets pass (long
   paths, a file another program holds, a wait that ends early). Every
   check must pass there too, and a few more ask how the layer met them. */

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <dirent.h> /* on Windows host_windows.h has the folder calls */
#include <sys/resource.h>
#endif

#if defined(_WIN32) && defined(PORT_HOST_LAYER_LIBRARY)

/* ---- the test's own library ---- */

__declspec(dllimport) unsigned long __stdcall GetThreadErrorMode(void);

unsigned long port_library_mode = 0xfffffffful;

int __stdcall port_library_sum(int a, int b)
{
	return a + b;
}

/* the stand-in wave call: a device named 0x1234 and the result 7 */
unsigned int __stdcall port_library_wave_open(void **device, unsigned int which, const void *format,
	unsigned long notice, unsigned long word, unsigned long flags)
{
	(void)which;
	(void)format;
	(void)notice;
	(void)word;
	(void)flags;
	*device = (void *)0x1234;
	return 7;
}

/* Save the loading thread's error mode when the library loads into
   a program (reason 1). Always return 1 for success. */
int __stdcall port_library_entry(void *library, unsigned long reason, void *reserved)
{
	(void)library;
	(void)reserved;
	if (reason == 1)
		port_library_mode = GetThreadErrorMode();
	return 1;
}

#else

#ifdef _WIN32
#include "../host_windows_calls.h"
/* the calling thread's error mode, for the checks of dlopen */
__declspec(dllimport) unsigned long __stdcall GetThreadErrorMode(void);
__declspec(dllimport) int __stdcall SetThreadErrorMode(unsigned long mode, unsigned long *before);
/* a thread by its id, and a look at whether it has ended (a wait of no
   time), for the check of pthread_join */
#define SYNCHRONIZE 0x00100000ul
__declspec(dllimport) void *__stdcall OpenThread(unsigned long access, int inherit, unsigned long id);
__declspec(dllimport) long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable,
	const long long *timeout);
/* Get the current thread's ID from its handle. The test compares this
   value with the ID that port_host_thread_id gets from GetCurrentThreadId. */
__declspec(dllimport) void *__stdcall GetCurrentThread(void);
__declspec(dllimport) unsigned long __stdcall GetThreadId(void *thread);
#include "../host_wave.h"
int __cdecl _access(const char *path, int mode); /* test_root.h's */
int __cdecl _dup(int handle);
#define dup(handle) _dup(handle)
#endif
#ifdef PORT_STRICT_SYSTEM
extern const char *port_strict_disk;
extern int port_strict_shared;
extern uint64_t port_strict_time;
extern int port_strict_hold, port_strict_old, port_strict_early, port_strict_link, port_strict_refused;
extern int port_strict_pending, port_strict_empty, port_strict_renames, port_strict_full, port_strict_let;
extern int port_strict_mapped, port_strict_unlisted;
extern int port_strict_window, port_strict_lines, port_strict_language, port_strict_lacked, port_strict_room;
extern volatile int port_strict_selecting;
/* the message window the player has open now, those opened so far, the most
   at once, and the last one's text */
extern volatile int port_strict_box_open, port_strict_boxes, port_strict_boxes_most;
extern unsigned short port_strict_box_text[];
#endif

#include "../test_root.h"

static int test_failures;

#define TEST_CHECK(call, what, condition) \
	do { \
		if (condition) \
			printf("PASS %s %s\n", call, what); \
		else \
		{ \
			printf("FAIL %s %s (line %d)\n", call, what, __LINE__); \
			test_failures++; \
		} \
	} while (0)

/* values the compiler cannot fold away */
static volatile double g_half = 0.5, g_two = 2.0, g_zero = 0.0;
static volatile float g_halff = 0.5f, g_twof = 2.0f;

/* ---- threads ---- */

static pthread_mutex_t g_again = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_mutex_t g_guard = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_ready = PTHREAD_COND_INITIALIZER;
static int g_stage, g_try_result = -1;

static void *try_from_another_thread(void *argument)
{
	g_try_result = pthread_mutex_trylock(&g_again);
	if (g_try_result == 0)
		pthread_mutex_unlock(&g_again);
	return (char *)argument + 1;
}

#ifdef _WIN32
/* the joined thread's id, for the check that pthread_join waits for its
   end */
static void *say_its_id(void *argument)
{
	*(unsigned long *)argument = port_host_thread_id();
	return NULL;
}

/* a thread's two ids: the host layer's and its handle's */
struct thread_ids
{
	unsigned long layer, handle;
};

static void *say_both_ids(void *argument)
{
	struct thread_ids *ids = (struct thread_ids *)argument;
	ids->layer = port_host_thread_id();
	ids->handle = GetThreadId(GetCurrentThread());
	return NULL;
}

/* seconds between two readings of the steady clock */
static double seconds_between(const struct timespec *from, const struct timespec *to)
{
	return (double)(to->tv_sec - from->tv_sec) + (double)(to->tv_nsec - from->tv_nsec) / 1e9;
}
#endif

static void *wake_the_waiter(void *argument)
{
	(void)argument;
	pthread_mutex_lock(&g_guard);
	g_stage = 1;
	pthread_cond_signal(&g_ready);
	pthread_mutex_unlock(&g_guard);
	return NULL;
}

/* ---- the way out ---- */

/* Report that the exit handler runs. Use write so the line does not
   wait in a buffer that the C library empties after this handler returns. */
static void at_exit(void)
{
	static const char line[] = "PASS atexit the routine runs on the way out\n";
	fflush(NULL);
	if (write(1, line, sizeof(line) - 1) < 0)
		return;
}

/* ---- a thread's processor time ---- */

static pthread_mutex_t g_clock_guard = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_clock_changed = PTHREAD_COND_INITIALIZER;
/* 1: the busy thread has done its work; 2: it may end; 3: it is ending */
static int g_clock_stage;
/* the busy thread's own clock once its work was done, in seconds */
static double g_clock_own;
/* 1: the sleeping thread's clock has been read, so it may end */
static int g_idle_read;
static volatile unsigned long g_spin;

/* a clock's time in seconds, or -1 when it cannot be read */
static double clock_seconds(clockid_t clock)
{
	struct timespec now;
	if (clock_gettime(clock, &now) != 0)
		return -1.0;
	return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

/* works until the calling thread's processor time has grown by AMOUNT
   seconds (20 s on the steady clock at most); its processor time then */
static double work_for(double amount)
{
	double start = clock_seconds(CLOCK_MONOTONIC), from = clock_seconds(CLOCK_THREAD_CPUTIME_ID), now;
	do
	{
		int i;
		for (i = 0; i < 100000; i++)
			g_spin++;
		now = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
	} while (from >= 0 && now >= 0 && now - from < amount && clock_seconds(CLOCK_MONOTONIC) - start < 20.0);
	return now;
}

/* works for 0.2 s of its own processor time, says so, and waits to be
   let go */
static void *work_then_wait(void *argument)
{
	double own = work_for(0.2);
	(void)argument;
	pthread_mutex_lock(&g_clock_guard);
	g_clock_own = own;
	g_clock_stage = 1;
	pthread_cond_broadcast(&g_clock_changed);
	while (g_clock_stage < 2)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	g_clock_stage = 3;
	pthread_cond_broadcast(&g_clock_changed);
	pthread_mutex_unlock(&g_clock_guard);
	return NULL;
}

/* sleeps 0.4 s, then waits (asleep) until its clock has been read: a
   thread that has ended has no clock to read, and on a loaded machine the
   busy thread's 0.2 s of work can take longer than the sleep */
static void *sleep_a_while(void *argument)
{
	struct timespec moment = {0, 400 * 1000000L};
	(void)argument;
	nanosleep(&moment, NULL);
	pthread_mutex_lock(&g_clock_guard);
	while (!g_idle_read)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	pthread_mutex_unlock(&g_clock_guard);
	return NULL;
}

/* ---- names, open files and waits, as a real Windows PC has them
   (host_windows_files.c, "names") ---- */

/* Return true if the folder lists the name exactly once, byte for byte. */
static int is_listed(const char *folder, const char *name)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int found = 0;
	if (!directory)
		return 0;
	while ((entry = readdir(directory)) != NULL)
		if (strcmp(entry->d_name, name) == 0)
			found++;
	closedir(directory);
	return found == 1;
}

/* a new file of these bytes; whether it worked */
static int make_file(const char *path, const char *bytes)
{
	int size = (int)strlen(bytes), fd = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	int good = fd >= 0 && write(fd, bytes, (size_t)size) == size;
	if (fd >= 0)
		close(fd);
	return good;
}

/* a folder of this name made, a file in it written, found and read,
   both listed by name, the file renamed and deleted and the folder removed:
   the number of the first step that failed, 0 when all worked */
static int use_folder(const char *parent, const char *name)
{
	static char folder[1100], file[1200], other[1200];
	char bytes[4] = {0};
	struct stat status;
	FILE *stream;
	int good;
	snprintf(folder, sizeof(folder), "%s/%s", parent, name);
	snprintf(file, sizeof(file), "%s/data.bin", folder);
	snprintf(other, sizeof(other), "%s/other.bin", folder);
	if (mkdir(folder, 0777) != 0)
		return 1;
	if (stat(folder, &status) != 0 || !S_ISDIR(status.st_mode))
		return 2;
	if (!make_file(file, "abc"))
		return 3;
	if (stat(file, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size != 3)
		return 4;
	stream = fopen(file, "rb");
	good = stream && fread(bytes, 1, 3, stream) == 3 && memcmp(bytes, "abc", 3) == 0;
	if (stream)
		fclose(stream);
	if (!good)
		return 5;
	if (!is_listed(parent, name) || !is_listed(folder, "data.bin"))
		return 6;
	if (rename(file, other) != 0 || stat(file, &status) == 0 || stat(other, &status) != 0)
		return 7;
	if (unlink(other) != 0 || stat(other, &status) == 0)
		return 8;
	return rmdir(folder) == 0 && stat(folder, &status) != 0 ? 0 : 9;
}

static void test_names(const char *root)
{
	/* a space; a letter of Western Europe; Cyrillic; Japanese; a device's
	   names and one with an ending; a dot at the end */
	static const struct { const char *what, *name; } folders[] = {
		{"with a space in its name", "with a space"}, {"named with a Latin letter past ASCII", "Zo\xc3\xab"},
		{"named in Cyrillic", "\xd0\x98\xd0\xb3\xd1\x80\xd1\x8b"},
		{"named in Japanese", "\xe3\x83\x98\xe3\x82\xa4\xe3\x83\xad\xe3\x83\xbc"},
		{"named as a device (aux)", "aux"}, {"named as a device with an ending (nul.map)", "nul.map"},
		{"named as a numbered device (Com1.bin)", "Com1.bin"}, {"with a dot at its name's end", "dot."}};
	static char deep[1024], text[200];
	size_t i, length;
	int step;
	for (i = 0; i < sizeof(folders) / sizeof(folders[0]); i++)
	{
		step = use_folder(root, folders[i].name);
		snprintf(text, sizeof(text), "a folder %s and a file in it (made, read, listed, renamed, deleted)%s%d",
			folders[i].what, step ? ": step " : "; steps failed: ", step);
		TEST_CHECK("mkdir", text, step == 0);
	}
	/* a path past the system's 260 characters */
	length = (size_t)snprintf(deep, sizeof(deep), "%s", root);
	for (i = 0; i < 5 && length < sizeof(deep) - 80; i++)
	{
		length += (size_t)snprintf(deep + length, sizeof(deep) - length, "/a_folder_whose_name_makes_the_path_long_%d", (int)i);
		if (mkdir(deep, 0777) != 0)
			break;
	}
	step = use_folder(deep, "the last one");
	snprintf(text, sizeof(text), "a folder at the end of a path past 260 characters and a file in it%s%d",
		step ? ": step " : "; steps failed: ", step);
	TEST_CHECK("mkdir", text, i == 5 && length > 260 && step == 0);
	while (i-- > 0)
	{
		rmdir(deep);
		*strrchr(deep, '/') = 0;
	}
	TEST_CHECK("rmdir", "the long path's folders are gone again", !is_listed(root, "a_folder_whose_name_makes_the_path_long_0"));
}

static void test_open_files(const char *root)
{
	static char path[1100];
	char bytes[8] = {0};
	struct stat status;
	int fd, again, good, i;
	snprintf(path, sizeof(path), "%s/open_file.bin", root);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	good = fd >= 0 && write(fd, "abcde", 5) == 5;
	TEST_CHECK("stat", "gives the size of a file that is still being written", good && stat(path, &status) == 0 && status.st_size == 5);
	good = unlink(path) == 0 && stat(path, &status) != 0;
	TEST_CHECK("unlink", "takes an open file's name away at once", good);
	again = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	good = again >= 0 && write(again, "new", 3) == 3 && lseek(fd, 0, SEEK_SET) == 0 && read(fd, bytes, 8) == 5 &&
		memcmp(bytes, "abcde", 5) == 0;
	TEST_CHECK("open", "makes a new file of that name while the old one is open, which keeps its bytes", good);
	if (again >= 0)
		close(again);
	if (fd >= 0)
		close(fd);
	TEST_CHECK("unlink", "the new file is still there when the old one is closed, and goes in its turn",
		stat(path, &status) == 0 && status.st_size == 3 && unlink(path) == 0 && stat(path, &status) != 0);
	good = make_file(path, "abc") && chmod(path, 0400) == 0 && stat(path, &status) == 0 && !(status.st_mode & 0200);
	errno = 0;
	good = good && open(path, O_RDWR | O_CLOEXEC) < 0 && errno == EACCES;
	fd = good && chmod(path, status.st_mode | 0200) == 0 ? open(path, O_RDWR | O_CLOEXEC) : -1;
	TEST_CHECK("chmod", "a file that may only be read, and then be written to again", fd >= 0);
	if (fd >= 0)
		close(fd);
	errno = 0;
	TEST_CHECK("chmod", "fails on a missing file", chmod("no such file", 0400) != 0 && errno == ENOENT);
	good = chmod(path, 0400) == 0;
	TEST_CHECK("unlink", "deletes a read-only file, as on Linux", good && unlink(path) == 0 && stat(path, &status) != 0);
	/* a file's length set: longer, with zeros behind what it held and the
	   position left alone, and shorter */
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	good = fd >= 0 && write(fd, "abcde", 5) == 5 && ftruncate(fd, 3 << 20) == 0 && lseek(fd, 0, SEEK_CUR) == 5 &&
		fstat(fd, &status) == 0 && status.st_size == 3 << 20 && pread(fd, bytes, 8, 0) == 8;
	for (i = 5; i < 8; i++)
		good = good && bytes[i] == 0;
	good = good && pread(fd, bytes, 8, (3 << 20) - 4) == 4 && bytes[0] == 0 && bytes[3] == 0;
	TEST_CHECK("ftruncate", "makes a file longer with zeros and leaves the position", good);
	TEST_CHECK("ftruncate", "makes it shorter", fd >= 0 && ftruncate(fd, 2) == 0 && fstat(fd, &status) == 0 && status.st_size == 2);
	if (fd >= 0)
		close(fd);
	unlink(path);
}

/* ---- names and tables in use: what several threads, a full table and a
   call that fails half way leave behind ---- */

/* Return true if the file contains exactly the expected text.
   The expected text must be shorter than 64 bytes so the read can
   detect an extra byte. */
static int holds(const char *path, const char *text)
{
	char bytes[64];
	int size = (int)strlen(text), fd = open(path, O_RDONLY | O_CLOEXEC), good;
	if (fd < 0)
		return 0;
	good = read(fd, bytes, sizeof(bytes)) == size && memcmp(bytes, text, (size_t)size) == 0;
	close(fd);
	return good;
}

/* how many names a folder lists, "." and ".." apart; -1 without it */
static int count_names(const char *folder)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int count = 0;
	if (!directory)
		return -1;
	while ((entry = readdir(directory)) != NULL)
		if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0)
			count++;
	closedir(directory);
	return count;
}

#ifdef PORT_STRICT_SYSTEM
/* what a failed check left in a folder, taken away */
static void empty_folder(const char *folder)
{
	static char path[1400];
	DIR *directory = opendir(folder);
	struct dirent *entry;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		if (entry->d_name[0] != '.')
			unlink(path);
	}
	if (directory)
		closedir(directory);
}
#endif

/* Return true if the calls fail as expected when the table is full
   (EMFILE). Test fopen alone when streams is set, otherwise test both
   open and fopen. After it frees some room, test_full_tables checks
   that the existing file keeps its bytes and no new file appears. */
static int refused_without_room(const char *kept, const char *fresh, int streams)
{
	FILE *stream;
	int good = 1;
	if (!streams)
	{
		errno = 0;
		good = open(kept, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666) < 0 && errno == EMFILE &&
			open(kept, O_WRONLY | O_TRUNC | O_CLOEXEC, 0666) < 0 &&
			open(fresh, O_RDWR | O_CREAT | O_CLOEXEC, 0666) < 0 &&
			open(fresh, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666) < 0 && errno == EMFILE;
	}
	errno = 0;
	stream = fopen(kept, "w");
	good = good && !stream && errno == EMFILE;
	stream = fopen(fresh, "wb");
	good = good && !stream && errno == EMFILE;
	stream = fopen(fresh, "a");
	return good && !stream;
}

static void test_full_tables(const char *folder)
{
	static int held[9000];
	static FILE *streams[1200];
	static char kept[1100], fresh[1100];
	struct stat status;
	int fd, count = 0, good;
#ifndef _WIN32
	/* Linux's table is as long as the process's limit says: a short one */
	struct rlimit before, few;
	getrlimit(RLIMIT_NOFILE, &before);
	few = before;
	few.rlim_cur = 64;
	setrlimit(RLIMIT_NOFILE, &few);
#endif
	snprintf(kept, sizeof(kept), "%s/kept.bin", folder);
	snprintf(fresh, sizeof(fresh), "%s/fresh.bin", folder);
	make_file(kept, "kept bytes");
	fd = open(kept, O_RDONLY | O_CLOEXEC);
	while (count < 9000 && (held[count] = dup(fd)) >= 0)
		count++;
	good = count < 9000 && refused_without_room(kept, fresh, 0);
	printf("NOTE %d files open at once\n", count + 4);
	if (count > 0)
		close(held[--count]);
	TEST_CHECK("open", "with no room for another open file fails (EMFILE), as fopen does", good);
	TEST_CHECK("open", "and empties no file and makes none", holds(kept, "kept bytes") && stat(fresh, &status) != 0 && errno == ENOENT);
	good = make_file(fresh, "abc") && unlink(fresh) == 0;
	TEST_CHECK("open", "works again once a file is closed", good);
	while (count > 0)
		close(held[--count]);
	close(fd);
	while (count < 1200 && (streams[count] = fopen(kept, "rb")) != NULL)
		count++;
	good = count < 1200 && refused_without_room(kept, fresh, 1);
	printf("NOTE %d streams open at once\n", count);
	while (count > 0)
		fclose(streams[--count]);
	TEST_CHECK("fopen", "with no room for another stream fails (EMFILE), empties no file and makes none",
		good && holds(kept, "kept bytes") && stat(fresh, &status) != 0 && errno == ENOENT);
	unlink(kept);
#ifndef _WIN32
	setrlimit(RLIMIT_NOFILE, &before);
#endif
}

static void test_streams(const char *folder)
{
	static char path[1100], other[1100];
	char bytes[32];
	struct stat status;
	FILE *stream, *second;
	int good;
	snprintf(path, sizeof(path), "%s/stream.bin", folder);
	snprintf(other, sizeof(other), "%s/other.bin", folder);
	stream = fopen(path, "wb");
	good = stream && fputs("0123456789", stream) >= 0 && fclose(stream) == 0 && holds(path, "0123456789");
	stream = fopen(path, "r+b");
	good = good && stream && fputs("AB", stream) >= 0 && fseek(stream, 1, SEEK_SET) == 0 && fread(bytes, 1, 3, stream) == 3 &&
		memcmp(bytes, "B23", 3) == 0 && fclose(stream) == 0 && holds(path, "AB23456789");
	TEST_CHECK("fopen", "r+ reads and writes a file that is there, its bytes kept", good);
	stream = fopen(path, "ab");
	second = fopen(path, "ab");
	good = stream && second && fputs("x", stream) >= 0 && fflush(stream) == 0 && fputs("y", second) >= 0 && fflush(second) == 0 &&
		fputs("z", stream) >= 0 && fclose(stream) == 0 && fclose(second) == 0 && holds(path, "AB23456789xyz");
	TEST_CHECK("fopen", "a writes at the end, wherever that is by then", good);
	stream = fopen(path, "w+b");
	good = stream && fputs("new", stream) >= 0 && fseek(stream, 0, SEEK_SET) == 0 && fread(bytes, 1, 8, stream) == 3 &&
		memcmp(bytes, "new", 3) == 0 && fclose(stream) == 0 && holds(path, "new");
	TEST_CHECK("fopen", "w+ empties the file and reads back what it writes", good);
	errno = 0;
	good = fopen(path, "wbx") == NULL && errno == EEXIST && holds(path, "new");
	errno = 0;
	good = good && fopen(other, "rb") == NULL && errno == ENOENT && fopen(other, "r+") == NULL && errno == ENOENT;
	errno = 0;
	TEST_CHECK("fopen", "x takes a new name only, r one that is there, and no other letter is a mode",
		good && fopen(path, "q") == NULL && errno == EINVAL && stat(other, &status) != 0);
	/* a file with a stream open on it, as one from open */
	stream = fopen(path, "rb");
	good = stream && make_file(other, "newer") && rename(other, path) == 0 && holds(path, "newer") &&
		fread(bytes, 1, 8, stream) == 3 && memcmp(bytes, "new", 3) == 0;
	if (stream)
		fclose(stream);
	TEST_CHECK("fopen", "another file can be put in the place of one a stream reads, which keeps its bytes", good);
	stream = fopen(path, "rb");
	good = stream && unlink(path) == 0 && stat(path, &status) != 0 && fread(bytes, 1, 8, stream) == 5 && memcmp(bytes, "newer", 5) == 0;
	if (stream)
		fclose(stream);
	TEST_CHECK("fopen", "a file a stream reads can be deleted, and its name is free at once", good && count_names(folder) == 0);
}

/* two files of one folder, both open, replaced one after the other by one
   thread; each keeps its bytes for whoever has it open, and once they are
   closed the folder has the two names and no other */
static int replace_two_open_files(const char *folder)
{
	static char names[2][1100], fresh[1100];
	char bytes[16];
	int fds[2], i, good = 1;
	snprintf(fresh, sizeof(fresh), "%s/fresh.bin", folder);
	for (i = 0; i < 2; i++)
	{
		snprintf(names[i], sizeof(names[i]), "%s/open_%d.bin", folder, i);
		good = make_file(names[i], "old") && good;
		fds[i] = open(names[i], O_RDONLY | O_CLOEXEC);
	}
	for (i = 0; i < 2; i++)
		good = make_file(fresh, "new") && rename(fresh, names[i]) == 0 && holds(names[i], "new") && good;
	for (i = 0; i < 2; i++)
	{
		good = fds[i] >= 0 && read(fds[i], bytes, 16) == 3 && memcmp(bytes, "old", 3) == 0 && good;
		close(fds[i]);
	}
	good = count_names(folder) == 2 && good;
	unlink(fresh);
	for (i = 0; i < 2; i++)
		unlink(names[i]);
	return good;
}

#ifdef PORT_STRICT_SYSTEM
/* Replace the same file repeatedly and keep the first 20 old files open.
   Return true if every replacement succeeds, the name holds the new
   bytes and the first open file still holds the original bytes.

   port_rename_aside cycles through 256 temporary names per thread.
   The caller asks for 300 replacements so the count wraps around.
   The first 20 names then belong to open files. The rename must skip
   them even though 20 exceeds the usual retry limit for a held file. */
static int replace_with_old_ones_open(const char *folder, int times)
{
	static char name[1100], fresh[1100];
	char bytes[16];
	int kept[20], count = 0, fd, i, good;
	snprintf(name, sizeof(name), "%s/kept.bin", folder);
	snprintf(fresh, sizeof(fresh), "%s/fresh.bin", folder);
	good = make_file(name, "old");
	for (i = 0; i < times && good; i++)
	{
		fd = open(name, O_RDONLY | O_CLOEXEC);
		good = fd >= 0 && make_file(fresh, "new") && rename(fresh, name) == 0;
		if (fd >= 0 && count < 20)
			kept[count++] = fd;
		else if (fd >= 0)
			close(fd);
	}
	if (!good)
		printf("NOTE rename %d of %d failed (error %d)\n", i, times, errno);
	good = good && holds(name, "new") && read(kept[0], bytes, 16) == 3 && memcmp(bytes, "old", 3) == 0;
	while (count)
		close(kept[--count]);
	unlink(fresh);
	unlink(name);
	return good;
}

/* a folder kept from the other programs that ask for it (the locks are the
   system's own, so a second lock of this program is refused too) */
static void test_folder_lock(const char *folder)
{
	static char missing[1100], marked[1100];
	intptr_t lock = -1, other = -1;
	int good, held;
	good = count_names(folder) == 0 && port_host_folder_take(folder, &lock) == 1;
	held = port_host_folder_take(folder, &other) == 0;
	TEST_CHECK("port_host_folder_take", "gives a folder to one at a time", good && held && other == -1);
	port_host_folder_let_go(lock);
	good = count_names(folder) == 0 && port_host_folder_take(folder, &other) == 1;
	port_host_folder_let_go(other);
	TEST_CHECK("port_host_folder_let_go", "lets it go, and leaves nothing in it", good && count_names(folder) == 0);
	snprintf(marked, sizeof(marked), "%s/port~saves.lock", folder);
	good = make_file(marked, "") && chmod(marked, 0400) == 0 && port_host_folder_take(folder, &lock) == 1;
	if (good)
		port_host_folder_let_go(lock);
	chmod(marked, 0600);
	unlink(marked);
	TEST_CHECK("port_host_folder_take", "takes one whose lock file came back from a backup, marked against writing", good);
	snprintf(missing, sizeof(missing), "%s/no_such_folder", folder);
	TEST_CHECK("port_host_folder_take", "says that a folder that is not there cannot be locked",
		port_host_folder_take(missing, &lock) == -1);
}

#endif

static void test_renames(const char *folder)
{
	static char name[1100], other[1100], inner[1100];
	char bytes[16];
	struct timespec from, to;
	int fd, good;
	snprintf(name, sizeof(name), "%s/name.bin", folder);
	snprintf(other, sizeof(other), "%s/other.bin", folder);
	snprintf(inner, sizeof(inner), "%s/inner", folder);
	good = make_file(name, "old bytes") && make_file(other, "new");
	fd = open(name, O_RDONLY | O_CLOEXEC);
	good = good && fd >= 0 && rename(other, name) == 0 && holds(name, "new") && read(fd, bytes, 16) == 9 && memcmp(bytes, "old bytes", 9) == 0;
	TEST_CHECK("rename", "replaces a file that is open, which keeps its bytes for whoever has it open", good);
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "and leaves the new name alone in the folder", count_names(folder) == 1);
	errno = 0;
	good = count_names(folder) == 1 && errno == 0;
	errno = EXDEV;
	TEST_CHECK("readdir", "leaves errno as it was at the list's end", good && count_names(folder) == 1 && errno == EXDEV);
	good = make_file(other, "newest") && chmod(name, 0400) == 0;
	TEST_CHECK("rename", "replaces a read-only file", good && rename(other, name) == 0 && holds(name, "newest"));
	/* what fails must leave both names as they were, open or not */
	fd = open(name, O_RDONLY | O_CLOEXEC);
	errno = 0;
	good = rename(other, name) != 0 && errno == ENOENT && holds(name, "newest");
	TEST_CHECK("rename", "of a file that is not there fails (ENOENT) and leaves the file at the new name", good);
	good = rename(name, name) == 0 && holds(name, "newest");
	TEST_CHECK("rename", "to its own name changes nothing", good);
	mkdir(inner, 0777);
	errno = 0;
	good = rename(name, inner) != 0 && errno == EISDIR && holds(name, "newest");
	snprintf(other, sizeof(other), "%s/no_such_folder/x.bin", folder);
	errno = 0;
	good = good && rename(name, other) != 0 && errno == ENOENT && holds(name, "newest");
	TEST_CHECK("rename", "to a folder's name (EISDIR) or into a folder that is not there (ENOENT) fails and changes nothing", good);
	if (fd >= 0)
		close(fd);
	clock_gettime(CLOCK_MONOTONIC, &from);
	errno = 0;
	good = unlink(inner) != 0 && errno == EISDIR;
	clock_gettime(CLOCK_MONOTONIC, &to);
	good = good && rename(inner, other) != 0 && errno == ENOENT;
	snprintf(other, sizeof(other), "%s/moved", folder);
	TEST_CHECK("unlink", "leaves a folder alone (EISDIR), and rename moves one", good && rename(inner, other) == 0 &&
		count_names(other) == 0 && rmdir(other) == 0);
	printf("NOTE the refusal of a folder took %.1f ms\n", (double)(to.tv_sec - from.tv_sec) * 1e3 + (double)(to.tv_nsec - from.tv_nsec) / 1e6);
	mkdir(inner, 0777);
	errno = 0;
	good = rename(inner, name) != 0 && errno == ENOTDIR && holds(name, "newest") && count_names(inner) == 0;
	TEST_CHECK("rename", "of a folder to a file's name fails (ENOTDIR) and leaves both", good);
	rmdir(inner);
	unlink(name);
	rmdir(name);
	TEST_CHECK("rename", "replaces two open files of a folder one after the other", replace_two_open_files(folder));
}

/* what the threads below work on, the first fault and the counts */
static char g_shared[1100], g_temporary[1100];
static volatile int g_race_over;
static struct { const char *what; int error; } g_race_fault;
enum { RACE_FILE_BYTES = 4096 };
enum look_method { LOOK_OPEN, LOOK_FOPEN, LOOK_STAT, LOOK_COUNT };
static int g_race_faults, g_race_found[LOOK_COUNT], g_folders_made;

static void race_fault(const char *what)
{
	int e = errno;
	pthread_mutex_lock(&g_guard);
	if (g_race_faults++ == 0)
	{
		g_race_fault.what = what;
		g_race_fault.error = e;
	}
	pthread_mutex_unlock(&g_guard);
}

/* one look at the shared name: by open, by fopen or by stat. A read gives
   4,096 bytes, all the same. With gone_is_good the file may still be
   growing or the name may have no file (ENOENT, and nothing else) */
static void look_once(enum look_method way, int gone_is_good)
{
	char bytes[RACE_FILE_BYTES];
	struct stat status;
	int got = -1, i;
	if (way == LOOK_STAT)
	{
		if (stat(g_shared, &status) == 0)
		{
			if (!gone_is_good && !S_ISREG(status.st_mode))
				race_fault("a file of another size");
			g_race_found[way]++;
		}
		else if (!gone_is_good || errno != ENOENT)
			race_fault("stat");
		return;
	}
	if (way == LOOK_FOPEN)
	{
		FILE *stream = fopen(g_shared, "rb");
		if (stream)
		{
			got = (int)fread(bytes, 1, sizeof(bytes), stream);
			fclose(stream);
		}
	}
	else
	{
		int fd = open(g_shared, O_RDONLY | O_CLOEXEC);
		if (fd >= 0)
		{
			got = (int)read(fd, bytes, sizeof(bytes));
			close(fd);
		}
	}
	if (got < 0)
	{
		if (!gone_is_good || errno != ENOENT)
			race_fault(way == LOOK_FOPEN ? "fopen" : "open");
		return;
	}
	/* a file being made may not have its bytes yet */
	if (got != RACE_FILE_BYTES && !gone_is_good)
		race_fault("a file of another size");
	for (i = 1; i < got; i++)
		if (bytes[i] != bytes[0])
		{
			race_fault("two files' bytes");
			break;
		}
	g_race_found[way]++;
}

static void *look_at_a_replaced_name(void *argument)
{
	while (!g_race_over)
		look_once(*(enum look_method *)argument, 0);
	return NULL;
}

static void *look_at_a_deleted_name(void *argument)
{
	while (!g_race_over)
		look_once(*(enum look_method *)argument, 1);
	return NULL;
}

/* a file of 4,096 bytes of one letter at a name that has none */
static int make_whole(const char *path, int letter)
{
	char bytes[RACE_FILE_BYTES];
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666), good;
	if (fd < 0)
		return 0;
	memset(bytes, letter, sizeof(bytes));
	good = write(fd, bytes, sizeof(bytes)) == (ssize_t)sizeof(bytes);
	return close(fd) == 0 && good;
}

static void race(const char *call, const char *what, void *(*looker)(void *), int rounds)
{
	static enum look_method ways[LOOK_COUNT] = {LOOK_OPEN, LOOK_FOPEN, LOOK_STAT};
	char text[200];
	pthread_t threads[LOOK_COUNT];
	int i, started = 0, made = 0;
	memset(g_race_found, 0, sizeof(g_race_found));
	g_race_faults = g_race_over = 0;
	if (looker == look_at_a_replaced_name)
		make_whole(g_shared, 'a');
	for (i = 0; i < LOOK_COUNT; i++)
		if (pthread_create(&threads[started], NULL, looker, &ways[i]) == 0)
			started++;
	for (i = 0; i < rounds; i++)
	{
		if (looker == look_at_a_replaced_name)
		{
			if (!make_whole(g_temporary, 'b' + i % 20))
				race_fault("the new file's making");
			else if (rename(g_temporary, g_shared) != 0)
				race_fault("rename");
			else
				made++;
		}
		else if (!make_whole(g_shared, 'b' + i % 20))
			race_fault("a new file of the name just deleted");
		else if (unlink(g_shared) != 0)
			race_fault("unlink");
		else
			made++;
	}
	g_race_over = 1;
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	unlink(g_shared);
	unlink(g_temporary);
	snprintf(text, sizeof(text), "%s (%d rounds)%s%s", what, rounds, g_race_faults ? "; first: " : "",
		g_race_faults ? g_race_fault.what : "");
	TEST_CHECK(call, text, started == LOOK_COUNT && made == rounds && g_race_faults == 0);
	printf("NOTE %s: %d of %d rounds, the name found %d, %d and %d times by open, fopen and stat; %d faults (errno %d)\n",
		call, made, rounds, g_race_found[LOOK_OPEN], g_race_found[LOOK_FOPEN], g_race_found[LOOK_STAT],
		g_race_faults, g_race_faults ? g_race_fault.error : 0);
}

/* each round two threads try to take one file's name away at once */
static int g_round, g_round_left, g_taken_away;
static pthread_cond_t g_round_changed = PTHREAD_COND_INITIALIZER;
enum { DELETE_ROUNDS = 150 };

static void *delete_each_round(void *argument)
{
	int round;
	for (round = 1; round <= DELETE_ROUNDS; round++)
	{
		int done;
		pthread_mutex_lock(&g_guard);
		while (g_round < round)
			pthread_cond_wait(&g_round_changed, &g_guard);
		pthread_mutex_unlock(&g_guard);
		done = unlink(g_shared) == 0;
		if (!done && errno != ENOENT)
			race_fault("unlink");
		pthread_mutex_lock(&g_guard);
		g_taken_away += done;
		g_round_left--;
		pthread_cond_broadcast(&g_round_changed);
		pthread_mutex_unlock(&g_guard);
	}
	return argument;
}

/* four threads make and remove one folder; each either makes it or finds it
   there, and the one that made it removes it */
static void *make_and_remove(void *argument)
{
	int i;
	for (i = 0; i < 60; i++)
	{
		if (mkdir(g_shared, 0777) == 0)
		{
			__atomic_add_fetch(&g_folders_made, 1, __ATOMIC_RELAXED);
			if (rmdir(g_shared) != 0)
				race_fault("rmdir");
		}
		else if (errno != EEXIST)
			race_fault("mkdir");
	}
	return argument;
}

/* Runs COUNT threads at once, eight at most, the first, the third and so on with ROUTINE and the others with OTHER, and waits
   until all have ended. Returns how many could be started. */
static int run_threads(int count, void *(*routine)(void *), void *(*other)(void *))
{
	pthread_t threads[8];
	int i, started = 0;
	for (i = 0; i < count; i++)
		if (pthread_create(&threads[started], NULL, i % 2 ? other : routine, NULL) == 0)
			started++;
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	return started;
}

static void test_names_from_threads(const char *folder)
{
	pthread_t threads[2];
	struct stat status;
	int i, started = 0;
	snprintf(g_shared, sizeof(g_shared), "%s/shared.bin", folder);
	snprintf(g_temporary, sizeof(g_temporary), "%s/temporary.bin", folder);
	race("rename", "over a name three threads look at: each finds a whole file every time", look_at_a_replaced_name, 200);
	race("unlink", "of a name three threads look at: each finds a file or none, and the name is free for the next",
		look_at_a_deleted_name, 200);
	g_race_faults = g_round = g_taken_away = 0;
	for (i = 0; i < 2; i++)
		if (pthread_create(&threads[started], NULL, delete_each_round, NULL) == 0)
			started++;
	for (i = 1; started == 2 && i <= DELETE_ROUNDS; i++)
	{
		if (!make_whole(g_shared, 'x'))
			race_fault("the file's making");
		pthread_mutex_lock(&g_guard);
		g_round = i;
		g_round_left = 2;
		pthread_cond_broadcast(&g_round_changed);
		while (g_round_left > 0)
			pthread_cond_wait(&g_round_changed, &g_guard);
		pthread_mutex_unlock(&g_guard);
	}
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	TEST_CHECK("unlink", "of one file by two threads at once: one takes the name, the other finds none (150 times)",
		started == 2 && g_race_faults == 0 && g_taken_away == DELETE_ROUNDS && stat(g_shared, &status) != 0);
	if (g_race_faults || g_taken_away != DELETE_ROUNDS)
		printf("NOTE %d names taken, %d faults, the first %s (errno %d)\n", g_taken_away, g_race_faults,
			g_race_faults ? g_race_fault.what : "none", g_race_faults ? g_race_fault.error : 0);
	g_race_faults = g_folders_made = 0;
	started = run_threads(4, make_and_remove, make_and_remove);
	TEST_CHECK("mkdir", "of one folder by four threads: made or there already, and removed by its maker",
		started == 4 && g_race_faults == 0 && g_folders_made > 0 && stat(g_shared, &status) != 0);
	if (g_race_faults)
		printf("NOTE %d faults, the first %s (errno %d)\n", g_race_faults, g_race_fault.what, g_race_fault.error);
}

/* ---- mutexes, conditions, a first call and threads, from many threads ---- */

enum { ITEMS_EACH = 1500 };
static pthread_cond_t g_items_changed = PTHREAD_COND_INITIALIZER;
static int g_items, g_items_taken, g_items_late;
static pthread_once_t g_first_call = PTHREAD_ONCE_INIT;
static volatile int g_first_calls;
static int g_first_seen, g_threads_run;

/* the time so many seconds from now on the real-time clock */
static struct timespec seconds_from_now(int seconds)
{
	struct timespec when;
	clock_gettime(CLOCK_REALTIME, &when);
	when.tv_sec += seconds;
	return when;
}

/* Add one item at a time and signal once per item. Alternate between
   signaling before and after releasing the mutex. Half the threads
   add items and half take them. The 60-second limit gives the test
   time to receive a signal and lets it finish if a signal is lost. */
static void *put_items(void *argument)
{
	int i;
	for (i = 0; i < ITEMS_EACH; i++)
	{
		struct timespec limit = seconds_from_now(60);
		if (i % 3 == 0 ? pthread_mutex_timedlock(&g_guard, &limit) : pthread_mutex_lock(&g_guard))
		{
			__atomic_add_fetch(&g_items_late, 1, __ATOMIC_RELAXED);
			continue;
		}
		g_items++;
		if (i % 2)
			pthread_cond_signal(&g_items_changed);
		pthread_mutex_unlock(&g_guard);
		if (!(i % 2))
			pthread_cond_signal(&g_items_changed);
	}
	return argument;
}

static void *take_items(void *argument)
{
	int i;
	for (i = 0; i < ITEMS_EACH; i++)
	{
		struct timespec limit = seconds_from_now(60);
		int result = 0;
		pthread_mutex_lock(&g_guard);
		while (g_items == 0 && result == 0)
			result = pthread_cond_timedwait(&g_items_changed, &g_guard, &limit);
		if (g_items > 0)
		{
			g_items--;
			g_items_taken++;
		}
		else
			g_items_late++;
		pthread_mutex_unlock(&g_guard);
	}
	return argument;
}

/* Count how many times pthread_once runs this routine. Sleep first
   so other threads have time to call pthread_once while it runs. */
static void first_call(void)
{
	struct timespec moment = {0, 20 * 1000000L};
	nanosleep(&moment, NULL);
	g_first_calls++;
}

static void *call_first(void *argument)
{
	pthread_once(&g_first_call, first_call);
	if (g_first_calls == 1)
		__atomic_add_fetch(&g_first_seen, 1, __ATOMIC_RELAXED);
	return argument;
}

static void *run_and_end(void *argument)
{
	__atomic_add_fetch(&g_threads_run, 1, __ATOMIC_RELAXED);
	return argument;
}

static void test_items_of_eight_threads(void)
{
	const int started = run_threads(8, put_items, take_items);
	TEST_CHECK("pthread_cond_timedwait", "no signal is lost: four threads take what four put (6000 items)",
		started == 8 && g_items == 0 && g_items_taken == 4 * ITEMS_EACH && g_items_late == 0);
}

static void test_first_call_of_eight_threads(void)
{
	const int started = run_threads(8, call_first, call_first);
	TEST_CHECK("pthread_once", "of eight threads at once: one runs the routine, and all return after it",
		started == 8 && g_first_calls == 1 && g_first_seen == 8);
}

static void test_joined_and_detached_threads(void)
{
	static pthread_t threads[200];
	int i, joined = 0, detached = 0;
	for (i = 0; i < 200; i++)
	{
		void *result = NULL;
		if (pthread_create(&threads[i], NULL, run_and_end, &threads[i]) != 0)
			continue;
		if (i % 2)
			detached += pthread_detach(threads[i]) == 0;
		else
			joined += pthread_join(threads[i], &result) == 0 && result == (void *)&threads[i];
	}
	for (i = 0; i < 5000 && __atomic_load_n(&g_threads_run, __ATOMIC_RELAXED) < 200; i++)
	{
		struct timespec moment = {0, 1000000L};
		nanosleep(&moment, NULL);
	}
	TEST_CHECK("pthread_create", "200 threads one after another, every second one detached as it runs or ends",
		joined == 100 && detached == 100 && g_threads_run == 200);
}

/* A detached thread's clock, kept beyond its end: a look at it has to fail with EINVAL, also once another allocation has the
   memory that the thread's record had. */
static void test_clock_of_a_gone_thread(void)
{
	pthread_t thread;
	clockid_t clock = 0;
	struct timespec now, moment = {0, 1000000L};
	enum { THREAD_RECORD_WORDS = 7 };
	int *blocks[200];
	int i, have, failed, word;
	pthread_mutex_lock(&g_clock_guard);
	g_idle_read = 0;
	pthread_mutex_unlock(&g_clock_guard);
	have = pthread_create(&thread, NULL, sleep_a_while, NULL) == 0 && pthread_getcpuclockid(thread, &clock) == 0;
	have = have && pthread_detach(thread) == 0 && clock_gettime(clock, &now) == 0;
	pthread_mutex_lock(&g_clock_guard);
	g_idle_read = 1;
	pthread_cond_broadcast(&g_clock_changed);
	pthread_mutex_unlock(&g_clock_guard);
	errno = 0;
	for (i = 0, failed = 0; have && i < 20000 && !(failed = clock_gettime(clock, &now) != 0); i++)
		nanosleep(&moment, NULL);
	TEST_CHECK("clock_gettime", "a detached thread's clock fails (EINVAL) once the thread is gone",
		have && failed && errno == EINVAL);
	/* Try to reuse the detached thread's memory. On 32-bit Windows,
	   port_thread_record in host_windows_threads.c takes seven
	   4-byte words. The clock ID encodes the record's address.
	   Fill every word with -2, the Windows handle for the calling
	   thread. A clock that still reads the freed record could then
	   return the calling thread's time instead of failing. */
	for (i = 0; i < 200; i++)
	{
		blocks[i] = malloc(THREAD_RECORD_WORDS * sizeof(*blocks[i]));
		if (blocks[i])
			for (word = 0; word < THREAD_RECORD_WORDS; word++)
				blocks[i][word] = -2;
	}
	errno = 0;
	failed = clock_gettime(clock, &now) != 0;
	TEST_CHECK("clock_gettime", "and goes on failing when its memory is used again", have && failed && errno == EINVAL);
	for (i = 0; i < 200; i++)
		free(blocks[i]);
	pthread_mutex_lock(&g_clock_guard);
	g_idle_read = 0; /* for the next thread that sleeps a while */
	pthread_mutex_unlock(&g_clock_guard);
}

/* a sleep is never shorter than asked */
static void test_sleeps(void)
{
	int i, shorter = 0;
	for (i = 0; i < 12; i++)
	{
		struct timespec from, to, wait = {0, (i % 4 * 3 + 2) * 1000000L};
		long long slept;
		clock_gettime(CLOCK_MONOTONIC, &from);
		nanosleep(&wait, NULL);
		clock_gettime(CLOCK_MONOTONIC, &to);
		slept = (to.tv_sec - from.tv_sec) * 1000000000LL + (to.tv_nsec - from.tv_nsec);
		shorter += slept < wait.tv_nsec;
	}
	TEST_CHECK("nanosleep", "never ends before its time (12 sleeps of 2 to 11 ms)", shorter == 0);
}

/* Set a deadline 60 ms ahead on the clock the wait uses. */
static struct timespec wait_deadline(clockid_t clock)
{
	struct timespec deadline;
	clock_gettime(clock, &deadline);
	deadline.tv_nsec += 60 * 1000000L;
	if (deadline.tv_nsec >= 1000000000L)
	{
		deadline.tv_sec++;
		deadline.tv_nsec -= 1000000000L;
	}
	return deadline;
}

/* Return true once the chosen clock reaches the deadline. */
static int is_past(clockid_t clock, const struct timespec *deadline)
{
	struct timespec now;
	clock_gettime(clock, &now);
	return now.tv_sec > deadline->tv_sec || (now.tv_sec == deadline->tv_sec && now.tv_nsec >= deadline->tv_nsec);
}

/* waits on a condition nobody signals until 60 ms from now: what the last
   wait gave, how many wakes came before it, and whether the time had come */
static void test_timed_wait(void)
{
	struct timespec deadline = wait_deadline(CLOCK_REALTIME);
	int result, early = 0, past;
	pthread_mutex_lock(&g_guard);
	while ((result = pthread_cond_timedwait(&g_ready, &g_guard, &deadline)) == 0 && early < 1000)
		early++;
	past = is_past(CLOCK_REALTIME, &deadline);
	pthread_mutex_unlock(&g_guard);
	TEST_CHECK("pthread_cond_timedwait", "says the time is up only when it is", result == ETIMEDOUT && past);
#ifdef PORT_STRICT_SYSTEM
	TEST_CHECK("pthread_cond_timedwait", "a wait the system ends early is a wake without a signal", early >= 1);
#endif
}

/* Try to lock the mutex the caller holds. Set the caller's integer
   to true if the attempt times out and the steady clock has reached
   the deadline. The steady and real-time clocks are far apart.
   A wait that confuses them ends at once or waits indefinitely. */
static void *lock_held(void *argument)
{
	struct timespec deadline = wait_deadline(CLOCK_MONOTONIC);
	int result = pthread_mutex_clocklock(&g_guard, CLOCK_MONOTONIC, &deadline);
	*(int *)argument = result == ETIMEDOUT && is_past(CLOCK_MONOTONIC, &deadline);
	if (result == 0)
		pthread_mutex_unlock(&g_guard);
	return NULL;
}

static void test_steady_waits(void)
{
	struct timespec deadline = wait_deadline(CLOCK_MONOTONIC);
	pthread_t thread;
	int result, wakes = 0, late = 0;
	pthread_mutex_lock(&g_guard);
	while ((result = pthread_cond_clockwait(&g_ready, &g_guard, CLOCK_MONOTONIC, &deadline)) == 0 && wakes < 1000)
		wakes++;
	TEST_CHECK("pthread_cond_clockwait", "waits by the steady clock", result == ETIMEDOUT && is_past(CLOCK_MONOTONIC, &deadline));
	pthread_create(&thread, NULL, lock_held, &late);
	pthread_join(thread, NULL);
	pthread_mutex_unlock(&g_guard);
	TEST_CHECK("pthread_mutex_clocklock", "waits by the steady clock for a mutex another thread has", late);
	deadline = wait_deadline(CLOCK_MONOTONIC);
	TEST_CHECK("pthread_mutex_clocklock", "takes a free one",
		pthread_mutex_clocklock(&g_guard, CLOCK_MONOTONIC, &deadline) == 0 && pthread_mutex_unlock(&g_guard) == 0);
}

#ifdef _WIN32
/* the form a path is given to the system in: narrow text of the result, or
   "" for a refusal */
static const char *wide_form(const char *path)
{
	static unsigned short wide[PORT_HOST_WIDE_SIZE];
	static char text[PORT_HOST_WIDE_SIZE];
	int i = 0;
	text[0] = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) == 0)
		do
			text[i] = (char)wide[i];
		while (wide[i++]);
	return text;
}

static void test_wide_names(void)
{
	enum { UTF_8 = 65001 };
	static const struct { const char *path, *form; } forms[] = {
		/* nothing special: as it is, with the system's own separator */
		{"C:/games/drives/d/maps", "C:\\games\\drives\\d\\maps"}, {"C:\\a b\\..\\c.txt", "C:\\a b\\..\\c.txt"},
		{"//server/share/a", "\\\\server\\share\\a"}, {"\\\\server\\share\\a&b (1) 5%\\maps", "\\\\server\\share\\a&b (1) 5%\\maps"},
		{"C:/", "C:\\"}, {"C:", "C:"}, {"", ""},
		{"C:/console/com10/com/auxiliary/nul_", "C:\\console\\com10\\com\\auxiliary\\nul_"}, {"C:/a/./../b", "C:\\a\\.\\..\\b"},
		/* a name alone may be the device itself */
		{"NUL", "NUL"}, {"nul", "nul"},
		/* a special name: the longer form, put in order */
		{"C:/x/aux/y.bin", "\\\\?\\C:\\x\\aux\\y.bin"}, {"c:\\x\\\\.\\y/../NUL.map", "\\\\?\\c:\\x\\NUL.map"},
		{"C:/../../con", "\\\\?\\C:\\con"}, {"C:/lpt9 .x", "\\\\?\\C:\\lpt9 .x"}, {"C:/dot./x/", "\\\\?\\C:\\dot.\\x"},
		{"C:/aux/..", "\\\\?\\C:\\"}, {"C:/end /x", "\\\\?\\C:\\end \\x"}, {"C:/ConOut$", "\\\\?\\C:\\ConOut$"},
		{"//server/share/a/../../../com1", "\\\\?\\UNC\\server\\share\\com1"},
		/* the longer form given already, by a program that starts this one */
		{"\\\\?\\C:\\aux\\x", "\\\\?\\C:\\aux\\x"}, {"\\\\?\\C:/games/drives/d/maps", "\\\\?\\C:\\games\\drives\\d\\maps"},
		{"//?/C:/games/maps", "\\\\?\\C:\\games\\maps"}};
	static char path[1200], want[1200];
	unsigned int (__stdcall *code_page)(void);
	size_t i, right = 0;
	for (i = 0; i < sizeof(forms) / sizeof(forms[0]); i++)
	{
		if (strcmp(wide_form(forms[i].path), forms[i].form) == 0)
			right++;
		else
			printf("NOTE port_host_wide_name(%s) gave %s, not %s\n", forms[i].path, wide_form(forms[i].path), forms[i].form);
	}
	TEST_CHECK("port_host_wide_name", "gives each path the form the system needs (23 paths)",
		right == sizeof(forms) / sizeof(forms[0]) && right == 23);
	/* the length: 239 characters go plain, 240 do not */
	memset(path, 'p', sizeof(path));
	memcpy(path, "C:\\", 3);
	path[239] = 0;
	right = strcmp(wide_form(path), path) == 0;
	path[239] = 'p';
	path[240] = 0;
	snprintf(want, sizeof(want), "\\\\?\\C:\\%s", path + 3);
	TEST_CHECK("port_host_wide_name", "a path of 239 characters goes plain, one of 240 in the longer form",
		right && strcmp(wide_form(path), want) == 0);
	/* the same on another PC's share, as a folder dropped from it is named */
	memset(path, 'p', sizeof(path));
	memcpy(path, "\\\\server\\share\\a&b\\", 19);
	path[239] = 0;
	right = strcmp(wide_form(path), path) == 0;
	path[239] = 'p';
	path[240] = 0;
	snprintf(want, sizeof(want), "\\\\?\\UNC\\%s", path + 2);
	TEST_CHECK("port_host_wide_name", "a path of 239 characters on a share goes plain, one of 240 in the longer form",
		right && strcmp(wide_form(path), want) == 0);
	/* a relative path with a folder in it is made whole from the current
	   one; one too long for the buffer is refused */
	snprintf(want, sizeof(want), "%s", wide_form("here/aux/x"));
	TEST_CHECK("port_host_wide_name", "a relative path with a special name is made whole",
		strncmp(want, "\\\\?\\", 4) == 0 && want[5] == ':' && strlen(want) > 18 &&
		strcmp(want + strlen(want) - 11, "\\here\\aux\\x") == 0);
	memset(path, 'p', sizeof(path));
	path[sizeof(path) - 1] = 0;
	errno = 0;
	TEST_CHECK("port_host_wide_name", "a path past its buffer is refused (ENAMETOOLONG)",
		wide_form(path)[0] == 0 && errno == ENAMETOOLONG);
	/* asked of the system by name: the start-up's manifest wants UTF-8 */
	code_page = (unsigned int (__stdcall *)(void))GetProcAddress(LoadLibraryA("kernel32.dll"), "GetACP");
	TEST_CHECK("getenv", "the program's code page is UTF-8, so its settings and paths keep every letter",
		code_page && code_page() == UTF_8);
}
#endif

/* test_tools.py writes "kept\n" and sets each modification time. The link names one.bin. */
enum { KEPT_ONE, KEPT_TWO, KEPT_OLD, KEPT_LINK, KEPT_COUNT };
static const struct kept_file
{
	const char *name;
	long long seconds;
	long units; /* 100 ns after the whole second */
} kept[KEPT_COUNT] = {
	[KEPT_ONE] = {"one.bin", 1766454400, 1234567},
	[KEPT_TWO] = {"two.bin", 1766454400, 9999999},
	[KEPT_OLD] = {"old.bin", 946684800, 1},
	[KEPT_LINK] = {"link.bin", 1766454400, 1234567}
};

/* Compare the size and write time at the precision Windows stores. */
static int matches_kept_file(const struct stat *status, const struct kept_file *expected)
{
	return status->st_mtim.tv_sec == expected->seconds && status->st_mtim.tv_nsec / 100 == expected->units &&
		status->st_size == sizeof("kept\n") - 1;
}

#ifdef PORT_STRICT_SYSTEM
/* Measure elapsed seconds for the strict system's timing checks.
   Multiplication and seconds_between's division round differently at
   the 0.3 s limit when a reading crosses a whole second. */
static double strict_seconds(struct timespec from, struct timespec to)
{
	return (double)(to.tv_sec - from.tv_sec) + (double)(to.tv_nsec - from.tv_nsec) * 1e-9;
}

/* seconds a line for the player takes */
static double say_seconds(void)
{
	struct timespec from, to;
	clock_gettime(CLOCK_MONOTONIC, &from);
	port_host_console_say("a line for the player\n");
	clock_gettime(CLOCK_MONOTONIC, &to);
	return strict_seconds(from, to);
}

/* seconds a message window's call takes */
static double message_seconds(const char *text, int seconds)
{
	struct timespec from, to;
	clock_gettime(CLOCK_MONOTONIC, &from);
	port_host_message(text, seconds);
	clock_gettime(CLOCK_MONOTONIC, &to);
	return strict_seconds(from, to);
}

/* Wait until at least COUNT message windows have opened, with up to
   1,000 sleeps of 5 ms. Return true only if exactly COUNT have opened. */
static int messages_are(int count)
{
	const struct timespec moment = {0, 5000000L};
	int i;
	for (i = 0; i < 1000 && port_strict_boxes < count; i++)
		nanosleep(&moment, NULL);
	return port_strict_boxes == count;
}

static void *close_message(void *message_count)
{
	const struct timespec moment = {0, 300000000L};
	messages_are(*(int *)message_count);
	nanosleep(&moment, NULL);
	port_strict_box_open = 0;
	return NULL;
}

/* message windows: one at a time, none for a program that ends at once,
   and the two ways to wait */
static void test_strict_message(void)
{
	static const unsigned short want[] = {'T', 'h', 'e', ' ', 'd', 'i', 's', 'k', ' ', 0xe9, ' ', 0x65e5, 0};
	const struct timespec moment = {0, 100000000L};
	pthread_t player;
	int third = 3;
	double took = message_seconds("The disk \xc3\xa9 \xe6\x97\xa5", 0);
	TEST_CHECK("port_host_message", "a game that goes on does not wait for the window", took < 0.3);
	nanosleep(&moment, NULL);
	TEST_CHECK("port_host_message", "and none is there yet, for a program that ends now", port_strict_boxes == 0);
	message_seconds("the second", 0);
	TEST_CHECK("port_host_message", "it comes a moment later, every letter of it", messages_are(1) &&
		memcmp(port_strict_box_text, want, sizeof(want)) == 0);
	nanosleep(&moment, NULL);
	TEST_CHECK("port_host_message", "a second one waits until the first is closed", port_strict_boxes == 1);
	port_strict_box_open = 0;
	TEST_CHECK("port_host_message", "and comes then", messages_are(2) && port_strict_box_text[4] == 's');
	port_strict_box_open = 0;
	pthread_create(&player, NULL, close_message, &third);
	took = message_seconds("the last word", 20);
	pthread_join(player, NULL);
	TEST_CHECK("port_host_message", "a program that ends waits until its window is closed", port_strict_boxes == 3 &&
		took >= 0.25 && took < 15);
	took = message_seconds("nobody is there", 1);
	TEST_CHECK("port_host_message", "but no longer than it was told to", port_strict_boxes == 4 && took >= 0.9 && took < 10);
	port_strict_box_open = 0;
	TEST_CHECK("port_host_message", "never two at once", port_strict_boxes_most == 1);
}

/* a line in the text window, with and without a selection of the player's
   there; the languages of a user's Windows; a Windows before 8 */
static void test_strict_player(void)
{
	struct timespec now;
	static const struct { int number; const char *letters; } windows[] = {
		{0x0409, "en"}, {0x0809, "en"}, {0x0411, "ja"}, {0x0407, "de"}, {0x0c07, "de"}, {0x040c, "fr"}, {0x0c0c, "fr"},
		{0x0c0a, "es"}, {0x080a, "es"}, {0x0410, "it"}, {0x0412, "ko"}, {0x0404, "zh"}, {0x0416, "pt"}, {0x0419, NULL},
		{0x0415, NULL}};
	const struct timespec moment = {0, 5000000L};
	double held;
	int i, good = 0, before;
	port_strict_window = 1;
	before = port_strict_lines;
	say_seconds();
	TEST_CHECK("port_host_console_say", "the line is in the text window when the call returns", port_strict_lines == before + 1);
	port_strict_selecting = 1;
	held = say_seconds();
	printf("NOTE port_host_console_say: %.2f s with a selection in the window\n", held);
	/* (the write itself would wait a minute for the player) */
	TEST_CHECK("port_host_console_say", "does not wait for a player who has a selection there",
		held >= 0.4 && port_strict_lines == before + 1);
	port_strict_selecting = 0;
	for (i = 0; i < 12000 && port_strict_lines != before + 2; i++)
		nanosleep(&moment, NULL);
	TEST_CHECK("port_host_console_say", "and the line comes when the selection is gone", port_strict_lines == before + 2);
	port_strict_window = 0;
	for (i = 0; i < (int)(sizeof(windows) / sizeof(windows[0])); i++)
	{
		const char *letters;
		port_strict_language = windows[i].number;
		letters = port_host_language();
		good += letters && windows[i].letters ? strcmp(letters, windows[i].letters) == 0 : letters == windows[i].letters;
	}
	port_strict_language = 0;
	TEST_CHECK("port_host_language", "the language of the user's Windows, whatever its country (15 of them)", good == 15);
	TEST_CHECK("clock_gettime", "a Windows before 8 lacks the exact clock's call and gets the older one", port_strict_lacked >= 1);
	port_strict_time = PORT_UNIX_EPOCH_UNITS - 1;
	clock_gettime(CLOCK_REALTIME, &now);
	port_strict_time = 0;
	TEST_CHECK("clock_gettime", "one tick before 1970", now.tv_sec == -1 && now.tv_nsec == 999999900);
}

/* another program holds the file for a moment, or for good; and a file
   system without the POSIX delete */
static void test_held_files(const char *root)
{
	static char path[1100], other[1100];
	struct stat status;
	struct timespec from, to;
	FILE *stream;
	int fd, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	snprintf(other, sizeof(other), "%s/held_other.bin", root);
	make_file(path, "abc");
	port_strict_hold = 2;
	fd = open(path, O_RDWR | O_CLOEXEC);
	TEST_CHECK("open", "tries again when another program holds the file for a moment", fd >= 0 && port_strict_hold == 0);
	if (fd >= 0)
		close(fd);
	port_strict_hold = 3;
	TEST_CHECK("rename", "tries again when another program holds the file for a moment",
		rename(path, other) == 0 && port_strict_hold == 0 && stat(other, &status) == 0);
	port_strict_hold = 5;
	TEST_CHECK("unlink", "tries again when another program holds the file for a moment",
		unlink(other) == 0 && port_strict_hold == 0 && stat(other, &status) != 0);
	mkdir(path, 0777);
	port_strict_hold = 2;
	TEST_CHECK("rmdir", "tries again when a file just deleted still has its name in the folder",
		rmdir(path) == 0 && port_strict_hold == 0 && stat(path, &status) != 0);
	make_file(path, "abc");
	port_strict_hold = 1000;
	clock_gettime(CLOCK_MONOTONIC, &from);
	errno = 0;
	good = unlink(path) != 0 && errno == EACCES;
	clock_gettime(CLOCK_MONOTONIC, &to);
	TEST_CHECK("unlink", "gives up on a file that stays held (EACCES, ten calls)", good && port_strict_hold == 990);
	printf("NOTE the give-up took %.0f ms\n", seconds_between(&from, &to) * 1000.0);
	port_strict_hold = 0;
	port_strict_old = 1;
	TEST_CHECK("unlink", "deletes a file where the file system has no POSIX delete", unlink(path) == 0 && stat(path, &status) != 0);
	good = make_file(path, "abc") && chmod(path, 0400) == 0;
	TEST_CHECK("unlink", "and a read-only one", good && unlink(path) == 0 && stat(path, &status) != 0);
	port_strict_old = 0;
	make_file(path, "abc");
	port_strict_hold = 3;
	stream = fopen(path, "rb");
	TEST_CHECK("fopen", "tries again when another program holds the file for a moment", stream && port_strict_hold == 0);
	if (stream)
		fclose(stream);
	port_strict_hold = 0;
	unlink(path);
}

/* Check that open retries when another program briefly maps the file.
   Windows refuses to shorten a mapped file. If the mapping persists,
   open and ftruncate must give up and leave the bytes intact. */
static void test_mapped_files(const char *root)
{
	static char path[1100];
	int fd, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	make_file(path, "abc");
	port_strict_mapped = 2;
	fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	TEST_CHECK("open", "empties a file that another program has mapped for a moment", fd >= 0 && port_strict_mapped == 0 &&
		lseek(fd, 0, SEEK_END) == 0);
	good = fd >= 0 && write(fd, "abcd", 4) == 4;
	port_strict_mapped = 1000;
	errno = 0;
	good = good && ftruncate(fd, 2) != 0 && errno == EACCES && port_strict_mapped == 995;
	TEST_CHECK("ftruncate", "gives up on one that stays mapped, as on a file another program holds (EACCES, five calls)", good);
	if (fd >= 0)
		close(fd);
	errno = 0;
	good = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666) < 0 && errno == EACCES;
	port_strict_mapped = 0;
	TEST_CHECK("open", "and so does an open that is to empty it, which leaves its bytes", good && holds(path, "abcd"));
	unlink(path);
}

/* a disk that fills up in the middle of a write, after a call that failed for another reason */
static void test_full_disk(const char *root)
{
	static char path[1100], back[16];
	struct stat status;
	int fd, good;
	snprintf(path, sizeof(path), "%s/none.bin", root);
	good = stat(path, &status) != 0;
	snprintf(path, sizeof(path), "%s/full.bin", root);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0666);
	port_strict_room = 5;
	TEST_CHECK("write", "gives the part that a disk took as it filled up", good && fd >= 0 && write(fd, "12345678", 8) == 5);
	errno = 0;
	TEST_CHECK("write", "and fails for want of room after it (ENOSPC)", write(fd, "678", 3) < 0 && errno == ENOSPC);
	errno = 0;
	TEST_CHECK("pwrite", "a full disk leaves the write error and the original position",
		pwrite(fd, "x", 1, 0) == -1 && errno == ENOSPC && lseek(fd, 0, SEEK_CUR) == 5);
	port_strict_room = -1;
	TEST_CHECK("write", "the rest goes behind that part once there is room", write(fd, "678", 3) == 3 &&
		pread(fd, back, sizeof(back), 0) == 8 && memcmp(back, "12345678", 8) == 0);
	close(fd);
	unlink(path);
}

/* a link, by the file it names */
static void test_links(const char *root)
{
	static char other[1100];
	struct stat status;
	int good;
	snprintf(other, sizeof(other), "%s/times/%s", root, kept[KEPT_TWO].name);
	port_strict_link = 1;
	good = stat(other, &status) == 0 && matches_kept_file(&status, &kept[KEPT_TWO]) && S_ISREG(status.st_mode);
	TEST_CHECK("stat", "gives a link the size and the time, to 100 ns, of the file it names", good);
	good = stat(root, &status) == 0 && S_ISDIR(status.st_mode);
	snprintf(other, sizeof(other), "%s/no_such_file.bin", root);
	TEST_CHECK("stat", "a link to a folder is a folder, and one to nothing fails (ENOENT)",
		good && stat(other, &status) != 0 && errno == ENOENT);
	good = lstat(root, &status) == 0 && !S_ISDIR(status.st_mode) && !S_ISREG(status.st_mode);
	TEST_CHECK("stat", "lstat gives the link's own entry, which is no folder", good);
	port_strict_link = 0;
}

/* Check available space on a network share and identify file systems
   that must write the added bytes when a file grows. FAT and FAT32
   require this. NTFS and exFAT can record the new length without it. */
static void test_disk_kinds(const char *root)
{
	struct statvfs disk;
	static char path[1100];
	int fd, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	make_file(path, "abc");
	fd = open(path, O_RDONLY | O_CLOEXEC);
	good = fd >= 0;
	TEST_CHECK("statvfs", "counts the room on a network share",
		statvfs("//203.0.113.1/share", &disk) == 0 && disk.f_bavail == 1024);
	port_strict_disk = "FAT32";
	good = good && port_host_disk_fills_room(fd);
	port_strict_disk = "FAT";
	good = good && port_host_disk_fills_room(fd);
	port_strict_disk = "exFAT";
	good = good && !port_host_disk_fills_room(fd);
	port_strict_disk = "NTFS";
	good = good && !port_host_disk_fills_room(fd);
	port_strict_disk = 0;
	TEST_CHECK("port_host_disk_fills_room", "FAT alone writes a longer length out", good && !port_host_disk_fills_room(-1));
	if (fd >= 0)
		close(fd);
	unlink(path);
}

/* a rename over an open file where the system knows no POSIX rename */
static void test_old_renames(const char *root)
{
	static char path[1100], other[1100];
	int fd = -1, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	snprintf(other, sizeof(other), "%s/held_other.bin", root);
	make_file(path, "abc");
	port_strict_old = 1;
	good = make_file(other, "new") && (fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0;
	port_strict_shared = 0;
	good = good && rename(other, path) == 0;
	TEST_CHECK("rename", "the first try takes the names lock", port_strict_shared > 0);
	good = good && holds(path, "new");
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "replaces an open file where the system has no POSIX rename", good && !is_listed(root, "held_other.bin"));
	/* and when its second step fails: the file at the new name stands aside
	   by then */
	good = make_file(other, "newer") && (fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0;
	port_strict_full = 1;
	errno = 0;
	good = good && rename(other, path) != 0 && errno == ENOSPC && port_strict_full == 0;
	port_strict_full = 0;
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "that fails half way there leaves both files as they were", good && holds(path, "new") &&
		holds(other, "newer"));
	/* Check that rename retries when another program holds the old file
	   as rename tries to put it back. The simulated hold skips the first
	   four attempts. The fourth fails because the disk is full. */
	fd = open(path, O_RDONLY | O_CLOEXEC);
	port_strict_full = port_strict_hold = 1;
	port_strict_let = 4;
	errno = 0;
	good = rename(other, path) != 0 && errno == ENOSPC && port_strict_full == 0 && port_strict_hold == 0;
	port_strict_full = port_strict_hold = port_strict_let = 0;
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "that fails half way tries again to put the old file back", good && holds(path, "new") &&
		holds(other, "newer"));
	port_strict_old = 0;
	unlink(other);
	unlink(path);
}

/* Check that a rename leaves no old file behind on a system without
   POSIX rename. Once the new file has the name, simulate another
   program holding the old file for two attempts to delete it. */
static void test_old_files_aside(const char *root)
{
	static char folder[1100], path[1100], other[1100];
	int fd = -1, good;
	snprintf(folder, sizeof(folder), "%s/asides", root);
	snprintf(path, sizeof(path), "%s/asides/held.bin", root);
	snprintf(other, sizeof(other), "%s/asides/held_other.bin", root);
	mkdir(folder, 0777);
	port_strict_old = 1;
	good = make_file(path, "old") && make_file(other, "new") && (fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0;
	port_strict_hold = 2;
	port_strict_let = 4;
	good = good && rename(other, path) == 0 && port_strict_hold == 0 && holds(path, "new");
	port_strict_hold = port_strict_let = 0;
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "leaves no old file behind when another program holds it for a moment",
		good && count_names(folder) == 1);
	unlink(path);
	TEST_CHECK("rename", "replaces two open files of a folder there too", replace_two_open_files(folder));
	TEST_CHECK("rename", "replaces an open file 300 times with the first 20 old ones still open",
		replace_with_old_ones_open(folder, 300) && count_names(folder) == 0);
	port_strict_old = 0;
	test_folder_lock(folder);
	port_strict_old = 1;
	empty_folder(folder);
	rmdir(folder);
	port_strict_old = 0;
}

/* Check that unlink restores the read-only attribute and leaves the
   file's contents intact when it gives up on a held file. */
static void test_marks_put_back(const char *root)
{
	static char path[1100];
	struct stat status;
	int good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	port_strict_old = 1;
	make_file(path, "new");
	chmod(path, 0400);
	port_strict_hold = 1000;
	good = unlink(path) != 0 && errno == EACCES;
	port_strict_hold = 0;
	TEST_CHECK("unlink", "gives a read-only file its mark back when it gives up", good && stat(path, &status) == 0 &&
		!(status.st_mode & 0200) && holds(path, "new"));
	port_strict_old = 0;
	unlink(path);
}

/* a name whose file is deleted and still open somewhere */
static void test_pending_names(const char *root)
{
	static char path[1100], other[1100];
	struct stat status;
	int fd, good, pending_before;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	snprintf(other, sizeof(other), "%s/held_other.bin", root);
	make_file(path, "abc");
	port_strict_pending = 1000;
	errno = 0;
	good = open(path, O_RDWR | O_CLOEXEC) < 0 && errno == ENOENT && stat(path, &status) != 0 && errno == ENOENT &&
		unlink(path) != 0 && errno == ENOENT && fopen(path, "rb") == NULL && errno == ENOENT && rename(path, other) != 0 &&
		errno == ENOENT;
	TEST_CHECK("open", "finds no file at a name on its way out, nor do stat, unlink, fopen and rename (ENOENT)", good);
	pending_before = port_strict_pending;
	errno = 0;
	fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
	TEST_CHECK("open", "gives up on a new file at a name that stays so (EACCES, five calls)", fd < 0 && errno == EACCES &&
		port_strict_pending == pending_before - 5);
	unlink(path);
	port_strict_pending = 0;
	unlink(path);
	port_strict_pending = 2;
	fd = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	good = fd >= 0 && port_strict_pending == 0;
	if (fd >= 0)
		close(fd);
	unlink(path);
	port_strict_pending = 2;
	good = good && mkdir(path, 0777) == 0 && port_strict_pending == 0 && rmdir(path) == 0;
	TEST_CHECK("open", "waits for a name on its way out to be free for a new file, and mkdir for a new folder", good);
	port_strict_pending = 1000;
	errno = 0;
	TEST_CHECK("mkdir", "says that a name that stays on its way out is taken (EEXIST)", mkdir(path, 0777) != 0 && errno == EEXIST);
	port_strict_pending = 0;
}

/* a drive that lists nothing, not even itself */
static void test_empty_folder(const char *root)
{
	static char other[1100];
	int good;
	port_strict_empty = 1;
	good = count_names(root) == 0;
	snprintf(other, sizeof(other), "%s/no_such_folder", root);
	errno = 0;
	good = good && count_names(other) == -1 && errno == ENOENT;
	port_strict_empty = 0;
	TEST_CHECK("opendir", "lists an empty drive as an empty folder, and fails for a folder that is not there", good);
}

/* a folder whose names the system does not give */
static void test_unlisted_folder(const char *root)
{
	int good;
	port_strict_unlisted = 5; /* access denied */
	errno = 0;
	good = opendir(root) == NULL && errno == EACCES;
	port_strict_unlisted = 0;
	TEST_CHECK("opendir", "says that a folder may not be read (EACCES)", good);
	port_strict_unlisted = 53; /* no such network path */
	errno = 0;
	good = opendir(root) == NULL && errno != 0 && errno != ENOENT;
	port_strict_unlisted = 0;
	TEST_CHECK("opendir", "does not call a folder missing whose server is silent", good);
}

static void test_strict_system(const char *root)
{
	test_held_files(root);
	test_mapped_files(root);
	test_full_disk(root);
	test_links(root);
	test_disk_kinds(root);
	test_old_renames(root);
	test_old_files_aside(root);
	test_marks_put_back(root);
	test_pending_names(root);
	test_empty_folder(root);
	test_unlisted_folder(root);
	TEST_CHECK("rename", "went by POSIX's rule where the system has it", port_strict_renames > 200);
	printf("NOTE %d renames by POSIX's rule\n", port_strict_renames);
	TEST_CHECK("port_host_wide_name", "no call gave the system a path in a form Windows refuses", port_strict_refused == 0);
	if (port_strict_refused)
		printf("NOTE %d paths refused\n", port_strict_refused);
}
#endif

#if defined(_WIN32) && !defined(PORT_STRICT_SYSTEM)
/* ---- the system's own message window, in a run of its own (test.py runs it
   on a desktop with no display) ---- */

#define MESSAGE_TEXT "The game's window could not be opened. (\xc3\xa9, \xe6\x97\xa5)"

static struct
{
	void *user;
	int found, button, text;
} g_message;

/* Count buttons and controls with the expected text ending, including
   both non-ASCII characters. test_strict_message checks a different
   message in full. */
static int __stdcall message_part(void *part, intptr_t unused)
{
	static const unsigned short last[] = {' ', '(', 0xe9, ',', ' ', 0x65e5, ')', 0};
	const int ending = (int)(sizeof(last) / sizeof(last[0])) - 1;
	typedef int (__stdcall *window_text_call)(void *window, unsigned short *text, int size);
	typedef int (__stdcall *window_class_call)(void *window, char *name, int size);
	unsigned short text[200];
	char name[40] = "";
	int length;
	window_text_call text_of = (window_text_call)GetProcAddress(g_message.user, "GetWindowTextW");
	window_class_call class_of = (window_class_call)GetProcAddress(g_message.user, "GetClassNameA");
	(void)unused;
	class_of(part, name, (int)sizeof(name));
	length = text_of(part, text, 200);
	g_message.button += strcmp(name, "Button") == 0;
	if (length > ending && memcmp(text + length - ending, last, sizeof(last)) == 0)
		g_message.text++;
	return 1;
}

/* the player: finds the window by its title, reads it and closes it */
static void *message_player(void *unused)
{
	const struct timespec moment = {0, 20000000L};
	typedef void *(__stdcall *find_window_call)(const char *kind, const char *title);
	typedef int (__stdcall *enum_children_call)(void *window, int (__stdcall *each)(void *, intptr_t), intptr_t value);
	typedef int (__stdcall *post_message_call)(void *window, unsigned int message, uintptr_t first, intptr_t second);
	void *window = NULL;
	int i;
	find_window_call find = (find_window_call)GetProcAddress(g_message.user, "FindWindowA");
	enum_children_call parts = (enum_children_call)GetProcAddress(g_message.user, "EnumChildWindows");
	post_message_call post = (post_message_call)GetProcAddress(g_message.user, "PostMessageA");
	(void)unused;
	for (i = 0; i < 1000 && !window; i++)
	{
		window = find(NULL, "Halo 2 (native port)");
		nanosleep(&moment, NULL);
	}
	if (!window)
		return NULL;
	g_message.found = 1;
	/* the parts are made with the window; a moment for the last of them */
	for (i = 0; i < 100 && !(g_message.text && g_message.button); i++)
	{
		g_message.text = g_message.button = 0;
		parts(window, message_part, 0);
		nanosleep(&moment, NULL);
	}
	post(window, 0x10 /* WM_CLOSE asks the window to close */, 0, 0);
	return NULL;
}

static int test_message(void)
{
	pthread_t player;
	struct timespec from, to;
	g_message.user = LoadLibraryA("user32.dll");
	pthread_create(&player, NULL, message_player, NULL);
	clock_gettime(CLOCK_MONOTONIC, &from);
	port_host_message(MESSAGE_TEXT, 60);
	clock_gettime(CLOCK_MONOTONIC, &to);
	pthread_join(player, NULL);
	TEST_CHECK("port_host_message", "the system's own window has the game's name as its title", g_message.found);
	TEST_CHECK("port_host_message", "one button, and every letter of the text", g_message.button == 1 && g_message.text == 1);
	TEST_CHECK("port_host_message", "the call returns when the player closes it", to.tv_sec - from.tv_sec < 50);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
	return test_failures ? 1 : 0;
}
#endif

static void test_math(void)
{
	TEST_CHECK("floorf", "rounds down", floorf(-g_halff) == -1.0f && floorf(g_twof + g_halff) == 2.0f);
	TEST_CHECK("fabsf", "drops the sign", fabsf(-g_twof) == 2.0f);
	{
		/* stored as floats before they are compared: an x87 register
		   holds more digits than a float */
		volatile float root = sqrtf(g_twof), nearest = (float)sqrt(2.0), four = sqrtf(g_twof * 8.0f);
		TEST_CHECK("sqrtf", "is the float nearest the root", root == nearest && four == 4.0f);
	}
	TEST_CHECK("lrintf", "rounds a tie to the even integer", lrintf(g_twof + g_halff) == 2 && lrintf(3.0f + g_halff) == 4 &&
		lrintf(-g_halff) == 0);
	TEST_CHECK("lrint", "rounds a tie to the even integer", lrint(g_two + g_half) == 2 && lrint(-g_two - g_half) == -2 &&
		lrint(g_two + 0.75) == 3);
	TEST_CHECK("exp2", "is 2 to the power", exp2(g_two * 5.0) == 1024.0 && exp2(-g_two / 2.0) == 0.5);
	TEST_CHECK("exp2f", "is 2 to the power", exp2f(g_twof * 5.0f) == 1024.0f && exp2f(-1.0f) == 0.5f);
	TEST_CHECK("log2f", "is the power of 2", log2f(g_twof * 4.0f) == 3.0f && log2f(g_halff) == -1.0f);
	TEST_CHECK("powf", "raises to a power", powf(g_twof, 10.0f) == 1024.0f &&
		fabsf(powf(g_twof, g_halff) - 1.41421356f) < 2e-7f);
	/* (2 written out: an optimising compiler makes exp2 of it, which one of
	   the two C libraries lacks, so the program would not link) */
	TEST_CHECK("powf", "raises a 2 that the compiler sees", powf(2.0f, g_twof * 5.0f) == 1024.0f);
	{
		/* within a float's last digit (the Windows forms go through
		   double); stored as floats first, as sqrtf's are */
		volatile float sixth = asinf(g_halff), less = asinf(-g_halff), quarter = asinf(-g_halff * g_twof),
			zero = asinf(g_zero), outside = asinf(g_twof);
		TEST_CHECK("asinf", "is the arc sine, an odd function",
			fabsf(sixth - 0.523598776f) <= 6e-8f && fabsf(quarter + 1.57079633f) <= 1.2e-7f && zero == 0.0f &&
			less == -sixth);
		TEST_CHECK("asinf", "is not a number outside -1 to 1", isnan(outside));
	}
	{
		volatile float thousand = log10f(g_twof * 500.0f), one = log10f(g_twof / 2.0f),
			tenth = log10f(g_halff / 5.0f), level = log10f(g_twof * 0.5f + 1.0f), nothing = log10f(g_zero);
		TEST_CHECK("log10f", "is the power of 10",
			fabsf(thousand - 3.0f) <= 2.4e-7f && one == 0.0f && fabsf(tenth + 1.0f) <= 1.2e-7f &&
			fabsf(level - 0.301029996f) <= 3e-8f);
		TEST_CHECK("log10f", "is minus infinity for 0", isinf(nothing) && nothing < 0.0f);
	}
	TEST_CHECK("fmin", "the smaller, and the number when the other is not one",
		fmin(g_two, g_half) == 0.5 && fmin(g_zero / g_zero, g_two) == 2.0 && fmin(g_two, g_zero / g_zero) == 2.0);
	TEST_CHECK("fmax", "the larger, and the number when the other is not one",
		fmax(g_two, g_half) == 2.0 && fmax(g_zero / g_zero, g_half) == 0.5 && fmax(g_half, g_zero / g_zero) == 0.5);
	TEST_CHECK("isfinite", "tells numbers from infinity and not-a-number",
		isfinite(g_two) && !isfinite(g_two / g_zero) && !isfinite(g_zero / g_zero) && !isfinite((double)INFINITY));
	TEST_CHECK("sin", "the C library's double functions", sin(g_zero) == 0.0 && cos(g_zero) == 1.0 && tan(g_zero) == 0.0 &&
		fabs(asin(g_two / 2.0) * 2.0 - 3.14159265358979) < 1e-12 && exp(g_zero) == 1.0 && pow(g_two, 10.0) == 1024.0 &&
		sqrt(g_two * 8.0) == 4.0 && fabs(-g_half) == 0.5);
}

static void test_standard_output(void)
{
	/* printf's own stream: the middle one of these three lines is made
	   with fputs, fprintf and fputc to stdout, and the three must come
	   out whole and in this order (test.py looks for them) */
	int put, printed, first_mark, second_mark;
	printf("STDOUT one: printf\n");
	put = fputs("STDOUT two: fputs, ", stdout);
	printed = fprintf(stdout, "fprintf %d, fputc", 2);
	first_mark = fputc('!', stdout);
	second_mark = fputc('\n', stdout);
	printf("STDOUT three: printf\n");
	TEST_CHECK("stdout", "fputs, fprintf and fputc to it give their results",
		put >= 0 && printed == 16 && first_mark == '!' && second_mark == '\n');
	TEST_CHECK("fflush", "empties the standard output", fflush(stdout) == 0);
}

static void test_float_environment(void)
{
	fenv_t saved;
	volatile double two_thirds;
	unsigned short narrow = 0x007f, restored = 0; /* x87 control word: 24-bit results, all exceptions masked */
	int kept;
	fegetenv(&saved);
	__asm__ volatile("fldcw %0" : : "m"(narrow));
	fesetenv(&saved);
	__asm__ volatile("fnstcw %0" : "=m"(restored));
	kept = restored != narrow;
	two_thirds = g_two / 3.0;
	TEST_CHECK("fesetenv", "puts back the environment fegetenv stored", kept && two_thirds > 0.66 && two_thirds < 0.67);
}

static void test_strings(void)
{
	static const char block[] = "name\0value\0";
	char text[16] = "abcdefgh";
	char words[] = " ,one,, two, ", rest[] = "a,b", *next, *word;
	word = strtok_r(words, " ,", &next);
	TEST_CHECK("strtok_r", "skips leading and repeated separators", word && !strcmp(word, "one") &&
		(word = strtok_r(NULL, " ,", &next)) && !strcmp(word, "two") && !strtok_r(NULL, " ,", &next));
	word = strtok_r(rest, "", &next);
	TEST_CHECK("strtok_r", "with no separators the whole string is one word",
		word && !strcmp(word, "a,b") && !strtok_r(NULL, "", &next));
	memmove(text + 2, text, 6);
	TEST_CHECK("memmove", "copies overlapping bytes", memcmp(text, "ababcdef", 8) == 0);
	TEST_CHECK("strstr", "finds a part, or NULL", strstr("gamepad library", "pad") != NULL &&
		strcmp(strstr("gamepad library", "pad"), "pad library") == 0 && strstr("gamepad", "x") == NULL);
	TEST_CHECK("strtol", "reads a signed number", strtol("-42z", NULL, 10) == -42 && strtol("0x10", NULL, 0) == 16);
	TEST_CHECK("memchr", "finds the first byte of a value, the zero byte too, or NULL",
		memchr(block, 0, sizeof(block)) == block + 4 && memchr(block, 'v', sizeof(block)) == block + 5 &&
		memchr(block, 'x', sizeof(block)) == NULL && memchr(block, 'v', 4) == NULL);
}

static void test_time(void)
{
	struct timespec now, until, after;
	time_t seconds = time(NULL);
	long long difference;
	clock_gettime(CLOCK_REALTIME, &now);
	difference = (long long)seconds - (long long)now.tv_sec;
	TEST_CHECK("time", "is the real-time clock's seconds", difference >= -2 && difference <= 2 && sizeof(time_t) == 8);
	until = wait_deadline(CLOCK_MONOTONIC);
	TEST_CHECK("clock_nanosleep", "returns 0", clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == 0);
	TEST_CHECK("clock_nanosleep", "sleeps until the time given", is_past(CLOCK_MONOTONIC, &until));
	clock_gettime(CLOCK_MONOTONIC, &now);
	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
	clock_gettime(CLOCK_MONOTONIC, &after);
	difference = (after.tv_sec - now.tv_sec) * 1000LL + (after.tv_nsec - now.tv_nsec) / 1000000;
	TEST_CHECK("clock_nanosleep", "returns at once for a time already past", difference < 40);
}

/* C99's rule for a print into a buffer: the whole length back, the text cut to the buffer and ended */
static void test_prints(void)
{
	char small[8];
	char *wide = (char *)malloc(3001);
	TEST_CHECK("snprintf", "prints a text that fits",
		snprintf(small, sizeof(small), "%d-%s", 42, "ab") == 5 && strcmp(small, "42-ab") == 0);
	TEST_CHECK("snprintf", "a text one shorter than the buffer fits",
		snprintf(small, sizeof(small), "%s", "abcdefg") == 7 && strcmp(small, "abcdefg") == 0);
	TEST_CHECK("snprintf", "cuts a longer text, ends it and gives its whole length",
		snprintf(small, sizeof(small), "%s", "0123456789") == 10 && strcmp(small, "0123456") == 0);
	TEST_CHECK("snprintf", "with size 0 writes nothing and gives the length", snprintf(NULL, 0, "%05d", 7) == 5);
	if (wide)
	{
		memset(wide, 'w', 3000);
		wide[3000] = 0;
	}
	TEST_CHECK("snprintf", "gives the whole length of a text of 3,000 characters",
		wide && snprintf(small, sizeof(small), "%s!", wide) == 3001 && strcmp(small, "wwwwwww") == 0);
	free(wide);
}

/* a text longer than any small buffer arrives whole */
static void test_long_text(const char *path)
{
	static char wide[3001];
	long length = -1;
	FILE *file;
	memset(wide, 'w', sizeof(wide) - 1);
	wide[sizeof(wide) - 1] = 0;
	file = fopen(path, "w");
	TEST_CHECK("fprintf", "writes a text of 3,000 characters whole", file && fprintf(file, "%s!", wide) == 3001);
	if (file)
		fclose(file);
	file = fopen(path, "r");
	if (file && fseek(file, 0, SEEK_END) == 0)
		length = ftell(file);
	TEST_CHECK("fprintf", "the file is as long as the text", length == 3001);
	if (file)
		fclose(file);
	remove(path);
}

/* bytes of every kind, as a sound file's samples are written; the value given back is the byte written */
static void test_bytes(const char *path)
{
	unsigned char bytes[8];
	size_t got = 0;
	int given;
	FILE *file;
	file = fopen(path, "wb");
	given = file ? fputc('a', file) : -2;
	TEST_CHECK("fputc", "writes a character to a file's stream and gives it back", given == 'a');
	given = file ? fputc(0xff, file) : -2;
	TEST_CHECK("fputc", "gives back 255 as 255, not as -1", given == 0xff);
	given = file ? fputc(0, file) : -2;
	TEST_CHECK("fputc", "writes a zero byte", given == 0);
	given = file ? fputc(0x141, file) : -2;
	TEST_CHECK("fputc", "writes the low byte of a larger value and gives that back", given == 0x41);
	if (file)
		fclose(file);
	file = fopen(path, "rb");
	if (file)
	{
		got = fread(bytes, 1, sizeof(bytes), file);
		fclose(file);
	}
	TEST_CHECK("fputc", "the file holds the four bytes", got == 4 && memcmp(bytes, "a\xff\0A", 4) == 0);
	remove(path);
}

static void test_standard_error(void)
{
	fputs("host_layer_test: a line for the standard error\n", stderr);
	TEST_CHECK("fputs", "writes to the standard error", 1);
	TEST_CHECK("fputc", "writes to the standard error and gives the character back",
		fputc('-', stderr) == '-' && fputc('\n', stderr) == '\n');
}

/* a file written, moved, and moved over another one */
static void test_moved_file(const char *first, const char *second)
{
	char line[64];
	FILE *file;

	file = fopen(first, "w");
	TEST_CHECK("fputs", "writes to a file's stream", file && fputs("line one\n", file) >= 0);
	TEST_CHECK("fprintf", "writes to a file's stream", file && fprintf(file, "value %d %s\n", 42, "text") == 14);
	if (file)
		fclose(file);
	TEST_CHECK("rename", "moves a file", rename(first, second) == 0);
	file = fopen(first, "r");
	TEST_CHECK("rename", "the old name is gone", file == NULL);
	if (file)
		fclose(file);
	file = fopen(second, "r");
	TEST_CHECK("fprintf", "the file holds both lines", file && fgets(line, sizeof(line), file) && strcmp(line, "line one\n") == 0 &&
		fgets(line, sizeof(line), file) && strcmp(line, "value 42 text\n") == 0);
	if (file)
		fclose(file);
	/* a rename over a file already there replaces it (POSIX's rule) */
	file = fopen(first, "w");
	if (file)
	{
		fputs("newer\n", file);
		fclose(file);
	}
	file = NULL;
	if (rename(second, first) == 0 && rename(first, second) == 0)
	{
		/* the file moved back holds what it held */
		file = fopen(second, "r");
	}
	TEST_CHECK("rename", "replaces a file already at the new name", file && fgets(line, sizeof(line), file) &&
		strcmp(line, "line one\n") == 0 && fopen(first, "r") == NULL);
	if (file)
		fclose(file);
}

/* a write at an offset leaves the file's position where it was */
static void test_write_at(const char *path)
{
	int fd = open(path, O_RDWR);
	char bytes[32];
	int moved = fd >= 0 && lseek(fd, 5, SEEK_SET) == 5;
	int wrote = fd >= 0 && pwrite(fd, "LINE", 4, 0) == 4;
	int stayed = fd >= 0 && lseek(fd, 0, SEEK_CUR) == 5;
	int got = fd >= 0 && lseek(fd, 0, SEEK_SET) == 0 && read(fd, bytes, 8) == 8 && memcmp(bytes, "LINE one", 8) == 0;
	TEST_CHECK("pwrite", "writes at the offset and leaves the file's position", moved && wrote && stayed && got);
	if (fd >= 0)
		close(fd);
}

/* Checks that pread reads at the given offset without moving the file's position,
   and gives only the bytes left at the end. port/runtime/log_limit.c reads the log this way. */
static void test_read_at(const char *path)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	char bytes[8] = {0};
	int moved = fd >= 0 && lseek(fd, 2, SEEK_SET) == 2;
	int got = fd >= 0 && pread(fd, bytes, 3, 5) == 3 && memcmp(bytes, "one", 3) == 0;
	int stayed = fd >= 0 && lseek(fd, 0, SEEK_CUR) == 2;
	/* the file's lines end as its text stream wrote them (CR LF
	   on Windows), so the end is found, not counted, and the last
	   bytes are compared with a plain read's */
	char tail[4] = {0};
	off_t length = fd >= 0 ? lseek(fd, 0, SEEK_END) : -1;
	int short_read = length > 3 && lseek(fd, length - 3, SEEK_SET) == length - 3 && read(fd, tail, 3) == 3 &&
		pread(fd, bytes, 8, length - 3) == 3 && memcmp(bytes, tail, 3) == 0 && tail[2] == '\n';
	int past_end = length > 0 && pread(fd, bytes, 8, length + 100) == 0;
	TEST_CHECK("O_NONBLOCK", "an open of a plain file with it succeeds", fd >= 0);
	TEST_CHECK("pread", "reads at the offset and leaves the file's position", moved && got && stayed);
	TEST_CHECK("pread", "gives fewer bytes at the file's end, 0 past it", short_read && past_end);
	errno = 0;
	TEST_CHECK("pread", "a negative offset fails without moving the position or blocking the next read",
		fd >= 0 && pread(fd, bytes, 1, -1) == -1 && errno != 0 && lseek(fd, 0, SEEK_CUR) == length &&
		pread(fd, bytes, 3, 5) == 3 && memcmp(bytes, "one", 3) == 0);
#ifdef _WIN32
	/* the disc's image is read so (port/runtime/disc_image.c) */
	int placed = fd >= 0 && port_host_read_at(fd, bytes, 3, 5) == 3 && memcmp(bytes, "one", 3) == 0 &&
		port_host_read_at(fd, bytes, 8, length - 3) == 3 && memcmp(bytes, tail, 3) == 0;
	TEST_CHECK("port_host_read_at", "reads at the offset, fewer bytes at the file's end and 0 past it",
		placed && port_host_read_at(fd, bytes, 8, length) == 0 && port_host_read_at(fd, bytes, 8, length + 100) == 0);
	errno = 0;
	TEST_CHECK("port_host_read_at", "a file that is not open fails with a reason",
		port_host_read_at(-1, bytes, 1, 0) == -1 && errno != 0);
#endif
	if (fd >= 0)
		close(fd);
}

static void test_file_kinds(const char *root, const char *second)
{
	struct stat file_status, folder_status;
	int file_ok = stat(second, &file_status) == 0, folder_ok = stat(root, &folder_status) == 0;
	TEST_CHECK("S_ISREG", "is true for a plain file and false for a folder",
		file_ok && folder_ok && S_ISREG(file_status.st_mode) && !S_ISREG(folder_status.st_mode) &&
		S_ISDIR(folder_status.st_mode));
}

/* a file's write time to 100 ns, where the Windows C library's own is a whole second. Both systems' programs must
   read the same units from the files in the times folder. A link has the time of the file it names */
static void test_file_times(const char *root)
{
	int i, fd, by_name = 0, by_handle = 0;
	for (i = 0; i < KEPT_COUNT; i++)
	{
		char path[1024];
		struct stat status;
		snprintf(path, sizeof(path), "%s/times/%s", root, kept[i].name);
		if (stat(path, &status) == 0 && matches_kept_file(&status, &kept[i]))
			by_name++;
		fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd >= 0 && fstat(fd, &status) == 0 && matches_kept_file(&status, &kept[i]))
			by_handle++;
		if (fd >= 0)
			close(fd);
	}
	TEST_CHECK("stat", "gives a file's write time to 100 ns, a link the time of its file (4 names)", by_name == KEPT_COUNT);
	TEST_CHECK("fstat", "gives an open file's write time to 100 ns (4 files)", by_handle == KEPT_COUNT);
}

static void test_files(const char *root)
{
	char first[1024], second[1024], folder[1024];
	snprintf(first, sizeof(first), "%s/host_layer_first.txt", root);
	snprintf(second, sizeof(second), "%s/host_layer_second.txt", root);
	test_long_text(first);
	test_bytes(first);
	test_moved_file(first, second);
	test_write_at(second);
	test_read_at(second);
	test_file_kinds(root, second);
	test_file_times(root);
	TEST_CHECK("remove", "deletes a file", remove(second) == 0 && fopen(second, "r") == NULL);
	TEST_CHECK("remove", "fails for a file that is not there", remove(second) != 0);
	test_names(root);
	test_open_files(root);
	/* these in a folder of their own, so what they leave shows */
	snprintf(folder, sizeof(folder), "%s/in_use", root);
	mkdir(folder, 0777);
	test_full_tables(folder);
	test_streams(folder);
	test_renames(folder);
	test_names_from_threads(folder);
	TEST_CHECK("rmdir", "nothing is left of all these in their folder", count_names(folder) == 0 && rmdir(folder) == 0);
}

static void test_mutex(void)
{
	pthread_t thread;
	void *result = NULL;
	int made;
	char mark[2];
	TEST_CHECK("pthread_mutex_trylock", "takes a free mutex", pthread_mutex_trylock(&g_again) == 0);
	TEST_CHECK("pthread_mutex_trylock", "its owner takes a recursive mutex again",
		pthread_mutex_trylock(&g_again) == 0 && pthread_mutex_unlock(&g_again) == 0);
	made = pthread_create(&thread, NULL, try_from_another_thread, mark) == 0;
	TEST_CHECK("pthread_join", "returns the routine's result when it has ended",
		made && pthread_join(thread, &result) == 0 && result == (void *)(mark + 1));
	TEST_CHECK("pthread_mutex_trylock", "is refused (EBUSY) while another thread holds the mutex", g_try_result == EBUSY);
	pthread_mutex_unlock(&g_again);
	made = pthread_create(&thread, NULL, try_from_another_thread, mark) == 0;
	TEST_CHECK("pthread_mutex_trylock", "and succeeds once it is free", made && pthread_join(thread, NULL) == 0 && g_try_result == 0);
}

#ifdef _WIN32
/* Check that the mutexes and conditions use the ID that each thread's
   own handle gives. The main thread and eight other threads must all
   have different IDs. Time both ways of getting the ID and a mutex
   lock and unlock pair.
   The host layer looks up GetCurrentThreadId by name. It reads the ID
   in user mode. GetThreadId asks the system for the ID of a handle.
   Under Wine that request goes to the Wine server. */
static void test_thread_ids(void)
{
	struct thread_ids ids[9];
	pthread_t threads[8];
	struct timespec from, to;
	double layer_seconds, handle_seconds, lock_seconds;
	volatile unsigned long sink = 0;
	int i, j, same = 1, distinct = 1, started = 0;
	TEST_CHECK("port_host_thread_id", "comes from the system's current-thread-id call, looked up by name",
		port_host_thread_id_source() == 1);
	say_both_ids(&ids[0]);
	for (i = 0; i < 8; i++)
		if (pthread_create(&threads[i], NULL, say_both_ids, &ids[i + 1]) == 0)
			started++;
		else
			ids[i + 1].layer = ids[i + 1].handle = 0;
	for (i = 0; i < 8; i++)
		pthread_join(threads[i], NULL);
	for (i = 0; i < 9; i++)
	{
		same = same && ids[i].layer != 0 && ids[i].layer == ids[i].handle;
		for (j = 0; j < i; j++)
			distinct = distinct && ids[i].layer != ids[j].layer;
	}
	TEST_CHECK("port_host_thread_id", "is the id of the thread's own handle, on the main thread and 8 more, each its own",
		started == 8 && same && distinct);
	/* the time a call takes: the system's call reads memory, the
	   handle's id is a request; 100,000 of the first and 1,000 of
	   the second, and 100,000 lock and unlock pairs */
	clock_gettime(CLOCK_MONOTONIC, &from);
	for (i = 0; i < 100000; i++)
		sink += port_host_thread_id();
	clock_gettime(CLOCK_MONOTONIC, &to);
	layer_seconds = seconds_between(&from, &to);
	clock_gettime(CLOCK_MONOTONIC, &from);
	for (i = 0; i < 1000; i++)
		sink += GetThreadId(GetCurrentThread());
	clock_gettime(CLOCK_MONOTONIC, &to);
	handle_seconds = seconds_between(&from, &to);
	clock_gettime(CLOCK_MONOTONIC, &from);
	for (i = 0; i < 100000; i++)
	{
		pthread_mutex_lock(&g_guard);
		pthread_mutex_unlock(&g_guard);
	}
	clock_gettime(CLOCK_MONOTONIC, &to);
	lock_seconds = seconds_between(&from, &to);
	printf("NOTE port_host_thread_id: %.1f ns a call (100,000 calls); the handle's id %.1f us a call (1,000 calls); "
		"a mutex lock and unlock %.1f ns (100,000 pairs)\n", layer_seconds * 1e4, handle_seconds * 1e3,
		lock_seconds * 1e4);
	TEST_CHECK("port_host_thread_id", "asks the system nothing: 100,000 calls take under half a second",
		layer_seconds < 0.5);
}

/* pthread_join returns once the thread has ended, not only its routine (as glibc's join): 200 threads, each looked
   at at once after its join. A thread that has ended can no longer be opened by its id, or its handle is signalled */
static void test_joined_threads(void)
{
	pthread_t thread;
	int i, joined = 0, running = 0;
	for (i = 0; i < 200; i++)
	{
		unsigned long id = 0;
		void *handle;
		long long now = 0;
		if (pthread_create(&thread, NULL, say_its_id, &id) != 0 || pthread_join(thread, NULL) != 0)
			continue;
		joined++;
		handle = OpenThread(SYNCHRONIZE, 0, id);
		if (handle && NtWaitForSingleObject(handle, 0, &now) != 0)
			running++;
		if (handle)
			NtClose(handle);
	}
	printf("NOTE pthread_join: %d of %d joined threads still running when it returned\n", running, joined);
	TEST_CHECK("pthread_join", "returns once the thread itself has ended (200 threads)",
		joined == 200 && running == 0);
}
#endif

/* a condition from a static initializer, and a thread detached after its start */
static void test_condition(void)
{
	pthread_t thread;
	int made;
	pthread_mutex_lock(&g_guard);
	made = pthread_create(&thread, NULL, wake_the_waiter, NULL) == 0;
	TEST_CHECK("pthread_detach", "detaches a running thread", made && pthread_detach(thread) == 0);
	while (made && !g_stage)
		pthread_cond_wait(&g_ready, &g_guard);
	pthread_mutex_unlock(&g_guard);
	TEST_CHECK("pthread_cond_wait", "a statically initialized condition wakes its waiter", g_stage == 1);
}

static void test_system_numbers(void)
{
	long page = sysconf(_SC_PAGESIZE), processors = sysconf(_SC_NPROCESSORS_ONLN), other;
	const char *count = getenv("NUMBER_OF_PROCESSORS");
	errno = 0;
	other = sysconf(12345);
	TEST_CHECK("sysconf", "the page is 4096 bytes", page == 4096);
	TEST_CHECK("sysconf", "the processors online: one at least, and not the page's 4096",
		processors >= 1 && processors < 4096);
	printf("NOTE sysconf: %ld processors online\n", processors);
	if (count && *count)
		TEST_CHECK("sysconf", "the processors as the system's environment counts them",
			processors == strtol(count, NULL, 10));
	TEST_CHECK("sysconf", "-1 with errno EINVAL for a name it does not know", other == -1 && errno == EINVAL);
}

/* a thread's processor time: the calling thread's clock, and another thread's through pthread_getcpuclockid (the graphics
   device's drawing threads are detached at their start and their clocks read later) */
static void test_thread_clocks(void)
{
	pthread_t busy, idle;
	clockid_t busy_clock = 0, idle_clock = 0;
	int made_busy, made_idle, have_busy, have_idle;
	double start, worked, slept, before, after, used, own;
	struct timespec rest = {0, 300 * 1000000L};
	start = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
	worked = work_for(0.1);
	nanosleep(&rest, NULL);
	slept = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
	TEST_CHECK("clock_gettime", "the calling thread's processor time grows while it works (0.1 s)",
		start >= 0 && worked - start >= 0.1);
	TEST_CHECK("clock_gettime", "and by little while it sleeps (0.3 s)", slept >= worked && slept - worked < 0.1);
	made_busy = pthread_create(&busy, NULL, work_then_wait, NULL) == 0;
	made_idle = pthread_create(&idle, NULL, sleep_a_while, NULL) == 0;
	TEST_CHECK("pthread_detach", "detaches a thread whose clock is read later", made_busy && pthread_detach(busy) == 0);
	have_busy = made_busy && pthread_getcpuclockid(busy, &busy_clock) == 0;
	have_idle = made_idle && pthread_getcpuclockid(idle, &idle_clock) == 0;
	TEST_CHECK("pthread_getcpuclockid", "a clock for a running thread, detached or not", have_busy && have_idle);
	TEST_CHECK("pthread_getcpuclockid", "each thread's its own, not the calling thread's clock",
		have_busy && have_idle && busy_clock != idle_clock && busy_clock != CLOCK_THREAD_CPUTIME_ID &&
		idle_clock != CLOCK_THREAD_CPUTIME_ID);
	before = have_idle ? clock_seconds(idle_clock) : -1.0;
	pthread_mutex_lock(&g_clock_guard);
	while (made_busy && g_clock_stage < 1)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	own = g_clock_own;
	pthread_mutex_unlock(&g_clock_guard);
	used = have_busy ? clock_seconds(busy_clock) : -1.0;
	after = have_idle ? clock_seconds(idle_clock) : -1.0;
	printf("NOTE pthread_getcpuclockid: the busy thread's clock %.3f s (its own reading %.3f s), the sleeping "
		"thread's %.3f s to %.3f s\n", used, own, before, after);
	TEST_CHECK("clock_gettime", "a detached busy thread's clock, read from another: its work (0.2 s)",
		own >= 0.2 && used >= own);
	TEST_CHECK("clock_gettime", "a sleeping thread's clock grows by little", before >= 0 && after >= before &&
		after < 0.1);
	pthread_mutex_lock(&g_clock_guard);
	g_idle_read = 1;
	pthread_cond_broadcast(&g_clock_changed);
	pthread_mutex_unlock(&g_clock_guard);
	TEST_CHECK("pthread_join", "joins the thread whose clock was read", made_idle && pthread_join(idle, NULL) == 0);
	/* the busy thread let go; it ends on its own */
	pthread_mutex_lock(&g_clock_guard);
	g_clock_stage = made_busy ? 2 : 3;
	pthread_cond_broadcast(&g_clock_changed);
	while (g_clock_stage < 3)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	pthread_mutex_unlock(&g_clock_guard);
#ifdef _WIN32
	TEST_CHECK("pthread_getcpuclockid", "ESRCH for a thread made detached (no pthread_t)",
		pthread_getcpuclockid(0, &idle_clock) == ESRCH);
#endif
}

/* a library loaded at run time: the C library's own cos */
static void test_library(void)
{
#ifdef _WIN32
	const char *name = "msvcrt.dll";
#else
	const char *name = "libm.so.6";
#endif
	void *library = dlopen(name, RTLD_NOW | RTLD_LOCAL);
	double (*cosine)(double) = library ? (double (*)(double))dlsym(library, "cos") : NULL;
	TEST_CHECK("dlopen", "loads a library", library != NULL);
	TEST_CHECK("dlsym", "finds a call by name", cosine != NULL && cosine(g_zero) == 1.0);
	TEST_CHECK("dlsym", "NULL for a name the library lacks", library && dlsym(library, "port_no_such_call") == NULL);
	TEST_CHECK("dlclose", "returns 0", library && dlclose(library) == 0);
	TEST_CHECK("dlopen", "NULL for a library that is not there", dlopen("port_no_such_library.so", RTLD_NOW) == NULL);

	/* loaded twice: it stays until its second close */
	{
		void *once = dlopen(name, RTLD_NOW | RTLD_LOCAL), *twice = dlopen(name, RTLD_NOW | RTLD_LOCAL);
		int closed = once && dlclose(once) == 0;
		cosine = twice ? (double (*)(double))dlsym(twice, "cos") : NULL;
		TEST_CHECK("dlclose", "a library loaded twice stays until its second close",
			closed && cosine != NULL && cosine(g_zero) == 1.0 && dlclose(twice) == 0);
	}
}

/* a file that is there and is not a library */
static void test_no_library(const char *root)
{
	char path[1024];
	int written;
	FILE *file;
#ifdef _WIN32
	char *at;
	snprintf(path, sizeof(path), "%s/host_layer_not_a_library.dll", root);
	/* Windows's loader wants a path's own separators */
	for (at = path; *at; at++)
		if (*at == '/')
			*at = '\\';
#else
	snprintf(path, sizeof(path), "%s/host_layer_not_a_library.so", root);
#endif
	file = fopen(path, "wb");
	written = file && fputs("this file is not a library\n", file) >= 0;
	if (file)
		fclose(file);
	TEST_CHECK("dlopen", "NULL for a file that is not a library", written && dlopen(path, RTLD_NOW | RTLD_LOCAL) == NULL);
	remove(path);
}

#ifdef _WIN32
/* the test's own library, beside the program: a standard call by its plain name, and the error mode while it loaded */
static void test_own_library(void)
{
	enum { SEM_FAILCRITICALERRORS = 0x0001, SEM_NOOPENFILEERRORBOX = 0x8000 };
	const unsigned long no_error_windows = SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX;
	unsigned long original = 0, after;
	void *library;
	int (__stdcall *sum)(int, int);
	unsigned long *mode;
	SetThreadErrorMode(0, &original);
	library = dlopen("port_host_layer_library.dll", RTLD_NOW | RTLD_LOCAL);
	after = GetThreadErrorMode();
	SetThreadErrorMode(original, NULL);
	sum = library ? (int (__stdcall *)(int, int))dlsym(library, "port_library_sum") : NULL;
	mode = library ? (unsigned long *)dlsym(library, "port_library_mode") : NULL;
	TEST_CHECK("dlopen", "loads a library beside the program by its file name", library != NULL);
	TEST_CHECK("dlsym", "finds a standard call by its plain name, and the call works",
		sum != NULL && sum((int)g_two * 9 + 1, 23) == 42);
	TEST_CHECK("dlopen", "the loader's error windows are off while a library loads",
		mode != NULL && (*mode & no_error_windows) == no_error_windows);
	TEST_CHECK("dlopen", "and the thread's error mode is as before afterwards", after == 0);
	if (library)
		dlclose(library);
}

/* the wave loader (host_wave.h): the system's library, of which no device is opened, one that is not there, and the test's own
   with one call */
static void test_wave_calls(void)
{
	const struct port_wave_calls *system = port_host_wave_calls(NULL);
	const struct port_wave_calls *named = port_host_wave_calls("winmm.dll");
	const struct port_wave_calls *own = port_host_wave_calls("port_host_layer_library.dll");
	void *device = NULL;
	TEST_CHECK("port_host_wave_calls", "loads the system's library and finds its seven input and six output calls",
		system != NULL && system->input && system->output && system->in_open && system->in_add &&
		system->out_open && system->out_write && system->out_close);
	TEST_CHECK("port_host_wave_calls", "and the output's pause and restart",
		system != NULL && system->out_pause && system->out_restart);
	TEST_CHECK("port_host_wave_calls", "loads a library once: the same table for the system's name and NULL",
		system != NULL && named == system && port_host_wave_calls("") == system);
	TEST_CHECK("port_host_wave_calls", "NULL for a library that is not there",
		port_host_wave_calls("port_no_such_wave.dll") == NULL);
	TEST_CHECK("port_host_wave_calls", "a stand-in with one call: that call, the rest NULL, neither set whole",
		own != NULL && own != system && own->out_open && !own->out_write && !own->in_open && !own->input &&
		!own->output && !own->out_pause && !own->out_restart);
	TEST_CHECK("port_host_wave_calls", "and the call is the stand-in's",
		own != NULL && own->out_open && own->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, NULL, 0, 0, 0) == 7 &&
		device == (void *)0x1234);
}
#endif

int main(void)
{
	const char *root = getenv("HALO2_PORT_ROOT");
	static const struct timespec moment = {0, 50 * 1000000L};
#if defined(_WIN32) && !defined(PORT_STRICT_SYSTEM)
	if (getenv("HALO2_PORT_TEST_MODE") && strcmp(getenv("HALO2_PORT_TEST_MODE"), "message") == 0)
		return test_message();
#endif
	test_own_root();
	atexit(at_exit);
	if (strlen(root) > 900)
	{
		printf("FAIL rename HALO2_PORT_ROOT is too long for the names of this test\n");
		return 1;
	}
	test_math();
	test_standard_output();
	test_standard_error();
	test_float_environment();
	test_strings();
	test_time();
	test_prints();
	test_files(root);
#ifdef PORT_STRICT_SYSTEM
	test_strict_system(root);
	test_strict_player();
	test_strict_message();
#endif
#ifdef _WIN32
	test_wide_names();
#endif
#ifdef PORT_STRICT_SYSTEM
	port_strict_early = 1;
#endif
	test_timed_wait();
	test_steady_waits();
	test_sleeps();
#ifdef PORT_STRICT_SYSTEM
	port_strict_early = 0;
#endif
	test_mutex();
#ifdef _WIN32
	test_thread_ids();
	test_joined_threads();
#endif
	test_condition();
	test_items_of_eight_threads();
	test_first_call_of_eight_threads();
	test_joined_and_detached_threads();
	test_clock_of_a_gone_thread();
	test_system_numbers();
	test_thread_clocks();
	test_library();
	test_no_library(root);
#ifdef _WIN32
	test_own_library();
	test_wave_calls();
#endif
	/* the detached thread's last steps before the way out */
	nanosleep(&moment, NULL);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

#endif
