/* Implements the game's file and directory calls on the host and waits for pending writes at shutdown.
   Start with port_CreateFileA to follow a file from its console path to an open host file.
   It allocates a handle before it creates or truncates the file. port_file_close finishes the writes
   and releases the file. Start with port_files_finish for the wait at shutdown.

   The player's copy of the game, d:, can be the image of the disc. A file there is a place in it
   (disc_files.h): port_open_in_image opens one, and port_read_on and port_move read and move in it.
   Calls that would change something there are refused, as on a disc.

   struct port_file (save_files.h) is an open file. Three words in it belong to saves. A side file is a
   new file beside the old one of a save. The game's writes go there. At close the runtime tries to put it
   in the save's place if the writes succeeded. Gathered bytes are those of a save that is written over
   the old file, as on a full disk. They wait in memory until they are written out. Kept bytes are a copy
   in memory of what the file of a save is to hold, to write it out again after its disk was away.

   saves.c handles save replacement and recovery. map_copies.c handles the special rules for map
   copies. lost_files.c handles a disk that goes away and comes back. file_search.c handles searches. */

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
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "game_waits.h"
#include "host_paths.h"
#include "host_waits.h"
#include "runtime.h"
#include "monotonic.h"
#include "save_files.h"
#include "map_copies.h"
#include "lost_files.h"

/* null in a test's program without map_packs.c */
#pragma weak port_map_pack_start
#pragma weak port_map_pack_made

/* Wait at shutdown for writes to finish. A save creates its folder and
   writes several files on a worker thread, so allow short gaps between
   writes. When no writes remain and saves have been quiet long enough,
   stop waiting. If no save has finished yet, no quiet period is needed.

   Shut out other writers when the wait ends or after one second,
   whichever comes first. The thread ending the program may still write.
   Once other writers are shut out, wait only for work already in progress.
   Limit the whole wait to three seconds in case the disk stalls.
   A writer that is shut out sleeps PORT_WRITING_EXCLUDED_MS at a time
   and never goes on. */
#define PORT_WRITING_QUIET_MS 250
#define PORT_WRITING_NEW_MS 1000
#define PORT_WRITING_MOST_MS 3000
#define PORT_WRITING_POLL_MS 5
#define PORT_WRITING_EXCLUDED_MS 1000

static pthread_mutex_t port_writing_lock = PTHREAD_MUTEX_INITIALIZER;
/* under the lock: how many are under way, the saves among them, whether
   other threads are shut out, whether a first write has begun, and when
   the last file or folder of a save was done (0: none was) */
static int port_writing, port_writing_saves, port_writing_over, port_writing_registered;
static int64_t port_writing_last;
static __thread int port_writing_ender; /* set on the thread that ends the program */

void port_files_finish(void)
{
	int64_t start = port_monotonic_ms(), now;
	port_writing_ender = 1;
	for (;;)
	{
		int done;
		now = port_monotonic_ms();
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
		port_writing_pause(PORT_WRITING_POLL_MS);
	}
}

void port_writing_begin(int save)
{
	int first;
	pthread_mutex_lock(&port_writing_lock);
	while (port_writing_over && !port_writing_ender)
	{
		pthread_mutex_unlock(&port_writing_lock);
		port_writing_pause(PORT_WRITING_EXCLUDED_MS);
		pthread_mutex_lock(&port_writing_lock);
	}
	port_writing++;
	port_writing_saves += save;
	first = !port_writing_registered;
	port_writing_registered = 1;
	pthread_mutex_unlock(&port_writing_lock);
	/* at the first write, so that it comes before the exit-time functions
	   already registered, which may take long. Sound shutdown can register
	   later and run first. Not under the lock: Windows's C library lets nobody
	   register one while it runs them, and one of them may write too */
	if (first)
		atexit(port_files_finish);
}

void port_writing_end(int save)
{
	int64_t now = save ? port_monotonic_ms() : 0;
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
	rest = port_writing_saves ? 0 : port_writing_last ? port_monotonic_ms() - port_writing_last : -1;
	pthread_mutex_unlock(&port_writing_lock);
	return rest > 0x7fffffff ? 0x7fffffff : (int)rest;
}

/* ---- open files ---- */

/* Returns the category in which game_waits.c counts time the game spends
   waiting for reads from this file. */
static int port_file_work_of(const struct port_file *file, const char *path)
{
	if (file->copy_length || file->drive == 'd')
		return PORT_WORK_LEVEL;
	if (file->drive == 'u')
		return PORT_WORK_SAVE;
	/* (g_game_state_cache_path_template, version_compatibility.cpp) */
	return strcasecmp(path, "n:\\savegame0.bin") == 0 || strcasecmp(path, "n:\\savegame1.bin") == 0 ? PORT_WORK_CHECKPOINT :
		PORT_WORK_FILE;
}

/* Starts counting file work for a write, flush or close. Count work on
   a level file as copying because the game writes maps only as copies. */
