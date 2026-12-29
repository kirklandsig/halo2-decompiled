/* port/runtime/saves_test_host.h: part of the test of the saves
   (saves_test.cpp): the host's calls that the runtime makes for a save, by
   their names on each system, and what else the test asks of the host. */

/* The flags of open that are the same on each system: O_RDONLY, O_WRONLY, the
   access mode mask (O_ACCMODE) and O_TRUNC. HOST_MAKE below is O_CREAT. */
enum { HOST_READ_ONLY = 0, HOST_WRITE_ONLY = 1, HOST_ACCESS_MASK = 3, HOST_EMPTY = 0x200 };
enum { HOST_ERROR_BIT = 0x20000000u, /* PORT_ERROR_HOST in runtime.h */
	/* errno's numbers, in this order: EPERM, EIO, EACCES, EINVAL, ENOSPC */
	HOST_NOT_ALLOWED = 1, HOST_FAILS = 5,
	HOST_REFUSED = 13, HOST_NO_CALL = 22, HOST_NO_ROOM = 28 };

/* Pass __wrap_ for the test's replacement or __real_ for the host call it wraps. */

#ifdef __ELF__
#define HOST_WRITE(prefix) prefix##write
#define HOST_FLUSH(prefix) prefix##fsync
#define HOST_RENAME(prefix) prefix##rename
#define HOST_UNLINK(prefix) prefix##unlink
#define HOST_OPEN(prefix) prefix##open64
#define HOST_CLOSE(prefix) prefix##close
#define HOST_CUT(prefix) prefix##ftruncate64
#define HOST_MAKE_FOLDER(prefix) prefix##mkdir
#define HOST_REMOVE_FOLDER(prefix) prefix##rmdir
#define HOST_DISK(prefix) prefix##statvfs64
#define HOST_LIST(prefix) prefix##opendir
#define HOST_NEXT_NAME(prefix) prefix##readdir64
#ifdef PORT_ARM64_32
#define HOST_STATUS(prefix) prefix##stat64
#define HOST_LINK_STATUS(prefix) prefix##lstat64
struct s_host_disk { unsigned long long block_size, unit, blocks, free_blocks, available, rest[11]; };
#define HOST_UTIME utime
#else
#define HOST_UTIME __utime64
#define HOST_STATUS(prefix) prefix##__stat64_time64
#define HOST_LINK_STATUS(prefix) prefix##__lstat64_time64
struct s_host_disk /* glibc's 32-bit statvfs64 */
{
	unsigned long block_size, unit;
	unsigned long long blocks, free_blocks, available, rest[8];
};
#endif
#define HOST_PLACE lseek64
extern "C" long long __cdecl lseek64(int file, long long offset, int origin);
extern "C" int __cdecl read(int file, void *bytes, unsigned int size);
#define HOST_READ read
enum { HOST_MAKE = 0x40, HOST_WRITE_ACCESS = 2, HOST_SIGKILL = 9 };
extern "C" int *__cdecl __errno_location(void);
extern "C" int __cdecl kill(int process, int signal);
extern "C" int __cdecl getpid(void);
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" int __cdecl symlink(const char *aim, const char *path);
extern "C" int __cdecl readlink(const char *path, char *aim, unsigned int size);
static void host_error(int e) { *__errno_location() = e; }
static void host_end() { kill(getpid(), HOST_SIGKILL); }
static bool host_there(const char *path) { return access(path, 0) == 0; }
#else
#define HOST_WRITE(prefix) prefix##_write
#define HOST_FLUSH(prefix) prefix##_commit
#define HOST_RENAME(prefix) prefix##port_host_rename
#define HOST_UNLINK(prefix) prefix##port_host_unlink
#define HOST_OPEN(prefix) prefix##port_host_open
#define HOST_CLOSE(prefix) prefix##_close
#define HOST_CUT(prefix) prefix##port_host_ftruncate
#define HOST_MAKE_FOLDER(prefix) prefix##port_host_mkdir
#define HOST_REMOVE_FOLDER(prefix) prefix##port_host_rmdir
#define HOST_DISK(prefix) prefix##port_host_statvfs
#define HOST_LIST(prefix) prefix##port_host_opendir
#define HOST_NEXT_NAME(prefix) prefix##port_host_readdir
#define HOST_STATUS(prefix) prefix##port_host_stat
#define HOST_LINK_STATUS(prefix) prefix##port_host_lstat
struct s_host_disk { unsigned long long available, blocks, free_blocks; unsigned long unit; }; /* host_windows.h */
#define HOST_UTIME _utime64
#define HOST_PLACE _lseeki64
extern "C" long long __cdecl _lseeki64(int file, long long offset, int origin);
extern "C" int __cdecl _read(int file, void *bytes, unsigned int size);
#define HOST_READ _read
enum { HOST_MAKE = 0x100, HOST_SHARE_WRITE = 2, HOST_FORCED_EXIT = 77 };
#define HOST_CURRENT_PROCESS ((void *)-1)
extern "C" int *__cdecl _errno(void);
extern "C" unsigned long *__cdecl __doserrno(void);
extern "C" __declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned int status);
extern "C" __declspec(dllimport) void *__stdcall CreateFileW(const unsigned short *path, unsigned long access,
	unsigned long share, void *security, unsigned long disposition, unsigned long flags, void *pattern);
extern "C" __declspec(dllimport) long __stdcall NtClose(void *handle);
extern "C" int __cdecl port_host_wide_name(const char *path, unsigned short *wide, int size);
extern "C" int __cdecl port_host_chmod(const char *path, unsigned int mode);
#define chmod port_host_chmod
static void host_error(int e)
{
	*_errno() = e;
	*__doserrno() = 0;
}
static void host_end() { TerminateProcess(HOST_CURRENT_PROCESS, HOST_FORCED_EXIT); }
static bool host_there(const char *path) { return _access(path, 0) == 0; }
#endif

enum { HOST_NEW_FILE = HOST_WRITE_ONLY | HOST_MAKE | HOST_EMPTY };

extern "C" int __cdecl HOST_UTIME(const char *path, const long long *times);

/* Give stale saves a fixed time well before any file created by the test. */
static const long long OLD_SAVE_TIME = 1000000000, EARLIER_SAVE_TIME = 900000000; /* 2001 and 1998 */

/* Set both the access and modification times to seconds since the Unix epoch. */
static void host_age(const char *path, long long seconds)
{
	const long long times[2] = {seconds, seconds};
	HOST_UTIME(path, times);
}
