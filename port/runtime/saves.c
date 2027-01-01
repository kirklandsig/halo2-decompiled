/* port/runtime/saves.c: writes and recovers the files inside a save.
   The game overwrites a file and writes its signature last. The runtime
   normally directs those writes to a numbered .port-new- file beside the
   original, the side file. At close it flushes the side file and renames it
   to .port-whole, a name that says that the file is complete. Then it gives
   it the original file's name.

   Start with port_save_open. At close, port_side_finish tries to put the
   new file in place and port_save_file_end handles the result.
   If a rename fails, the next start can still recover the file.
   port_save_settle checks a folder for both kinds of leftover files, and
   port_new_is_last decides whether a leftover file should replace the target.

   See save_full_disk.c for saves on a disk with no room for a second file, and
   save_lost_disk.c for those on a disk that goes away meanwhile.
   save_folders.h lists the files that manage save folders. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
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
#include "save_folders.h"

/* Another program may be in the way of a rename, or have a file open. A call
   is tried again for up to PORT_SAVE_HELD_MS, with a pause of
   PORT_SAVE_AGAIN_MS before each new try. */
#define PORT_SAVE_HELD_MS 1000
#define PORT_SAVE_AGAIN_MS 20
/* so many such waits for a new save that can be neither renamed nor copied */
#define PORT_SAVE_TURNS 6
/* Leave recent side files alone. Another process may still be writing. */
#define PORT_SAVE_LEFT_SECONDS 30

static pthread_mutex_t port_save_files_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_file *port_save_files; /* under the lock */

/* Returns 1 if the folder contains savename.port or we cannot tell whether
   it does. In either case the runtime takes extra care when writing the file.
   The runtime gives a save folder a name of 8 hex digits. A file manager
   can give a copy another name, such as "00000001 - Copy". */
int port_file_of_save(const char *host_path)
{
	char path[PORT_SAVE_PATH_SIZE];
	const char *name = strrchr(host_path, '/');
	struct stat status;
	if (!name)
		return 0;
	snprintf(path, sizeof(path), "%.*s/" PORT_SAVE_NAME_FILE, (int)(name - host_path), host_path);
	return port_is_there(stat(path, &status)) != 0;
}

/* Writes the path of this program's side file for HOST_PATH into SIDE. The
   number at its end is made at the first call, from the process id and the
   clock. It stays the same until the program ends, so a later call gives the
   same path again. */
