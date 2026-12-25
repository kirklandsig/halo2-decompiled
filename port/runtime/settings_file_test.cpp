/* port/runtime/settings_file_test.cpp: the settings file (settings.c), as a
   program finds it at its start. test.py puts a file into the root before
   each run (settings_test.py has the files and what each has to give), and
   looks at what this program says and at the file it leaves.

   HALO2_PORT_TEST_MODE:
   - none: every setting that has a value is said, "VALUE NAME=value", and
     where it comes from;
   - start: the same, then the game's own start (its call for the utility
	 drive), which writes the file or adds to it
   - flush-refused, close-refused, rollback: the disk then refuses the flush,
	 the close, or both the flush and shortening the file again. */

#include "test.h"
#include "test_root.h"
#include "host_settings.h"

extern "C" int __cdecl port_settings_from(const char *name);
extern "C" const char *__cdecl port_settings_file(void);

/* A disk that reports a failed write only at flush or close. */
#ifdef __ELF__
#define HOST_SHORTEN(prefix) prefix##ftruncate64
#define HOST_FLUSH(prefix) prefix##fsync
#define HOST_CLOSE(prefix) prefix##close
extern "C" int *__cdecl __errno_location(void);
static void disk_error() { *__errno_location() = 5; }
#else
#define HOST_SHORTEN(prefix) prefix##port_host_ftruncate
#define HOST_FLUSH(prefix) prefix##_commit
#define HOST_CLOSE(prefix) prefix##_close
extern "C" int *__cdecl _errno(void);
extern "C" unsigned long *__cdecl __doserrno(void);
static void disk_error()
{
	*_errno() = 9;
	*__doserrno() = 5;
}
#endif

static bool fail_flush, fail_close, fail_shorten;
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

/* the table's names, by the table itself */
#define GROUP(title, folders)
#define GROUP_VARIABLES(title, folders)
#define GROUP_OUTSIDE(title, folders)
#define ROW(words)
#define SETTING(name, takes, usual) name,
static const char *const g_names[] = {
#include "settings_table.h"
	"HALO2_PORT_DRIVE_N"};

static void say_values()
{
	static const char *const from[] = {"nowhere", "start file", "file", "environment"};
	for (unsigned long i = 0; i < sizeof(g_names) / sizeof(g_names[0]); i++)
	{
		const char *value = port_setting(g_names[i]);
		if (value)
			printf("VALUE %s=%s\nFROM %s %s\n", g_names[i], value, g_names[i], from[port_settings_from(g_names[i])]);
	}
}

int __cdecl main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	say_values();
	TEST_CHECK("port_setting", "gives null for a name that is not set", !port_setting("HALO2_PORT_NO_SUCH_SETTING"));
	fail_shorten = mode && test_same(mode, "rollback");
	fail_flush = fail_shorten || (mode && test_same(mode, "flush-refused"));
	fail_close = mode && test_same(mode, "close-refused");
	if (fail_flush || fail_close || (mode && test_same(mode, "start")))
		XMountSecondaryUtilityDrive();
	printf("FILE %s\n", port_settings_file());
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
