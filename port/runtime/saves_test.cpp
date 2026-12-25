/* port/runtime/saves_test.cpp: a save on the disk, step by step (files.c,
   "a save's files"): what is there when a step fails, is refused for a
   moment or for good, or is the program's last one.

   The test makes the campaign's save and the player's profile with the
   game's own steps (signed_file_write_work and saved_game_file_write,
   saved_game_file_tasks.cpp). The linker's --wrap puts the functions below in place
   of the host's calls that the runtime makes, so that they can be counted,
   made to fail, or be where the program ends at once, as by a kill.
   HALO2_PORT_TEST_MODE says what is done; saves_test.py starts the program
   and reads its lines:

   - steps: the checks, one after another in one program;
   - cut: looks at the save there is, as the game does at its start, then
     makes the next one and ends at the host call HALO2_PORT_TEST_STEP;
     HALO2_PORT_TEST_HOST says what the system does: "plain", "refused" (no
     file takes the name of the one there: another program holds it),
     "server" (none ever does, and there is no call that flushes, as in some
     servers' folders), "full" (no room for a second file but what the
     runtime keeps for that) or "no room" (nor that);
     "first": the campaign has no save yet; "power" and "power names": the
     PC's power goes with the program (below, "the power"), and "first
     power" both;
   - rename: looks at the save there is, which must be the only one listed,
     then gives it another name with the game's own steps
     (saved_game_file_copy_update) and ends at the host call
     HALO2_PORT_TEST_STEP; with the host "filled" the disk is full from that
     call on instead, and the program goes on; with "power" the PC's power
     goes with the program; with "end" it only looks, once
     what ended programs left is a day old (saves_test.py makes it so);
   - kill: looks at the save there is, then makes one after another and ends
     at a moment that HALO2_PORT_TEST_STEP (a seed) chooses;
   - pair: makes saves for a while beside another program that does the same;
   - record: makes, changes, renames and deletes a save and writes down what
     the disk is told on the way (the file HALO2_PORT_TEST_RECORD), for
     power_cut.py; with the host "refused" no file takes the name of the one
     there, with "held" the new one gets no second name either;
   - after: starts on a disk that power_cut.py made of such a record, says
     what it finds, and makes the next save;
   - broken: what an end, a disk or a player's own copying can leave in the
     folder of the saves, and that a new profile can still be made there;
   - scanner: a new file that another program holds against every use, for some
     seconds or until this program has ended.

   The number of the last save begun and of the last one the game was told is
   done are kept in a file of their own (z:\told.bin). */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"

extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl atoi(const char *text);
extern "C" int __cdecl fflush(void *stream);
extern "C" int __cdecl memcmp(const void *a, const void *b, unsigned int size);
extern "C" char *__cdecl strstr(const char *text, const char *part);
extern "C" int __cdecl sprintf(char *text, const char *format, ...);
extern "C" void __cdecl port_saves_start(void); /* save_folders.c: the game's start */

/* longer than a save without files counts as one that is being made (save_folders.c, PORT_SAVE_MAKING_MS) */
enum { PAST_MAKING_MS = 250 };

/* ---- the host's calls ---- */

enum { HOST_READ_ONLY = 0, HOST_NOT_ALLOWED = 1, HOST_FAILS = 5, HOST_REFUSED = 13, HOST_NO_CALL = 22, HOST_NO_ROOM = 28 };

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
#ifdef PORT_ARM64_32
struct s_host_disk { unsigned long long block_size, unit, blocks, free_blocks, available, rest[11]; };
#define HOST_UTIME utime
#else
#define HOST_UTIME __utime64
struct s_host_disk { unsigned long block_size, unit; unsigned long long blocks, free_blocks, available, rest[8]; }; /* glibc's, 32-bit */
#endif
#define HOST_PLACE lseek64
extern "C" long long __cdecl lseek64(int file, long long offset, int origin);
extern "C" int __cdecl read(int file, void *bytes, unsigned int size);
#define HOST_READ read
enum { HOST_NEW_FILE = 0x241, HOST_MAKE = 0x40, HOST_WRITE_ONLY = 1, HOST_EMPTY = 0x200 }; /* write only, make, empty */
extern "C" int *__cdecl __errno_location(void);
extern "C" int __cdecl kill(int process, int signal);
extern "C" int __cdecl getpid(void);
extern "C" int __cdecl access(const char *path, int mode);
extern "C" int __cdecl HOST_UTIME(const char *path, const long long *times);
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" int __cdecl symlink(const char *aim, const char *path);
extern "C" int __cdecl readlink(const char *path, char *aim, unsigned int size);
static void host_error(int e) { *__errno_location() = e; }
static void host_end() { kill(getpid(), 9); }
static bool host_there(const char *path) { return access(path, 0) == 0; }
static void host_age(const char *path, long long seconds)
{
	const long long times[2] = {seconds, seconds};
	HOST_UTIME(path, times);
}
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
struct s_host_disk { unsigned long long available, blocks, free_blocks; unsigned long unit; }; /* host_windows.h */
#define HOST_PLACE _lseeki64
extern "C" long long __cdecl _lseeki64(int file, long long offset, int origin);
extern "C" int __cdecl _read(int file, void *bytes, unsigned int size);
#define HOST_READ _read
enum { HOST_NEW_FILE = 0x301, HOST_MAKE = 0x100, HOST_WRITE_ONLY = 1, HOST_EMPTY = 0x200 };
extern "C" int *__cdecl _errno(void);
extern "C" unsigned long *__cdecl __doserrno(void);
extern "C" int __cdecl _access(const char *path, int mode);
extern "C" int __cdecl _utime64(const char *path, const long long *times);
extern "C" __declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned int status);
extern "C" __declspec(dllimport) void *__stdcall CreateFileW(const unsigned short *path, unsigned long access,
	unsigned long share, void *security, unsigned long disposition, unsigned long flags, void *pattern);
extern "C" __declspec(dllimport) long __stdcall NtClose(void *handle);
extern "C" int __cdecl port_host_wide_name(const char *path, unsigned short *wide, int size);
static void host_error(int e)
{
	*_errno() = e;
	*__doserrno() = 0;
}
static void host_end() { TerminateProcess((void *)-1, 77); }
static bool host_there(const char *path) { return _access(path, 0) == 0; }
static void host_age(const char *path, long long seconds)
{
	long long times[2] = {seconds, seconds};
	_utime64(path, times);
}
#endif

/* what is watched: the calls on files in the save's folder */
static bool g_watch;
static int g_calls, g_last_call;          /* counted, and the one the program ends at (0: none) */
static int g_renames, g_flushes, g_writes_not_flushed, g_renamed_not_flushed;
static int g_refuse_name, g_refuse_whole; /* renames to refuse: so many, or -1 for all */
static bool g_refused, g_refuse_open;     /* no open of the save there for writing */
static double g_scanned_until;            /* till then no second file can be read or renamed */
static bool g_fail_flush, g_server;       /* no flush works; the folder is a server's */
static long g_room;                       /* bytes the disk still has for second files, -1 for enough */
static int g_fill_at;                     /* the call from which on the disk is full (0: none) */
static bool g_filled;
static long g_filled_room;                /* what was given back since then */
static long g_has[4096];                  /* the bytes an open file has its room for */
static int g_reserved;                    /* lengths set that took their room */
static bool g_empty_write;                /* one write makes no progress */
static int g_fail_write;                  /* the write to a second file that fails (0: none) */
static bool g_saves_file[4096], g_second_file[4096];
static bool g_disk_named;                 /* how much room the disk has: so many bytes */
static unsigned long g_disk_room;

/* ---- the power ----

   A program that ends leaves its files to the system, which writes them to
   the disk in its own time. When the power goes, that time does not come:
   what was written to a file since its last flush is lost (here: zeros, as
   the length is there already), while its new name may have come through.
   That is the host "power". With "power names" the names given, taken and
   made since the folder's last flush are lost as well. Windows has no flush
   of a folder, so that one is for Linux alone. */
static bool g_power, g_power_names;
enum { MOST_PATHS = 16, PATH_SIZE = 1200 };
static char g_open_path[MOST_PATHS][PATH_SIZE];   /* of the files being written, by g_open_file */
static int g_open_file[MOST_PATHS], g_folder_file; /* handles, plus 1 */
static char g_behind[MOST_PATHS][PATH_SIZE];      /* files with bytes that are not on the disk */
struct s_name_change { char from[PATH_SIZE], to[PATH_SIZE], kept[PATH_SIZE]; }; /* no TO: made or taken away; KEPT: the file that was there */
static s_name_change g_names[MOST_PATHS];
static int g_name_count;
static void power_goes();

static char *path_of(int file)
{
	for (int i = 0; i < MOST_PATHS; i++)
		if (g_open_file[i] == file + 1)
			return g_open_path[i];
	return NULL;
}

static void behind(const char *path, bool is)
{
	int place = -1;
	for (int i = 0; i < MOST_PATHS; i++)
	{
		if (test_same(g_behind[i], path))
			place = i;
		else if (place < 0 && is && !g_behind[i][0])
			place = i;
	}
	if (place >= 0)
		test_copy(g_behind[place], is ? path : "");
}

