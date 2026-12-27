/* port/runtime/saves.c: writes and recovers the files inside a save.
   The game overwrites a file and writes its signature last. The runtime
   normally directs those writes to a numbered .port-new- file beside the
   original. It flushes the new file, renames it to .port-whole and then
   gives it the original file's name.

   Start with port_save_open. At close, port_side_finish tries to put the
   new file in place and port_save_file_end handles the result.
   If a rename fails, the next start can still recover the file.
   port_save_settle checks a folder for both kinds of leftover files.

   See save_full_disk.c for saves on a disk with no room for a second file.
   save_folders.h lists the files that manage save folders. */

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
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "host_paths.h"
#include "runtime.h"
#include "monotonic.h"
#include "save_files.h"

/* another program may be in the way of a rename, or have a file open: so long
   a call is tried again */
#define PORT_SAVE_HELD_MS 1000
#define PORT_SAVE_AGAIN_MS 20
/* so many such waits for a new save that can be neither renamed nor copied */
#define PORT_SAVE_TURNS 6
/* Leave recent side files alone. Another process may still be writing. */
#define PORT_SAVE_LEFT_SECONDS 30

static pthread_mutex_t port_save_files_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_file *port_save_files; /* under the lock */

/* whether a host path is a file in a save's folder: 8 hex digits, with the
   save's name in it */
int port_file_of_save(const char *host_path)
{
	char path[PORT_SAVE_PATH_SIZE];
	const char *name = strrchr(host_path, '/');
	struct stat status;
	if (!name || name - host_path < 9 || name[-9] != '/' || !port_save_folder_digits(name - 8))
		return 0;
	snprintf(path, sizeof(path), "%.*s/" PORT_SAVE_NAME_FILE, (int)(name - host_path), host_path);
	return stat(path, &status) == 0;
}

