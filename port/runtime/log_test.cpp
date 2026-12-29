/* port/runtime/log_test.cpp tests how port_log_watch (log_limit.c) limits
   the size of log.txt by cutting lines from the middle. Start at main
   for the writers and log_file_checks in output_checks.py for the checks
   on the resulting file.

   On Linux test.py directs standard error to the null device so the
   runtime uses log.txt. On Windows own_log opens the file as the program
   does at startup, allowing others to read it but not write it.

   HALO2_PORT_TEST_MODE selects the run.

   - long: numbered lines past the limit twice, each time until the log is
     short again. The sound's device goes in the first lines and comes back in
     the middle, which is taken out: the log has both in the end;
   - two: two threads that write at once, over several cuts;
   - whole: lines past 1 MB where no limit of 1 MB is set;
   - wrong: the same with a setting that is no number;
   - crash: the end by a fault while the middle is taken out (its line
     waits for that). The first lines have one on the sound that tells of
     neither a loss nor a return. The sound's device goes in the middle and
     stays away;
   - endless (Windows): the same with a cut that never ends: the line waits two
     seconds and is written all the same;
   - memory (Linux): the root may not be written to, so the lines stay in
     memory, which has the same limit; then it may, and they go to the log. */

#include "test.h"
#include "test_root.h"
#include "host_player.h"

extern "C" int __cdecl fflush(void *stream);

static bool mode_is(const char *mode)
{
	const char *now = getenv("HALO2_PORT_TEST_MODE");
	return now && test_same(now, mode);
}

/* 1 while the log is being cut off */
static volatile long g_cutting;
static void cut_slowly()
{
	g_cutting = 1;
	Sleep(mode_is("endless") ? 600000 : 150);
}

#ifdef __ELF__
extern "C" long __cdecl lseek(int file, long offset, int origin);
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" void *stderr;
extern "C" int __cdecl fputs(const char *text, void *stream);
static void own_log() {}
/* the runtime's call that cuts the log off (the linker's --wrap), made slow,
   so that what another thread does meanwhile shows */
extern "C" int __cdecl __real_ftruncate64(int file, long long size);
extern "C" int __cdecl __wrap_ftruncate64(int file, long long size)
{
	cut_slowly();
	const int result = __real_ftruncate64(file, size);
	g_cutting = 0;
	return result;
}
/* one write each, under the C library's lock, as the port's lines are */
static void put(const char *text) { fputs(text, stderr); }
static void open_root() { chmod(getenv("HALO2_PORT_ROOT"), 0755); }
/* where the next line goes, the log's length except during a cut */
static long length_now() { return lseek(2, 0, 1); }
#else
/* the same on Windows (lld-link's /wrap) */
extern "C" int __cdecl __real_port_host_ftruncate(int file, long long size);
extern "C" int __cdecl __wrap_port_host_ftruncate(int file, long long size)
{
	cut_slowly();
	const int result = __real_port_host_ftruncate(file, size);
	g_cutting = 0;
	return result;
}
extern "C" void __cdecl port_host_error_text(const char *text);
extern "C" int __cdecl _open_osfhandle(int handle, int flags);
extern "C" int __cdecl _dup2(int from, int to);
extern "C" __declspec(dllimport) void *__stdcall CreateFileW(const unsigned short *path, unsigned long access,
	unsigned long share, void *security, unsigned long disposition, unsigned long flags, void *other);
extern "C" __declspec(dllimport) int __stdcall GetFileInformationByHandle(void *file, unsigned long *words);
static void *g_log;
static void own_log()
{
	unsigned short path[600];
	const char *root = getenv("HALO2_PORT_ROOT");
	static const char name[] = "\\log.txt";
	int length = 0;
	for (; *root; root++)
		path[length++] = (unsigned char)(*root == '/' ? '\\' : *root);
	for (int i = 0; i < (int)sizeof(name); i++)
		path[length++] = (unsigned char)name[i];
	g_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	_dup2(_open_osfhandle((int)g_log, 0x4000 /* text, as the standard error is */), 2);
}
static void put(const char *text) { port_host_error_text(text); }
static void open_root() {}
/* the log's length. (_lseek(2, 0, 1) asks for the place and then sets it: in
   the middle of a cut that would be the old place again) */
static long length_now()
{
	/* BY_HANDLE_FILE_INFORMATION, as in host_windows_files.h. */
	enum { FILE_INFO_WORDS = 13, SIZE_LOW_WORD = 9 };
	unsigned long words[FILE_INFO_WORDS];
	words[SIZE_LOW_WORD] = 0;
	GetFileInformationByHandle(g_log, words);
	return (long)words[SIZE_LOW_WORD];
}
#endif