static bool is_behind(const char *path)
{
	for (int i = 0; i < MOST_PATHS; i++)
		if (test_same(g_behind[i], path))
			return true;
	return false;
}

/* the end of the program, at a watched call */
static void end_here()
{
	if (g_power)
		power_goes();
	host_end();
}

static void unwatch()
{
	g_watch = false;
	g_last_call = 0;
	g_refuse_name = g_refuse_whole = 0;
	g_refused = g_refuse_open = g_fail_flush = g_empty_write = g_server = g_filled = false;
	g_room = -1;
	g_fill_at = g_fail_write = 0;
	g_filled_room = 0;
}

static void watch()
{
	unwatch();
	g_calls = g_renames = g_flushes = g_writes_not_flushed = g_renamed_not_flushed = 0;
	g_watch = true;
}

static double seconds_now();

/* whether another program holds a second file against every use just now */
static bool is_scanned(const char *path)
{
	return strstr(path, ".port-new") != NULL && seconds_now() < g_scanned_until;
}

/* a watched call, by its name; true at the one the program ends at (it ends
   here, but for a write, which gets half way) */
static bool counted(const char *call)
{
	if (!g_watch)
		return false;
	if (++g_calls == g_fill_at)
		g_filled = true;
	if (g_calls != g_last_call)
		return false;
	printf("ENDED at call %d: %s\n", g_calls, call);
	fflush(NULL);
	if (!test_same(call, "write"))
		end_here();
	return true;
}

static bool in_save(const char *path) { return strstr(path, "/0000000") != NULL; }
static bool is_kept_room(const char *path) { return strstr(path, "/port~saves.room") != NULL; }

/* a file is to have room up to END: false on a full disk */
static bool takes_room(int file, long end)
{
	const long more = end - g_has[file];
	if (more <= 0)
		return true;
	if (g_filled && more > g_filled_room)
	{
		host_error(HOST_NO_ROOM);
		return false;
	}
	if (g_filled)
		g_filled_room -= more;
	g_has[file] = end;
	return true;
}

/* a file that goes gives its room back */
static void gives_room(const char *path);

/* what the disk is told, one line each: the call, the file's number, two
   numbers, and one or two paths below u:. The bytes of a write follow its line */
static int g_record = -1;
static char g_record_root[1100];
static bool g_recorded[4096];

static const char *below_root(const char *path)
{
	unsigned long i = 0;
	while (g_record_root[i] && path[i] == g_record_root[i])
		i++;
	return g_record < 0 || g_record_root[i] || (path[i] && path[i] != '/') ? NULL : path[i] ? path + i + 1 : path + i;
}

static void recorded(const char *call, int file, long long first, long long second, const char *path = "", const char *to = "");
static bool ends_so(const char *path, const char *end)
{
	const unsigned long a = test_length(path), b = test_length(end);
	return a >= b && test_same(path + a - b, end);
}

static void name_changes(const char *from, const char *to);

extern "C"
{
#ifdef PORT_ARM64_32
typedef long long host_write_result;
#else
typedef int host_write_result;
#endif
host_write_result __cdecl HOST_WRITE(__real_)(int file, const void *bytes, unsigned int size);
host_write_result __cdecl HOST_WRITE(__wrap_)(int file, const void *bytes, unsigned int size)
{
	if (file >= 0 && file < 4096 && g_saves_file[file])
	{
		if (counted("write"))
		{
			if (!g_second_file[file])
				printf("CUT in the save itself\n"); /* this end costs it */
			fflush(NULL);
			HOST_WRITE(__real_)(file, bytes, size / 2);
			if (g_power && path_of(file))
				behind(path_of(file), true);
			end_here();
		}
		if (g_power && path_of(file))
			behind(path_of(file), true);
		if (g_watch)
			g_writes_not_flushed++;
		if (g_empty_write)
		{
			g_empty_write = false;
			return 0;
		}
		const long more = (long)HOST_PLACE(file, 0, 1) + (long)size - g_has[file];
		if (g_second_file[file] && ((g_fail_write && !--g_fail_write) || (g_room >= 0 && more > g_room)))
		{
			host_error(HOST_NO_ROOM);
			return -1;
		}
		if (g_second_file[file] && g_room >= 0 && more > 0)
			g_room -= more;
		if (!takes_room(file, (long)HOST_PLACE(file, 0, 1) + (long)size))
			return -1;
	}
	else if (g_filled && file > 2 && size >= 0x10000)
	{
		host_error(HOST_NO_ROOM); /* (the room kept for a full disk, made again) */
		return -1;
	}
	if (file < 0 || file >= 4096 || !g_recorded[file])
	{
		const host_write_result done = HOST_WRITE(__real_)(file, bytes, size);
		if (g_watch && file >= 0 && file < 4096 && g_saves_file[file] && !g_second_file[file])
		{
			printf("WROTE the save itself\n"); /* no end after this one costs it */
			fflush(NULL);
		}
		return done;
	}
	const long long place = HOST_PLACE(file, 0, 1);
	const host_write_result done = HOST_WRITE(__real_)(file, bytes, size);
	if (done > 0)
	{
		recorded("write", file, place, done);
		HOST_WRITE(__real_)(g_record, bytes, (unsigned int)done);
	}
	return done;
}

int __cdecl HOST_FLUSH(__real_)(int file);
int __cdecl HOST_FLUSH(__wrap_)(int file)
{
	if (file >= 0 && file < 4096 && g_saves_file[file])
	{
		counted("flush");
		if (g_fail_flush || g_server)
		{
			host_error(g_server ? HOST_NO_CALL : HOST_FAILS);
			return -1;
		}
		g_flushes++;
		g_writes_not_flushed = 0;
		if (g_power && path_of(file))
			behind(path_of(file), false);
	}
	if (g_folder_file == file + 1)
		g_name_count = 0;
	const int result = HOST_FLUSH(__real_)(file);
	if (result == 0 && file >= 0 && file < 4096 && g_recorded[file])
		recorded("flush", file, 0, 0);
	return result;
}

int __cdecl HOST_RENAME(__real_)(const char *from, const char *to);
int __cdecl HOST_RENAME(__wrap_)(const char *from, const char *to)
{
	if (is_scanned(from))
	{
		host_error(HOST_REFUSED);
		return -1;
	}
	if (in_save(to))
	{
		int *refuse = ends_so(to, ".port-whole") ? &g_refuse_whole : &g_refuse_name;
		if (!*refuse || !g_refused)
			counted("rename"); /* (one that is tried again counts once) */
		if (*refuse)
		{
			g_refused = true;
			if (*refuse > 0)
				--*refuse;
			host_error(g_server ? HOST_NOT_ALLOWED : HOST_REFUSED);
			return -1;
		}
		g_renames++;
		g_renamed_not_flushed += g_writes_not_flushed;
		gives_room(to);
		if (g_power)
		{
			name_changes(from, to);
			behind(to, is_behind(from));
			behind(from, false);
		}
	}
	const int result = HOST_RENAME(__real_)(from, to);
	if (result == 0)
		recorded("rename", -1, 0, 0, from, to);
	return result;
}

int __cdecl HOST_UNLINK(__real_)(const char *path);
int __cdecl HOST_UNLINK(__wrap_)(const char *path)
{
	if (in_save(path))
	{
		counted("unlink");
		gives_room(path);
		if (g_power && host_there(path))
		{
			name_changes(path, "");
			behind(path, false);
		}
	}
	if (is_kept_room(path) && host_there(path))
	{
		gives_room(path);
		if (g_room >= 0)
			g_room += 0x3ff000;
	}
	const int result = HOST_UNLINK(__real_)(path);
	if (result == 0)
		recorded("unlink", -1, 0, 0, path);
	return result;
}

int __cdecl HOST_MAKE_FOLDER(__real_)(const char *path, unsigned int mode);
int __cdecl HOST_MAKE_FOLDER(__wrap_)(const char *path, unsigned int mode)
{
	if (in_save(path) && !host_there(path))
	{
		counted("make folder");
		if (g_filled)
		{
			host_error(HOST_NO_ROOM);
			return -1;
		}
	}
	const int result = HOST_MAKE_FOLDER(__real_)(path, mode);
	if (result == 0)
		recorded("mkdir", -1, 0, 0, path);
	return result;
}

int __cdecl HOST_REMOVE_FOLDER(__real_)(const char *path);
int __cdecl HOST_REMOVE_FOLDER(__wrap_)(const char *path)
{
	if (in_save(path))
		counted("remove folder");
	const int result = HOST_REMOVE_FOLDER(__real_)(path);
	if (result == 0)
		recorded("rmdir", -1, 0, 0, path);
	return result;
}

/* the disk's free room, where the test names it */
int __cdecl HOST_DISK(__real_)(const char *path, s_host_disk *disk);
int __cdecl HOST_DISK(__wrap_)(const char *path, s_host_disk *disk)
{
	const int result = HOST_DISK(__real_)(path, disk);
	if (result == 0 && g_disk_named)
		disk->available = g_disk_room / (disk->unit ? disk->unit : 1);
	return result;
}

int __cdecl HOST_OPEN(__real_)(const char *path, int flags, int mode);
int __cdecl HOST_OPEN(__wrap_)(const char *path, int flags, int mode)
{
	const bool save = in_save(path), second = save && strstr(path, ".port-new") != NULL;
	int file;
	if ((flags & 3) == HOST_READ_ONLY && is_scanned(path))
	{
		host_error(HOST_REFUSED);
		return -1;
	}
	if (save && (flags & 3) != HOST_READ_ONLY)
	{
		counted("open");
		if (g_refuse_open && !second)
		{
			host_error(HOST_REFUSED);
			return -1;
		}
		if (g_filled && (flags & HOST_MAKE) && !host_there(path))
		{
			host_error(HOST_NO_ROOM);
			return -1;
		}
		if (g_power && !host_there(path))
			name_changes("", path);
	}
	file = HOST_OPEN(__real_)(path, flags, mode);
	if (g_power && file >= 0 && in_save(path) && (flags & 3) == HOST_READ_ONLY && !strstr(strstr(path, "/0000000") + 1, "/"))
		g_folder_file = file + 1;
	else if (g_power && file >= 0 && save && (flags & 3) != HOST_READ_ONLY)
		for (int i = 0; i < MOST_PATHS; i++)
			if (!g_open_file[i])
			{
				g_open_file[i] = file + 1;
				test_copy(g_open_path[i], path);
				break;
			}
	if (file >= 0 && file < 4096)
	{
		g_saves_file[file] = save && (flags & 3) != HOST_READ_ONLY;
		g_second_file[file] = second;
		if (g_saves_file[file])
		{
			g_has[file] = (long)HOST_PLACE(file, 0, 2);
			HOST_PLACE(file, 0, 0);
		}
		g_recorded[file] = below_root(path) != NULL;
		if (g_recorded[file])
			recorded("open", file, flags & HOST_MAKE ? 1 : 0, flags & HOST_EMPTY ? 1 : 0, path);
	}
	return file;
}

int __cdecl HOST_CLOSE(__real_)(int file);
int __cdecl HOST_CLOSE(__wrap_)(int file)
{
	if (file >= 0 && file < 4096 && g_saves_file[file])
	{
		counted("close");
		g_saves_file[file] = g_second_file[file] = false;
	}
	if (file >= 0 && file < 4096 && g_recorded[file])
	{
		g_recorded[file] = false;
		recorded("close", file, 0, 0);
	}
	for (int i = 0; i < MOST_PATHS; i++)
		if (g_open_file[i] == file + 1)
			g_open_file[i] = 0;
	if (g_folder_file == file + 1)
		g_folder_file = 0;
	if (file >= 0 && file < 4096 && g_recorded[file])
	{
		g_recorded[file] = false;
		recorded("close", file, 0, 0);
	}
	return HOST_CLOSE(__real_)(file);
}

int __cdecl HOST_CUT(__real_)(int file, long long size);
int __cdecl HOST_CUT(__wrap_)(int file, long long size)
{
	if (file >= 0 && file < 4096 && g_saves_file[file])
	{
		counted("length");
		if (size < g_has[file])
			g_has[file] = (long)size;
#ifndef __ELF__
		else if (!takes_room(file, (long)size)) /* (the system gives the room with the length) */
			return -1;
#endif
	}
	const int result = HOST_CUT(__real_)(file, size);
	if (result == 0 && file >= 0 && file < 4096 && g_recorded[file])
		recorded("length", file, size, 0);
	return result;
}

#ifdef __ELF__
int __cdecl __real_fallocate64(int file, int mode, long long offset, long long size);
int __cdecl __wrap_fallocate64(int file, int mode, long long offset, long long size)
{
	if (file >= 0 && file < 4096 && g_saves_file[file])
	{
		counted("room");
		if (!takes_room(file, (long)(offset + size)))
			return -1;
		g_reserved++;
	}
	const int result = __real_fallocate64(file, mode, offset, size);
	if (result == 0 && file >= 0 && file < 4096 && g_recorded[file])
		recorded("room", file, offset + size, 0);
	return result;
}
#endif
}