static void port_file_write_begin(const struct port_file *file)
{
	port_work_begin(file->work == PORT_WORK_LEVEL ? PORT_WORK_COPY : file->work);
}

/* Returns whether a read of the file that failed may be made once more, since its lost disk is back. *TRIES counts such
   questions within one call of the game's: after PORT_FOUND_AGAIN_MOST of them the next failure is the game's. */
static int port_read_retry(struct port_file *file, int *tries)
{
	return (*tries)++ < PORT_FOUND_AGAIN_MOST && port_file_found_again(file, PORT_DRIVE_READ);
}

/* After a failed change, try to reopen the file or write a save anew from the bytes kept in memory.
   Return 1 to retry the change. Allow up to PORT_FOUND_AGAIN_MOST such retries. */
static int port_change_retry(struct port_file *file, int *tries)
{
	return (*tries)++ < PORT_FOUND_AGAIN_MOST &&
		(port_file_found_again(file, PORT_DRIVE_WRITE) || port_save_written_again(file));
}

/* Closes the host's file. For a save opened for writing only, write out gathered bytes and flush unless a write
   failed. Remove a side file on failure or put it in the save's place on success. If only that last step
   fails, the new file stays beside the save (port_side_finish). Returns 0 or errno's number. */
static int port_descriptor_close(struct port_file *file)
{
	int e = 0, tries = 0;
	if (file->gathered && !file->failed)
	{
		/* (while it is open it can still be told whether its disk was away) */
		errno = e = port_save_gathered_out(file);
		file->failed = e && !port_change_retry(file, &tries);
		if (!file->failed)
			e = 0;
	}
	if (!e && file->is_save_write && !file->failed)
		e = port_file_flush(file->descriptor);
	if ((e || file->failed) && file->save_target && !file->side_target && file->before != PORT_WAS_WHOLE)
		(void)!ftruncate(file->descriptor, 0);
	/* a disk on a network may say only now that a write failed */
	if (close(file->descriptor) != 0 && !e)
		e = errno;
	file->descriptor = -1;
	return file->side_target ? port_side_finish(file, e) : e;
}

/* Finishes an open file and frees it, as the close routine of its handle (port_handle_new). It writes out what is still
   in memory and puts a save's side file in its place. If close fails after the disk goes away and no earlier write
   failed, it tries to write the save again from any bytes it still keeps. It passes any remaining error to
   port_drive_fault for possible reporting to the player. CloseHandle still returns TRUE. */
void port_file_close(void *object)
{
	struct port_file *file = (struct port_file *)object;
	port_file_write_begin(file);
	if (file->beside >= 0 && file->beside != file->descriptor)
		close(file->beside);
	if (file->descriptor >= 0)
	{
		int e = port_descriptor_close(file), tries;
		for (tries = 0; e && !file->failed && tries < PORT_FOUND_AGAIN_MOST; tries++)
		{
			errno = e;
			if (!port_save_written_again(file))
				break;
			e = port_descriptor_close(file);
		}
		if (e)
			port_drive_fault(file->drive, e, PORT_DRIVE_WRITE);
		if (file->save_target)
			port_save_file_end(file, e);
		if (file->delete_path)
			unlink(file->delete_path);
	}
	if (file->side_target)
		port_side_forget(file);
	if (file->write_counted)
		port_writing_end(1);
	if (file->gathered_size)
		pthread_mutex_destroy(&file->gathered_lock);
	if (file->disc.in_image)
		pthread_mutex_destroy(&file->disc_lock);
	free(file->made);
	free(file->gathered);
	free(file->kept);
	free(file->save_target);
	free(file->delete_path);
	free(file->lasting_path);
	free(file);
	port_work_end();
}

#ifdef PORT_APP
void port_file_abort(void *object)
{
	struct port_file *file = object;
	file->failed = 1;
	port_file_close(file);
}
#endif

/* the file behind a handle, held until port_handle_drop: when another
   thread closes the handle meanwhile, the host's file stays open until the
   call is done with it (handles.c) */
static struct port_file *port_file_hold(HANDLE handle)
{
	return (struct port_file *)port_handle_hold(handle, PORT_HANDLE_FILE);
}

/* Holds the file behind the handle and locks its position if the file has
   a lock for writes in memory. Returns NULL for an invalid handle.
   Release a successful hold with port_position_drop.

   A write in memory moves the host position and copies the bytes in
   separate steps. The lock keeps them together, including the switch to disk. */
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

static int port_open_flags(DWORD access, DWORD creation_disposition)
{
	int open_flags;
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
		return -1;
	}
	return open_flags;
}

int port_make_writable(const char *host_path)
{
	struct stat status;
	return stat(host_path, &status) == 0 && !(status.st_mode & 0200) && chmod(host_path, status.st_mode | 0200) == 0;
}

int port_open_own(const char *host_path, int open_flags)
{
	const int descriptor = open(host_path, open_flags, 0666);
	if (descriptor >= 0 || errno != EACCES)
		return descriptor;
	if (port_make_writable(host_path))
		return open(host_path, open_flags, 0666);
	errno = EACCES;
	return -1;
}

