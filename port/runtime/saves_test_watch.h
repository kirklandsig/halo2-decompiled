/* port/runtime/saves_test_watch.h lets saves_test.cpp count, interrupt and
   record the host calls that make a save. The linker's --wrap puts these
   functions in place of the host calls. They can simulate a full disk,
   a server that refuses a call or another program that holds a file.

   Start with watch() and counted() to see how the test selects a call.
   HOST_WRITE shows how the program can stop halfway through a write.
   power_goes() simulates the loss of unflushed data and, when requested,
   name changes. The record mode logs disk operations for power_cut.py. */

enum { HOST_SEEK_SET = 0, HOST_SEEK_CUR = 1, HOST_SEEK_END = 2 };
enum { DESCRIPTOR_LIMIT = 4096, LAST_STANDARD_DESCRIPTOR = 2 };
/* The campaign reserve and the size of a full write to it in save_full_disk.c. */
enum { RESERVE_BYTES = 0x3ff000, RESERVE_WRITE_BYTES = 0x10000 };

/* what is watched: the calls on the save's folder and its files */
static bool g_watch;
static int g_calls, g_last_call;          /* counted, and the one the program ends at (0: none) */
static bool g_end_in_the_save;            /* it ends in the first write into the save itself, whatever its number */
static int g_renames;
static int g_move_error; /* fail a move of a Windows copy folder with this errno */
static int g_moves;
static int g_writes_since_flush;          /* write attempts on all save files since the last flush that the test let through */
static int g_renamed_not_flushed;
static int g_refuse_name, g_refuse_whole; /* renames left to refuse to other names and to .port-whole, -1 for all */
static bool g_refused, g_refuse_open;     /* a rename has been refused, and whether to block writes to the old file */
static const char *g_held_suffix;         /* refuse opens of paths with this suffix */
static const char *g_second_held_suffix;  /* refuse opens for this suffix too */
static bool g_held_from_reading;          /* allow write-only opens for both suffixes */
static bool g_block_rename_and_delete;    /* also block renames and deletes for g_held_suffix alone */
static const char *g_refused_status_suffix; /* refuse status requests for paths ending in this suffix */
static const char *g_unlisted;            /* folder suffix selected for listing failures */
static int g_lists_left;                  /* complete listings allowed before a failure */
static int g_list_ends;                   /* names returned before failure (-1 refuses the whole listing) */
static void *g_ending_list;               /* listing to interrupt */
static int g_names_left;                  /* names left before interrupting it */
static bool g_hold_names;                 /* another program is in the way of each rename to savename.port */
static int g_let_renames = -1;            /* save rename attempts this limit still lets through to the host (-1 means no limit) */
static bool g_break_in_place;             /* each write into a save's own file fails in the middle */
static double g_scanned_until;            /* block read-only opens and renames of .port-new files until this time */
static bool g_fail_flush, g_server;       /* g_fail_flush makes flushes report a disk error.
   g_server makes save file flushes report HOST_NO_CALL. Renames refused
   by g_refuse_name or g_refuse_whole then report HOST_NOT_ALLOWED.
   Other simulated rename refusals still report HOST_REFUSED. */
static long g_room;                       /* bytes the disk still has for second files, -1 for enough */
static int g_fill_at;                     /* the call from which on the disk is full (0: none) */
static bool g_filled;
static long g_filled_room;                /* bytes freed since the disk filled, less any reused */
static long g_has[DESCRIPTOR_LIMIT];      /* bytes already allocated to each save file open for writing, by descriptor */
static int g_reserved;                    /* fallocate64 calls that pass the space check */
static bool g_empty_write;                /* one write makes no progress */
static int g_fail_write;                  /* the write to a second file that fails (0: none) */
/* By descriptor: whether it is a save's file open for writing, and whether it is a second file. A second file is the new form
   of a save's file, written beside the old one (.port-new, savename.new or savename.new-file).
   Once it is whole, the runtime tries to put it in the old one's place. */