static void recorded(const char *call, int file, long long first, long long second, const char *path, const char *to)
{
	static char line[2600];
	if (g_record < 0 || (*path && !below_root(path)))
		return;
	const int length = sprintf(line, "%s|%d|%lld|%lld|%s|%s\n", call, file, first, second, *path ? below_root(path) : "",
		*to ? below_root(to) : "");
	HOST_WRITE(__real_)(g_record, line, (unsigned int)length);
}

static void gives_room(const char *path)
{
	int file;
	if (!g_filled || (file = HOST_OPEN(__real_)(path, HOST_READ_ONLY, 0)) < 0)
		return;
	g_filled_room += (long)HOST_PLACE(file, 0, 2);
	HOST_CLOSE(__real_)(file);
}

/* the whole of a file to another place */
static void file_goes_to(const char *from, const char *to)
{
	static char bytes[0x10000];
	const int in = HOST_OPEN(__real_)(from, HOST_READ_ONLY, 0), out = HOST_OPEN(__real_)(to, HOST_NEW_FILE, 0644);
	int size;
	while (in >= 0 && out >= 0 && (size = HOST_READ(in, bytes, sizeof(bytes))) > 0)
		HOST_WRITE(__real_)(out, bytes, size);
	if (in >= 0)
		HOST_CLOSE(__real_)(in);
	if (out >= 0)
		HOST_CLOSE(__real_)(out);
}

/* a name that changes: noted, and the file it had before kept */
static void name_changes(const char *from, const char *to)
{
	const char *gone = to[0] ? to : from;
	if (!g_power_names || g_name_count == MOST_PATHS)
		return;
	s_name_change *change = &g_names[g_name_count++];
	test_copy(change->from, from);
	test_copy(change->to, to);
	change->kept[0] = 0;
	if (from[0] && host_there(gone))
	{
		port_host_path("z:\\kept0.bin", change->kept, sizeof(change->kept));
		change->kept[test_length(change->kept) - 5] = (char)('a' + g_name_count);
		file_goes_to(gone, change->kept);
	}
}

static void power_goes()
{
	static const char nothing[0x10000] = {0};
	for (int i = 0; i < MOST_PATHS; i++)
	{
		const int file = g_behind[i][0] ? HOST_OPEN(__real_)(g_behind[i], HOST_WRITE_ONLY, 0) : -1;
		if (file < 0)
			continue;
		for (long left = (long)HOST_PLACE(file, 0, 2), at = (long)HOST_PLACE(file, 0, 0); at < left; at += sizeof(nothing))
			HOST_WRITE(__real_)(file, nothing, left - at < (long)sizeof(nothing) ? (unsigned int)(left - at) : sizeof(nothing));
		HOST_CLOSE(__real_)(file);
	}
	while (g_name_count)
	{
		const s_name_change *change = &g_names[--g_name_count];
		if (change->from[0] && change->to[0])
			HOST_RENAME(__real_)(change->to, change->from);
		else if (change->to[0])
			HOST_UNLINK(__real_)(change->to);
		if (change->kept[0])
			file_goes_to(change->kept, change->to[0] ? change->to : change->from);
	}
}

/* ---- the game's saves ---- */

enum { HEADER = 0x1288, BODY = 0x3fcd78, MARK = 20, CAMPAIGN = HEADER + BODY, PROFILE = 0x1e0, SMALL_BODY = 0x10000 };

static BYTE g_data[CAMPAIGN], g_back[CAMPAIGN + MARK + 1];
static DWORD g_body = BODY; /* (a small one where hundreds of disks are made of it) */
static const wchar_t g_name[] = L"Player", g_other_name[] = L"Second";
static char g_campaign[300], g_profile[300], g_campaign_host[1100], g_profile_host[1100];

static void sign(const void *bytes, DWORD size, void *mark)
{
	HANDLE sum = XCalculateSignatureBegin(0);
	XCalculateSignatureUpdate(sum, (const BYTE *)bytes, size);
	XCalculateSignatureEnd(sum, (XCALCSIG_SIGNATURE *)mark);
}

static bool put(HANDLE file, DWORD at, const void *bytes, DWORD size)
{
	DWORD done = 0;
	return SetFilePointer(file, (LONG)at, NULL, FILE_BEGIN) == at && WriteFile(file, bytes, size, &done, NULL) && done == size;
}

static void fill(DWORD number, DWORD size)
{
	DWORD value = number * 2654435761u, *words = (DWORD *)g_data;
	for (DWORD i = 0; i < size / 4; i++)
		words[i] = value = value * 1664525u + 1013904223u;
	words[0] = number;
}