#ifdef _WIN32
/* Tries an open again that another program does not allow yet, such as a
   backup or sync program that lets nobody else write to the file. The game
   opens its settings, its copies of the maps and its two files for checkpoints
   once, as it starts, and does without one it does not get until the next
   start: it calls the disc dirty, or forgets the settings and copies every map
   anew. All these files share one deadline, in case the reason is one that
   stays. */
#define PORT_HELD_PATIENCE_MS 10000
#define PORT_HELD_AGAIN_MS 20 /* between two tries */

static int port_open_held(const char *host_path, int open_flags)
{
	static int64_t until; /* (the game opens them all on one thread) */
	struct stat status;
	int descriptor;
	if (stat(host_path, &status) != 0)
	{
		errno = EACCES; /* keep the error of the failed open */
		return -1;
	}
	if (!until)
		until = port_monotonic_ms() + PORT_HELD_PATIENCE_MS;
	do
	{
		port_writing_pause(PORT_HELD_AGAIN_MS);
		descriptor = open(host_path, open_flags, 0666);
	} while (descriptor < 0 && errno == EACCES && port_monotonic_ms() < until);
	return descriptor;
}
#endif

/* Opens the host file and returns its descriptor or -1 on failure.
   For writes on z: and n:, try to make a read-only file writable.
   On Windows, also retry a read/write open if access is still denied. */
static int port_open_host(const struct port_file *file, const char *host_path, int open_flags)
{
	int descriptor;
	if (!(open_flags & (O_WRONLY | O_RDWR)) || (file->drive != 'z' && file->drive != 'n'))
		return open(host_path, open_flags, 0666);
	descriptor = port_open_own(host_path, open_flags);
#ifdef _WIN32
	/* (on these drives the game opens only the files of its start for reading and writing at once) */
	if (descriptor < 0 && errno == EACCES && (open_flags & O_RDWR))
		descriptor = port_open_held(host_path, open_flags);
#endif
	return descriptor;
}

/* Opens a file in the disc image. Returns 0 on success or -1 with errno set.
   The disc is read-only. Write access or truncation gives EROFS before
   the file is looked up. Otherwise, creating a missing file gives EROFS
   and requiring a new file when one exists gives EEXIST. */
static int port_open_in_image(struct port_file *file, const char *host_path, int open_flags)
{
	const int there = (open_flags & (O_WRONLY | O_RDWR | O_TRUNC)) ? -1 : port_disc_open(host_path, &file->disc);
	if (there != 0)
	{
		if ((open_flags & (O_WRONLY | O_RDWR | O_TRUNC)) || (errno == ENOENT && (open_flags & O_CREAT)))
			errno = EROFS;
		return -1;
	}
	pthread_mutex_init(&file->disc_lock, NULL);
	if (open_flags & O_EXCL)
	{
		port_disc_close(&file->disc);
		errno = EEXIST;
		return -1;
	}
	file->descriptor = file->disc.descriptor;
	port_file_lasts(file, open_flags);
	return 0;
}

/* Opens a file of a save that is only read. Returns its descriptor, or -1 with errno set. It takes the replacement that
   NEWEST names, or the game's own file where that one is not there: port_file_settle (saves.c) also names a replacement
   that it could not look at. The replacement is never made here, since an empty one would count as the newer save.
   NEWEST has room for PORT_SAVE_PATH_SIZE bytes, and gets the path that was tried last. */
static int port_open_newest(const struct port_file *file, const char *host_path, char *newest, int open_flags)
{
	if (strcmp(newest, host_path) != 0)
	{
		const int descriptor = port_open_host(file, newest, open_flags & ~O_CREAT);
		if (descriptor >= 0 || errno != ENOENT)
			return descriptor;
		snprintf(newest, PORT_SAVE_PATH_SIZE, "%s", host_path);
	}
	return port_open_host(file, host_path, open_flags);
}

/* Opens the host file and records its descriptor in the game's file object.
   Recovery may redirect a read to a completed side file. A write-only open
   tries a side file when replacing a save. Returns 0, or -1 with errno set. */