static bool g_saves_file[DESCRIPTOR_LIMIT], g_second_file[DESCRIPTOR_LIMIT];
static bool g_disk_named;                 /* override the free space reported by statvfs */
static unsigned long g_disk_room;         /* free bytes to report */
static const char *g_whole_disk;          /* the path of a folder that stands for a whole disk, without its last separator */

#include "saves_test_power.h"

/* the end of the program, at a watched call */
static void end_here()
{
	if (g_power)
		power_goes();
	host_end();
}

/* Stop counting and clear the simulated failures. watch() calls this first, so set a failure after watch().
   g_scanned_until, g_disk_named and the power settings stay as they are. */
static void unwatch()
{
	g_watch = false;
	g_last_call = 0;
	g_end_in_the_save = false;
	g_refuse_name = g_refuse_whole = 0;
	g_refused = g_refuse_open = g_hold_names = g_break_in_place = g_fail_flush = g_empty_write = g_server = g_filled = false;
	g_held_suffix = g_second_held_suffix = g_refused_status_suffix = g_unlisted = NULL;
	g_held_from_reading = g_block_rename_and_delete = false;
	g_lists_left = 0;
	g_list_ends = -1;
	g_let_renames = -1;
	g_move_error = 0;
	g_room = -1;
	g_fill_at = g_fail_write = 0;
	g_filled_room = 0;
}

static void watch()
{
	unwatch();
	g_calls = g_moves = g_renames = g_writes_since_flush = g_renamed_not_flushed = 0;
	g_watch = true;
}

static double seconds_now();

/* whether another program holds a second file against read-only opens and renames just now */
static bool is_scanned(const char *path)
{
	return strstr(path, ".port-new") != NULL && seconds_now() < g_scanned_until;
}

/* Count a watched call and fill the disk at g_fill_at.
   At g_last_call, end here unless this is a write. Return true to let the caller write half first. */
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

/* Find the slash before a numbered test save folder, if any. */
static const char *save_path_start(const char *path) { return strstr(path, "/0000000"); }
static bool is_kept_room(const char *path) { return strstr(path, "/port~saves.room") != NULL; }

/* Only descriptors in this range have slots in the per-file tables. */
static bool tracks_descriptor(int file) { return file >= 0 && file < DESCRIPTOR_LIMIT; }

static bool is_of_a_save(int file) { return tracks_descriptor(file) && g_saves_file[file]; }

/* Account for the space the file needs to reach end bytes. Return true
   if it already has enough space or can get the extra bytes. Once the
   disk fills, only space freed since then is available. Return false
   and set HOST_NO_ROOM if that space runs out. */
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

/* Record format for power_cut.py, one line per event:
   call|file descriptor|first number|second number|path|destination
   Paths are relative to u: and may be empty. An unused number is 0, an unused descriptor is -1.
   A write's bytes follow its line. The two numbers are, for
     open               1 if the call may create the file, and 1 if it empties it
     write              the offset and the number of bytes
     length, room       the end that is set or reserved, and 0
     campaign, profile  the last save begun and the last one done (tell() in saves_test_game.h) */
static int g_record = -1;
static char g_record_root[1100];
static bool g_recorded[DESCRIPTOR_LIMIT];

static bool is_recorded(int file) { return tracks_descriptor(file) && g_recorded[file]; }

/* Return a relative path, empty for the recording root itself.
   Return NULL when recording is off or the path lies outside that root. */
static const char *below_root(const char *path)
{
	if (g_record < 0)
		return NULL;
	unsigned long i = 0;
	while (g_record_root[i] && path[i] == g_record_root[i])
		i++;
	if (g_record_root[i] || (path[i] && path[i] != '/'))
		return NULL;
	return path + i + (path[i] == '/');
}

static void recorded(const char *call, int file, long long first, long long second, const char *path = "", const char *to = "");
static bool ends_so(const char *path, const char *end)
{
	const unsigned long a = test_length(path), b = test_length(end);
	return a >= b && test_same(path + a - b, end);
}

