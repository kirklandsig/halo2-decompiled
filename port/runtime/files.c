/* port/runtime/files.c: files, directories, attributes, free space and
   file searches, on POSIX calls, with console paths mapped by paths.c.

   What the callers rely on:
   - CreateFileA returns INVALID_HANDLE_VALUE on failure, and the last error
     then tells file not found (2), path not found (3) and access denied (5)
     apart (files.cpp's file_ref_open switch; file_ref_exists tests the
     first two after GetFileAttributesA). The game's dispositions are
     CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING and OPEN_ALWAYS
     (async_open_queue_task's callers, file_copy_open, saved_game_file_tasks.cpp).
   - ReadFile reports the bytes it read and succeeds at the end of a file
     with fewer bytes: file_ref_read sets ERROR_HANDLE_EOF itself when the
     count is short, and adds the count to its position even on failure.
   - SetFilePointer returns the new position (the game compares it with
     the position it asked for) or INVALID_SET_FILE_POINTER; with a high
     word (async_file_tasks.cpp) the position is 64 bits. file_copy_open
     reads the last error right after it and goes on only when it is
     ERROR_SUCCESS, so a move that works clears the last error.
   - GetFileSize returns the size or INVALID_FILE_SIZE (file_copy_open).
   - GetFileAttributesA returns 0xFFFFFFFF for a missing name
     (file_ref_exists); the attribute words the game tests are
     FILE_ATTRIBUTE_DIRECTORY (file_search_next) and NORMAL.
   - GetFileAttributesExA fills the last write time and the size
     (file_ref_modified_time, file_ref_size).
   - file_ref_delete sets a file's attributes to NORMAL before deleting it.
   - A search (file_search_next) lists "." and ".." too and skips them;
     FindNextFileA fails with ERROR_NO_MORE_FILES at the end (content_find_next
     compares 0x12); searches are closed with CloseHandle (file_search_end).
   - Free space: saved_game_storage_blocks.cpp compares the available bytes with what a
     save needs, and rounds a save's size with the cluster size in blocks of
     0x4000. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "host_paths.h"
#include "runtime.h"

#define PORT_PATH_SIZE 1024

/* ---- files being written when the program ends ----

   The game writes a saved file in place: opened for writing alone, over
   the old one, its body, its signature last, then closed
   (signed_file_write_work, saved_game_file_tasks.cpp), on a thread of its own. A
   new save's folder comes first and its files a moment later
   (saved_game_file_allocate_disk_slot, saved_game_catalog.cpp). The console never ended a game in
   the middle of that. A player who closes the window does, and the save is
   then neither the old one nor the new: the game's next start finds it
   damaged. So the end of the program waits here:

   - until no file is open for writing alone, no write is under way and no
     save's folder is being made or removed, and PORT_WRITING_QUIET_MS have
     passed since the last of them (the next file of the same save);
   - after PORT_WRITING_NEW_MS no other thread begins one more: it stays in
     its call until the process ends. A program that saves again and again
     is not cut either;
   - PORT_WRITING_MOST_MS at most: a disk that hangs must not keep a closed
     game.

   The map copies are open for reading and writing as long as the game
   runs, so of those files only each write counts, and no quiet after it. */
#define PORT_WRITING_QUIET_MS 250
#define PORT_WRITING_NEW_MS 1000
#define PORT_WRITING_MOST_MS 3000

static pthread_mutex_t port_writing_lock = PTHREAD_MUTEX_INITIALIZER;
/* under the lock: how many are under way, the saves among them, whether no
   more may begin, and when the last file or folder of a save was done (0:
   none was) */
static int port_writing, port_writing_saves, port_writing_over, port_writing_registered;
static int64_t port_writing_last;
static __thread int port_writing_ender; /* set on the thread that ends the program */

static int64_t port_writing_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void port_writing_pause(int milliseconds)
{
	struct timespec time = {milliseconds / 1000, milliseconds % 1000 * 1000000L};
	nanosleep(&time, NULL);
}

void port_files_finish(void)
{
	int64_t start = port_writing_now(), now;
	port_writing_ender = 1;
	for (;;)
	{
		int done;
		now = port_writing_now();
		pthread_mutex_lock(&port_writing_lock);
		if (now - start >= PORT_WRITING_NEW_MS)
			port_writing_over = 1;
		done = now - start >= PORT_WRITING_MOST_MS || (!port_writing && (port_writing_over || !port_writing_last ||
			now - port_writing_last >= PORT_WRITING_QUIET_MS));
		if (done)
			port_writing_over = 1;
		pthread_mutex_unlock(&port_writing_lock);
		if (done)
			return;
		port_writing_pause(5);
	}
}

void port_writing_begin(int save)
{
	int first;
	pthread_mutex_lock(&port_writing_lock);
	while (port_writing_over && !port_writing_ender)
	{
		pthread_mutex_unlock(&port_writing_lock);
		port_writing_pause(1000);
		pthread_mutex_lock(&port_writing_lock);
	}
	port_writing++;
	port_writing_saves += save;
	first = !port_writing_registered;
	port_writing_registered = 1;
	pthread_mutex_unlock(&port_writing_lock);
	/* at the first write, so that it comes before the exit-time functions
	   registered as the program began (the sound's end and the like), which
	   may take long. Not under the lock: Windows's C library lets nobody
	   register one while it runs them, and one of them may write too */
	if (first)
		atexit(port_files_finish);
}

void port_writing_end(int save)
{
	int64_t now = save ? port_writing_now() : 0;
	pthread_mutex_lock(&port_writing_lock);
	port_writing--;
	port_writing_saves -= save;
	if (save)
		port_writing_last = now;
	pthread_mutex_unlock(&port_writing_lock);
}

int PORT_HOST_CALL port_host_saves_rest(void)
{
	int64_t rest;
	pthread_mutex_lock(&port_writing_lock);
	rest = port_writing_saves ? 0 : port_writing_last ? port_writing_now() - port_writing_last : -1;
	pthread_mutex_unlock(&port_writing_lock);
	return rest > 0x7fffffff ? 0x7fffffff : (int)rest;
}

/* ---- open files ---- */

/* the bytes of an unbuffered file that may wait in the PC's memory
   (port_behind_next) */
#define PORT_BEHIND_LEAST (1u << 20)
#define PORT_BEHIND_MOST (8u << 20)
#define PORT_FLUSH_SLOW_MS 160
#define PORT_BEHIND_REST 16