/* the campaign's save: 1 when every step worked */
static bool save_campaign(DWORD number)
{
	static const BYTE empty[HEADER] = {0};
	BYTE mark[MARK];
	HANDLE file;
	const DWORD size = HEADER + g_body;
	fill(number, size);
	file = CreateFileA(g_campaign, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	bool good = put(file, 0, empty, HEADER);
	good = good && put(file, HEADER, g_data + HEADER, g_body);
	good = good && put(file, 0, g_data, HEADER);
	sign(g_data, size, mark);
	good = good && put(file, size, mark, MARK);
	CloseHandle(file); /* the game does not ask what it says */
	return good;
}

static bool save_profile(DWORD number)
{
	BYTE mark[MARK];
	HANDLE file;
	fill(number, PROFILE);
	file = CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	bool good = put(file, 0, g_data, PROFILE);
	sign(g_data, PROFILE, mark);
	good = good && put(file, PROFILE, mark, MARK);
	CloseHandle(file);
	return good;
}

/* the number of the save there is, 0 for one the game throws away */
static DWORD read_back(const char *path, DWORD size)
{
	BYTE mark[MARK];
	DWORD got = 0;
	HANDLE file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return 0;
	ReadFile(file, g_back, size + MARK + 1, &got, NULL);
	CloseHandle(file);
	if (got != size + MARK)
		return 0;
	sign(g_back, size, mark);
	return memcmp(mark, g_back + size, MARK) == 0 ? *(DWORD *)g_back : 0;
}

static bool campaign_is(DWORD number) { return read_back(g_campaign, HEADER + g_body) == number; }

/* the saves listed, as the game does it first of all: how many */
static int list()
{
	XGAME_FIND_DATA data;
	int count = 0;
	HANDLE find = XFindFirstSaveGame("u:\\", &data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
		count++;
	while (XFindNextSaveGame(find, &data));
	XFindClose(find);
	return count;
}

/* how many files of the port's are left in the save's folder */
static int left_over()
{
	WIN32_FIND_DATA data;
	char pattern[300];
	int count = 0;
	test_copy(pattern, g_campaign);
	test_copy(pattern + test_length(pattern) - test_length("auxilary.bin"), "*.port-*");
	HANDLE find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
		count++;
	while (FindNextFileA(find, &data));
	CloseHandle(find);
	return count;
}

static const char *beside(const char *host, const char *end)
{
	static char path[1200];
	test_copy(path, host);
	test_copy(path + test_length(path), end);
	return path;
}

static void make_file(const char *path, const void *bytes, unsigned int size)
{
	int file = HOST_OPEN(__real_)(path, HOST_NEW_FILE, 0644);
	HOST_WRITE(__real_)(file, bytes, size);
	HOST_CLOSE(__real_)(file);
}

static bool open_save(DWORD disposition, const wchar_t *name = g_name)
{
	char folder[256];
	if (XCreateSaveGame("u:\\", name, disposition, 0, folder, sizeof(folder)) != ERROR_SUCCESS)
		return false;
	test_copy(g_campaign, folder);
	test_copy(g_campaign + test_length(g_campaign), "auxilary.bin");
	test_copy(g_profile, folder);
	test_copy(g_profile + test_length(g_profile), "profile");
	return port_host_path(g_campaign, g_campaign_host, sizeof(g_campaign_host)) == 0 &&
		port_host_path(g_profile, g_profile_host, sizeof(g_profile_host)) == 0;
}

/* ---- the last save begun and the last one done ---- */

static DWORD g_told[4]; /* the campaign's two, the profile's two */
static HANDLE g_told_file;

static void tell(int which, DWORD number)
{
	g_told[which] = number;
	if (g_record < 0)
		put(g_told_file, 0, g_told, sizeof(g_told));
	else
		recorded(which < 2 ? "campaign" : "profile", -1, g_told[which & 2], g_told[(which & 2) + 1]);
}

static void told_open()
{
	DWORD got = 0;
	g_told_file = CreateFileA("z:\\told.bin", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
	ReadFile(g_told_file, g_told, sizeof(g_told), &got, NULL);
}

/* the save there is after an end: whole, and none older than the last one
   the game was told is done */
static void look(const char *what, const char *path, DWORD size, int which)
{
	const DWORD found = read_back(path, size);
	printf("LOOK %s %lu, begun %lu, done %lu: %s\n", what, found, g_told[which], g_told[which + 1],
		GetFileAttributesA(path) == 0xFFFFFFFF ? "NONE" : !found ? "LOST" : found < g_told[which + 1] ? "OLDER" : found > g_told[which] ? "STRANGE" : "whole");
}

/* ---- a save's new name ---- */

/* the game's steps: a new save with a file of zeros and a copy of the
   campaign, the old one deleted, the new one's file written: whether the
   game has seen all of them work. LEFT_OUT: the file is not written */
static bool rename_save(const wchar_t *from, const wchar_t *to, DWORD number, bool left_out = false)
{
	static BYTE copy[CAMPAIGN + MARK];
	char old_campaign[300];
	DWORD size = 0, got = 0;
	HANDLE file, old;
	bool good;
	if (!open_save(OPEN_EXISTING, from))
		return false;
	test_copy(old_campaign, g_campaign);
	if (!open_save(CREATE_NEW, to))
		return false;
	CloseHandle(CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
	file = CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	good = file != INVALID_HANDLE_VALUE && SetFilePointer(file, PROFILE + MARK, NULL, FILE_BEGIN) == PROFILE + MARK && SetEndOfFile(file);
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	old = good ? CreateFileA(old_campaign, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL) : INVALID_HANDLE_VALUE;
	if (old != INVALID_HANDLE_VALUE)
	{
		ReadFile(old, copy, sizeof(copy), &size, NULL);
		CloseHandle(old);
		file = CreateFileA(g_campaign, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
		good = file != INVALID_HANDLE_VALUE && SetFilePointer(file, size, NULL, FILE_BEGIN) == size && SetEndOfFile(file);
		for (DWORD at = 0; good && at < size; at += got)
			good = SetFilePointer(file, at, NULL, FILE_BEGIN) == at &&
				WriteFile(file, copy + at, size - at < 0x100000 ? size - at : 0x100000, &got, NULL) && got;
		if (file != INVALID_HANDLE_VALUE)
			CloseHandle(file);
	}
	if (!good)
	{
		XDeleteSaveGame("u:\\", to);
		return false;
	}
	XDeleteSaveGame("u:\\", from);
	return left_out || save_profile(number);
}

/* ---- the checks ---- */

#ifndef __ELF__
static DWORD WINAPI let_go_later(void *held)
{
	Sleep(400);
	NtClose(held);
	return 0;
}
#endif

/* Two users of a save being rewritten in memory share one position. */
static DWORD WINAPI write_bytes(void *file)
{
	DWORD done;
	for (int i = 0; i < 1024; ++i)
		if (!WriteFile(file, "a", 1, &done, NULL) || done != 1)
			break;
	return 0;
}

/* the campaign that lies there: save_campaign wrote it with this number */
static DWORD g_number = 1;

static void two_saves()
{
	watch();
	bool good = save_campaign(g_number);
	TEST_CHECK("CloseHandle", "a first save is whole", good && campaign_is(g_number));
	TEST_CHECK("CloseHandle", "a first save is on the disk when its close is done", !g_writes_not_flushed);
	watch();
	good = save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "a second save is whole", good);
	TEST_CHECK("CloseHandle", "it is on the disk before it is renamed, and then takes the first one's name",
		!g_writes_not_flushed && g_renames == 2 && !g_renamed_not_flushed && !left_over());
}

static void failing_disk()
{
	watch();
	g_fail_write = 6; /* four copy the old one, the fifth is the empty header */
	const bool good = save_campaign(g_number + 1);
	unwatch();
	TEST_CHECK("WriteFile", "the disk is full in the middle: the game is told, the save before stays", !good && campaign_is(g_number) &&
		!left_over());
	watch();
	g_fail_flush = true;
	save_campaign(g_number + 1);
	unwatch();
	TEST_CHECK("CloseHandle", "the disk says only at the end that it failed: the save before stays", campaign_is(g_number) && !left_over());
}

static void empty_write()
{
	DWORD written = 1;
	watch();
	HANDLE file = CreateFileA(g_campaign, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	g_empty_write = true;
	const bool good = WriteFile(file, g_back, HEADER, &written, NULL) != 0;
	CloseHandle(file);
	TEST_CHECK("WriteFile", "a write of no bytes stops and keeps the old save",
		!g_empty_write && !good && !written && campaign_is(g_number) && !left_over());
	unwatch();
}

static void failed_flush()
{
	watch();
	HANDLE file = CreateFileA(g_campaign, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	const bool good = put(file, 0, g_data, HEADER);
	g_fail_flush = true;
	FlushFileBuffers(file);
	g_fail_flush = false;
	CloseHandle(file);
	unwatch();
	TEST_CHECK("FlushFileBuffers", "a disk error before the close keeps the old save even if the close succeeds",
		good && campaign_is(g_number) && !left_over());
}

static void no_room_for_a_name()
{
	static const WCHAR name[] = {'n', 'o', ' ', 'r', 'o', 'o', 'm', 0};
	char folder[260];
	const int before = list();
	watch();
	host_error(0);
	g_empty_write = true;
	const DWORD result = XCreateSaveGame("u:\\", name, CREATE_NEW, 0, folder, sizeof(folder));
	const bool refused = !g_empty_write && result == (0x20000000u | HOST_NO_ROOM);
	unwatch();
	TEST_CHECK("XCreateSaveGame", "no room for a new save's name: the game is told so, and nothing of the save stays",
		refused && list() == before && !left_over() &&
		XCreateSaveGame("u:\\", name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS && list() == before + 1);
	XDeleteSaveGame("u:\\", name);
}

static void two_writers()
{
	watch();
	g_room = 0;
	HANDLE file = CreateFileA(g_campaign, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	HANDLE thread = CreateThread(NULL, 0, write_bytes, file, 0, NULL);
	write_bytes(file);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	TEST_CHECK("WriteFile", "two writers in place advance the position once for each byte",
		SetFilePointer(file, 0, NULL, 1) == 2048);
	/* Restore the bytes read by campaign_is above. */
	put(file, 0, g_back, 2048);
	CloseHandle(file);
	unwatch();
}

static void no_second_file()
{
	watch();
	g_room = 0;
	const bool good = save_campaign(++g_number);
	unwatch();
	TEST_CHECK("CreateFileA", "no room for a second file: the save is written in place", good && campaign_is(g_number) && !left_over());
}

/* the room kept for a second file: its name on the disk */
static const char *kept_room()
{
	static char room[1100];
	port_host_path("u:\\port~saves.room", room, sizeof(room));
	return room;
}

static void saves_with_kept_room()
{
	const char *room = kept_room();
	bool good = true;
	port_saves_start();
	TEST_CHECK("XMountSecondaryUtilityDrive", "the start keeps room for a second file", host_there(room));
	for (int i = 0; i < 3; i++)
	{
		watch();
		g_room = 0;
		good = good && save_campaign(++g_number) && g_renames == 2 && campaign_is(g_number) && !left_over() && host_there(room);
		unwatch();
	}
	TEST_CHECK("CreateFileA", "a full disk with that room: the save is written beside the old one, again and again", good);
}

/* the game wants 281 blocks of 16 KB free as a player signs in; that much is never taken from it */
static void how_much_is_kept()
{
	const char *room = kept_room();
	const unsigned long wanted = 0x464000, kept = 0x3ff000, some = 0x10000;
	static const struct { const char *what; unsigned long room; bool there, after; } rooms[] = {
		{"with the game's own room there is some to keep", wanted + kept + some, false, true},
		{"a disk without both: the game has it", wanted + kept - some, false, false},
		{"with too little for the game anyway, the save has it", wanted - some, false, true},
		{"no room for either", kept - some, false, false},
		{"kept, and the game has its own beside it", wanted + some, true, true},
		{"kept, and the game misses it: given back", wanted - some, true, false},
		{"kept, and too little for the game with it", wanted - kept - some, true, true}};
	g_disk_named = true;
	for (int i = 0; i < (int)(sizeof(rooms) / sizeof(rooms[0])); i++)
	{
		g_disk_room = 0x7fff0000;
		DeleteFileA("u:\\port~saves.room");
		if (rooms[i].there)
			port_saves_start();
		const bool good = host_there(room) == rooms[i].there;
		g_disk_room = rooms[i].room;
		port_saves_start();
		TEST_CHECK("XMountSecondaryUtilityDrive", rooms[i].what, good && host_there(room) == rooms[i].after);
	}
	g_disk_named = false;
	port_saves_start();
}

static void first_save_with_kept_room()
{
	const char *room = kept_room();
	watch();
	g_room = 0;
	DeleteFileA(g_campaign);
	const bool good = host_there(room) && save_campaign(++g_number) && campaign_is(g_number);
	unwatch();
	TEST_CHECK("WriteFile", "and a campaign's first save has it too", good && !left_over());
	HOST_UNLINK(__real_)(room);
}

static void refused_names()
{
	watch();
	g_refuse_name = g_refuse_whole = 4;
	bool good = save_campaign(++g_number);
	TEST_CHECK("CloseHandle", "the names refused for a moment: the save is there", good && g_renames == 2 && campaign_is(g_number) &&
		!left_over());
	watch();
	g_refuse_name = -1;
	good = save_campaign(++g_number);
	unwatch();
	TEST_CHECK("CloseHandle", "the save's name refused for good: written in place, whole", good && campaign_is(g_number) && !left_over());
	watch();
	g_refuse_name = g_refuse_whole = -1;
	good = save_campaign(++g_number);
	unwatch();
	TEST_CHECK("CloseHandle", "both names refused for good: written in place, whole", good && campaign_is(g_number) && !left_over());
}

/* the save there may be opened, and at the end neither replaced nor
   written to */
static void save_held_by_another()
{
	watch();
	HANDLE file = CreateFileA(g_campaign, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
	BYTE mark[MARK];
	fill(++g_number, CAMPAIGN);
	sign(g_data, CAMPAIGN, mark);
	const bool good = put(file, 0, g_data, CAMPAIGN) && put(file, CAMPAIGN, mark, MARK);
	g_refuse_name = -1;
	g_refuse_open = true;
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "a save held by another program: the new one is kept beside it, and is what the game reads",
		good && host_there(beside(g_campaign_host, ".port-whole")) && campaign_is(g_number));
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "let go again, the new one is in its place", list() == 1 && !left_over() &&
		campaign_is(g_number));
}

/* a program ended between its last steps, or on a system that
   takes the old name away first */
static void ended_between_its_steps()
{
	static BYTE older[CAMPAIGN + MARK];
	DWORD got = 0;
	HANDLE file = CreateFileA(g_campaign, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	ReadFile(file, older, sizeof(older), &got, NULL);
	CloseHandle(file);
	HOST_RENAME(__real_)(g_campaign_host, beside(g_campaign_host, ".port-whole"));
	TEST_CHECK("XFindFirstSaveGame", "a save under its second name alone is found", list() == 1 &&
		GetFileAttributesA(g_campaign) == FILE_ATTRIBUTE_NORMAL && campaign_is(g_number) && !left_over());
	make_file(beside(g_campaign_host, ".port-whole"), older, sizeof(older));
	make_file(g_campaign_host, "cut", 3);
	TEST_CHECK("XCreateSaveGame", "a save cut while it was written in place is whole again", open_save(OPEN_EXISTING) &&
		!left_over() && campaign_is(g_number));
	/* The held name now accepts writes, but the disk loses them at flush. */
	make_file(beside(g_campaign_host, ".port-whole"), older, sizeof(older));
	make_file(g_campaign_host, "cut", 3);
	watch();
	g_room = 0;
	g_refuse_name = -1;
	g_fail_flush = true;
	const bool written = save_campaign(g_number + 1);
	unwatch();
	TEST_CHECK("CloseHandle", "a failed write in place leaves the waiting save intact",
		written && campaign_is(g_number) && !left_over());
	make_file(beside(g_campaign_host, ".port-whole"), older, sizeof(older));
	watch();
	g_room = 0;
	g_refuse_name = -1;
	const bool good = save_campaign(++g_number);
	unwatch();
	list();
	TEST_CHECK("CreateFileA", "a save written in place is not replaced by an older one", good && campaign_is(g_number) && !left_over());
	make_file(beside(g_campaign_host, ".port-whole"), older, sizeof(older));
	DeleteFileA(g_campaign);
	TEST_CHECK("DeleteFileA", "a file that is deleted does not come back", list() == 1 &&
		GetFileAttributesA(g_campaign) == 0xFFFFFFFF && !left_over());
	save_campaign(++g_number);
}

/* what programs that ended have left */
static void left_by_ended_programs()
{
	make_file(beside(g_campaign_host, ".port-new-00000abc"), "half", 4);
	host_age(beside(g_campaign_host, ".port-new-00000abc"), 1000000000);
	make_file(beside(g_campaign_host, ".port-new-00000abd"), "half", 4);
	const bool good = campaign_is(g_number) && save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "an old second file is of no account and goes at the next save, another program's stays", good &&
		!host_there(beside(g_campaign_host, ".port-new-00000abc")) && host_there(beside(g_campaign_host, ".port-new-00000abd")));
}

#ifdef __ELF__
static void rights_and_links()
{
	char aim[1100], found[1100];
	chmod(g_campaign_host, 0640);
	bool good = save_campaign(++g_number) && campaign_is(g_number);
	TEST_CHECK("CloseHandle", "the file's rights stay", good && access(g_campaign_host, 2) == 0);
	test_copy(aim, beside(g_campaign_host, ".elsewhere"));
	HOST_RENAME(__real_)(g_campaign_host, aim);
	symlink(aim, g_campaign_host);
	good = save_campaign(++g_number) && campaign_is(g_number);
	const int length = readlink(g_campaign_host, found, sizeof(found));
	TEST_CHECK("CloseHandle", "a link to a file elsewhere stays one", good && length == (int)test_length(aim));
	HOST_UNLINK(__real_)(g_campaign_host);
	HOST_RENAME(__real_)(aim, g_campaign_host);
}
#else
/* the save there really open in another program (share: 1 for reading,
   2 for writing, not its name; 0 nothing), for a moment and for good */
static void save_open_elsewhere()
{
	static const struct { unsigned long share; bool good; const char *moment, *always; } others[] = {
		{3, true, "a save another program holds for a moment is replaced", "one it holds for good is written in place"},
		{1, true, "the same, held against writing", "held for good, the new one is what the game reads"},
		{0, false, "the same, held against all", "held for good, the game is told"}};
	unsigned short wide[1100];
	void *held, *thread;
	port_host_wide_name(g_campaign_host, wide, 1100);
	for (int i = 0; i < 3; i++)
	{
		held = CreateFileW(wide, 0x80000000ul, others[i].share, NULL, 3, 0, NULL);
		thread = CreateThread(NULL, 0, let_go_later, held, 0, NULL);
		bool good = save_campaign(++g_number) && campaign_is(g_number);
		TEST_CHECK("CloseHandle", others[i].moment, good);
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
		held = CreateFileW(wide, 0x80000000ul, others[i].share, NULL, 3, 0, NULL);
		good = save_campaign(++g_number);
		TEST_CHECK("CloseHandle", others[i].always, good == others[i].good && (!good || campaign_is(g_number)));
		NtClose(held);
		if (!good)
			g_number--;
		TEST_CHECK("XFindFirstSaveGame", "and when that program has ended", list() == 1 && campaign_is(g_number) &&
			!host_there(beside(g_campaign_host, ".port-whole")));
	}
}
#endif

static void profile()
{
	DWORD own = 1;
	const bool good = save_profile(own) && save_profile(++own) && read_back(g_profile, PROFILE) == own;
	TEST_CHECK("CloseHandle", "a profile is written in the same way", good);
}

static void new_name_for_a_save()
{
	DWORD kept = g_number;
	bool good = rename_save(g_name, g_other_name, 3) && list() == 1 && !open_save(OPEN_EXISTING) && open_save(OPEN_EXISTING, g_other_name) &&
		read_back(g_profile, PROFILE) == 3 && campaign_is(kept);
	TEST_CHECK("XDeleteSaveGame", "a save with a new name is there once, with its campaign", good);
#ifdef __ELF__
	TEST_CHECK("SetEndOfFile", "a length set takes its room on the disk", g_reserved > 0);
#endif
	/* the old one waits for the new one's file */
	char old[1100];
	test_copy(old, g_profile_host);
	good = rename_save(g_other_name, g_name, 0, true) && list() == 1 && !open_save(OPEN_EXISTING, g_other_name) && host_there(old);
	TEST_CHECK("XDeleteSaveGame", "the old one stays on the disk until the new one's file is written, but not in the list", good);
	good = open_save(OPEN_EXISTING) && save_profile(4) && !host_there(old) && read_back(g_profile, PROFILE) == 4;
	TEST_CHECK("CloseHandle", "and goes then", good && list() == 1);
	/* the player deletes the new one, which was never written */
	good = rename_save(g_name, g_other_name, 0, true);
	XDeleteSaveGame("u:\\", g_other_name);
	TEST_CHECK("XDeleteSaveGame", "a new name that was never written goes: the old save is back", good && list() == 1 &&
		open_save(OPEN_EXISTING) && read_back(g_profile, PROFILE) == 4 && campaign_is(kept));
}

/* a new save whose file could not be written, and another one deleted to make room */
static void deleted_to_make_room()
{
	char folder[1100];
	XCreateSaveGame("u:\\", g_other_name, CREATE_NEW, 0, folder, sizeof(folder));
	test_copy(folder + test_length(folder), "profile");
	CloseHandle(CreateFileA(folder, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
	XDeleteSaveGame("u:\\", g_name);
	TEST_CHECK("XDeleteSaveGame", "a save deleted beside a new empty one goes at once", !host_there(g_profile_host) &&
		!host_there(g_campaign_host));
	XDeleteSaveGame("u:\\", g_other_name);
	open_save(CREATE_NEW);
	save_campaign(++g_number);
	CloseHandle(CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
	save_profile(1);
}

static void deleted_save()
{
	make_file(beside(g_campaign_host, ".port-whole"), "half", 4);
	XDeleteSaveGame("u:\\", g_name);
	TEST_CHECK("XDeleteSaveGame", "a save is deleted with all of it", list() == 0 && !host_there(g_campaign_host) &&
		!host_there(beside(g_campaign_host, ".port-whole")) && !host_there(beside(g_campaign_host, ".port-new-00000abd")));
}

/* each goes on with the save the one before it left */
static void steps()
{
	two_saves();
	failing_disk();
	empty_write();
	failed_flush();
	no_room_for_a_name();
	two_writers();
	no_second_file();
	saves_with_kept_room();
	how_much_is_kept();
	first_save_with_kept_room();
	refused_names();
	save_held_by_another();
	ended_between_its_steps();
	left_by_ended_programs();
#ifdef __ELF__
	rights_and_links();
#else
	save_open_elsewhere();
#endif
	profile();
	new_name_for_a_save();
	deleted_to_make_room();
	deleted_save();
}

/* the new file of a save, left by this program, as one that a program which
   has ended left: with that one's number in its name */
static bool leave_new_file()
{
	WIN32_FIND_DATA data;
	char pattern[300], from[1200];
	test_copy(pattern, g_campaign);
	test_copy(pattern + test_length(pattern), ".port-new-*");
	HANDLE find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(find);
	test_copy(from, g_campaign_host);
	test_copy(from + test_length(from) - test_length("auxilary.bin"), data.cFileName);
	return HOST_RENAME(__real_)(from, beside(g_campaign_host, ".port-new-00000abc")) == 0;
}

/* a save whose new file is held until this program has ended */
static bool save_held_for_good(DWORD number)
{
	g_scanned_until = seconds_now() + 3600;
	const bool good = save_campaign(number);
	g_scanned_until = 0;
	return good && leave_new_file();
}

/* a virus scanner looks at the new file as soon as it is closed, and may let
   nobody else have it meanwhile */
static void scanner()
{
	DWORD number = 1;
	bool good = save_campaign(number);
	g_scanned_until = seconds_now() + 3;
	good = save_campaign(++number) && good;
	TEST_CHECK("CloseHandle", "the new file held for three seconds: the save is there", good && campaign_is(number) && !left_over());

	g_scanned_until = seconds_now() + 3600;
	good = save_campaign(++number);
	g_scanned_until = 0;
	TEST_CHECK("CreateFileA", "released after close, the new save can be read without restarting",
		good && campaign_is(number) && !left_over());

	good = save_held_for_good(++number) && campaign_is(number - 1);
	TEST_CHECK("CloseHandle", "held for good: the save before is there, and the new one beside it", good);
	host_age(g_campaign_host, 1000000000);
	host_age(beside(g_campaign_host, ".port-new-00000abc"), 1000000000);
	TEST_CHECK("XFindFirstSaveGame", "at the next start the new one wins even in the same clock tick", list() == 1 && campaign_is(number) && !left_over());

	good = save_held_for_good(++number);
	host_age(beside(g_campaign_host, ".port-new-00000abc"), 900000000);
	TEST_CHECK("XFindFirstSaveGame", "one older than the save there does not", good && list() == 1 && campaign_is(number - 1));
	HOST_UNLINK(__real_)(beside(g_campaign_host, ".port-new-00000abc"));

	/* a PC without power in the middle of the copy leaves the file with
	   nothing in it */
	good = save_held_for_good(++number);
	make_file(g_campaign_host, "", 0);
	TEST_CHECK("XFindFirstSaveGame", "the save there cut to nothing: the new one takes its place", good && list() == 1 &&
		campaign_is(number) && !left_over());

	DeleteFileA(g_campaign);
	good = save_held_for_good(++number) && !host_there(g_campaign_host);
	TEST_CHECK("XFindFirstSaveGame", "a campaign's first save held for good is there at the next start", good && list() == 1 &&
		campaign_is(number) && !left_over());

	g_scanned_until = seconds_now() + 3600;
	good = save_campaign(++number);
	g_scanned_until = 0;
	DeleteFileA(g_campaign);
	TEST_CHECK("DeleteFileA", "a save that is deleted goes with its new file", good && !left_over() && list() == 1 &&
		!host_there(g_campaign_host));
}

/* what may lie in the folder of the saves: the game lists the saves, makes a
   profile, and deletes it, whatever is there */
static const wchar_t g_second_name[] = L"Second";

static void strange_neighbours()
{
	static const struct { const char *what, *folder, *file, *bytes; int size; } left[] = {
		{"a folder with nothing in it", "u:\\00000001", NULL, NULL, 0},
		{"a folder with an empty name file", "u:\\00000001", "u:\\00000001\\savename.port", "", 0},
		{"a name file of one byte", "u:\\00000001", "u:\\00000001\\savename.port", "P", 1},
		{"a name file of zeros", "u:\\00000001", "u:\\00000001\\savename.port", "\0\0\0\0\0\0\0\0", 8},
		{"a name file far too long", "u:\\00000001", "u:\\00000001\\savename.port", NULL, 70000},
		{"a folder in the name file's place", "u:\\00000001", "u:\\00000001\\savename.port", NULL, -1},
		{"a file where a save's folder goes", NULL, "u:\\00000001", "words", 5},
		{"a player's own files beside the saves", "u:\\my saves", "u:\\notes.txt", "words", 5},
		{"a whole file with nothing beside it", "u:\\00000001", "u:\\00000001\\profile.port-whole", "words", 5}};
	char folder[256], host[1100];
	for (int i = 0; i < (int)(sizeof(left) / sizeof(left[0])); i++)
	{
		int before;
		if (left[i].folder)
			CreateDirectoryA(left[i].folder, NULL);
		if (left[i].size < 0)
			CreateDirectoryA(left[i].file, NULL);
		else if (port_host_path(left[i].file, host, sizeof(host)) == 0)
		{
			memset(g_back, 'a', sizeof(g_back));
			if (left[i].file)
				make_file(host, left[i].bytes ? (const void *)left[i].bytes : g_back, left[i].size);
		}
		/* (a name with no file beside it is listed at first: another program may be making that save) */
		if (left[i].folder)
			Sleep(PAST_MAKING_MS);
		before = list();
		bool good = XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS && list() == before + 1;
		good = good && XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) != ERROR_SUCCESS;
		XDeleteSaveGame("u:\\", g_second_name);
		TEST_CHECK("XCreateSaveGame", left[i].what, good && list() == before);
		if (left[i].file && left[i].size >= 0)
			DeleteFileA(left[i].file);
		else if (left[i].file)
			RemoveDirectoryA(left[i].file);
		if (left[i].folder)
		{
			DeleteFileA("u:\\00000001\\profile");
			RemoveDirectoryA(left[i].folder);
		}
	}
}

/* a save whose name the disk lost is not listed, and nothing touches its files */
static void lost_names()
{
	char folder[256], host[1100];
	static const struct { const char *what, *bytes; int size; } lost[] = {{"a save whose name is lost: an empty file", "", 0},
		{"a save whose name is lost: zeros", "\0\0\0\0\0\0\0\0", 8}, {"a save whose name is lost: half a letter", "P", 1}};
	for (int i = 0; i < 3; i++)
	{
		CreateDirectoryA("u:\\00000001", NULL);
		port_host_path("u:\\00000001\\profile", host, sizeof(host));
		make_file(host, "words", 5);
		port_host_path("u:\\00000001\\savename.port", host, sizeof(host));
		make_file(host, lost[i].bytes, lost[i].size);
		bool good = list() == 0 && XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS &&
			strstr(folder, "00000002") != NULL && list() == 1;
		XDeleteSaveGame("u:\\", g_second_name);
		good = good && list() == 0 && GetFileAttributesA("u:\\00000001\\profile") != 0xffffffff;
		TEST_CHECK("XFindFirstSaveGame", lost[i].what, good);
		DeleteFileA("u:\\00000001\\savename.port");
		DeleteFileA("u:\\00000001\\profile");
		RemoveDirectoryA("u:\\00000001");
	}
}

/* a save another program was making when it ended: the game had made its file but not written it */
static void half_made_saves()
{
	char folder[256], host[1100];
	static const struct { const char *what; int size; long long made; int saves; const char *picture; } half[] = {
		{"a save that was being made when the program ended is none", 0, 1000000000ll, 0, ""},
		{"the same with its picture still to be put in its place is none", 0, 1000000000ll, 0, ".port-whole"},
		{"the same in a folder whose time is ahead of the PC's clock is none", 0, 4000000000ll, 0, ""},
		{"the same with its file written is one", 5, 1000000000ll, 1, ""},
		{"a save another program is making now is one", 0, 0, 1, ""}};
	for (int i = 0; i < 5; i++)
	{
		CreateDirectoryA("u:\\00000001", NULL);
		port_host_path("u:\\00000001\\savename.port", host, sizeof(host));
		make_file(host, g_second_name, sizeof(g_second_name) - sizeof(g_second_name[0]));
		port_host_path("u:\\00000001\\profile", host, sizeof(host));
		make_file(host, "words", half[i].size);
		port_host_path("u:\\00000001\\SaveImage.xbx", host, sizeof(host));
		make_file(beside(host, half[i].picture), "picture", 7);
		port_host_path("u:\\00000001\\profile", host, sizeof(host));
		host[test_length(host) - sizeof("/profile") + 1] = 0;
#ifdef __ELF__
		if (half[i].made)
			host_age(host, half[i].made);
#else
		if (half[i].made && !half[i].size)
			Sleep(400); /* (Windows's C library sets no folder's time) */
#endif
		bool good = list() == half[i].saves && (!half[i].made || list() == half[i].saves);
		for (int again = 0; !good && !half[i].made && again < 20; again++)
		{
			/* (a busy PC may take longer to get here than such a save is left alone) */
			CreateDirectoryA("u:\\00000001\\now", NULL);
			RemoveDirectoryA("u:\\00000001\\now");
			good = list() == half[i].saves;
		}
		/* the name is free where the save is none */
		if (half[i].made)
			good = good && (XCreateSaveGame("u:\\", g_second_name, CREATE_NEW, 0, folder, sizeof(folder)) == ERROR_SUCCESS) == !half[i].saves && list() == 1;
		XDeleteSaveGame("u:\\", g_second_name);
		TEST_CHECK("XFindFirstSaveGame", half[i].what, good && (!half[i].made || list() == 0));
		DeleteFileA("u:\\00000001\\SaveImage.xbx");
		DeleteFileA("u:\\00000001\\SaveImage.xbx.port-whole");
		DeleteFileA("u:\\00000001\\savename.port");
		DeleteFileA("u:\\00000001\\profile");
		RemoveDirectoryA("u:\\00000001");
	}
}

#ifdef __ELF__
/* the saves of a PC whose clock was wrong: the game sorts by the time */
static void strange_dates()
{
	char folder[256], host[1100];
	static const struct { const char *what; long long seconds; int year; } dates[] = {{"a save of 1970", 0, 1970},
		{"a save of 1960", -315619200, 1960}, {"a save of 2040", 2208988800ll, 2040}, {"a save of 2110", 4417977600ll, 2110}};
	for (int i = 0; i < 4; i++)
	{
		XGAME_FIND_DATA data;
		SYSTEMTIME time;
		FILETIME local;
		memset(&time, 0, sizeof(time));
		XCreateSaveGame("u:\\", g_second_name, OPEN_ALWAYS, 0, folder, sizeof(folder));
		port_host_path(folder, host, sizeof(host));
		host[test_length(host) - (host[test_length(host) - 1] == '/')] = 0;
		host_age(host, dates[i].seconds + 40 * 86400);
		HANDLE find = XFindFirstSaveGame("u:\\", &data);
		TEST_CHECK("XFindFirstSaveGame", dates[i].what, find != INVALID_HANDLE_VALUE &&
			FileTimeToLocalFileTime(&data.wfd.ftLastWriteTime, &local) && FileTimeToSystemTime(&local, &time) &&
			time.wYear == dates[i].year);
		XFindClose(find);
	}
}
#endif

/* A rename interrupted before the new file was written. */
static void retry_name()
{
	char host[1100];
	CreateDirectoryA("u:\\00000001", NULL);
	port_host_path("u:\\00000001\\profile", host, sizeof(host));
	make_file(host, "words", 5);
	port_host_path("u:\\00000001\\savename.old-00000002", host, sizeof(host));
	make_file(host, g_name, sizeof(g_name));
	g_refuse_name = 1;
	const bool hidden = list() == 0;
	unwatch();
	TEST_CHECK("XFindFirstSaveGame", "a scanner lets go of an interrupted rename after the first search",
		hidden && list() == 1);
	XDeleteSaveGame("u:\\", g_name);
}

/* A first profile whose signed file never got its final name. */
static void waiting_profile()
{
	char host[1100];
	CreateDirectoryA("u:\\00000001", NULL);
	port_host_path("u:\\00000001\\savename.port", host, sizeof(host));
	make_file(host, g_name, sizeof(g_name));
	port_host_path("u:\\00000001\\profile", host, sizeof(host));
	make_file(host, "", 0);
	fill(7, PROFILE);
	sign(g_data, PROFILE, g_data + PROFILE);
	make_file(beside(host, ".port-new-00000abc"), g_data, PROFILE + MARK);
#ifdef __ELF__
	port_host_path("u:\\00000001", host, sizeof(host));
	host_age(host, 1000000000);
#else
	Sleep(PAST_MAKING_MS);
#endif
	g_scanned_until = seconds_now() + 3600;
	port_saves_start();
	g_scanned_until = 0;
	TEST_CHECK("XFindFirstSaveGame", "a first profile waiting beside an empty file survives cleanup",
		list() == 1 && read_back("u:\\00000001\\profile", PROFILE) == 7);
	XDeleteSaveGame("u:\\", g_name);
}

static void broken()
{
	retry_name();
	waiting_profile();
	strange_neighbours();
	lost_names();
	half_made_saves();
#ifdef __ELF__
	strange_dates();
#endif
}

/* one start of the test of a new name: the save an ended program left must
   be the only one in the list, and whole; then it gets the other name */
static int new_name(const char *host, int step)
{
	const bool filled = host && test_same(host, "filled"), end = host && test_same(host, "end");
	const wchar_t *from = g_name, *to = g_other_name;
	Sleep(PAST_MAKING_MS); /* (a save made a moment ago may be another program's) */
	port_saves_start();
	const int listed = list();
	if (!open_save(OPEN_EXISTING, from))
	{
		from = g_other_name;
		to = g_name;
	}
	told_open();
	if (!g_told[0])
	{
		if (!open_save(CREATE_NEW, from))
			return 2;
		CloseHandle(CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
		save_campaign(1);
		save_profile(1);
		tell(0, 1);
		tell(1, 1);
		tell(2, 1);
		tell(3, 1);
	}
	else
	{
		if (!open_save(OPEN_EXISTING, from))
			g_profile[0] = g_campaign[0] = 'q'; /* no save has either name */
		look("campaign", g_campaign, CAMPAIGN, 0);
		look("profile", g_profile, PROFILE, 2);
		WIN32_FIND_DATA data;
		int folders = 0;
		HANDLE find = FindFirstFileA("u:\\0*", &data);
		if (find != INVALID_HANDLE_VALUE)
		{
			do
				folders++;
			while (FindNextFileA(find, &data));
			CloseHandle(find);
		}
		printf("LISTED %d of %d folders\n", listed, folders);
	}
	fflush(NULL);
	if (!end)
	{
		tell(2, g_told[2] + 1);
		watch();
		if (filled)
			g_fill_at = step;
		else
			g_last_call = step;
		g_power = host && test_same(host, "power");
		const bool good = rename_save(from, to, g_told[2]);
		if (good)
			tell(3, g_told[2]);
		unwatch();
		printf("CALLS %d, %s\n", g_calls, good ? "made" : "refused");
		if (g_power)
			power_goes();
	}
	printf("done ok\n");
	return 0;
}

/* ---- the power cut ---- */

/* a save made as the game does it: the profile's file empty, then the
   profile, then a campaign */
static bool record(const char *path, bool refused, bool held)
{
	g_body = SMALL_BODY;
	port_host_path("u:\\", g_record_root, sizeof(g_record_root));
	for (unsigned long end = test_length(g_record_root); end && g_record_root[end - 1] == '/';)
		g_record_root[--end] = 0;
	g_record = HOST_OPEN(__real_)(path, HOST_NEW_FILE, 0644);
	if (g_record < 0)
		return false;
	tell(2, 1);
	bool good = open_save(CREATE_NEW);
	CloseHandle(CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
	good = good && save_profile(1);
	tell(3, 1);
	for (DWORD number = 1; number <= 3; number++)
	{
		if ((refused || held) && number > 1)
			g_refuse_name = -1;
		g_refuse_whole = held && number > 1 ? -1 : 0;
		tell(0, number);
		good = good && save_campaign(number);
		tell(1, number);
	}
	tell(2, 2);
	good = good && save_profile(2);
	tell(3, 2);
	g_refuse_name = g_refuse_whole = 0;
	tell(2, 3);
	good = good && rename_save(g_name, g_other_name, 3);
	tell(3, 3);
	tell(0, 4);
	good = good && open_save(OPEN_EXISTING, g_other_name) && save_campaign(4);
	tell(1, 4);
	/* from here on nothing is promised: whole, or not there */
	tell(1, 0);
	tell(3, 0);
	XDeleteSaveGame("u:\\", g_other_name);
	HOST_CLOSE(__real_)(g_record);
	g_record = -1;
	return good;
}

static void found(const char *what, const char *path, DWORD size)
{
	const DWORD number = read_back(path, size);
	printf("FOUND %s %s %lu\n", what, GetFileAttributesA(path) == 0xFFFFFFFF ? "none" : number ? "whole" : "broken", number);
}

/* a start on a disk after the power was cut; HALO2_PORT_TEST_STEP: the
   number of the saves made here */
static void after(DWORD number)
{
	g_body = SMALL_BODY;
	g_disk_named = true; /* (none to spare: no room is kept, which would be written at each start) */
	port_saves_start();
	const int saves = list();
	const bool there = open_save(OPEN_EXISTING) || open_save(OPEN_EXISTING, g_other_name);
	printf("SAVES %d%s\n", saves, there == (saves > 0) ? "" : ", and none by its name");
	if (there)
	{
		found("campaign", g_campaign, HEADER + g_body);
		found("profile", g_profile, PROFILE);
	}
	else if (open_save(CREATE_NEW))
		CloseHandle(CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
	const bool good = save_profile(number) && save_campaign(number) && campaign_is(number) && read_back(g_profile, PROFILE) == number;
	printf("NEXT %s, %d saves, %d files left\n", good ? "whole" : "broken", list(), left_over());
}

extern "C" int __stdcall QueryPerformanceCounter(unsigned __int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(unsigned __int64 *rate);

static double seconds_now()
{
	unsigned __int64 count = 0, rate = 1;
	QueryPerformanceCounter(&count);
	QueryPerformanceFrequency(&rate);
	return (double)count / (double)rate;
}

static double g_end_at;

static DWORD WINAPI ender(void *)
{
	while (seconds_now() < g_end_at)
		;
	host_end();
	return 0;
}

/* ---- the modes ---- */

static int done(bool good)
{
	printf("done %s\n", good ? "ok" : "with failures");
	return good ? 0 : 1;
}

/* steps or scanner, over one save made here */
static int over_a_save(void (*checks)())
{
	HANDLE file;
	if (!open_save(CREATE_NEW) || (file = CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL)) == INVALID_HANDLE_VALUE)
		return 2;
	CloseHandle(file);
	checks();
	return done(!test_failures);
}

/* as the game starts: the saves listed first, and looked at; made where there are none. false: there is no save */
static bool saves_there()
{
	list();
	if (!open_save(OPEN_ALWAYS))
		return false;
	told_open();
	if (g_told[0])
	{
		look("campaign", g_campaign, CAMPAIGN, 0);
		look("profile", g_profile, PROFILE, 2);
	}
	else
	{
		CloseHandle(CreateFileA(g_profile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
		save_campaign(1);
		save_profile(1);
		tell(0, 1);
		tell(1, 1);
		tell(2, 1);
		tell(3, 1);
	}
	fflush(NULL);
	return true;
}

/* one more save, ended at its call number LAST_CALL, or by what HOST says of the PC */
static int cut_mode(const char *host, int last_call)
{
	if (host && strstr(host, "first"))
	{
		DeleteFileA(g_campaign);
		tell(1, 0);
	}
	tell(0, g_told[0] + 1);
	watch();
	g_last_call = last_call;
	g_power = host && strstr(host, "power") != NULL;
	g_power_names = host && test_same(host, "power names");
	g_server = host && test_same(host, "server");
	if (g_server || (host && test_same(host, "refused")))
		g_refuse_name = -1;
	if (host && (test_same(host, "full") || test_same(host, "no room")))
		g_room = 0;
	if (save_campaign(g_told[0]))
		tell(1, g_told[0]);
	unwatch();
	printf("CALLS %d\ndone ok\n", g_calls);
	if (g_power)
		power_goes(); /* right after the game was told that its save is done */
	return 0;
}

/* saves without an end, until another thread ends the program at a moment that STEP chooses */
static int kill_mode(int step)
{
	/* (a longer time where a save takes longer) */
	double begun = seconds_now();
	DWORD chosen = (DWORD)step * 2654435761u + 12345u;
	tell(0, g_told[0] + 1);
	if (save_campaign(g_told[0]))
		tell(1, g_told[0]);
	begun = seconds_now() - begun;
	chosen = (chosen ^ (chosen >> 15)) * 2246822519u;
	chosen ^= chosen >> 13;
	g_end_at = seconds_now() + begun * 2.5 * (chosen % 10007) / 10007.0;
	CreateThread(NULL, 0, ender, NULL, 0, NULL);
	for (;;)
	{
		tell(2, g_told[2] + 1);
		if (save_profile(g_told[2]))
			tell(3, g_told[2]);
		tell(0, g_told[0] + 1);
		if (save_campaign(g_told[0]))
			tell(1, g_told[0]);
	}
}

/* one of two programs that save side by side for three seconds */
static int pair_mode()
{
	const double until = seconds_now() + 3;
	int made = 0, wrong = 0;
	while (seconds_now() < until)
	{
		wrong += !save_campaign(1000 + made);
		wrong += !save_profile(1000 + made);
		made++;
	}
	printf("PAIR %d made, %d failed\ndone ok\n", made, wrong);
	return 0;
}

int main()
{
	const char *mode = getenv("HALO2_PORT_TEST_MODE"), *host = getenv("HALO2_PORT_TEST_HOST"), *step = getenv("HALO2_PORT_TEST_STEP");
	const int number = step ? atoi(step) : 0;
	test_own_root();
	unwatch();
	if (!mode)
		return 2;
	if (test_same(mode, "broken"))
	{
		broken();
		return done(!test_failures);
	}
	if (test_same(mode, "steps"))
		return over_a_save(steps);
	if (test_same(mode, "scanner"))
		return over_a_save(scanner);
	if (test_same(mode, "rename"))
		return new_name(host, number);
	if (test_same(mode, "record"))
	{
		const char *path = getenv("HALO2_PORT_TEST_RECORD");
		return done(path && record(path, host && test_same(host, "refused"), host && test_same(host, "held")));
	}
	if (test_same(mode, "after"))
	{
		after(step ? (DWORD)number : 1);
		done(true);
		fflush(NULL);
		host_end(); /* (an end by itself waits a moment for the saves) */
	}
	if (host && test_same(host, "full"))
		port_saves_start(); /* the room kept */
	if (!saves_there())
		return 2;
	if (test_same(mode, "cut"))
		return cut_mode(host, number);
	if (test_same(mode, "kill"))
		return kill_mode(number);
	if (test_same(mode, "pair"))
		return pair_mode();
	return 2;
}