/* Return true if another program holds this path against the requested access. */
static bool blocks_open(const char *path, int access_mode)
{
	if (g_held_from_reading && access_mode == HOST_WRITE_ONLY)
		return false;
	return (g_held_suffix && ends_so(path, g_held_suffix)) ||
		(g_second_held_suffix && ends_so(path, g_second_held_suffix));
}

/* whether another program holds this file against being renamed or deleted */
static bool blocks_rename_or_delete(const char *path)
{
	return g_block_rename_and_delete && g_held_suffix && ends_so(path, g_held_suffix);
}

static void name_changes(const char *from, const char *to);

/* Track whether a power cut would lose the contents of this open file. */
static void update_flush_state(int file, bool unflushed)
{
	const char *path = g_power ? path_of(file) : NULL;
	if (path)
		set_behind(path, unflushed);
}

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
	if (is_of_a_save(file))
	{
		if (counted("write") || (g_end_in_the_save && !g_second_file[file]))
		{
			if (!g_second_file[file])
				printf("CUT in the save itself\n"); /* this end can cost it */
			fflush(NULL);
			HOST_WRITE(__real_)(file, bytes, size / 2);
			update_flush_state(file, true);
			end_here();
		}
		update_flush_state(file, true);
		if (g_watch)
			g_writes_since_flush++;
		if (g_empty_write)
		{
			g_empty_write = false;
			return 0;
		}
		if (g_break_in_place && !g_second_file[file])
		{
			HOST_WRITE(__real_)(file, bytes, size / 2);
			host_error(HOST_FAILS);
			return -1;
		}
		const long end = (long)HOST_PLACE(file, 0, HOST_SEEK_CUR) + (long)size;
		const long more = end - g_has[file];
		if (g_second_file[file] && ((g_fail_write && !--g_fail_write) || (g_room >= 0 && more > g_room)))
		{
			host_error(HOST_NO_ROOM);
			return -1;
		}
		if (g_second_file[file] && g_room >= 0 && more > 0)
			g_room -= more;
		if (!takes_room(file, end))
			return -1;
	}
	else if (g_filled && file > LAST_STANDARD_DESCRIPTOR && size >= RESERVE_WRITE_BYTES)
	{
		host_error(HOST_NO_ROOM); /* (the room kept for a full disk, made again) */
		return -1;
	}
	const bool recording = is_recorded(file);
	const long long place = recording ? HOST_PLACE(file, 0, HOST_SEEK_CUR) : 0;
	const host_write_result done = HOST_WRITE(__real_)(file, bytes, size);
	if (recording && done > 0)
	{
		recorded("write", file, place, done);
		HOST_WRITE(__real_)(g_record, bytes, (unsigned int)done);
	}
	else if (!recording && g_watch && is_of_a_save(file) && !g_second_file[file])
	{
		/* With no spare room, close writes the save in one go. An end after this write cannot spoil it. */
		printf("WROTE the save itself\n");
		fflush(NULL);
	}
	return done;
}

int __cdecl HOST_FLUSH(__real_)(int file);
int __cdecl HOST_FLUSH(__wrap_)(int file)
{
	if (is_of_a_save(file))
	{
		counted("flush");
		if (g_fail_flush || g_server)
		{
			host_error(g_server ? HOST_NO_CALL : HOST_FAILS);
			return -1;
		}
		g_writes_since_flush = 0;
		update_flush_state(file, false);
	}
	if (g_folder_file == file + 1)
		g_name_count = 0;
	const int result = HOST_FLUSH(__real_)(file);
	if (result == 0 && is_recorded(file))
		recorded("flush", file, 0, 0);
	return result;
}

/* Moving a folder must never replace an existing name. It uses a
   different host call from the renames of individual files below. */
static bool refuse_move()
{
	g_moves++;
	if (!g_move_error)
		return false;
	host_error(g_move_error);
	return true;
}