static void port_side_name(const char *host_path, char *side, size_t size)
{
	static unsigned long number; /* 0 until it is made; if several threads make one at once, all use the one stored first */
	if (!__atomic_load_n(&number, __ATOMIC_RELAXED))
	{
		struct timespec now;
		unsigned long made, none = 0;
		clock_gettime(CLOCK_REALTIME, &now);
		made = ((port_host_process_id() * 2654435761ul) ^ (unsigned long)now.tv_nsec ^ ((unsigned long)now.tv_sec << 12)) & 0xfffffffful;
		__atomic_compare_exchange_n(&number, &none, made ? made : 1, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
	}
	snprintf(side, size, "%s" PORT_SAVE_SIDE "%08lx", host_path, __atomic_load_n(&number, __ATOMIC_RELAXED));
}

/* Write the name of the complete replacement waiting beside the game's file. */
static void port_whole_name(const char *host_path, char *whole, size_t size)
{
	snprintf(whole, size, "%s" PORT_SAVE_WHOLE, host_path);
}

/* Copy the folder and return the file name in host_path. Save paths always contain a slash. */
static const char *port_save_parent(const char *host_path, char *folder, size_t size)
{
	const char *slash = strrchr(host_path, '/');
	snprintf(folder, size, "%.*s", (int)(slash - host_path), host_path);
	return slash + 1;
}

/* ---- the new file in the place of the old one ---- */

/* Copy from the current file positions. Retry interrupted reads and writes. Return zero or the first other error
   number. */
static int port_file_copy(int from, int to)
{
	const size_t block_size = 0x100000;
	char *block = (char *)malloc(block_size);
	int e = block ? 0 : ENOMEM;
	while (!e)
	{
		const ssize_t got = read(from, block, block_size);
		if (got == 0)
			break;
		if (got > 0)
			e = port_write_whole(to, block, (size_t)got);
		else if (errno != EINTR)
			e = errno;
	}
	free(block);
	return e;
}

/* Tries to flush the file's name to disk after its last rename. Linux
   flushes the folder. Windows flushes the file. Report a full disk. */
#ifndef _WIN32
static void port_name_flush(const char *host_path, char drive)
{
	char folder[PORT_PATH_SIZE];
	port_save_parent(host_path, folder, sizeof(folder));
	port_save_flush_names(folder, drive);
}
#else
static void port_name_flush(const char *host_path, char drive)
{
	const int file = open(host_path, O_WRONLY | O_CLOEXEC);
	if (file >= 0)
	{
		if (fsync(file) != 0 && errno == ENOSPC)
			port_drive_fault(drive, errno, PORT_DRIVE_WRITE);
		close(file);
	}
}
#endif

/* Renames a file and returns 0 on success or the error number on failure.
   Retry until the given time if another program may be in the way.
   Do not retry EPERM. A folder on a server can give this error whenever
   one file would replace another. */
int port_rename_until(const char *from, const char *to, int64_t until)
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

/* Puts a whole file, which is flushed to the disk already, in the place of the
   game's. It tries to rename the file until the given time. If that fails it
   copies the bytes over the game's file and then removes the whole one.
   Returns 0, or errno's number, and then the whole one is still there. */
static int port_whole_in_place(const char *whole, const char *host_path, char drive, int64_t until)
{
	struct stat status;
	int from, to, e = port_rename_until(whole, host_path, until);
	if (!e)
	{
		port_name_flush(host_path, drive);
		return 0;
	}
	/* no whole file any more: another thread, or another copy of the game,
	   has put it in place */
	if (e == ENOENT && lstat(whole, &status) != 0 && stat(host_path, &status) == 0)
		return 0;
	/* The whole one must be found under its name after a power cut in the
	   middle of what follows. Without this flush a disk may keep the new
	   bytes here and not yet the name there. */
	port_name_flush(whole, drive);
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

/* Replaces the game's file with the side file. First try to rename the
   side file to .port-whole. If another program blocks that rename, try
   the replacement directly. Set *named to 1 if the first rename succeeds
   and 0 otherwise. Return 0 on success or an error number on failure. */
static int port_side_in_place(const char *side, const char *host_path, char drive, int64_t until, int *named)
{
	char whole[PORT_SAVE_PATH_SIZE];
	port_whole_name(host_path, whole, sizeof(whole));
	*named = port_rename_until(side, whole, until) == 0;
	return port_whole_in_place(*named ? whole : side, host_path, drive, until);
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
   the same. -1 where one of them cannot be read just now */
static int port_same_save(const char *a, const char *b)
{
	const char *const paths[2] = {a, b};
	char marks[2][PORT_SAVE_SIGNATURE];
	int i;
	for (i = 0; i < 2; i++)
	{
		const int file = open(paths[i], O_RDONLY | O_CLOEXEC);
		const int got = file >= 0 && lseek(file, -(off_t)sizeof(marks[i]), SEEK_END) >= 0 &&
			read(file, marks[i], sizeof(marks[i])) == (ssize_t)sizeof(marks[i]);
		if (file >= 0)
			close(file);
		if (!got)
			return -1;
	}
	return memcmp(marks[0], marks[1], sizeof(marks[0])) == 0;
}

/* whether MADE is the later file, or one of the same clock tick */
static int port_is_at_least_as_new(const struct stat *made, const struct stat *there)
{
	return made->st_mtim.tv_sec > there->st_mtim.tv_sec ||
		(made->st_mtim.tv_sec == there->st_mtim.tv_sec && made->st_mtim.tv_nsec >= there->st_mtim.tv_nsec);
}

/* Returns 1 if the side file should replace the target, 0 if it should
   not, or -1 if we cannot tell because a file cannot be read.
   If is_whole is set, the new file has the name .port-whole, which tells us
   that it is complete.
   A numbered file must pass the signature check.
   Either can replace a missing target or a regular file that fails the
   signature check. A later timestamp protects a signed target. A tie alone does not.
   Another program may have held a complete side file while a later save
   took its place.
   A numbered file with the same signature as the signed target does not
   replace it. Another program may have just copied the target to begin
   writing a save. */
static int port_new_is_last(const char *path_of_new_file, const char *host_path, int is_whole)
{
	struct stat made, there;
	int answer = port_is_there(stat(path_of_new_file, &made));
	if (answer > 0 && !is_whole)
		answer = port_save_file_signed(path_of_new_file);
	if (answer <= 0)
		return answer;
	answer = port_is_there(lstat(host_path, &there));
	if (answer <= 0)
		return answer ? -1 : 1;
	if (!S_ISREG(there.st_mode))
		return 0;
	answer = port_save_file_signed(host_path);
	if (answer <= 0)
		return answer ? -1 : 1;
	if (!port_is_at_least_as_new(&made, &there))
		return 0;
	answer = is_whole ? 0 : port_same_save(path_of_new_file, host_path);
	return answer < 0 ? -1 : !answer;
}

/* Try to install a .port-whole file left by an earlier run when
   port_new_is_last allows it. Return 0 and put the game's path in newest if no
   replacement is pending. Return 1 and put the .port-whole path in newest
   if the replacement still waits, as when another program holds a file
   open. Return -1 if we cannot tell whether to replace the game's file.
   The .port-whole path is in newest then too. */
static int port_file_settle(const char *host_path, char drive, char *newest, size_t size)
{
	struct stat status;
	int last;
	port_whole_name(host_path, newest, size);
	last = port_is_there(lstat(newest, &status));
	if (last > 0)
		last = port_new_is_last(newest, host_path, 1);
	if (last > 0 && port_whole_in_place(newest, host_path, drive, 0) == 0)
		last = 0;
	if (!last)
		snprintf(newest, size, "%s", host_path);
	return last;
}

/* Try to install a numbered file if port_new_is_last gives it priority
   over both the game's file and any waiting .port-whole file.
   Claim the name as a writer does. Even our own side file may be ready
   now if a scanner held it past close. Return -1 while it still waits,
   otherwise 0. */
static int port_side_settle(const char *side, const char *host_path, char drive)
{
	char path[PORT_SAVE_PATH_SIZE];
	struct port_file claim = {0};
	struct stat status;
	int last, named = 0;
	if (!port_side_enter(&claim, host_path))
		return -1; /* Another writer holds the name or we lack memory to claim it. */
	last = port_new_is_last(side, host_path, 0);
	port_whole_name(host_path, path, sizeof(path));
	if (last > 0 && port_is_there(lstat(path, &status)) != 0)
		last = port_new_is_last(side, path, 0);
	/* A killed writer may have signed the file without flushing it. */
	if (last > 0)
	{
		const int fd = port_open_own(side, O_RDWR | O_CLOEXEC);
		const int error = fd < 0 ? errno : port_file_flush(fd);
		if (fd >= 0 && close(fd) == 0 && !error && port_side_in_place(side, host_path, drive, 0, &named) == 0)
			last = 0;
	}
	port_side_forget(&claim);
	if (!last)
		return 0;
	if (named)
		return -1; /* (it is whole beside the game's now, and read from there) */
	port_save_parent(host_path, path, sizeof(path));
	port_save_say(path, "has a file that may be newer than the one the game reads, and it cannot be read or put in its place "
		"now. Both stay. The game looks again when it next lists the saves.");
	return -1;
}

/* Recovers saves from numbered side files and .port-whole files in the folder.
   Skip paths that do not fit the buffers. Try each remaining file even
   if another one fails. Return -1 if a check finds that a newer file may
   still be waiting or the folder cannot be read. Return 0 otherwise,
   including when the folder is missing. */
int port_save_settle(const char *folder)
{
	const size_t end = sizeof(PORT_SAVE_WHOLE) - 1;
	char *const names = port_folder_names(folder);
	char side_path[PORT_SAVE_PATH_SIZE], path[PORT_PATH_SIZE], newest[PORT_SAVE_PATH_SIZE];
	const char *name;
	int result = 0;
	if (!names)
		return port_is_there(-1); /* (where there is no folder nothing waits) */
	/* The numbered files first. A whole one that had to be copied into its place would look newer than they are. */
	for (name = names; *name; name = port_next_name(name))
	{
		const char *side = strstr(name, PORT_SAVE_SIDE);
		if (side && snprintf(path, sizeof(path), "%s/%.*s", folder, (int)(side - name), name) < (int)sizeof(path) &&
			snprintf(side_path, sizeof(side_path), "%s/%s", folder, name) < (int)sizeof(side_path) &&
			port_side_settle(side_path, path, 'u') != 0)
			result = -1;
	}
	for (name = names; *name; name = port_next_name(name))
	{
		const size_t length = strlen(name);
		if (length <= end || strcmp(name + length - end, PORT_SAVE_WHOLE) != 0 ||
			snprintf(path, sizeof(path), "%s/%.*s", folder, (int)(length - end), name) >= (int)sizeof(path))
			continue;
		if (port_file_settle(path, 'u', newest, sizeof(newest)) != 0)
			result = -1;
	}
	free(names);
	return result;
}

/* Removes numbered side files for this target that hold nothing newer than it
   and whose modification times differ from the new file's by more than
   PORT_SAVE_LEFT_SECONDS. The descriptor belongs to the new file. A side file
   close to it in time may still belong to another program that is writing the
   save. */
static void port_side_clear(const char *host_path, int descriptor)
{
	char path[PORT_PATH_SIZE + 256], *names;
	const char *target, *name;
	const size_t mark = sizeof(PORT_SAVE_SIDE) - 1;
	size_t length;
	struct stat now, status;
	if (fstat(descriptor, &now) != 0)
		return;
	target = port_save_parent(host_path, path, sizeof(path));
	length = strlen(target);
	names = port_folder_names(path);
	for (name = names; names && *name; name = port_next_name(name))
	{
		long long apart;
		if (strncmp(name, target, length) != 0 || strncmp(name + length, PORT_SAVE_SIDE, mark) != 0)
			continue;
		snprintf(path, sizeof(path), "%.*s%s", (int)(target - host_path), host_path, name);
		if (stat(path, &status) != 0)
			continue;
		/* the file system's own times, whatever the PC's clock says now */
		apart = (long long)now.st_mtim.tv_sec - (long long)status.st_mtim.tv_sec;
		if ((apart > PORT_SAVE_LEFT_SECONDS || apart < -PORT_SAVE_LEFT_SECONDS) && port_new_is_last(path, host_path, 0) == 0)
			unlink(path);
	}
	free(names);
}

/* ---- the side file ---- */

/* Whether another program may have the file open. On Windows EACCES can
   also mean access is denied. On Linux treat EBUSY and ETXTBSY as signs
   that the file may be held. */
#ifdef _WIN32
static int port_file_is_held(int e) { return e == EACCES; }
#else
static int port_file_is_held(int e) { return e == EBUSY || e == ETXTBSY; }
#endif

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

#ifdef _WIN32
/* Does nothing on Windows, where a file has no permission bits for its owner, its group and all others. */
static void port_side_copy_mode(const char *host_path, int to)
{
	(void)host_path;
	(void)to;
}
#else
/* Gives a side file the access rights of the save's file, if there is one. */
static void port_side_copy_mode(const char *host_path, int to)
{
	struct stat status;
	if (lstat(host_path, &status) == 0)
		(void)!fchmod(to, status.st_mode & 0777);
}
#endif

/* Create the side file and return its descriptor at offset zero, or -1 with errno set.
   Use the bytes kept in memory if available. Otherwise copy from the file
   descriptor FROM, or start empty if FROM is -1. If the disk fills, retry
   once with the reserved space if this save may use it. */
static int port_side_make(const struct port_file *file, const char *host_path, const char *side, int from)
{
	for (;;)
	{
		const int to = open(side, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
		int e = to < 0 ? errno : 0;
		if (!e)
			port_side_clear(host_path, to);
		if (!e && file->kept)
			e = port_write_whole(to, file->kept, (size_t)file->kept_size);
		else if (!e && from >= 0)
			e = port_file_copy(from, to);
		if (!e && lseek(to, 0, SEEK_SET) != 0)
			e = errno;
		if (!e)
		{
			port_side_copy_mode(host_path, to);
			return to;
		}
		if (to >= 0)
			close(to);
		if (e != ENOSPC || !file->may_have_room || !port_save_room_give(host_path))
		{
			if (to >= 0)
				unlink(side);
			errno = e;
			return -1;
		}
		if (from >= 0)
			lseek(from, 0, SEEK_SET);
	}
}

/* Makes the side file of a save anew with the bytes kept of it in memory (save_lost_disk.c). Returns its descriptor, at its
   beginning, or -1 with errno set. */
int port_side_make_anew(const struct port_file *file)
{
	char side[PORT_SAVE_PATH_SIZE];
	port_side_name(file->side_target, side, sizeof(side));
	return port_side_make(file, file->side_target, side, -1);
}

/* Opens a side file for writing and returns its descriptor, or -1 for
   the caller to write in place. Copy the save that port_file_settle
   identifies as newest unless the caller requests truncation.
   A new save starts with an empty side file too. If the game closes it
   without writing, the empty file can get the save's name. */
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
			/* (a waiting file that port_file_settle could not tell of may not be there) */
			const int waiting = open(newest, O_RDONLY | O_CLOEXEC);
			if (waiting >= 0 || errno != ENOENT)
			{
				close(from);
				from = waiting;
			}
		}
		if (from < 0)
			return -1;
	}
	if (!port_side_enter(file, host_path))
		to = -1;
	else
	{
		const int old = open_flags & O_TRUNC ? -1 : from;
		port_side_name(host_path, side, sizeof(side));
		to = port_side_make(file, host_path, side, old);
		if (to >= 0)
			port_save_keep(file, old);
	}
	if (from >= 0)
		close(from);
	return to;
}

/* ---- opened and closed ---- */

/* Tries to replace the game's file with the closed, flushed side file.
   Returns 0 on success or an error number on failure.
   A virus scanner may block reads and renames for seconds. Make up to
   PORT_SAVE_TURNS attempts while the file still has its numbered name.
   Once it is named .port-whole, the game can read the new save even if
   the final replacement fails. */
static int port_side_commit(const char *side, const char *host_path, char drive)
{
	int e, named, turn = 0;
	do
		e = port_side_in_place(side, host_path, drive, port_monotonic_ms() + PORT_SAVE_HELD_MS, &named);
	while (e && !named && ++turn < PORT_SAVE_TURNS);
	return e;
}

/* Handles the result of a save after the file closes. E is the error
   number or 0. On success, report the completed file and discard any
   waiting .port-whole file superseded by an in-place write. If an
   in-place write fails, remove the file only if it was absent before
   the write. Report any failed write. In either case, try to restore the
   disk space kept for saves. */
void port_save_file_end(struct port_file *file, int e)
{
	if (!e && !file->failed)
	{
		/* After an in-place save succeeds, try to remove the waiting .port-whole file
		   even if the game wrote nothing. */
		if (!file->side_target)
		{
			char whole[PORT_SAVE_PATH_SIZE];
			port_whole_name(file->save_target, whole, sizeof(whole));
			unlink(whole);
		}
		port_save_file_done(file->save_target);
	}
	else
	{
		if (!file->side_target && file->before == PORT_WAS_ABSENT)
			unlink(file->save_target); /* no part of a save that could not be written */
		/* Of a fault at the close the game hears nothing. */
		port_save_file_failed(file->save_target, e ? file->game_step : PORT_GAME_DONE);
	}
	port_save_room_again(file->save_target);
}

/* Return what an in-place write would replace. A negative result from
   port_file_settle means the file may be whole. Keep it intact if the write fails. */
static int port_save_before(const char *host_path, int whole_status)
{
	struct stat status;
	int there;
	if (whole_status)
		return whole_status > 0 ? PORT_WAS_WAITING : PORT_WAS_WHOLE;
	there = port_is_there(stat(host_path, &status));
	if (!there)
		return PORT_WAS_ABSENT;
	return there > 0 && port_save_file_signed(host_path) == 0 ? PORT_WAS_INCOMPLETE : PORT_WAS_WHOLE;
}

/* Prepares a save file for reading or writing and returns a side file descriptor or -1 for the caller to open it.
   A read can use a complete replacement still waiting for a rename. A write-only open tries a side file first
   when possible and remembers what an in-place write would replace in case it fails. */
int port_save_open(struct port_file *file, const char *host_path, int open_flags, int write_only, char *newest)
{
	char side[PORT_SAVE_PATH_SIZE];
	struct stat status;
	int descriptor = -1, whole_status, side_pending;
	port_side_name(host_path, side, sizeof(side));
	side_pending = port_is_there(lstat(side, &status)) != 0 && port_side_settle(side, host_path, file->drive) != 0;
	whole_status = port_file_settle(host_path, file->drive, newest, PORT_SAVE_PATH_SIZE);
	file->is_save_write = write_only;
	if (write_only && !file->delete_path && (file->save_target = strdup(host_path)) != NULL)
	{
		/* Let the campaign or a nonempty save use the room kept. The game
		   can report a full disk for a new save. */
		file->may_have_room = strcmp(strrchr(host_path, '/') + 1, PORT_SAVE_CAMPAIGN_FILE) == 0 ||
			(stat(newest, &status) == 0 && status.st_size > 0);
		/* (nothing is written over our own side file while it may hold the newest save) */
		if (!(open_flags & O_EXCL) && !side_pending)
			descriptor = port_side_open(file, host_path, newest, open_flags);
		if (descriptor < 0)
			file->before = port_save_before(host_path, whole_status);
	}
	if (descriptor < 0 && file->side_target)
		port_side_forget(file);
	return descriptor;
}

/* Deletes a file for the game. If it belongs to a save, what waits beside
   it goes first: its .port-whole file and this program's side file, or the
   deleted save would return. Stops at the first that cannot be removed.
   Flushes the folder of a save. Returns 0, or -1 with errno set. */
int port_unlink_file(const char *host_path, char drive)
{
	char waiting[PORT_SAVE_PATH_SIZE];
	if (!port_file_of_save(host_path))
		return unlink(host_path);
	port_whole_name(host_path, waiting, sizeof(waiting));
	if (unlink(waiting) != 0 && errno != ENOENT)
		return -1;
	port_side_name(host_path, waiting, sizeof(waiting));
	if (unlink(waiting) != 0 && errno != ENOENT)
		return -1;
	if (unlink(host_path) != 0)
		return -1;
	port_save_parent(host_path, waiting, sizeof(waiting));
	port_save_flush_names(waiting, drive);
	return 0;
}

/* Puts the side file of a save, flushed and closed, in the place of the game's
   file. ERROR is the error number of what failed before, or 0. If there is one,
   or a write failed (file->failed), the side file is removed instead, the old
   save stays and ERROR is returned as it is. Else returns 0 or the error number
   of the replacement. */
int port_side_finish(struct port_file *file, int error)
{
	char side[PORT_SAVE_PATH_SIZE];
	port_side_name(file->side_target, side, sizeof(side));
	if (error || file->failed)
		unlink(side);
	else
		error = port_side_commit(side, file->side_target, file->drive);
	return error;
}

/* Gives up the room kept for a full disk, if this file has a side file and may
   use that room. Returns 1 if it removes the reserve file. The call that
   found the disk full can then be tried again. Keep that call's error
   even if the reserve is missing or cannot be removed. */
int port_save_release_room(struct port_file *file)
{
	const int error = errno;
	const int released = file->side_target && file->may_have_room && port_save_room_give(file->side_target);
	errno = error;
	return released;
}