static void port_side_name(const char *host_path, char *side, size_t size)
{
	static unsigned long number; /* threads that make it at once use the first number that takes */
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

/* ---- the new file in the place of the old one ---- */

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

/* a file's name on the disk, as its last rename left it, and what was done
   to its folder before that. Linux has a call for the folder; Windows takes
   a file's name along with a flush of the file */
static void port_name_flush(const char *host_path)
{
#ifndef _WIN32
	char folder[PORT_PATH_SIZE];
	const char *name = strrchr(host_path, '/');
	int file;
	snprintf(folder, sizeof(folder), "%.*s", (int)(name - host_path), host_path);
	file = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
#else
	const int file = open(host_path, O_WRONLY | O_CLOEXEC);
#endif
	if (file >= 0)
	{
		fsync(file);
		close(file);
	}
}

/* a rename, tried again until a time while another program may be in its way:
   0, or errno's number. (EPERM is what a folder on a server gives that puts
   no file in another's place at all: waiting does not help there) */
static int port_rename_until(const char *from, const char *to, int64_t until)
{
	while (rename(from, to) != 0)
	{
		const int e = errno;
		if ((e != EACCES && e != EBUSY) || port_monotonic_ms() >= until)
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
		port_name_flush(host_path);
		return 0;
	}
	/* no whole file any more: another thread, or another copy of the game,
	   has put it in place */
	if (e == ENOENT && lstat(whole, &status) != 0 && stat(host_path, &status) == 0)
		return 0;
	/* The whole one must be found under its name after a power cut in the
	   middle of what follows. Without this flush a disk may keep the new
	   bytes here and not yet the name there. */
	port_name_flush(whole);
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

/* ---- the saves being written ---- */

/* puts FILE among the saves being written, by the name it is to have. 0 where
   that one is being written already, or the memory is short */
static int port_side_enter(struct port_file *file, const char *host_path)
{
	struct port_file *other;
	file->side_target = strdup(host_path);
	pthread_mutex_lock(&port_save_files_lock);
	for (other = port_save_files; other && file->side_target && strcmp(other->side_target, host_path) != 0;)
		other = other->next_save;
	if (!other && file->side_target)
	{
		file->next_save = port_save_files;
		port_save_files = file;
		pthread_mutex_unlock(&port_save_files_lock);
		return 1;
	}
	pthread_mutex_unlock(&port_save_files_lock);
	free(file->side_target);
	file->side_target = NULL;
	return 0;
}

void port_side_forget(struct port_file *file)
{
	struct port_file **at = &port_save_files;
	pthread_mutex_lock(&port_save_files_lock);
	while (*at && *at != file)
		at = &(*at)->next_save;
	if (*at)
		*at = file->next_save;
	pthread_mutex_unlock(&port_save_files_lock);
	free(file->side_target);
	file->side_target = NULL;
}

/* ---- what an ended program left ---- */

/* whether two whole files are one save: its signature, the last 20 bytes, is
   the same */
static int port_same_save(const char *a, const char *b)
{
	const char *const paths[2] = {a, b};
	char marks[2][20];
	int i, got = 0;
	for (i = 0; i < 2; i++)
	{
		const int file = open(paths[i], O_RDONLY | O_CLOEXEC);
		if (file < 0)
			break;
		got += lseek(file, -(off_t)sizeof(marks[i]), SEEK_END) >= 0 && read(file, marks[i], sizeof(marks[i])) == sizeof(marks[i]);
		close(file);
	}
	return got == 2 && memcmp(marks[0], marks[1], sizeof(marks[0])) == 0;
}

/* whether the side file SIDE should replace the game's file, which is
   missing, not whole, older or different in the same clock tick. A side file
   that begins as a copy and still is the same save may be another program's,
   which has just begun to write it */
static int port_side_is_last(const char *side, const char *host_path)
{
	struct stat made, there;
	if (stat(side, &made) != 0 || !port_save_file_whole(side))
		return 0;
	if (lstat(host_path, &there) != 0)
		return errno == ENOENT;
	if (!S_ISREG(there.st_mode))
		return 0;
	if (!port_save_file_whole(host_path))
		return 1;
	return (made.st_mtim.tv_sec > there.st_mtim.tv_sec ||
		(made.st_mtim.tv_sec == there.st_mtim.tv_sec && made.st_mtim.tv_nsec >= there.st_mtim.tv_nsec)) &&
		!port_same_save(side, host_path);
}

/* Claim the name just as a writer does. Even our own side file may be
   ready now if a scanner held it past close. */
static void port_side_settle(const char *path, const char *host_path)
{
	struct port_file claim = {0};
	if (!port_side_enter(&claim, host_path))
		return;
	if (port_side_is_last(path, host_path))
		port_whole_in_place(path, host_path, 0);
	port_side_forget(&claim);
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
		const char *side = strstr(entry->d_name, PORT_SAVE_SIDE);
		if (side && snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name) < PORT_PATH_SIZE)
		{
			snprintf(newest, sizeof(newest), "%s/%.*s", folder, (int)(side - entry->d_name), entry->d_name);
			port_side_settle(path, newest);
		}
		if (length <= end || strcmp(entry->d_name + length - end, PORT_SAVE_WHOLE) != 0)
			continue;
		if (snprintf(path, sizeof(path), "%s/%.*s", folder, (int)(length - end), entry->d_name) < PORT_PATH_SIZE)
			port_file_settle(path, newest, sizeof(newest));
	}
	closedir(directory);
}

/* Removes numbered side files for this target whose modification times
   differ from the new file's by more than PORT_SAVE_LEFT_SECONDS.
   The descriptor belongs to the new file. A side file close to it in
   time may still belong to another program that is writing the save. */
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

/* ---- the side file ---- */

/* whether a call failed because another program has the file open: Windows
   says so, and a Windows PC's folder on the network does to Linux. (There
   EACCES is the file's own rights) */
static int port_file_is_held(int e)
{
#ifdef _WIN32
	return e == EACCES;
#else
	return e == EBUSY || e == ETXTBSY;
#endif
}

/* Opens the existing save for copying and returns its descriptor or -1.
   Try read-write access first to check that the game may write the file.
   If another program holds it and its mode permits writing, read-only
   access is enough to make the copy. The game needs to replace the original
   only at the end. Retry while the file is held, up to PORT_SAVE_HELD_MS. */
