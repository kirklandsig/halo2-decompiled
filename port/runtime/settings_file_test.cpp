/* port/runtime/settings_file_test.cpp tests how settings.c reads and writes
   the player's file. output_checks.py asks for the cases and calls the
   checks on the output and the file left after each run.

   Each run prints the set values it checks and their sources. If the file
   moves the saves (HALO2_PORT_ROOT), the run also checks that
   HALO2_PORT_SETTINGS_FILE names the file, so that a program started by
   this one finds it.

   HALO2_PORT_TEST_MODE selects what happens next.
   - Unset or unrecognized modes leave the file alone.
   - start calls XMountSecondaryUtilityDrive to create or update the file.
   - start-again first starts this program once more, and the new program does
     the same as start. It gets the environment with the file's settings already
     in it, as the game does when the launcher on Windows starts it or when it
     restarts to get its memory ranges (port_start_again).
   - flush-refused and close-refused do the same as start, with a simulated
     error on flush or close.
   - rollback simulates failure both on flush and on the attempt to
     restore the file's original length. */

#include "test.h"
#include "test_root.h"
#include "host_settings.h"

extern "C" int __cdecl port_settings_from(const char *name);
extern "C" const char *__cdecl port_settings_file(void);

/* Simulate a disk that reports a failed write only at flush or close.
   Linux reports an I/O error (errno 5). On Windows, the C library reports
   a bad file descriptor (errno 9) for a Windows access denial (error 5). */
#ifdef __ELF__
#define HOST_SHORTEN(prefix) prefix##ftruncate64
#define HOST_FLUSH(prefix) prefix##fsync
#define HOST_CLOSE(prefix) prefix##close
extern "C" int *__cdecl __errno_location(void);
enum { HOST_IO_ERROR = 5 };
static void disk_error() { *__errno_location() = HOST_IO_ERROR; }
#else
#define HOST_SHORTEN(prefix) prefix##port_host_ftruncate
#define HOST_FLUSH(prefix) prefix##_commit
#define HOST_CLOSE(prefix) prefix##_close
extern "C" int *__cdecl _errno(void);
extern "C" unsigned long *__cdecl __doserrno(void);
enum { HOST_BAD_DESCRIPTOR = 9 };
static void disk_error()
{
	*_errno() = HOST_BAD_DESCRIPTOR;
	*__doserrno() = ERROR_ACCESS_DENIED;
}
#endif

static bool fail_flush, fail_close, fail_shorten;
/* Only the last file passed to flush can fail on close or truncation. */
static int flushed = -1;
extern "C" int __cdecl HOST_FLUSH(__real_)(int file);
extern "C" int __cdecl HOST_FLUSH(__wrap_)(int file)
{
	flushed = file;
	if (!fail_flush)
		return HOST_FLUSH(__real_)(file);
	disk_error();
	return -1;
}

extern "C" int __cdecl HOST_CLOSE(__real_)(int file);
extern "C" int __cdecl HOST_CLOSE(__wrap_)(int file)
{
	const int result = HOST_CLOSE(__real_)(file);
	if (!fail_close || file != flushed)
		return result;
	disk_error();
	return -1;
}

extern "C" int __cdecl HOST_SHORTEN(__real_)(int file, long long length);
extern "C" int __cdecl HOST_SHORTEN(__wrap_)(int file, long long length)
{
	if (!fail_shorten || file != flushed)
		return HOST_SHORTEN(__real_)(file, length);
	disk_error();
	return -1;
}

/* Check every name in the table and include drive N explicitly so the
   test can read it even when the table lists only other drive letters. */
#define GROUP(title, folders)
#define GROUP_VARIABLES(title, folders)
#define GROUP_OUTSIDE(title, folders)
#define ROW(words)
#define SETTING(name, takes, usual) name,
static const char *const g_names[] = {
#include "settings_table.h"
	"HALO2_PORT_DRIVE_N"};

/* where a value comes from (enum port_setting_from in runtime.h) */
enum { FROM_NOWHERE, FROM_START_FILE, FROM_FILE, FROM_ENVIRONMENT, FROM_COUNT };

static void say_values()
{
	static const char *const from[FROM_COUNT] = {"nowhere", "start file", "file", "environment"};
	for (unsigned long i = 0; i < sizeof(g_names) / sizeof(g_names[0]); i++)
	{
		const char *value = port_setting(g_names[i]);
		if (value)
			printf("VALUE %s=%s\nFROM %s %s\n", g_names[i], value,
				g_names[i], from[port_settings_from(g_names[i])]);
	}
}

/* Starts this program with these words. On Windows it starts PATH, waits for its end and returns its status, or -1 when it
   did not start. On Linux the new program takes the place of this process, so the function returns only when that fails. */
#ifdef __ELF__
extern "C" char **environ;
extern "C" int __cdecl execve(const char *path, char const *const *words, char **settings);
static int start_program(const char *, char const *const *words)
{
	return execve("/proc/self/exe", words, environ);
}
#else
extern "C" int __cdecl _spawnv(int mode, const char *path, char const *const *words);
static int start_program(const char *path, char const *const *words)
{
	enum { WAIT_FOR_IT = 0 };
	return _spawnv(WAIT_FOR_IT, path, words);
}
#endif

/* Run this program again with the current settings. Set PORT_TEST_SECOND_START
   so the new program does not start another copy. On Windows, run PATH and
   return its exit status. On Linux, the new program replaces this process.
   Return 127 if the program fails to start. */
static int run_again(const char *path)
{
	static char const *const words[] = {"settings_file_test", 0};
	setenv("PORT_TEST_SECOND_START", "1", 1);
	const int status = start_program(path, words);
	return status < 0 ? 127 : status;
}

int __cdecl main(int, char **words)
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	if (mode && test_same(mode, "start-again") && !getenv("PORT_TEST_SECOND_START"))
		return run_again(words[0]);
	say_values();
	TEST_CHECK("port_setting", "gives null for a name that is not set",
		!port_setting("HALO2_PORT_NO_SUCH_SETTING"));
	const char *place = getenv("HALO2_PORT_SETTINGS_FILE");
	TEST_CHECK("port_settings_load", "names the file in HALO2_PORT_SETTINGS_FILE if the file moves the saves",
		port_settings_from("HALO2_PORT_ROOT") != FROM_FILE || (place && test_same(place, port_settings_file())));
	fail_shorten = mode && test_same(mode, "rollback");
	fail_flush = fail_shorten || (mode && test_same(mode, "flush-refused"));
	fail_close = mode && test_same(mode, "close-refused");
	if (fail_flush || fail_close || (mode && (test_same(mode, "start") || test_same(mode, "start-again"))))
		XMountSecondaryUtilityDrive();
	printf("FILE %s\n", port_settings_file());
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