#ifdef __ELF__
int __cdecl __real_renameat2(int from_dir, const char *from, int to_dir, const char *to, unsigned flags);
int __cdecl __wrap_renameat2(int from_dir, const char *from, int to_dir, const char *to, unsigned flags)
{
	return refuse_move() ? -1 : __real_renameat2(from_dir, from, to_dir, to, flags);
}
#else
int __cdecl __real_port_host_move_folder(const char *from, const char *to);
int __cdecl __wrap_port_host_move_folder(const char *from, const char *to)
{
	return refuse_move() ? -1 : __real_port_host_move_folder(from, to);
}
#endif

int __cdecl HOST_RENAME(__real_)(const char *from, const char *to);
int __cdecl HOST_RENAME(__wrap_)(const char *from, const char *to)
{
	if (is_scanned(from) || blocks_rename_or_delete(from) || blocks_rename_or_delete(to) ||
		(g_hold_names && ends_so(to, "savename.port")) || (save_path_start(to) && !g_let_renames))
	{
		host_error(HOST_REFUSED);
		return -1;
	}
	if (save_path_start(to))
	{
		int *refuse = ends_so(to, ".port-whole") ? &g_refuse_whole : &g_refuse_name;
		if (!*refuse || !g_refused)
			counted("rename"); /* Count the first refusal and every attempt passed to the host. */
		if (*refuse)
		{
			g_refused = true;
			if (*refuse > 0)
				--*refuse;
			host_error(g_server ? HOST_NOT_ALLOWED : HOST_REFUSED);
			return -1;
		}
		g_renames++;
		if (g_let_renames > 0)
			g_let_renames--;
		g_renamed_not_flushed += g_writes_since_flush;
		gives_room(to);
		if (g_power)
		{
			name_changes(from, to);
			set_behind(to, is_behind(from));
			set_behind(from, false);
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
	if (blocks_rename_or_delete(path))
	{
		host_error(HOST_REFUSED);
		return -1;
	}
	if (save_path_start(path))
	{
		counted("unlink");
		gives_room(path);
		if (g_power && host_there(path))
		{
			name_changes(path, "");
			set_behind(path, false);
		}
	}
	if (is_kept_room(path) && host_there(path))
	{
		gives_room(path);
		if (g_room >= 0)
			g_room += RESERVE_BYTES;
	}
	const int result = HOST_UNLINK(__real_)(path);
	if (result == 0)
		recorded("unlink", -1, 0, 0, path);
	return result;
}

int __cdecl HOST_MAKE_FOLDER(__real_)(const char *path, unsigned int mode);
int __cdecl HOST_MAKE_FOLDER(__wrap_)(const char *path, unsigned int mode)
{
	if (save_path_start(path) && !host_there(path))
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
	if (save_path_start(path))
		counted("remove folder");
	const int result = HOST_REMOVE_FOLDER(__real_)(path);
	if (result == 0)
		recorded("rmdir", -1, 0, 0, path);
	return result;
}

/* Report the disk's free space. If the host call succeeds and g_disk_named
   is set, use g_disk_room bytes in the host's units. */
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
	const int access_mode = flags & HOST_ACCESS_MASK;
	const bool read_only = access_mode == HOST_READ_ONLY;
	const char *save = save_path_start(path);
	const bool second = save && (strstr(path, ".port-new") || strstr(path, "/savename.new"));
	int file;
	if ((read_only && is_scanned(path)) || blocks_open(path, access_mode))
	{
		host_error(HOST_REFUSED);
		return -1;
	}
	if (save && !read_only)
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
	/* A flush of the save folder makes its name changes permanent. Track its descriptor separately. */
	if (g_power && file >= 0 && save && read_only && !strstr(save + 1, "/"))
		g_folder_file = file + 1;
	else if (g_power && file >= 0 && save && !read_only)
		for (int i = 0; i < MOST_PATHS; i++)
			if (!g_open_file[i])
			{
				g_open_file[i] = file + 1;
				test_copy(g_open_path[i], path);
				break;
			}
	if (tracks_descriptor(file))
	{
		g_saves_file[file] = save && !read_only;
		g_second_file[file] = second;
		if (g_saves_file[file])
		{
			g_has[file] = (long)HOST_PLACE(file, 0, HOST_SEEK_END);
			HOST_PLACE(file, 0, HOST_SEEK_SET);
		}
		g_recorded[file] = below_root(path) != NULL;
		if (g_recorded[file])
			recorded("open", file, flags & HOST_MAKE ? 1 : 0, flags & HOST_EMPTY ? 1 : 0, path);
	}
	return file;
}

/* Refuse both kinds of status request for paths with the selected suffix. */
static bool refuse_status(const char *path)
{
	if (!g_refused_status_suffix || !ends_so(path, g_refused_status_suffix))
		return false;
	host_error(HOST_REFUSED);
	return true;
}

int __cdecl HOST_STATUS(__real_)(const char *path, void *status);
int __cdecl HOST_STATUS(__wrap_)(const char *path, void *status)
{
	return refuse_status(path) ? -1 : HOST_STATUS(__real_)(path, status);
}

int __cdecl HOST_LINK_STATUS(__real_)(const char *path, void *status);
int __cdecl HOST_LINK_STATUS(__wrap_)(const char *path, void *status)
{
	return refuse_status(path) ? -1 : HOST_LINK_STATUS(__real_)(path, status);
}

int __cdecl __real_port_host_folder_identity(const char *folder, unsigned long long identity[2]);
/* Look up the folder's identity. For the folder that represents a whole
   disk, fail if the path lacks its final separator. This simulates a disk
   root that needs the separator, such as "/" on Linux. */
int __cdecl __wrap_port_host_folder_identity(const char *folder, unsigned long long identity[2])
{
	return g_whole_disk && test_same(folder, g_whole_disk) ? -1 : __real_port_host_folder_identity(folder, identity);
}

void *__cdecl HOST_LIST(__real_)(const char *folder);
void *__cdecl HOST_LIST(__wrap_)(const char *folder)
{
	bool truncate_list = false;
	if (g_unlisted && ends_so(folder, g_unlisted))
	{
		if (g_lists_left)
			g_lists_left--;
		else if (g_list_ends < 0)
		{
			host_error(HOST_REFUSED);
			return NULL;
		}
		else
			truncate_list = true;
	}
	void *list = HOST_LIST(__real_)(folder);
	if (truncate_list)
	{
		g_ending_list = list;
		g_names_left = g_list_ends;
	}
	else if (list == g_ending_list)
		g_ending_list = NULL;
	return list;
}

void *__cdecl HOST_NEXT_NAME(__real_)(void *list);
void *__cdecl HOST_NEXT_NAME(__wrap_)(void *list)
{
	if (g_unlisted && list == g_ending_list && !g_names_left--)
	{
		host_error(HOST_FAILS);
		return NULL;
	}
	return HOST_NEXT_NAME(__real_)(list);
}

int __cdecl HOST_CLOSE(__real_)(int file);
int __cdecl HOST_CLOSE(__wrap_)(int file)
{
	if (is_of_a_save(file))
	{
		counted("close");
		g_saves_file[file] = g_second_file[file] = false;
	}
	if (is_recorded(file))
	{
		g_recorded[file] = false;
		recorded("close", file, 0, 0);
	}
	for (int i = 0; i < MOST_PATHS; i++)
		if (g_open_file[i] == file + 1)
			g_open_file[i] = 0;
	if (g_folder_file == file + 1)
		g_folder_file = 0;
	return HOST_CLOSE(__real_)(file);
}

int __cdecl HOST_CUT(__real_)(int file, long long size);
int __cdecl HOST_CUT(__wrap_)(int file, long long size)
{
	if (is_of_a_save(file))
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
	if (result == 0 && is_recorded(file))
		recorded("length", file, size, 0);
	return result;
}

#ifdef __ELF__
int __cdecl __real_fallocate64(int file, int mode, long long offset, long long size);
int __cdecl __wrap_fallocate64(int file, int mode, long long offset, long long size)
{
	if (is_of_a_save(file))
	{
		counted("room");
		if (!takes_room(file, (long)(offset + size)))
			return -1;
		g_reserved++;
	}
	const int result = __real_fallocate64(file, mode, offset, size);
	if (result == 0 && is_recorded(file))
		recorded("room", file, offset + size, 0);
	return result;
}
#endif
}

