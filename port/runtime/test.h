/* port/runtime/test.h: the checks and helpers shared by the runtime's test programs. The tests
   that use this header are compiled the way the game's objects are (Microsoft ABI, the platform
   layer's <xtl.h>), so the game's calls go through its own declarations
   and symbols. Each check prints one line, "PASS <call> <what>" or
   "FAIL <call> <what> (line <number>)", which port/runtime/test.py uses to report passing and failing calls.
   A test normally prints a last line that begins with "done ". On Linux,
   test.py reports an early stop if run_once sees no such line. The player
   and save tests check for themselves how each run ends. */
#ifndef PORT_RUNTIME_TEST_H
#define PORT_RUNTIME_TEST_H

#include <xtl.h>

extern "C" int __cdecl printf(const char *format, ...);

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

/* small string helpers, so a test needs no C library header */
static inline unsigned long test_length(const char *text)
{
	unsigned long length = 0;
	while (text[length])
		length++;
	return length;
}

static inline bool test_same(const char *a, const char *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return *a == *b;
}

static inline void test_fill(void *destination, int value, unsigned long size)
{
	unsigned char *bytes = (unsigned char *)destination;
	while (size--)
		*bytes++ = (unsigned char)value;
}

static inline void test_copy(char *destination, const char *source)
{
	while ((*destination++ = *source++) != 0)
		;
}

/* True when all count bytes have the given value. Reject a negative count. */
static inline bool test_bytes_equal(const char *bytes, long count, char value)
{
	for (long i = 0; i < count; i++)
		if (bytes[i] != value)
			return false;
	return count >= 0;
}

/* A host path under the test root, overwritten by the next call. */
static inline const char *test_host_path(const char *root, const char *relative)
{
	static char path[1024];
	test_copy(path, root);
	test_copy(path + test_length(path), "/");
	test_copy(path + test_length(path), relative);
	return path;
}

/* Return the 100 ns count stored in the two halves of a file time. */
static inline unsigned __int64 file_time_units(const FILETIME &time)
{
	return ((unsigned __int64)time.dwHighDateTime << 32) | time.dwLowDateTime;
}

/* The host's errno, read by checks and set by stand-ins. */
#ifdef __ELF__
extern "C" int *__cdecl __errno_location(void);
static inline int &host_errno() { return *__errno_location(); }
#else
extern "C" int *__cdecl _errno(void);
static inline int &host_errno() { return *_errno(); }
#endif

/* The platform header names only the seek methods the game uses. */
enum { FROM_CURRENT_POSITION = 1 };

/* Opens a console path with the game's own call. Passes zero for the sharing mode
   and NULL for the security attributes and template file. */
static inline HANDLE test_open(const char *path, DWORD access_mode, DWORD disposition, DWORD flags = FILE_ATTRIBUTE_NORMAL)
{
	return CreateFileA(path, access_mode, 0, NULL, disposition, flags, NULL);
}

/* On Linux, call test_few_files(true) to save the current open file limit
   and set it to 64 so the test can reach it. Call test_few_files(false)
   afterward to restore it. Resource 7 is the open file limit. The first
   word is the current limit and the second is the maximum allowed.
   On Windows this does nothing. The C library has a fixed number of slots. */
#ifdef __ELF__
#ifdef PORT_ARM64_32
typedef unsigned long long host_limit;
#else
typedef unsigned long host_limit;
#endif
extern "C" int __cdecl getrlimit(int which, host_limit *limits);
extern "C" int __cdecl setrlimit(int which, const host_limit *limits);
static inline void test_few_files(bool few)
{
	static host_limit before[2];
	host_limit limits[2];
	if (few)
		getrlimit(7, before);
	limits[0] = few ? 64 : before[0];
	limits[1] = before[1];
	setrlimit(7, limits);
}
#else
static inline void test_few_files(bool few) { (void)few; }
#endif

/* Set an environment variable. Linux (ELF) has POSIX's setenv. A Windows
   build (port/runtime/test.py --windows) uses the C library's _putenv,
   because msvcrt.dll has no setenv. There the overwrite argument is
   ignored, and NAME and VALUE together may have 1198 characters at most.
   An empty value removes the variable on Windows. On Linux it leaves an
   existing value alone if overwrite is zero. The runtime treats empty as unset. */
#ifdef __ELF__
extern "C" int __cdecl setenv(const char *name, const char *value, int overwrite);
#else
extern "C" int __cdecl _putenv(const char *setting);
static inline int setenv(const char *name, const char *value, int overwrite)
{
	static char setting[1200];
	(void)overwrite;
	test_copy(setting, name);
	test_copy(setting + test_length(setting), "=");
	test_copy(setting + test_length(setting), value);
	return _putenv(setting);
}
#endif

#endif