static int port_open_descriptor(struct port_file *file, const char *host_path, int open_flags)
{
	char newest[PORT_SAVE_PATH_SIZE];
	struct stat status;
	int descriptor;
	/* Shutdown can wait for writes to z: and n:, but not for the game to close
	   its lists there (the players it met, what it downloaded). */
	const int write_only = (open_flags & (O_RDONLY | O_WRONLY | O_RDWR)) == O_WRONLY;
	if (port_disc_in_image(host_path))
		return port_open_in_image(file, host_path, open_flags);
	if (write_only && file->drive != 'z' && file->drive != 'n')
	{
		port_writing_begin(1);
		file->write_counted = 1;
	}
	newest[0] = 0;
	if (write_only && file->drive == 'u')
		port_save_bring_back(host_path);
	descriptor = port_file_of_save(host_path) ? port_save_open(file, host_path, open_flags, write_only, newest) : -1;
	if (descriptor < 0)
	{
		const int read_only = newest[0] && (open_flags & (O_RDONLY | O_WRONLY | O_RDWR | O_TRUNC)) == O_RDONLY;
		descriptor = read_only ? port_open_newest(file, host_path, newest, open_flags | O_CLOEXEC) :
			port_open_host(file, host_path, open_flags | O_CLOEXEC);
		if (read_only && file->lasting_path)
		{
			free(file->lasting_path);
			file->lasting_path = strdup(newest); /* (without memory the file is not opened anew) */
		}
	}
	/* a directory is not a file the game can open */
	if (descriptor >= 0 && fstat(descriptor, &status) == 0 && S_ISDIR(status.st_mode))
	{
		close(descriptor);
		errno = EISDIR;
		return -1;
	}
	if (descriptor < 0)
		return -1;
	file->descriptor = descriptor;
	if (file->unbuffered && (open_flags & (O_WRONLY | O_RDWR)))
		file->beside = port_behind_open(host_path, descriptor);
	port_file_lasts(file, open_flags);
	if (file->copy_length && (open_flags & O_RDWR))
		port_copy_promise(file);
	if (file->save_target && !file->side_target && file->before != PORT_WAS_ABSENT &&
		!(open_flags & O_TRUNC))
		port_save_gather(file, newest);
	return 0;
}

/* what the runtime keeps of an open file, before the host's file is opened; NULL without memory */
static struct port_file *port_file_new(const char *path, const char *host_path, DWORD access, DWORD flags)
{
	struct port_file *file = (struct port_file *)calloc(1, sizeof(*file));
	if (!file)
		return NULL;
	file->descriptor = file->beside = -1;
	file->drive = port_path_drive(path);
	file->unbuffered = (flags & FILE_FLAG_NO_BUFFERING) != 0;
	file->copy_length = file->unbuffered ? (off_t)port_copy_length(path) : 0;
	file->work = port_file_work_of(file, path);
	if (((flags & FILE_FLAG_DELETE_ON_CLOSE) && !(file->delete_path = strdup(host_path))) ||
		((file->drive != 'u' || !(access & GENERIC_WRITE)) && !(file->lasting_path = strdup(host_path))))
	{
		free(file->delete_path);
		free(file);
		return NULL;
	}
	return file;
}

/* Puts the game at a map's record where the file is a map pack's patch.lvl: at its place in the host's file, or before the
   bytes that the port has made for it. The game reads it once, from where it opens to its known length
   (level_load_map_patch). */
static void port_pack_record_begin(struct port_file *file, const char *path)
{
	const long start = port_map_pack_start ? port_map_pack_start(path) : 0;
	if (start)
		lseek(file->descriptor, start, SEEK_SET);
	file->made = port_map_pack_made ? port_map_pack_made(path, &file->made_size) : NULL;
}

/* Reports drive faults to the player when a call on an open file, or the opening of it, fails with errno's number E.
   The game only reads on t:, where the map packs are. */
static void port_file_fault(const struct port_file *file, int e, enum port_drive_use use)
{
	if (file->drive == 't' && use == PORT_DRIVE_READ && file->lasting_path)
		port_pack_file_fault(file->lasting_path, e);
	else
		port_drive_fault(file->drive, e, use);
}

/* Opens a file for the game. Returns its handle on success or INVALID_HANDLE_VALUE on failure.
   A map or save may be on a disk that goes away along with the map copies.
   If the open can be tried again, the call sets *WAITED to 1 and returns
   INVALID_HANDLE_VALUE. The disk may already be back. The wait can report
   a missing drive, but the call skips the separate report of the failed open.
   Ignore the last error in this case and try once more with WAITED set to NULL.
   With WAITED set to NULL, every failure counts. Other failures set the last error. */