static void recorded(const char *call, int file, long long first, long long second, const char *path, const char *to)
{
	static char line[2600];
	const char *relative = *path ? below_root(path) : "";
	if (g_record < 0 || !relative)
		return;
	const int length = sprintf(line, "%s|%d|%lld|%lld|%s|%s\n", call, file, first, second, relative,
		*to ? below_root(to) : "");
	HOST_WRITE(__real_)(g_record, line, (unsigned int)length);
}

static void gives_room(const char *path)
{
	int file;
	if (!g_filled || (file = HOST_OPEN(__real_)(path, HOST_READ_ONLY, 0)) < 0)
		return;
	g_filled_room += (long)HOST_PLACE(file, 0, HOST_SEEK_END);
	HOST_CLOSE(__real_)(file);
}

/* ---- the power goes (saves_test_power.h) ---- */

enum { POWER_BLOCK_BYTES = 0x10000 }; /* Copy or zero this many bytes at a time. */

/* Copies a file through the real host calls so the test does not count or interrupt the copy.
   It empties the destination even if the source cannot be opened. */
static void copy_host_file(const char *from, const char *to)
{
	static char bytes[POWER_BLOCK_BYTES];
	const int in = HOST_OPEN(__real_)(from, HOST_READ_ONLY, 0), out = HOST_OPEN(__real_)(to, HOST_NEW_FILE, 0644);
	int size;
	while (in >= 0 && out >= 0 && (size = HOST_READ(in, bytes, sizeof(bytes))) > 0)
		HOST_WRITE(__real_)(out, bytes, size);
	if (in >= 0)
		HOST_CLOSE(__real_)(in);
	if (out >= 0)
		HOST_CLOSE(__real_)(out);
}