struct port_file
{
	int written; /* open for writing alone: counted above until it is closed */
	int descriptor; /* -1 until CreateFileA has the host's file */
	char drive; /* the console drive it is on, a small letter */
	char *delete_path; /* FILE_FLAG_DELETE_ON_CLOSE: removed at close */
	int saved;       /* a file of a save (below): on the disk before its close is done */
	int failed;      /* a write did not work */
	int unbuffered;  /* FILE_FLAG_NO_BUFFERING: never far ahead of the disk (port_WriteFile) */
	DWORD behind;    /* of such a file: the bytes written since its last flush, */
	DWORD behind_most; /* how many there may be, */
	int behind_rest; /* for how many flushes that is not tried with more, */
	int64_t behind_took; /* and the milliseconds a flush of half as many took */
	int owed;        /* and the errno of a flush that failed, for the next write to give */
	char *save_path; /* the file a side file takes the place of; NULL without one */
	char *place;     /* a save's file: its host path */
	enum { PORT_WAS_WHOLE, PORT_WAS_NOTHING, PORT_WAS_ABSENT } before; /* what was there before one written in place */
	int may_have_room; /* the room kept for a full disk is for this file */
	char *gathered;  /* what one written in place is to hold, until its close; NULL without */
	off_t gathered_size; /* stays positive until close if the lock was made */
	pthread_mutex_t gathered_lock;
	struct port_file *next_save; /* the open files with a side file */
};

/* ---- a save's files ----

   The game writes a save over the old one in place: an empty header, the
   body, the header, the signature (signed_file_write_work,
   saved_game_file_tasks.cpp). A program that ends in between by a crash, a kill or
   the PC's power leaves neither the old save nor the new, and the game
   throws away what it finds. Nor does it flush the file, so for half a
   minute after a save that was finished a power cut could leave parts of
   both. So a file in a save's folder that the game opens for writing alone
   is written beside the old one, if there is one, and as the game closes it,
   in this order:

   - NAME.port-new-NUMBER is written, and flushed to the disk. A program that
     ends here leaves the old file as it was. The number is this program's
     own: two copies of the game may have one folder of saves;
   - it is renamed to NAME.port-whole. From here on that file is the save,
     whatever NAME holds;
   - it is renamed to NAME. Where the system refuses that for longer than
     PORT_SAVE_PATIENCE_MS (on Windows another program may hold the old file:
     a virus scanner, a backup), its bytes are written into NAME and it is
     deleted after that.

   A NAME.port-whole that is still there belongs in NAME's place: a program
   ended in one of the last steps. port_save_settle puts it there, as the
   game lists its saves, opens one by its name, or opens the file.

   When a write failed the old file stays, or there is none.

   A full disk has no room for a second campaign (4 MB). The game would not
   say that a campaign could not be saved: its screen waits for the save's
   end and does not ask how it went (saved_game_batch_on_poll). So the save must work
   there too. PORT_SAVE_ROOM_FILE beside the saves keeps that much room; it
   is given up when a second file finds none, and made again when the old
   save has gone. Without it, as on a disk that was all but full from the
   start, the game's file is written in place over the old one, whose room is
   enough. What the game writes is gathered in memory then and goes to the
   disk in one go at the close: an end before that leaves the old one whole,
   and only one in that very write costs it. */
#define PORT_SAVE_SIDE ".port-new-"
#define PORT_SAVE_WHOLE ".port-whole"
#define PORT_SAVE_PATIENCE_MS 1000
#define PORT_SAVE_AGAIN_MS 20
/* a side file this much older than one made now has no writer any more: its
   program has ended. (One that was only stopped cannot put its file in place
   then, and the save there is stays.) */
#define PORT_SAVE_LEFT_SECONDS 30
#define PORT_SAVE_PATH_SIZE (PORT_PATH_SIZE + 32)
#define PORT_SAVE_CAMPAIGN_FILE "/auxilary.bin"
#define PORT_SAVE_ROOM_FILE "port~saves.room"
#define PORT_SAVE_GATHERED 0x400000 /* the largest file gathered: more than a campaign */
#define PORT_SAVE_ROOM 0x3ff000 /* a campaign's 0x3fe014 bytes, in whole blocks */
/* what the game looks for before a player signs in: 281 blocks of 16 KB
   (minimal_storage_size_in_blocks, window_manager.cpp). With less it shows a
   page whose first choice ends the program */
#define PORT_SAVE_ROOM_WANTED 0x464000

static pthread_mutex_t port_save_files_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_file *port_save_files; /* under the lock */

/* whether a host path is a file in a save's folder: 8 hex digits, with the
   save's name in it (console.c) */
static int port_file_of_save(const char *host_path)
{
	char path[PORT_SAVE_PATH_SIZE];
	const char *name = strrchr(host_path, '/');
	struct stat status;
	int i;
	if (!name || name - host_path < 9 || name[-9] != '/')
		return 0;
	for (i = 1; i <= 8; i++)
		if (!((name[-i] >= '0' && name[-i] <= '9') || (name[-i] >= 'A' && name[-i] <= 'F')))
			return 0;
	snprintf(path, sizeof(path), "%.*s/savename.port", (int)(name - host_path), host_path);
	return stat(path, &status) == 0;
}