static HANDLE port_open_file(const char *path, DWORD access, DWORD creation_disposition, DWORD flags, int *waited)
{
	char host_path[PORT_PATH_SIZE];
	int open_flags;
	DWORD error;
	struct port_file *file;
	HANDLE handle;
	int tries = 0;
	struct stat status;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
	{
		if (waited && port_copies_waited(port_path_drive(path), PORT_DRIVE_READ))
			*waited = 1;
		else
			port_drive_fault(port_path_drive(path), errno, PORT_DRIVE_READ);
		return INVALID_HANDLE_VALUE;
	}
	open_flags = port_open_flags(access, creation_disposition);
	if (open_flags < 0)
		return INVALID_HANDLE_VALUE;
	/* the handle and the memory first, the host's file last: a call that
	   finds no room for them must not have made a file, or emptied one */
	file = port_file_new(path, host_path, access, flags);
	if (!file)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	handle = port_handle_new(PORT_HANDLE_FILE, file, port_file_close);
	if (!handle)
	{
		port_file_close(file);
		return INVALID_HANDLE_VALUE;
	}
	/* For OPEN_ALWAYS, check for an existing name before a save can open a side file. */
	error = creation_disposition == OPEN_ALWAYS && (port_disc_in_image(host_path) || stat(host_path, &status) == 0) ?
		183 /* already exists */ : ERROR_SUCCESS;
	if (port_open_descriptor(file, host_path, open_flags) != 0)
	{
		/* (a save's file that is not found may be on a lost disk of which the system remembers the folders) */
		if (waited && (file->drive == 'u' ? port_name_again('u', errno, &tries) :
			port_copies_waited(file->drive, PORT_DRIVE_READ)))
		{
			*waited = 1;
			port_handle_close(handle);
			return INVALID_HANDLE_VALUE;
		}
		if (errno != EISDIR)
			port_file_fault(file, errno, open_flags & (O_WRONLY | O_RDWR) ? PORT_DRIVE_WRITE : PORT_DRIVE_READ);
		error = errno == EEXIST ? PORT_ERROR_ALREADY_EXISTS : port_error_from_errno(errno, port_parent_exists(host_path));
		if (file->save_target)
			port_save_file_failed(host_path, PORT_GAME_DONE); /* A write that cannot begin has failed too. */
		port_handle_close(handle);
		port_set_error(error);
		return INVALID_HANDLE_VALUE;
	}
	port_pack_record_begin(file, path);
	port_set_error(error);
	return handle;
}

PORT_EXPORT(CreateFileA, "_CreateFileA@28");
HANDLE WINAPI port_CreateFileA(const char *path, DWORD access, DWORD share_mode, void *security,
	DWORD creation_disposition, DWORD flags, HANDLE template_file)
{
	int waited = 0;
	const HANDLE handle = port_open_file(path, access, creation_disposition, flags, &waited);
	(void)share_mode; /* see docs/calls.md: sharing is not enforced */
	(void)security;
	(void)template_file;
	return waited ? port_open_file(path, access, creation_disposition, flags, NULL) : handle;
}

/* Reads on from where the last read ended, as read does: in the record that the port has made for a map pack, in the disc's
   image, or in the host's file. port_move and port_GetFileSize go by the file alone, never by such a record. */
static ssize_t port_read_on(struct port_file *file, void *buffer, size_t size)
{
	long got;
	if (file->made)
	{
		size = size < file->made_size - file->made_read ? size : file->made_size - file->made_read;
		memcpy(buffer, file->made + file->made_read, size);
		file->made_read += size;
		return (ssize_t)size;
	}
	if (!file->disc.in_image)
		return read(file->descriptor, buffer, size);
	pthread_mutex_lock(&file->disc_lock);
	got = port_disc_read(&file->disc, file->disc_position, buffer, size);
	if (got > 0)
		file->disc_position += got;
	pthread_mutex_unlock(&file->disc_lock);
	return got;
}

/* Sets the position in a host file or a file in the disc image, as lseek does.
   A map record made by the port has its own read position, which stays unchanged. */
static off_t port_move(struct port_file *file, off_t offset, int whence)
{
	off_t position;
	if (!file->disc.in_image)
		return lseek(file->descriptor, offset, whence);
	pthread_mutex_lock(&file->disc_lock);
	position = offset + (whence == SEEK_CUR ? file->disc_position : whence == SEEK_END ? file->disc.size : 0);
	if (position >= 0)
		file->disc_position = position;
	pthread_mutex_unlock(&file->disc_lock);
	if (position >= 0)
		return position;
	errno = EINVAL;
	return -1;
}

PORT_EXPORT(ReadFile, "_ReadFile@20");
BOOL WINAPI port_ReadFile(HANDLE handle, void *buffer, DWORD size, DWORD *bytes_read, void *overlapped)
{
	struct port_file *file = port_file_hold(handle);
	DWORD total = 0;
	BOOL result = TRUE;
	int tries = 0;
	(void)overlapped; /* the game passes NULL */
	if (bytes_read)
		*bytes_read = 0;
	if (!file)
		return FALSE;
	port_work_begin(file->work);
	while (total < size)
	{
		const ssize_t n = port_file_usable(file, PORT_DRIVE_READ) ?
			port_read_on(file, (char *)buffer + total, size - total) : -1;
		if (n < 0)
		{
			if (errno == EINTR || port_read_retry(file, &tries))
				continue;
			port_file_fault(file, errno, PORT_DRIVE_READ);
			port_set_error(port_error_from_errno(errno, 1));
			result = FALSE;
			break;
		}
		if (n == 0)
		{
			if (file->promised)
				total += port_promised_read(file, (char *)buffer + total, size - total);
			break; /* end of the host file, disc file or map record. Success, possibly a short count. */
		}
		total += (DWORD)n;
	}
	port_work_end();
	port_handle_drop(handle);
	if (bytes_read)
		*bytes_read = total;
	return result;
}