/* Record a name change so power_goes() can undo it. An empty source means
   creation. An empty destination means deletion. For a deletion, keep a
   copy of the source. For a rename, keep a copy of any file it replaces. */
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
		static const char pattern[] = "z:\\kept%c.bin";
		char backup[sizeof(pattern)];
		sprintf(backup, pattern, 'a' + g_name_count);
		port_host_path(backup, change->kept, sizeof(change->kept));
		copy_host_file(gone, change->kept);
	}
}

static void power_goes()
{
	static const char nothing[POWER_BLOCK_BYTES] = {0};
	for (int i = 0; i < MOST_PATHS; i++)
	{
		const int file = g_behind[i][0] ? HOST_OPEN(__real_)(g_behind[i], HOST_WRITE_ONLY, 0) : -1;
		if (file < 0)
			continue;
		for (long length = (long)HOST_PLACE(file, 0, HOST_SEEK_END), at = (long)HOST_PLACE(file, 0, HOST_SEEK_SET);
			at < length; at += sizeof(nothing))
			HOST_WRITE(__real_)(file, nothing,
				length - at < (long)sizeof(nothing) ? (unsigned int)(length - at) : sizeof(nothing));
		HOST_CLOSE(__real_)(file);
	}

	/* Undo unflushed name changes in reverse order, restoring any files they displaced. */
	while (g_name_count)
	{
		const s_name_change *change = &g_names[--g_name_count];
		if (change->from[0] && change->to[0])
			HOST_RENAME(__real_)(change->to, change->from);
		else if (change->to[0])
			HOST_UNLINK(__real_)(change->to);
		if (change->kept[0])
			copy_host_file(change->kept, change->to[0] ? change->to : change->from);
	}
}