static void port_side_name(const char *host_path, char *side, size_t size)
{
	static unsigned long number; /* threads that make it at once make the same or the last */
	if (!__atomic_load_n(&number, __ATOMIC_RELAXED))
	{
		struct timespec now;
		unsigned long made, none = 0;
		clock_gettime(CLOCK_REALTIME, &now);
#ifdef _WIN32
		made = port_host_process_id();
#else
		made = (unsigned long)getpid();
#endif
		made = ((made * 2654435761ul) ^ (unsigned long)now.tv_nsec ^ ((unsigned long)now.tv_sec << 12)) & 0xfffffffful;
		__atomic_compare_exchange_n(&number, &none, made ? made : 1, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
	}
	snprintf(side, size, "%s" PORT_SAVE_SIDE "%08lx", host_path, __atomic_load_n(&number, __ATOMIC_RELAXED));
}

/* ---- room for one more campaign ---- */

static int port_save_room_given; /* given up by this program and not made again yet */

/* the room given up for a file of a save: whether there was any */
static int port_save_room_give(const char *host_path)
{
	char path[PORT_SAVE_PATH_SIZE];
	const char *name = strrchr(host_path, '/');
	snprintf(path, sizeof(path), "%.*s" PORT_SAVE_ROOM_FILE, (int)(name - host_path) - 8, host_path);
	if (unlink(path) != 0)
		return 0;
	__atomic_store_n(&port_save_room_given, 1, __ATOMIC_RELAXED);
	return 1;
}

/* written, and not only given its length: most systems keep no room for a
   length alone */
void port_save_room_keep(const char *host_root)
{
	char path[PORT_SAVE_PATH_SIZE];
	struct statvfs disk;
	struct stat status;
	uint64_t room;
	char *block;
	int file, left = PORT_SAVE_ROOM;
	const int e = errno;
	snprintf(path, sizeof(path), "%s/" PORT_SAVE_ROOM_FILE, host_root);
	if (lstat(path, &status) == 0 && status.st_size == PORT_SAVE_ROOM)
		left = 0;
	__atomic_store_n(&port_save_room_given, left != 0, __ATOMIC_RELAXED);
	if (statvfs(host_root, &disk) != 0)
	{
		errno = e;
		return;
	}
	room = (uint64_t)disk.f_bavail * disk.f_frsize;
	/* never the room that the game misses then: with it the player signs in */
	if (!left && room < PORT_SAVE_ROOM_WANTED && room + PORT_SAVE_ROOM >= PORT_SAVE_ROOM_WANTED && unlink(path) == 0)
		__atomic_store_n(&port_save_room_given, 1, __ATOMIC_RELAXED);
	/* (no try where it cannot work: it would fill the disk for a moment) */
	if (!left || room < PORT_SAVE_ROOM || (room >= PORT_SAVE_ROOM_WANTED && room - PORT_SAVE_ROOM < PORT_SAVE_ROOM_WANTED))
	{
		errno = e;
		return;
	}
	file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	block = (char *)calloc(1, 0x10000);
	while (file >= 0 && block && left > 0)
	{
		const ssize_t n = write(file, block, left < 0x10000 ? (size_t)left : 0x10000);
		if (n <= 0)
			break;
		left -= (int)n;
	}
	free(block);
	if (file >= 0)
	{
		if (close(file) != 0 || left > 0)
			unlink(path); /* no part of it: the player's own files need the room */
		else
			__atomic_store_n(&port_save_room_given, 0, __ATOMIC_RELAXED);
	}
	errno = e;
}

/* a file's bytes written over another's: 0, or errno's number */
static int port_file_copy(int from, int to)
{
	const size_t size = 0x100000;
	char *block = (char *)malloc(size);
	int e = block ? 0 : ENOMEM;
	while (!e)
	{
		ssize_t got = read(from, block, size), at = 0;
		if (got == 0)
			break;
		if (got < 0 && errno != EINTR)
			e = errno;
		while (!e && at < got)
		{
			const ssize_t n = write(to, block + at, (size_t)(got - at));
			if (n > 0)
				at += n;
			else if (n == 0 || errno != EINTR)
				e = n == 0 ? ENOSPC : errno;
		}
	}
	free(block);
	return e;
}

/* a file on the disk. Not every file system has the call (EINVAL), and
   EBADF is all the Windows C library says of a failure it has no word for
   (console.c) */
static int port_file_flush(int descriptor)
{
	return fsync(descriptor) != 0 && errno != EINVAL && errno != EBADF ? errno : 0;
}

/* how many bytes the next flush of an unbuffered file is for, after one that
   TOOK so many milliseconds. A flush holds up the game's reads, so on a slow
   disk it is for few bytes. But each also moves the disk's head, and beside
   another program's work it is slow whatever its size, so it is for as many
   as do not make it longer: twice as many are tried, and given up for a while
   where that flush is a slow one and half as long again as the last */
static void port_behind_next(struct port_file *file, int64_t took)
{
	if (took > PORT_FLUSH_SLOW_MS && took > file->behind_took + file->behind_took / 2 && file->behind_most > PORT_BEHIND_LEAST)
	{
		file->behind_most /= 2;
		file->behind_rest = PORT_BEHIND_REST;
	}
	else if (file->behind_rest)
		file->behind_rest--;
	else if (file->behind_most < PORT_BEHIND_MOST)
	{
		file->behind_took = took;
		file->behind_most *= 2;
	}
}

/* the folder's own entry on the disk (Windows keeps its names in a journal
   and has no such call) */
static void port_folder_flush(const char *host_path)
{
#ifndef _WIN32
	char folder[PORT_PATH_SIZE];
	const char *name = strrchr(host_path, '/');
	int file;
	snprintf(folder, sizeof(folder), "%.*s", (int)(name - host_path), host_path);
	file = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (file >= 0)
	{
		fsync(file);
		close(file);
	}
#else
	(void)host_path;
#endif
}

/* a rename, tried again until a time while another program may be in its way:
   0, or errno's number. (EPERM is what a folder on a server gives that puts
   no file in another's place at all: waiting does not help there) */
static int port_rename_until(const char *from, const char *to, int64_t until)
{
	while (rename(from, to) != 0)
	{
		const int e = errno;
		if ((e != EACCES && e != EBUSY) || port_writing_now() >= until)
			return e;
		port_writing_pause(PORT_SAVE_AGAIN_MS);
	}
	return 0;
}

/* a whole file, on the disk, in the place of the game's: 0, or errno's
   number, and then the whole one is still there */
static int port_whole_in_place(const char *whole, const char *host_path, int64_t until)
{
	struct stat status;
	int from, to, e = port_rename_until(whole, host_path, until);
	if (!e)
	{
		port_folder_flush(host_path);
		return 0;
	}
	/* no whole file any more: another thread, or another copy of the game,
	   has put it in place */
	if (e == ENOENT && lstat(whole, &status) != 0 && stat(host_path, &status) == 0)
		return 0;
	from = open(whole, O_RDONLY | O_CLOEXEC);
	to = from < 0 ? -1 : open(host_path, O_WRONLY | O_CREAT | O_CLOEXEC, 0666);
	if (to >= 0)
	{
		/* over the old bytes, and cut to its length last: a file that keeps
		   its room needs no more of the disk's */
		e = port_file_copy(from, to);
		if (!e && (fstat(from, &status) != 0 || ftruncate(to, status.st_size) != 0))
			e = errno;
		if (!e)
			e = port_file_flush(to);
		if (close(to) != 0 && !e)
			e = errno;
	}
	if (from >= 0)
		close(from);
	if (!e)
		unlink(whole);
	return e;
}

/* the whole file a program that ended has left beside the game's put in its
   place. newest: the file that holds the save now, which is still the whole
   one where another program holds the game's */
static void port_file_settle(const char *host_path, char *newest, size_t size)
{
	struct stat status;
	snprintf(newest, size, "%s" PORT_SAVE_WHOLE, host_path);
	if (lstat(newest, &status) != 0 || port_whole_in_place(newest, host_path, 0) == 0)
		snprintf(newest, size, "%s", host_path);
}

void port_save_settle(const char *folder)
{
	const size_t end = sizeof(PORT_SAVE_WHOLE) - 1;
	DIR *directory = opendir(folder);
	struct dirent *entry;
	if (!directory)
		return;
	while ((entry = readdir(directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 256], newest[PORT_SAVE_PATH_SIZE];
		const size_t length = strlen(entry->d_name);
		if (length <= end || strcmp(entry->d_name + length - end, PORT_SAVE_WHOLE) != 0)
			continue;
		if (snprintf(path, sizeof(path), "%s/%.*s", folder, (int)(length - end), entry->d_name) < PORT_PATH_SIZE)
			port_file_settle(path, newest, sizeof(newest));
	}
	closedir(directory);
}

/* the side files that programs which ended have left of one of the game's
   files, away; descriptor: the one made now */
static void port_side_clear(const char *host_path, int descriptor)
{
	char path[PORT_PATH_SIZE + 256];
	const char *name = strrchr(host_path, '/') + 1;
	const size_t length = strlen(name), mark = sizeof(PORT_SAVE_SIDE) - 1;
	struct stat now, status;
	struct dirent *entry;
	DIR *directory;
	if (fstat(descriptor, &now) != 0)
		return;
	snprintf(path, sizeof(path), "%.*s", (int)(name - 1 - host_path), host_path);
	directory = opendir(path);
	if (!directory)
		return;
	while ((entry = readdir(directory)) != NULL)
	{
		long long apart;
		if (strncmp(entry->d_name, name, length) != 0 || strncmp(entry->d_name + length, PORT_SAVE_SIDE, mark) != 0)
			continue;
		snprintf(path, sizeof(path), "%.*s%s", (int)(name - host_path), host_path, entry->d_name);
		if (stat(path, &status) != 0)
			continue;
		/* the file system's own times, whatever the PC's clock says now */
		apart = (long long)now.st_mtim.tv_sec - (long long)status.st_mtim.tv_sec;
		if (apart > PORT_SAVE_LEFT_SECONDS || apart < -PORT_SAVE_LEFT_SECONDS)
			unlink(path);
	}
	closedir(directory);
}

/* whether a call failed because another program has the file open: Windows
   says so, and a Windows PC's folder on the network does to Linux. (There
   EACCES is the file's own rights, the player's choice) */
static int port_file_is_held(int e)
{
#ifdef _WIN32
	return e == EACCES;
#else
	return e == EBUSY || e == ETXTBSY;
#endif
}

/* the save there is, opened to be read, if the game may write it: only its
   end needs more than that of a file another program holds. -1 for one that
   may not be written, or that nobody may open for longer than the patience */
static int port_old_open(const char *host_path, unsigned int mode)
{
	const int64_t until = port_writing_now() + PORT_SAVE_PATIENCE_MS;
	for (;;)
	{
		int file = open(host_path, O_RDWR | O_CLOEXEC);
		if (file >= 0 || !port_file_is_held(errno) || !(mode & 0222))
			return file;
		file = open(host_path, O_RDONLY | O_CLOEXEC);
		if (file >= 0 || !port_file_is_held(errno) || port_writing_now() >= until)
			return file;
		port_writing_pause(PORT_SAVE_AGAIN_MS);
	}
}

/* the side file for a save's file, holding what the one that is there does
   (newest: port_file_settle) unless it is to be emptied: its descriptor, or
   -1 when the game's file is to be written in place. One that is not there
   yet has a side file too, so that a cut one never has the save's name */
static int port_side_open(struct port_file *file, const char *host_path, const char *newest, int open_flags)
{
	char side[PORT_SAVE_PATH_SIZE];
	struct stat status;
	struct port_file *other;
	const int there = lstat(host_path, &status) == 0;
	int from = -1, to, e;
	/* a link is not replaced: the file it names is the player's choice */
	if (there ? !S_ISREG(status.st_mode) : errno != ENOENT || !(open_flags & O_CREAT) || strcmp(newest, host_path) != 0)
		return -1;
	/* one the game may not write is refused as before, by the open in place */
	if (there)
	{
		from = port_old_open(host_path, status.st_mode);
		if (from >= 0 && strcmp(newest, host_path) != 0)
		{
			close(from);
			from = open(newest, O_RDONLY | O_CLOEXEC);
		}
		if (from < 0)
			return -1;
	}
	file->save_path = strdup(host_path);
	pthread_mutex_lock(&port_save_files_lock);
	for (other = port_save_files; other && file->save_path && strcmp(other->save_path, host_path) != 0;)
		other = other->next_save;
	if (other || !file->save_path)
	{
		/* open for writing twice at once */
		pthread_mutex_unlock(&port_save_files_lock);
		free(file->save_path);
		file->save_path = NULL;
		if (from >= 0)
			close(from);
		return -1;
	}
	file->next_save = port_save_files;
	port_save_files = file;
	pthread_mutex_unlock(&port_save_files_lock);
	port_side_name(host_path, side, sizeof(side));
	for (;;)
	{
		to = open(side, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
		e = to < 0 ? errno : 0;
		if (!e)
			port_side_clear(host_path, to);
		if (!e && there && !(open_flags & O_TRUNC))
			e = port_file_copy(from, to);
		if (e != ENOSPC || !file->may_have_room || !port_save_room_give(host_path))
			break;
		if (to >= 0)
			close(to);
		if (from >= 0)
			lseek(from, 0, SEEK_SET);
	}
#ifndef _WIN32
	if (!e && there)
		(void)!fchmod(to, status.st_mode & 0777);
#endif
	if (from >= 0)
		close(from);
	if (!e && lseek(to, 0, SEEK_SET) == 0)
		return to;
	if (to >= 0)
	{
		close(to);
		unlink(side);
	}
	return -1;
}

/* a save that has to be written in place: its bytes in memory, for the game to
   write over. Without the memory it writes to the file */
static void port_save_gather(struct port_file *file, const char *host_path)
{
	struct stat status;
	off_t got = 0;
	const int from = open(host_path, O_RDONLY | O_CLOEXEC);
	if (from < 0)
		return;
	if (fstat(from, &status) == 0 && status.st_size > 0 && status.st_size <= PORT_SAVE_GATHERED &&
		(file->gathered = (char *)malloc((size_t)status.st_size)) != NULL)
	{
		while (got < status.st_size)
		{
			const ssize_t n = read(from, file->gathered + got, (size_t)(status.st_size - got));
			if (n <= 0)
				break;
			got += n;
		}
		if (got == status.st_size && pthread_mutex_init(&file->gathered_lock, NULL) == 0)
			file->gathered_size = got;
		else
		{
			free(file->gathered);
			file->gathered = NULL;
		}
	}
	close(from);
}

/* what was gathered, into the file; later writes go there too. 0, or
   errno's number */
static int port_save_gathered_out(struct port_file *file)
{
	const off_t position = lseek(file->descriptor, 0, SEEK_CUR);
	off_t done = 0;
	int e = position < 0 || lseek(file->descriptor, 0, SEEK_SET) != 0 ? errno : 0;
	while (!e && done < file->gathered_size)
	{
		const ssize_t n = write(file->descriptor, file->gathered + done, (size_t)(file->gathered_size - done));
		if (n > 0)
			done += n;
		else if (n == 0 || errno != EINTR)
			e = n == 0 ? EIO : errno;
	}
	if (!e && lseek(file->descriptor, position, SEEK_SET) != position)
		e = errno;
	free(file->gathered);
	file->gathered = NULL;
	if (e)
		__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
	return e;
}

/* a write that lies within the gathered bytes: 1; else they go out first,
   and the write is the file's: 0 (-1 when that failed) */
static int port_save_gathered_write(struct port_file *file, const void *buffer, DWORD size)
{
	const off_t position = lseek(file->descriptor, 0, SEEK_CUR);
	int e;
	if (position >= 0 && position + (off_t)size <= file->gathered_size &&
		lseek(file->descriptor, position + (off_t)size, SEEK_SET) == position + (off_t)size)
	{
		memcpy(file->gathered + position, buffer, size);
		return 1;
	}
	e = port_save_gathered_out(file);
	errno = e;
	return e ? -1 : 0;
}

static void port_side_forget(struct port_file *file)
{
	struct port_file **at = &port_save_files;
	pthread_mutex_lock(&port_save_files_lock);
	while (*at && *at != file)
		at = &(*at)->next_save;
	if (*at)
		*at = file->next_save;
	pthread_mutex_unlock(&port_save_files_lock);
	free(file->save_path);
	file->save_path = NULL;
}

/* the side file, closed and on the disk, in the place of the game's: 0, or
   errno's number */
static int port_side_commit(const char *side, const char *host_path)
{
	char whole[PORT_SAVE_PATH_SIZE];
	const int64_t until = port_writing_now() + PORT_SAVE_PATIENCE_MS;
	snprintf(whole, sizeof(whole), "%s" PORT_SAVE_WHOLE, host_path);
	/* (a new file is what a virus scanner looks at first) */
	return port_whole_in_place(port_rename_until(side, whole, until) == 0 ? whole : side, host_path, until);
}

/* a save's file was closed, E its error: what follows */
static void port_save_file_end(struct port_file *file, int e)
{
	if (!e && !file->failed)
		port_save_file_done(file->place); /* console.c */
	else if (!file->save_path && file->before == PORT_WAS_ABSENT)
		unlink(file->place); /* no part of a save that could not be written */
	if (__atomic_load_n(&port_save_room_given, __ATOMIC_RELAXED))
	{
		char root[PORT_PATH_SIZE];
		snprintf(root, sizeof(root), "%.*s", (int)(strrchr(file->place, '/') - file->place) - 9, file->place);
		port_save_room_keep(root);
	}
}

static void port_file_close(void *object)
{
	struct port_file *file = (struct port_file *)object;
	if (file->descriptor >= 0)
	{
		int e = file->gathered && !file->failed ? port_save_gathered_out(file) : 0;
		if (!e && file->saved && !file->failed)
			e = port_file_flush(file->descriptor);
		if ((e || file->failed) && file->place && !file->save_path && file->before != PORT_WAS_WHOLE)
			(void)!ftruncate(file->descriptor, 0);
		/* a disk on a network may say only now that a write failed */
		if (close(file->descriptor) != 0 && !e)
			e = errno;
		if (file->save_path)
		{
			char side[PORT_SAVE_PATH_SIZE];
			port_side_name(file->save_path, side, sizeof(side));
			if (e || file->failed)
				unlink(side);
			else
				e = port_side_commit(side, file->save_path);
		}
		if (e)
			port_drive_fault(file->drive, e, PORT_DRIVE_WRITE);
		if (file->place)
			port_save_file_end(file, e);
		if (file->delete_path)
			unlink(file->delete_path);
	}
	if (file->save_path)
		port_side_forget(file);
	if (file->written)
		port_writing_end(1);
	if (file->gathered_size)
		pthread_mutex_destroy(&file->gathered_lock);
	free(file->gathered);
	free(file->place);
	free(file->delete_path);
	free(file);
}

/* the file behind a handle, held until port_handle_drop: when another
   thread closes the handle meanwhile, the host's file stays open until the
   call is done with it (handles.c) */
static struct port_file *port_file_hold(HANDLE handle)
{
	return (struct port_file *)port_handle_hold(handle, PORT_HANDLE_FILE);
}

/* A write in memory moves the host position and copies the bytes in
   separate steps. Keep them together, including the switch to disk. */
static struct port_file *port_position_hold(HANDLE handle)
{
	struct port_file *file = port_file_hold(handle);
	if (file && file->gathered_size)
		pthread_mutex_lock(&file->gathered_lock);
	return file;
}

static void port_position_drop(HANDLE handle, struct port_file *file)
{
	if (file->gathered_size)
		pthread_mutex_unlock(&file->gathered_lock);
	port_handle_drop(handle);
}

/* the last error for a failed host call on a path */
static void port_path_error(const char *host_path, int e)
{
	port_set_error(port_error_from_errno(e, port_parent_exists(host_path)));
}

PORT_EXPORT(CreateFileA, "_CreateFileA@28");
HANDLE WINAPI port_CreateFileA(const char *path, DWORD access, DWORD share_mode, void *security,
	DWORD creation_disposition, DWORD flags, HANDLE template_file)
{
	char host_path[PORT_PATH_SIZE], newest[PORT_SAVE_PATH_SIZE];
	int open_flags;
	int descriptor, written;
	DWORD error;
	struct stat status;
	struct port_file *file;
	HANDLE handle;
	(void)share_mode; /* see the README: sharing is not enforced */
	(void)security;
	(void)template_file;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
	{
		port_drive_fault(port_path_drive(path), errno, PORT_DRIVE_READ); /* a folder that cannot be listed */
		return INVALID_HANDLE_VALUE;
	}
	if ((access & GENERIC_READ) && (access & GENERIC_WRITE))
		open_flags = O_RDWR;
	else if (access & GENERIC_WRITE)
		open_flags = O_WRONLY;
	else
		open_flags = O_RDONLY;
	switch (creation_disposition)
	{
	case CREATE_NEW: open_flags |= O_CREAT | O_EXCL; break;
	case CREATE_ALWAYS: open_flags |= O_CREAT | O_TRUNC; break;
	case OPEN_EXISTING: break;
	case OPEN_ALWAYS: open_flags |= O_CREAT; break;
	case TRUNCATE_EXISTING: open_flags |= O_TRUNC; break;
	default:
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	/* the handle and the memory first, the host's file last: a call that
	   finds no room for them must not have made a file, or emptied one */
	file = (struct port_file *)calloc(1, sizeof(*file));
	if (file)
	{
		file->descriptor = -1;
		file->drive = port_path_drive(path);
		file->unbuffered = (flags & FILE_FLAG_NO_BUFFERING) != 0;
		file->behind_most = PORT_BEHIND_LEAST;
	}
	if (!file || ((flags & FILE_FLAG_DELETE_ON_CLOSE) && !(file->delete_path = strdup(host_path))))
	{
		free(file);
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	handle = port_handle_new(PORT_HANDLE_FILE, file, port_file_close);
	if (!handle)
	{
		port_file_close(file);
		return INVALID_HANDLE_VALUE;
	}
	/* the game's lists on z: and n: (the players it met, what it downloaded)
	   may stay open until the program ends: no end waits for those */
	written = (open_flags & (O_RDONLY | O_WRONLY | O_RDWR)) == O_WRONLY;
	if (written && file->drive != 'z' && file->drive != 'n')
	{
		port_writing_begin(1);
		file->written = 1;
	}
	descriptor = -1;
	newest[0] = 0;
	if (port_file_of_save(host_path))
	{
		port_file_settle(host_path, newest, sizeof(newest));
		file->saved = written;
		if (written && !file->delete_path && (file->place = strdup(host_path)) != NULL)
		{
			/* (not for a new save: the game says so when that has no room) */
			file->may_have_room = strcmp(strrchr(host_path, '/'), PORT_SAVE_CAMPAIGN_FILE) == 0 ||
				(stat(newest, &status) == 0 && status.st_size > 0);
			if (!(open_flags & O_EXCL))
				descriptor = port_side_open(file, host_path, newest, open_flags);
			if (descriptor < 0)
				file->before = stat(newest, &status) != 0 ? PORT_WAS_ABSENT : port_save_file_whole(newest) ? PORT_WAS_WHOLE :
					PORT_WAS_NOTHING;
		}
	}
	if (descriptor < 0)
	{
		const int read_only = newest[0] && (open_flags & (O_RDONLY | O_WRONLY | O_RDWR | O_TRUNC)) == O_RDONLY;
		if (file->save_path)
			port_side_forget(file);
		descriptor = open(read_only ? newest : host_path, open_flags | O_CLOEXEC, 0666);
		/* written in place: what the game's file is to hold is what this
		   call's caller writes, not an older whole one's */
		if (descriptor >= 0 && !read_only && newest[0] && strcmp(newest, host_path) != 0)
			unlink(newest);
	}
	/* a directory is not a file the game can open */
	if (descriptor >= 0 && fstat(descriptor, &status) == 0 && S_ISDIR(status.st_mode))
	{
		close(descriptor);
		descriptor = -1;
		errno = EISDIR;
	}
	if (descriptor < 0)
	{
		if (errno != EISDIR)
			port_drive_fault(file->drive, errno, open_flags & (O_WRONLY | O_RDWR) ? PORT_DRIVE_WRITE : PORT_DRIVE_READ);
		error = errno == EEXIST ? PORT_ERROR_ALREADY_EXISTS : port_error_from_errno(errno, port_parent_exists(host_path));
		port_handle_close(handle);
		port_set_error(error);
		return INVALID_HANDLE_VALUE;
	}
	file->descriptor = descriptor;
	if (file->place && !file->save_path && file->before != PORT_WAS_ABSENT && !(open_flags & O_TRUNC) && strcmp(newest, host_path) == 0)
		port_save_gather(file, host_path);
	port_set_error(ERROR_SUCCESS);
	return handle;
}

PORT_EXPORT(ReadFile, "_ReadFile@20");
BOOL WINAPI port_ReadFile(HANDLE handle, void *buffer, DWORD size, DWORD *bytes_read, void *overlapped)
{
	struct port_file *file = port_file_hold(handle);
	DWORD total = 0;
	BOOL result = TRUE;
	(void)overlapped; /* the game passes NULL */
	if (bytes_read)
		*bytes_read = 0;
	if (!file)
		return FALSE;
	while (total < size)
	{
		ssize_t n = read(file->descriptor, (char *)buffer + total, size - total);
		if (n < 0)
		{
			if (errno == EINTR)
				continue;
			port_drive_fault(file->drive, errno, PORT_DRIVE_READ);
			port_set_error(port_error_from_errno(errno, 1));
			result = FALSE;
			break;
		}
		if (n == 0)
			break; /* the end of the file: a short count, and success */
		total += (DWORD)n;
	}
	port_handle_drop(handle);
	if (bytes_read)
		*bytes_read = total;
	return result;
}

PORT_EXPORT(WriteFile, "_WriteFile@20");
BOOL WINAPI port_WriteFile(HANDLE handle, const void *buffer, DWORD size, DWORD *bytes_written, void *overlapped)
{
	struct port_file *file = port_position_hold(handle);
	DWORD total = 0;
	BOOL result = TRUE;
	(void)overlapped;
	if (bytes_written)
		*bytes_written = 0;
	if (!file)
		return FALSE;
	if (!file->written)
		port_writing_begin(0);
	if (file->owed)
	{
		port_set_error(port_error_from_errno(file->owed, 1));
		file->owed = 0;
		result = FALSE;
	}
	if (result && file->gathered)
	{
		const int done = port_save_gathered_write(file, buffer, size);
		if (done > 0)
			total = size;
		else if (done < 0)
		{
			port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
			port_set_error(port_error_from_errno(errno, 1));
			result = FALSE;
		}
	}
	while (result && total < size)
	{
		ssize_t n = write(file->descriptor, (const char *)buffer + total, size - total);
		if (n <= 0)
		{
			if (!n)
				errno = EIO;
			if (errno == EINTR || (errno == ENOSPC && file->save_path && file->may_have_room && port_save_room_give(file->save_path)))
				continue;
			port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
			port_set_error(port_error_from_errno(errno, 1));
			__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
			result = FALSE;
			break;
		}
		total += (DWORD)n;
	}
	/* A file the game opens unbuffered goes to the console's disk as it is
	   written, so the flush at its end has nothing left to do. These are the
	   copies of the maps, some hundred MB each. Kept in the PC's memory, a
	   whole one would go to the disk in that one flush, seconds on a slow
	   disk, and the game's one thread for files would read nothing in that
	   time: the menus' letters and textures would come late. So such a file
	   is flushed on the way. */
	if (result && file->unbuffered && (file->behind += total) >= file->behind_most)
	{
		const int64_t begun = port_writing_now();
		const int e = port_file_flush(file->descriptor);
		file->behind = 0;
		port_behind_next(file, port_writing_now() - begun);
		if (e)
		{
			port_drive_fault(file->drive, e, PORT_DRIVE_WRITE);
			port_set_error(port_error_from_errno(e, 1));
			__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
			result = FALSE;
		}
	}
	if (!file->written)
		port_writing_end(0);
	port_position_drop(handle, file);
	if (bytes_written)
		*bytes_written = total;
	return result;
}

PORT_EXPORT(SetFilePointer, "_SetFilePointer@16");
DWORD WINAPI port_SetFilePointer(HANDLE handle, LONG distance, LONG *distance_high, DWORD method)
{
	struct port_file *file;
	int64_t offset;
	off_t position;
	int whence;
	if (distance_high)
		offset = (int64_t)(((uint64_t)(uint32_t)*distance_high << 32) | (uint32_t)distance);
	else
		offset = distance;
	switch (method)
	{
	case FILE_BEGIN: whence = SEEK_SET; break;
	case FILE_END: whence = SEEK_END; break;
	case 1: whence = SEEK_CUR; break; /* from the current position (the game does not use it) */
	default:
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_SET_FILE_POINTER;
	}
	file = port_position_hold(handle);
	if (!file)
		return INVALID_SET_FILE_POINTER;
	position = lseek(file->descriptor, (off_t)offset, whence);
	if (position < 0)
		port_set_error(port_error_from_errno(errno, 1));
	port_position_drop(handle, file);
	if (position < 0)
		return INVALID_SET_FILE_POINTER;
	if (distance_high)
		*distance_high = (LONG)((uint64_t)position >> 32);
	else if ((uint64_t)position > 0xFFFFFFFEu)
	{
		/* past what a 32-bit position can report */
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_SET_FILE_POINTER;
	}
	/* file_copy_open tests GetLastError() == ERROR_SUCCESS after this */
	port_set_error(ERROR_SUCCESS);
	return (DWORD)(uint64_t)position;
}

/* A file has its room on the disk with its length, as on the console. The game
   makes a new name's file so before it deletes the old one, and goes back when
   it cannot; and as it starts it gives its two files for a level's checkpoints
   their length (0x40b000 bytes, game_state_cache_files_open,
   game_state_cache.cpp) and writes them only as a level is played. On a disk that
   had filled up in between, a checkpoint would have no place, and a death would
   begin the level anew. The copies of the maps (80 MB and more each) take their
   room as they are written: a level needs a part of it, and drives.c says at
   the start how much may still come. (Windows gives the room itself) */
#define PORT_FILE_ROOM_AT_ONCE 0x800000
static int port_file_reserve(struct port_file *file, off_t length)
{
#ifndef _WIN32
	while (length > 0 && fallocate(file->descriptor, 0, 0, length) != 0)
		if (errno != EINTR && (errno != ENOSPC || !file->save_path || !file->may_have_room || !port_save_room_give(file->save_path)))
			return errno == ENOSPC || errno == EDQUOT || errno == EIO ? -1 : 0; /* else the disk has no such call */
#else
	(void)file;
	(void)length;
#endif
	return 0;
}

PORT_EXPORT(SetEndOfFile, "_SetEndOfFile@4");
BOOL WINAPI port_SetEndOfFile(HANDLE handle)
{
	struct port_file *file = port_position_hold(handle);
	off_t position;
	BOOL result = TRUE;
	if (!file)
		return FALSE;
	position = lseek(file->descriptor, 0, SEEK_CUR);
	if (file->gathered && position == file->gathered_size)
	{
		port_position_drop(handle, file);
		return TRUE;
	}
	if ((file->gathered && port_save_gathered_out(file) != 0) || position < 0 || ftruncate(file->descriptor, position) != 0 ||
		((file->place || position <= PORT_FILE_ROOM_AT_ONCE) && port_file_reserve(file, position) != 0))
	{
		port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
		port_set_error(port_error_from_errno(errno, 1));
		__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
		result = FALSE;
	}
	port_position_drop(handle, file);
	return result;
}

PORT_EXPORT(GetFileSize, "_GetFileSize@8");
DWORD WINAPI port_GetFileSize(HANDLE handle, DWORD *size_high)
{
	struct port_file *file = port_file_hold(handle);
	struct stat status;
	int failed;
	if (!file)
		return INVALID_FILE_SIZE;
	failed = fstat(file->descriptor, &status) != 0;
	if (failed)
		port_set_error(port_error_from_errno(errno, 1));
	port_handle_drop(handle);
	if (failed)
		return INVALID_FILE_SIZE;
	if (size_high)
		*size_high = (DWORD)((uint64_t)status.st_size >> 32);
	port_set_error(ERROR_SUCCESS);
	return (DWORD)(uint64_t)status.st_size;
}

/* the game flushes a saved file after writing it (async_file_tasks.cpp) */
PORT_EXPORT(FlushFileBuffers, "_FlushFileBuffers@4");
void WINAPI port_FlushFileBuffers(HANDLE handle)
{
	struct port_file *file = port_file_hold(handle);
	if (file)
	{
		/* A disk may report a write error only once. A later successful
		   close must not put that save in place. */
		int e = port_file_flush(file->descriptor);
		file->behind = 0;
		if (e)
		{
			__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
			port_drive_fault(file->drive, e, PORT_DRIVE_WRITE);
			/* The game does not ask how a flush went. After a map's copy
			   it writes the header that calls the copy whole. On the
			   console the write of the lost piece would have failed; here
			   that next write does, so the game copies the map again. */
			if (file->unbuffered)
				file->owed = e;
		}
		port_handle_drop(handle);
	}
}

/* ---- names ---- */

PORT_EXPORT(DeleteFileA, "_DeleteFileA@4");
BOOL WINAPI port_DeleteFileA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (lstat(host_path, &status) == 0 && S_ISDIR(status.st_mode))
	{
		port_set_error(ERROR_ACCESS_DENIED);
		return FALSE;
	}
	if (port_file_of_save(host_path))
	{
		/* one that belongs in its place would come back there */
		char whole[PORT_SAVE_PATH_SIZE];
		snprintf(whole, sizeof(whole), "%s" PORT_SAVE_WHOLE, host_path);
		unlink(whole);
	}
	if (unlink(host_path) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

static DWORD port_attributes_of(const struct stat *status)
{
	return S_ISDIR(status->st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

PORT_EXPORT(GetFileAttributesA, "_GetFileAttributesA@4");
DWORD WINAPI port_GetFileAttributesA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return 0xFFFFFFFF;
	if (stat(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return 0xFFFFFFFF;
	}
	return port_attributes_of(&status);
}

/* the game only sets NORMAL, before a delete (file_ref_delete); the host's
   permissions stay as they are, and the call succeeds for any name that
   exists */
PORT_EXPORT(SetFileAttributesA, "_SetFileAttributesA@8");
BOOL WINAPI port_SetFileAttributesA(const char *path, DWORD attributes)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	(void)attributes;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (stat(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

PORT_EXPORT(GetFileAttributesExA, "_GetFileAttributesExA@12");
BOOL WINAPI port_GetFileAttributesExA(const char *path, enum port_file_info_level level, void *information)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	WIN32_FILE_ATTRIBUTE_DATA *data = (WIN32_FILE_ATTRIBUTE_DATA *)information;
	if (level != GetFileExInfoStandard || !data)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (stat(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	memset(data, 0, sizeof(*data));
	data->dwFileAttributes = port_attributes_of(&status);
	port_file_time_store(&data->ftLastWriteTime, port_file_time_from_unix(status.st_mtim.tv_sec, status.st_mtim.tv_nsec));
	data->nFileSizeLow = S_ISDIR(status.st_mode) ? 0 : (DWORD)(uint64_t)status.st_size;
	return TRUE;
}

/* ---- directories and drives ---- */

PORT_EXPORT(CreateDirectoryA, "_CreateDirectoryA@8");
BOOL WINAPI port_CreateDirectoryA(const char *path, void *security)
{
	char host_path[PORT_PATH_SIZE];
	(void)security;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (mkdir(host_path, 0777) != 0)
	{
		if (errno == EEXIST)
			port_set_error(PORT_ERROR_ALREADY_EXISTS);
		else
		{
			port_drive_fault(port_path_drive(path), errno, PORT_DRIVE_WRITE);
			port_path_error(host_path, errno);
		}
		return FALSE;
	}
	return TRUE;
}

PORT_EXPORT(RemoveDirectoryA, "_RemoveDirectoryA@4");
BOOL WINAPI port_RemoveDirectoryA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (rmdir(host_path) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

PORT_EXPORT(GetDiskFreeSpaceExA, "_GetDiskFreeSpaceExA@16");
BOOL WINAPI port_GetDiskFreeSpaceExA(const char *root, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free_bytes)
{
	char host_path[PORT_PATH_SIZE];
	struct statvfs status;
	if (port_host_path(root, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (statvfs(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	if (available)
		available->QuadPart = (ULONGLONG)status.f_bavail * status.f_frsize;
	if (total)
		total->QuadPart = (ULONGLONG)status.f_blocks * status.f_frsize;
	if (free_bytes)
		free_bytes->QuadPart = (ULONGLONG)status.f_bfree * status.f_frsize;
	return TRUE;
}

/* the port's choice: 0x4000 bytes, the block unit saved_game_storage_blocks.cpp counts
   a save's size in, so the game's rounding is exact on the host */
PORT_EXPORT(XGetDiskClusterSize, "_XGetDiskClusterSize@4");
DWORD WINAPI port_XGetDiskClusterSize(const char *root)
{
	(void)root;
	return 0x4000;
}

/* drives are host folders, made when first used (paths.c): nothing to
   mount. The game calls it once, before its first file (render_device.cpp),
   so the folders are looked at here (drives.c) */
PORT_EXPORT(XMountSecondaryUtilityDrive, "_XMountSecondaryUtilityDrive@0");
void WINAPI port_XMountSecondaryUtilityDrive(void)
{
	port_drives_start();
}

/* ---- searches ---- */

struct port_find
{
	DIR *directory;
	char folder[PORT_PATH_SIZE];
	char pattern[256];
};

static void port_find_close(void *object)
{
	struct port_find *find = (struct port_find *)object;
	if (find->directory)
		closedir(find->directory);
	free(find);
}

static int port_find_lower(char c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : (unsigned char)c;
}

/* a name against a pattern, without regard to case: * is any letters, ? is
   one, and every other letter is itself, on both hosts (POSIX's fnmatch
   takes brackets for a set of letters) */
static int port_find_matches(const char *pattern, const char *name)
{
	/* the last star's place, to go back to when the rest fails */
	const char *star = NULL, *resume = NULL;
	while (*name)
	{
		if (*pattern == '*')
		{
			star = pattern++;
			resume = name;
		}
		else if (*pattern == '?' || (*pattern && port_find_lower(*pattern) == port_find_lower(*name)))
		{
			pattern++;
			name++;
		}
		else if (star)
		{
			pattern = star + 1;
			name = ++resume;
		}
		else
			return 0;
	}
	while (*pattern == '*')
		pattern++;
	return *pattern == 0;
}

/* the next name that matches, without regard to case ("*.*" is every
   name, with a dot or not); 0 at the end */
static int port_find_next(struct port_find *find, WIN32_FIND_DATA *data)
{
	struct dirent *entry;
	while ((entry = readdir(find->directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 256];
		struct stat status;
		if (strcmp(find->pattern, "*.*") != 0 && !port_find_matches(find->pattern, entry->d_name))
			continue;
		if (strlen(entry->d_name) >= sizeof(data->cFileName))
			continue;
		snprintf(path, sizeof(path), "%s/%s", find->folder, entry->d_name);
		memset(data, 0, sizeof(*data));
		if (stat(path, &status) == 0)
		{
			data->dwFileAttributes = port_attributes_of(&status);
			port_file_time_store(&data->ftLastWriteTime, port_file_time_from_unix(status.st_mtim.tv_sec, status.st_mtim.tv_nsec));
		}
		else if (errno == ENOENT)
		{
			/* deleted since the folder was read, or a link whose file is
			   gone: every other call says there is no such file */
			continue;
		}
		else
		{
			data->dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
		}
		strcpy(data->cFileName, entry->d_name);
		return 1;
	}
	return 0;
}

/* a search of a folder for a pattern, with its first name; NULL (last
   error set) when the folder is missing or nothing matches. Shared with the
   saved-game search (console.c). */
void *port_find_open(const char *console_pattern, WIN32_FIND_DATA *data)
{
	char console_folder[PORT_PATH_SIZE];
	const char *name = console_pattern;
	const char *letter;
	struct port_find *find;
	size_t folder_length;
	if (!console_pattern)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	/* past the drive, and past the last separator of either kind, as
	   port_host_path takes both */
	if (console_pattern[0] && console_pattern[1] == ':')
		name = console_pattern + 2;
	for (letter = name; *letter; letter++)
		if (*letter == '\\' || *letter == '/')
			name = letter + 1;
	folder_length = (size_t)(name - console_pattern);
	if (folder_length >= sizeof(console_folder))
	{
		port_set_error(ERROR_INVALID_NAME);
		return NULL;
	}
	memcpy(console_folder, console_pattern, folder_length);
	console_folder[folder_length] = 0;
	find = (struct port_find *)calloc(1, sizeof(*find));
	if (!find)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	/* a pattern alone is on d:, as a name alone is */
	if (port_host_path(console_folder[0] ? console_folder : "d:", find->folder, sizeof(find->folder)) != 0 ||
		strlen(name) >= sizeof(find->pattern))
	{
		free(find);
		port_set_error(ERROR_INVALID_NAME);
		return NULL;
	}
	strcpy(find->pattern, *name ? name : "*");
	find->directory = opendir(find->folder);
	if (!find->directory)
	{
		port_set_error(errno == ENOENT || errno == ENOTDIR ? ERROR_PATH_NOT_FOUND : port_error_from_errno(errno, 1));
		free(find);
		return NULL;
	}
	if (!port_find_next(find, data))
	{
		port_find_close(find);
		port_set_error(ERROR_FILE_NOT_FOUND);
		return NULL;
	}
	return find;
}

void port_find_free(void *object)
{
	port_find_close(object);
}

BOOL port_find_continue(void *object, WIN32_FIND_DATA *data)
{
	if (!port_find_next((struct port_find *)object, data))
	{
		port_set_error(ERROR_NO_MORE_FILES);
		return FALSE;
	}
	return TRUE;
}

const char *port_find_folder(void *object)
{
	return ((struct port_find *)object)->folder;
}

PORT_EXPORT(FindFirstFileA, "_FindFirstFileA@8");
HANDLE WINAPI port_FindFirstFileA(const char *pattern, WIN32_FIND_DATA *data)
{
	HANDLE handle;
	void *find = port_find_open(pattern, data);
	if (!find)
		return INVALID_HANDLE_VALUE;
	handle = port_handle_new(PORT_HANDLE_FIND, find, port_find_close);
	if (!handle)
	{
		port_find_close(find);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(FindNextFileA, "_FindNextFileA@8");
BOOL WINAPI port_FindNextFileA(HANDLE handle, WIN32_FIND_DATA *data)
{
	void *find = port_handle_hold(handle, PORT_HANDLE_FIND);
	BOOL result;
	if (!find)
		return FALSE;
	result = port_find_continue(find, data);
	port_handle_drop(handle);
	return result;
}