static int port_old_open(const char *host_path, unsigned int mode)
{
	const int64_t until = port_monotonic_ms() + PORT_SAVE_HELD_MS;
	for (;;)
	{
		int file = open(host_path, O_RDWR | O_CLOEXEC);
		if (file >= 0 || !port_file_is_held(errno) || !(mode & 0222))
			return file;
		file = open(host_path, O_RDONLY | O_CLOEXEC);
		if (file >= 0 || !port_file_is_held(errno) || port_monotonic_ms() >= until)
			return file;
		port_writing_pause(PORT_SAVE_AGAIN_MS);
	}
}

/* makes the side file SIDE of a save, with what FROM holds in it (-1: empty):
   its descriptor, or -1. On a full disk it tries once more with the room kept
   for a save, where the file may have that */
static int port_side_make(const struct port_file *file, const char *host_path, const char *side, int from)
{
	for (;;)
	{
		const int to = open(side, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
		int e = to < 0 ? errno : 0;
		if (!e)
			port_side_clear(host_path, to);
		if (!e && from >= 0)
			e = port_file_copy(from, to);
		if (!e && lseek(to, 0, SEEK_SET) == 0)
			return to;
		if (to >= 0)
			close(to);
		if (e != ENOSPC || !file->may_have_room || !port_save_room_give(host_path))
		{
			if (to >= 0)
				unlink(side);
			return -1;
		}
		if (from >= 0)
			lseek(from, 0, SEEK_SET);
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
	int there, from = -1, to;
	port_make_writable(host_path);
	there = lstat(host_path, &status) == 0;
	/* a link is not replaced: the file it names is the player's choice */
	if (there ? !S_ISREG(status.st_mode) : errno != ENOENT || !(open_flags & O_CREAT) || strcmp(newest, host_path) != 0)
		return -1;
	/* one the game may not write is refused by the open in place */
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
	if (!port_side_enter(file, host_path))
		to = -1;
	else
	{
		port_side_name(host_path, side, sizeof(side));
		to = port_side_make(file, host_path, side, open_flags & O_TRUNC ? -1 : from);
	}
#ifndef _WIN32
	if (to >= 0 && there)
		(void)!fchmod(to, status.st_mode & 0777);
#endif
	if (from >= 0)
		close(from);
	return to;
}

/* ---- opened and closed ---- */

/* the side file, closed and on the disk, in the place of the game's: 0, or
   errno's number. A virus scanner looks at a new file first, and may let
   nobody else rename or read it for seconds. Until it has its second name or
   is copied the game does not have the new save, so it is tried for longer. */
static int port_side_commit(const char *side, const char *host_path)
{
	char whole[PORT_SAVE_PATH_SIZE];
	int e, named, turn = 0;
	snprintf(whole, sizeof(whole), "%s" PORT_SAVE_WHOLE, host_path);
	do
	{
		const int64_t until = port_monotonic_ms() + PORT_SAVE_HELD_MS;
		named = port_rename_until(side, whole, until) == 0;
		e = port_whole_in_place(named ? whole : side, host_path, until);
	} while (e && !named && ++turn < PORT_SAVE_TURNS);
	return e;
}

/* Writes a small new file and flushes it: 0, or errno's number and no such file. A full disk may show only at the flush,
   and then not again at the close, or only at the close. */
int port_save_small_write(const char *host_path, const void *bytes, size_t size)
{
	const int file = open(host_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	ssize_t written;
	int e;
	if (file < 0)
		return errno;
	written = write(file, bytes, size);
	if (written != (ssize_t)size)
		e = written < 0 ? errno : ENOSPC; /* room for a part of it alone */
	else
		e = port_file_flush(file);
	if (close(file) != 0 && !e)
		e = errno;
	if (e)
		unlink(host_path);
	return e;
}

/* Writes the new bytes beside the save's file and then puts them in its place. What cannot be put there goes again: a
   whole file left waiting would replace the old one later, when nobody expects it any more. */
int port_save_file_replace(const char *host_path, const void *bytes, size_t size)
{
	struct port_file claim = {0};
	char side[PORT_SAVE_PATH_SIZE], whole[PORT_SAVE_PATH_SIZE];
	int e;
	if (!port_side_enter(&claim, host_path))
		return EBUSY; /* the game writes it just now */
	port_make_writable(host_path);
	port_side_name(host_path, side, sizeof(side));
	snprintf(whole, sizeof(whole), "%s" PORT_SAVE_WHOLE, host_path);
	e = port_save_small_write(side, bytes, size);
	if (!e)
		e = port_side_commit(side, host_path);
	if (e)
	{
		unlink(side);
		unlink(whole);
	}
	port_side_forget(&claim);
	return e;
}

/* a save's file was closed, E its error: what follows */
void port_save_file_end(struct port_file *file, int e)
{
	if (!e && !file->failed)
	{
		/* Only a write that reached the disk supersedes a waiting save. */
		if (file->before == PORT_WAS_WAITING)
		{
			char whole[PORT_SAVE_PATH_SIZE];
			snprintf(whole, sizeof(whole), "%s" PORT_SAVE_WHOLE, file->save_target);
			unlink(whole);
		}
		port_save_file_done(file->save_target);
	}
	else if (!file->side_target && file->before == PORT_WAS_ABSENT)
		unlink(file->save_target); /* no part of a save that could not be written */
	port_save_room_again(file->save_target);
}

/* Prepares a save file for reading or writing and returns a side file descriptor or -1 for the caller to open it.
   A read can use a complete replacement still waiting for a rename. A write-only open tries a side file first
   when possible and remembers what an in-place write would replace in case it fails. */
int port_save_open(struct port_file *file, const char *host_path, int open_flags, int write_only, char *newest)
{
	struct stat status;
	int descriptor = -1;
	port_file_settle(host_path, newest, PORT_SAVE_PATH_SIZE);
	if (strcmp(host_path, newest) == 0)
	{
		char side[PORT_SAVE_PATH_SIZE];
		port_side_name(host_path, side, sizeof(side));
		if (lstat(side, &status) == 0)
			port_side_settle(side, host_path);
	}
	file->is_save_write = write_only;
	if (write_only && !file->delete_path && (file->save_target = strdup(host_path)) != NULL)
	{
		/* Let the campaign or a nonempty save use the room kept. The game
		   can report a full disk for a new save. */
		file->may_have_room = strcmp(strrchr(host_path, '/') + 1, PORT_SAVE_CAMPAIGN_FILE) == 0 ||
			(stat(newest, &status) == 0 && status.st_size > 0);
		if (!(open_flags & O_EXCL))
			descriptor = port_side_open(file, host_path, newest, open_flags);
		if (descriptor < 0)
		{
			if (strcmp(newest, host_path) != 0)
				file->before = PORT_WAS_WAITING;
			else if (stat(newest, &status) != 0)
				file->before = PORT_WAS_ABSENT;
			else
				file->before = port_save_file_whole(newest) ? PORT_WAS_WHOLE : PORT_WAS_INCOMPLETE;
		}
	}
	if (descriptor < 0 && file->side_target)
		port_side_forget(file);
	return descriptor;
}

/* Remove a waiting replacement too, or the deleted save would return. */
void port_save_remove_waiting(const char *host_path)
{
	if (port_file_of_save(host_path))
	{
		char waiting[PORT_SAVE_PATH_SIZE];
		snprintf(waiting, sizeof(waiting), "%s" PORT_SAVE_WHOLE, host_path);
		unlink(waiting);
		port_side_name(host_path, waiting, sizeof(waiting));
		unlink(waiting);
	}
}

int port_side_finish(struct port_file *file, int error)
{
	char side[PORT_SAVE_PATH_SIZE];
	port_side_name(file->side_target, side, sizeof(side));
	if (error || file->failed)
		unlink(side);
	else
		error = port_side_commit(side, file->side_target);
	return error;
}

int port_save_release_room(struct port_file *file)
{
	return file->side_target && file->may_have_room && port_save_room_give(file->side_target);
}