/* A quota leaves the player just as short of room as a full disk. */
static DWORD port_write_error(int e)
{
#ifdef EDQUOT
	if (e == EDQUOT)
		e = ENOSPC;
#endif
	return e == ENOSPC ? 112 /* disk full */ : port_error_from_errno(e, 1);
}

/* Reports a failed write to the game using errno and tells the player about drive faults. */
static BOOL port_write_fails(struct port_file *file)
{
	__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
	if (file->unbuffered)
		port_behind_abandon(file);
	port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
	port_set_error(port_write_error(errno));
	return FALSE;
}

/* Returns TRUE if no flush error is waiting for this write.
   Otherwise reports the failure as this write's error, clears it from
   map_copies.c and returns FALSE. */
static BOOL port_write_owes_nothing(struct port_file *file)
{
	const int owed = port_behind_owed(file);
	if (owed)
		port_set_error(port_write_error(owed));
	return !owed;
}

static int port_file_reserve(struct port_file *file, off_t length, int mode);

/* When reserving more campaign space, the game blanks the header, then
   skips ahead to write zeros at 0x3f6000. Where supported, reserve
   through the end of that write, including the gap, without extending
   the file. Checkpoints and map copies get their lengths at startup. */
static int port_write_room(struct port_file *file, DWORD size)
{
#ifdef FALLOC_FL_KEEP_SIZE
	if (file->drive == 'u' || file->is_save_write)
	{
		struct stat status;
		const off_t at = lseek(file->descriptor, 0, SEEK_CUR);
		if (!at)
			return 1;
		if (at < 0 || fstat(file->descriptor, &status) != 0)
			return 0;
		if (at <= status.st_size)
			return 1;
		if (at > INT64_MAX - (off_t)size)
		{
			errno = EFBIG;
			return 0;
		}
		return port_file_reserve(file, at + (off_t)size, FALLOC_FL_KEEP_SIZE) == 0;
	}
#endif
	return 1;
}

/* Writes the remaining bytes of the buffer to the host file. *TOTAL counts bytes written so far. */
static BOOL port_write_host(struct port_file *file, const char *buffer, DWORD size, DWORD *total)
{
	int tries = 0;
	while (*total < size)
	{
		const ssize_t n = port_file_usable(file, PORT_DRIVE_WRITE) && port_write_room(file, size - *total) ?
			write(file->descriptor, buffer + *total, size - *total) : -1;
		if (n > 0)
		{
			port_file_wrote(file, buffer + *total, (DWORD)n);
			port_save_kept_write(file, buffer + *total, (DWORD)n);
			*total += (DWORD)n;
		}
		else
		{
			if (!n)
				errno = EIO;
			if (errno == EINTR || (errno == ENOSPC && port_save_release_room(file)) || port_change_retry(file, &tries))
				continue;
			return port_write_fails(file);
		}
	}
	return TRUE;
}