/* the limit of 1 MB these runs set: a log that ends right below it is not
   cut any more */
static const long LOG_LIMIT_BYTES = 1 << 20;

/* a line of the test, before any Windows newline conversion */
enum { LINE_BYTES = 100 };

/* Writes the lines with the numbers FROM to TO, both ends included.
   Each line starts with the writer's letter and seven digits. In two-thread
   mode each writer pauses after every 200th line. */
static void lines(char who, long from, long to)
{
	char text[LINE_BYTES + 1];
	for (long i = from; i <= to; i++)
	{
		long rest = i;
		text[0] = who;
		for (int at = 7; at > 0; at--, rest /= 10)
			text[at] = (char)('0' + rest % 10);
		for (int at = 8; at < LINE_BYTES - 1; at++)
			text[at] = at == 8 ? ' ' : (char)('a' + (at + i) % 26);
		text[LINE_BYTES - 1] = '\n';
		text[LINE_BYTES] = 0;
		put(text);
		if (mode_is("two") && i % 200 == 0)
			Sleep(20);
	}
}

/* the lines on the sound's device (port/sound/host_output.c) that the programs that read the log look for (log_words.h) */
static const char g_sound_goes[] = "sound: test output: no sound device now, silence until one opens\n",
	g_sound_comes[] = "sound: test output: a sound device opened, playing on it\n";

static bool short_again()
{
	for (int i = 0; i < 400 && length_now() > LOG_LIMIT_BYTES; i++)
		Sleep(50);
	return length_now() <= LOG_LIMIT_BYTES;
}

/* one of two threads that write at once. On a busy PC one may be done long
   before the other: they write their last lines together, or the first one's
   would be among those that are taken out */
static volatile long g_near_end, g_ended;

static DWORD WINAPI one_of_two(void *who)
{
	lines(*(const char *)who, 1, 29900);
	_InterlockedIncrement(&g_near_end);
	while (g_near_end < 2)
		Sleep(1);
	lines(*(const char *)who, 29901, 30000);
	_InterlockedIncrement(&g_ended);
	return 0;
}

/* Announce completion and fault during the cut. A normal cut may finish
   before we see g_cutting, so stop waiting if the log is short again. */
static void crash_during_cut(bool can_finish)
{
	printf("done ok\n");
	fflush(NULL);
	for (int i = 0; i < 5000 && !g_cutting && (!can_finish || length_now() > LOG_LIMIT_BYTES); i++)
		Sleep(1);
	*(volatile long *)8 = 1;
}

int main()
{
	test_own_root();
	own_log();
	XMountSecondaryUtilityDrive(); /* the game begins: this call starts port_log_watch (files.c, drives.c) */
	if (mode_is("endless"))
	{
		lines('a', 1, 11000);
		crash_during_cut(false);
	}
	else if (mode_is("two"))
	{
		CreateThread(NULL, 0, one_of_two, (void *)"b", 0, NULL);
		one_of_two((void *)"a");
		while (g_ended < 2)
			Sleep(10);
		TEST_CHECK("port_log_watch", "with two threads that write the log is short again within seconds", short_again());
	}
	else if (mode_is("whole") || mode_is("wrong"))
	{
		lines('a', 1, 20000);
		Sleep(2500); /* time for the watcher to look once a second if a limit is set */
		TEST_CHECK("port_log_watch", "nothing is taken out below the limit, or without one", length_now() >= 2000000);
	}
	else
	{
		const bool stays_away = mode_is("crash");
		lines('a', 1, 100);
		put(stays_away ? "sound: test output: 48000 Hz\n" : g_sound_goes);
		lines('a', 101, 10000);
		put(stays_away ? g_sound_goes : g_sound_comes);
		lines('a', 10001, 30000);
		TEST_CHECK("port_log_watch", "the log is short again within seconds", short_again());
		lines('a', 30001, 30010);
		/* twice their length, for a line that the runtime itself may add */
		TEST_CHECK("port_log_watch", "and the next lines come right after",
			length_now() <= LOG_LIMIT_BYTES + 2 * 10 * LINE_BYTES);
		lines('a', 30011, 60000);
		if (mode_is("crash"))
			crash_during_cut(true);
		TEST_CHECK("port_log_watch", "and once more", short_again());
		lines('a', 60001, 60010);
		if (mode_is("memory"))
		{
			open_root();
			port_host_player_say("port test: ", "the last line");
		}
	}
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
	return test_failures ? 1 : 0;
}