PORT_EXPORT(WriteFile, "_WriteFile@20");
BOOL WINAPI port_WriteFile(HANDLE handle, const void *buffer, DWORD size, DWORD *bytes_written, void *overlapped)
{
	struct port_file *file = port_position_hold(handle);
	DWORD total = 0;
	BOOL result = TRUE;
	int tries = 0;
	(void)overlapped;
	if (bytes_written)
		*bytes_written = 0;
	if (!file)
		return FALSE;
	file->game_step = PORT_GAME_DONE;
	if (!file->write_counted)
		port_writing_begin(0);
	port_file_write_begin(file);
	if (file->unbuffered)
		result = port_write_owes_nothing(file);
	if (result && file->gathered)
	{
		const int done = port_save_gathered_write(file, buffer, size);
		if (done > 0)
			total = size;
		else if (done < 0 && !port_change_retry(file, &tries))
			result = port_write_fails(file);
	}
	if (result)
		result = port_write_host(file, (const char *)buffer, size, &total);
	if (result && file->unbuffered)
		port_behind_add(handle, file, total);
	port_work_end();
	if (!file->write_counted)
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
	position = port_move(file, (off_t)offset, whence);
	if (position < 0 && file->is_save_write)
		port_write_fails(file);
	else if (position < 0)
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

/* Reserves disk space for the requested file length where the disk allows it.
   Returns -1 for a full disk, a quota failure or an I/O error. Other errors
   are ignored. Windows reserves the space itself.

   port_SetEndOfFile requests space for saves and for files up to
   PORT_FILE_ROOM_AT_ONCE bytes long. When the game renames a save, it sets
   the new file's length before it deletes the old file. It can still back
   out if there is no room.

   At startup the game sets the length of each of its two checkpoint files
   to 0x40b000 bytes (game_state_cache_files_open in game_state_cache.cpp).
   It writes the checkpoints during play. If the disk fills up in between,
   a lost checkpoint can send the player back to the start of the level
   after a death.

   Map copies are 80 MB or more each. Where extending a file costs disk
   space, map_copies.c can defer the extension. At startup drives.c
   reports how much space the copies may still need if it finds too little
   free space. */
#define PORT_FILE_ROOM_AT_ONCE 0x800000
#ifndef _WIN32
static int port_file_reserve(struct port_file *file, off_t length, int mode)
{
	while (length > 0 && fallocate(file->descriptor, mode, 0, length) != 0)
	{
		const int e = errno;
		if (e == EINTR || (e == ENOSPC && port_save_release_room(file)))
			continue;
		return e == ENOSPC || e == EDQUOT || e == EIO ? -1 : 0;
	}
	return 0;
}
#else
static int port_file_reserve(struct port_file *file, off_t length, int mode)
{
	(void)file;
	(void)length;
	(void)mode;
	return 0;
}
#endif

/* Gives the host's file this length, and a save or a file of PORT_FILE_ROOM_AT_ONCE bytes at most the room for it too,
   where the disk can do that. Returns 0, or -1 with errno set. */
static int port_length_set(struct port_file *file, off_t length)
{
	const int e = file->gathered ? port_save_gathered_out(file) : 0;
	if (e)
		errno = e;
	if (e || length < 0 || ftruncate(file->descriptor, length) != 0)
		return -1;
	return file->save_target || length <= PORT_FILE_ROOM_AT_ONCE ? port_file_reserve(file, length, 0) : 0;
}

PORT_EXPORT(SetEndOfFile, "_SetEndOfFile@4");
BOOL WINAPI port_SetEndOfFile(HANDLE handle)
{
	struct port_file *file = port_position_hold(handle);
	off_t position;
	BOOL result;
	int tries = 0;
	if (!file)
		return FALSE;
	position = lseek(file->descriptor, 0, SEEK_CUR);
	if ((file->gathered && position == file->gathered_size) || port_copy_length_promised(file, position))
	{
		port_position_drop(handle, file);
		return TRUE;
	}
	do
		result = port_length_set(file, position) == 0;
	while (!result && port_change_retry(file, &tries));
	if (result)
	{
		port_save_kept_length(file, position);
		if (file->game_step == PORT_GAME_OPENED)
			file->game_step = PORT_GAME_SET_LENGTH;
	}
	else
	{
		port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
		port_set_error(port_write_error(errno));
		__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
	}
	port_position_drop(handle, file);
	return result;
}

PORT_EXPORT(GetFileSize, "_GetFileSize@8");
DWORD WINAPI port_GetFileSize(HANDLE handle, DWORD *size_high)
{
	struct port_file *file = port_file_hold(handle);
	struct stat status;
	int failed, tries = 0;
	if (!file)
		return INVALID_FILE_SIZE;
	do
		failed = fstat(file->descriptor, &status) != 0;
	while (failed && port_read_retry(file, &tries));
	if (failed)
		port_set_error(port_error_from_errno(errno, 1));
	else if (file->disc.in_image)
		status.st_size = file->disc.size;
	else if (file->promised > status.st_size)
		status.st_size = file->promised;
	port_handle_drop(handle);
	if (failed)
		return INVALID_FILE_SIZE;
	if (size_high)
		*size_high = (DWORD)((uint64_t)status.st_size >> 32);
	port_set_error(ERROR_SUCCESS);
	return (DWORD)(uint64_t)status.st_size;
}

/* For an unbuffered file, flush and wait for any background flush of it.
   For other files, flush unless gathering the save's bytes in memory.
   The game calls this after writing its preferences
   (async_file_tasks.cpp). */
PORT_EXPORT(FlushFileBuffers, "_FlushFileBuffers@4");
void WINAPI port_FlushFileBuffers(HANDLE handle)
{
	struct port_file *file = port_file_hold(handle);
	int e;
	if (!file)
		return;
	port_file_write_begin(file);
	e = file->unbuffered ? port_behind_flush(file) : file->gathered ? 0 : port_file_flush(file->descriptor);
	errno = e;
	if (e && port_save_written_again(file))
		e = port_file_flush(file->descriptor);
	if (e)
	{
		/* A disk may report a write error only once. A later successful
		   close must not put that save in place. */
		__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
		port_file_flush_failed(file, e);
		port_drive_fault(file->drive, e, PORT_DRIVE_WRITE);
	}
	port_work_end();
	port_handle_drop(handle);
}

/* ---- names ---- */

/* Get the host path even if the wait for the disk gave up. Returns 0, or -1 with the last error set. */
static int port_path_of(const char *path, char *host_path)
{
	port_name_waits(port_path_drive(path));
	return port_host_path(path, host_path, PORT_PATH_SIZE);
}

/* The host path of a name that the game wants to change. Returns 0, or -1 with
   the last error set. Nothing on the disc's image can be changed: a name that
   is there is denied, and one that is not is not found. */
static int port_path_to_change(const char *path, char *host_path)
{
	struct port_disc_status status;
	if (port_path_of(path, host_path) != 0)
		return -1;
	if (!port_disc_in_image(host_path))
		return 0;
	port_path_error(host_path, port_disc_look(host_path, &status) == 0 ? EROFS : errno);
	return -1;
}

/* A failed delete leaves the last error set. Any waiting replacements
   already removed stay gone. */
PORT_EXPORT(DeleteFileA, "_DeleteFileA@4");
BOOL WINAPI port_DeleteFileA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	if (port_path_to_change(path, host_path) != 0)
		return FALSE;
	if (port_unlink_file(host_path, port_path_drive(path)) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

DWORD port_attributes_of(int is_folder)
{
	return is_folder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

/* Says what a console path names. Return FALSE with the last error set if translation or the look fails. */
static BOOL port_look_at_path(const char *path, struct port_disc_status *status)
{
	char host_path[PORT_PATH_SIZE];
	if (port_path_of(path, host_path) != 0)
		return FALSE;
	if (port_disc_look(host_path, status) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

PORT_EXPORT(GetFileAttributesA, "_GetFileAttributesA@4");
DWORD WINAPI port_GetFileAttributesA(const char *path)
{
	struct port_disc_status status;
	if (!port_look_at_path(path, &status))
		return 0xFFFFFFFF;
	return port_attributes_of(status.is_folder);
}

/* Returns TRUE if the name exists and leaves the host's permissions
   unchanged. The game only sets NORMAL before a delete (file_ref_delete). */
PORT_EXPORT(SetFileAttributesA, "_SetFileAttributesA@8");
BOOL WINAPI port_SetFileAttributesA(const char *path, DWORD attributes)
{
	struct port_disc_status status;
	(void)attributes;
	return port_look_at_path(path, &status);
}

PORT_EXPORT(GetFileAttributesExA, "_GetFileAttributesExA@12");
BOOL WINAPI port_GetFileAttributesExA(const char *path, enum port_file_info_level level, void *information)
{
	struct port_disc_status status;
	WIN32_FILE_ATTRIBUTE_DATA *data = (WIN32_FILE_ATTRIBUTE_DATA *)information;
	if (level != GetFileExInfoStandard || !data)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	if (!port_look_at_path(path, &status))
		return FALSE;
	memset(data, 0, sizeof(*data));
	data->dwFileAttributes = port_attributes_of(status.is_folder);
	port_file_time_store(&data->ftLastWriteTime, port_file_time_from_unix(status.seconds, status.nanoseconds));
	data->nFileSizeLow = status.is_folder ? 0 : (DWORD)(uint64_t)status.size;
	return TRUE;
}

/* ---- directories and drives ---- */

/* The host path of a folder that the game wants to make. Returns 0, or -1 with the last error set: the disc's image takes
   no new one. */
static int port_path_to_make(const char *path, char *host_path)
{
	struct port_disc_status status;
	if (port_path_of(path, host_path) != 0)
		return -1;
	if (!port_disc_in_image(host_path))
		return 0;
	if (port_disc_look(host_path, &status) == 0)
		port_set_error(PORT_ERROR_ALREADY_EXISTS);
	else
		port_path_error(host_path, port_parent_exists(host_path) ? EROFS : errno);
	return -1;
}

PORT_EXPORT(CreateDirectoryA, "_CreateDirectoryA@8");
BOOL WINAPI port_CreateDirectoryA(const char *path, void *security)
{
	char host_path[PORT_PATH_SIZE];
	(void)security;
	if (port_path_to_make(path, host_path) != 0)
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
	if (port_path_to_change(path, host_path) != 0)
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
	/* After XCreateSaveGame fails, saved_game_file_allocate_disk_slot checks the space and skips cleanup.
	   Stop treating the next delete as cleanup of that failed creation. */
	port_save_not_made_forget();
	if (port_path_of(root, host_path) != 0)
		return FALSE;
	memset(&status, 0, sizeof(status)); /* (the disc's image has no room) */
	if (!port_disc_in_image(host_path) && statvfs(host_path, &status) != 0)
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

/* Use the block size of saved_game_storage_blocks.cpp so its six clusters
   of overhead add exactly six blocks to the estimate. */
PORT_EXPORT(XGetDiskClusterSize, "_XGetDiskClusterSize@4");
DWORD WINAPI port_XGetDiskClusterSize(const char *root)
{
	(void)root;
	return 0x4000;
}

/* Starts counting the game thread's waits and creates and checks the drive
   folders (drives.c). The utility drive is a host folder, so there is
   nothing to mount. The game calls this once before opening its first file
   (program_lifecycle.cpp). */
PORT_EXPORT(XMountSecondaryUtilityDrive, "_XMountSecondaryUtilityDrive@0");
void WINAPI port_XMountSecondaryUtilityDrive(void)
{
	struct port_game_waits unused;
	/* The first such call marks this thread as the game's and begins to count its waits. The totals are not used here. From
	   now on the file thread can stop waiting for a background flush during a write once the game's thread
	   polls at least twice and waits at least 2 ms (port_flusher_wait in map_copies.c). An explicit flush still
	   waits for the background flush to finish. The log of slow frames asks for these waits too, but it may be off. */
	port_host_game_waits(&unused);
	port_drives_start();
}
