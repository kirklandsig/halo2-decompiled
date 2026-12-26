/* Map console paths to host files, directories and searches. Allocate a
   handle before creating or truncating a file. saves.c handles replacement
   and recovery of saved games. Shutdown waits here for pending writes. */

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

#include "host_faults.h" /* port_host_fault_stack */
#include "game_waits.h"
#include "host_paths.h"
#include "runtime.h"
#include "monotonic.h"
#include "save_files.h"

/* null in a test's program without map_packs.c */
#pragma weak port_map_pack_start

/* A save creates its folder and writes several files on a worker thread.
   Wait through short gaps between writes. Stop admitting new writers
   after a second and bound the whole wait in case the disk stalls. */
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

/* the bytes of an unbuffered file that wait in the PC's memory for the disk
   (port_behind_add): with so many a flush begins. */
#define PORT_BEHIND_LEAST (4u << 20)
/* The write that begins it waits so long for its end: what the game reads
   beside a flush moves a hard disk's head there and back, and the whole copy
   takes longer. A disk that needed longer than that is not waited for at its
   next flushes. */
#define PORT_FLUSH_WAIT_MS 150
#define PORT_FLUSH_NO_WAIT 4
/* With so many a write waits a moment, so that the disk can keep up, */
#define PORT_BEHIND_MANY (16u << 20)
#define PORT_BEHIND_WAIT_MS 50
/* and with so many until the flush is done */
#define PORT_BEHIND_MOST (32u << 20)
/* So often such a write looks whether the game stands and waits */
#define PORT_FLUSH_LOOK_MS 2

/* what a file is to somebody who waits for it */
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

/* before a write or a flush. A map is written only as a copy */
static void port_file_write_begin(const struct port_file *file)
{
	port_work_begin(file->work == PORT_WORK_LEVEL ? PORT_WORK_COPY : file->work);
}

void port_file_close(void *object)
{
	struct port_file *file = (struct port_file *)object;
	port_file_write_begin(file);
	if (file->beside >= 0 && file->beside != file->descriptor)
		close(file->beside);
	if (file->descriptor >= 0)
	{
		int e = file->gathered && !file->failed ? port_save_gathered_out(file) : 0;
		if (!e && file->is_save_write && !file->failed)
			e = port_file_flush(file->descriptor);
		if ((e || file->failed) && file->save_target && !file->side_target &&
			(file->before == PORT_WAS_NOTHING || file->before == PORT_WAS_ABSENT))
			(void)!ftruncate(file->descriptor, 0);
		/* a disk on a network may say only now that a write failed */
		if (close(file->descriptor) != 0 && !e)
			e = errno;
		if (file->side_target)
			e = port_side_finish(file, e);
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
	free(file->gathered);
	free(file->save_target);
	free(file->delete_path);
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

/* ---- a map's copy goes to the disk beside the game ----

   A file the game opens unbuffered goes to the console's disk as it is
   written, so the flush at its end has nothing left to do. These are the
   copies of the maps, some hundred MB each. Kept in the PC's memory, a whole
   one would go to the disk in that one flush, seconds on a slow disk, and the
   game's one thread for files would read nothing in that time: the menus'
   letters, textures and sounds would come late.

   So such a file is flushed on the way, by a thread of the port's own. An idle
   disk is soon done, and the game's thread waits for that. One that another
   program keeps busy may take seconds, and there the game's thread goes on
   reading. What is written while a flush runs is the next one's. Where the
   disk falls behind, each write waits a moment, and only a file far ahead of
   it waits for the flush's end.

   None of these waits is worth one of the game's. It may ask for a checkpoint
   or a texture meanwhile and stand still until the one thread for files has
   read it. So the write goes on without the flush, which runs to its end
   beside it, and the next write waits again. */

static pthread_mutex_t port_flusher_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_flusher_asked = PTHREAD_COND_INITIALIZER, port_flusher_done = PTHREAD_COND_INITIALIZER;
static struct port_file *port_flusher_file; /* the file it flushes, held by its handle, or NULL */
static HANDLE port_flusher_handle;
static int port_flusher_discard; /* a write of this copy already failed */
static int port_flusher_state; /* 0 not begun, 1 runs, -1 the host gave no thread */

/* a flush of an unbuffered file failed. The game does not ask how a flush
   went. On the console the write of the lost piece would have failed; here the
   next write does (port_WriteFile), so the game copies the map again. */
static void port_flush_failed(struct port_file *file, int e, int beside)
{
	pthread_mutex_lock(&port_flusher_lock);
	if (!beside || !port_flusher_discard)
		file->owed = e;
	pthread_mutex_unlock(&port_flusher_lock);
	port_drive_fault(file->drive, e, PORT_DRIVE_WRITE);
}

static void *port_flusher(void *unused)
{
	(void)unused;
	port_host_fault_stack();
	pthread_mutex_lock(&port_flusher_lock);
	for (;;)
	{
		struct port_file *file;
		HANDLE handle;
		int e;
		while (!port_flusher_file)
			pthread_cond_wait(&port_flusher_asked, &port_flusher_lock);
		file = port_flusher_file;
		handle = port_flusher_handle;
		pthread_mutex_unlock(&port_flusher_lock);
		e = port_file_flush(file->beside);
		if (e)
			port_flush_failed(file, e, 1);
		/* first, so that a file closed after the wait for this is closed at
		   once: Windows deletes no open one */
		port_handle_drop(handle);
		pthread_mutex_lock(&port_flusher_lock);
		port_flusher_file = NULL;
		pthread_cond_broadcast(&port_flusher_done);
	}
	return NULL;
}

/* under the lock: whether the thread is there; the first call begins it */
static int port_flusher_runs(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	if (port_flusher_state)
		return port_flusher_state > 0;
	port_flusher_state = -1;
	if (pthread_attr_init(&attributes) != 0)
		return 0;
	if (pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
		pthread_create(&thread, &attributes, port_flusher, NULL) == 0)
		port_flusher_state = 1;
	pthread_attr_destroy(&attributes);
	return port_flusher_state > 0;
}

/* under the lock: waits until the thread is done with FILE, however long it
   takes */
static void port_flusher_finish(struct port_file *file)
{
	while (port_flusher_file == file)
		pthread_cond_wait(&port_flusher_done, &port_flusher_lock);
}

/* under the lock: waits for the same MS milliseconds at most (0: any time),
   and not while the game waits. 1 where it left because of the game */
static int port_flusher_wait(struct port_file *file, int ms)
{
	const int64_t end = port_monotonic_ms() + ms;
	while (port_flusher_file == file && (!ms || port_monotonic_ms() < end))
	{
		const struct timespec look = port_monotonic_deadline(PORT_FLUSH_LOOK_MS);
		if (port_game_waits_long())
			return 1;
		pthread_cond_clockwait(&port_flusher_done, &port_flusher_lock, CLOCK_MONOTONIC, &look);
	}
	return 0;
}

/* SIZE more bytes were written to an unbuffered file, which its caller holds
   by HANDLE */
static void port_behind_add(HANDLE handle, struct port_file *file, DWORD size)
{
	int here = 0;
	pthread_mutex_lock(&port_flusher_lock);
	file->behind += size;
	if (file->behind >= PORT_BEHIND_MANY)
		port_flusher_wait(file, file->behind >= PORT_BEHIND_MOST ? 0 : PORT_BEHIND_WAIT_MS);
	if (file->behind >= PORT_BEHIND_LEAST && !port_flusher_file && file->beside >= 0 && port_flusher_runs() &&
		port_file_hold(handle))
	{
		file->behind = 0;
		port_flusher_file = file;
		port_flusher_handle = handle;
		port_flusher_discard = 0;
		pthread_cond_signal(&port_flusher_asked);
		if (file->no_wait)
			file->no_wait--;
		/* (a wait given up for the game says nothing of the disk) */
		else if (!port_flusher_wait(file, PORT_FLUSH_WAIT_MS) && port_flusher_file == file)
			file->no_wait = PORT_FLUSH_NO_WAIT;
	}
	else if (file->behind >= PORT_BEHIND_MANY && port_flusher_file != file)
	{
		/* no thread, or it has another file */
		file->behind = 0;
		here = 1;
	}
	pthread_mutex_unlock(&port_flusher_lock);
	if (here)
	{
		const int e = port_file_flush(file->descriptor);
		if (e)
			port_flush_failed(file, e, 0);
	}
}

/* ---- the length of a map's copy ----

   Before its first picture the game gives the six files for its copies of
   the maps their whole length, 1.5 GB together, and later fills each only
   as far as its map needs. Most disks keep no bytes for what was never
   written. Two kinds do:

   - a memory stick's file system (FAT): the whole length goes to it as
     zeros, and the game stands still before a black picture for as long as
     a slow stick needs for that;
   - Windows' own gives a file the room of its length at once. With less
     free than all six may take, the last ones get no file, and the game
     calls the disc dirty.

   There the file stays as long as what was written to it, and the runtime
   keeps the length that the game gave it: as its size, and as zeros for a
   read behind its end. */

/* longer than a cluster of any stick, which is given to a file whole */
#define PORT_ROOM_TRIAL 0x100000

/* whether the file should not have a longer length on its disk. On Linux
   tried on the file, which has its old length again afterwards */
static int port_length_costs(int descriptor, off_t size)
{
#ifdef _WIN32
	(void)size;
	return port_host_disk_fills_room(descriptor) || !port_copies_fit();
#else
	struct stat before, after;
	int fills;
	if (fstat(descriptor, &before) != 0)
		return 0;
	if (ftruncate(descriptor, size + PORT_ROOM_TRIAL) != 0)
		return errno == ENOSPC; /* a length alone never needs room elsewhere */
	fills = fstat(descriptor, &after) == 0 && (int64_t)(after.st_blocks - before.st_blocks) * 512 >= PORT_ROOM_TRIAL / 2;
	return ftruncate(descriptor, size) == 0 && fills;
#endif
}

/* the length of a map's copy that an earlier start left shorter: the game
   would take it for a wrong file, and empty it and delete every copy after
   it. One that is shorter than its own header says was cut short by something
   else: that one the game is to make anew */
static void port_copy_promise(struct port_file *file)
{
	int32_t header[3]; /* s_cache_header (map_tags_and_load_progress.h): its mark, its version, its map's size */
	struct stat status;
	if (fstat(file->descriptor, &status) == 0 && status.st_size < file->copy_length &&
		pread(file->descriptor, header, sizeof(header), 0) == (ssize_t)sizeof(header) &&
		(header[0] != 0x68656164 || header[2] <= status.st_size))
		file->promised = file->copy_length;
}

/* zeros for a read that goes on behind the file's end: how many */
static DWORD port_promised_read(struct port_file *file, char *buffer, DWORD size)
{
	const off_t position = lseek(file->descriptor, 0, SEEK_CUR);
	if (position < 0 || position >= file->promised)
		return 0;
	if ((off_t)size > file->promised - position)
		size = (DWORD)(file->promised - position);
	if (lseek(file->descriptor, size, SEEK_CUR) < 0)
		return 0;
	memset(buffer, 0, size);
	return size;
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

/* Recovery may redirect a read to a completed side file. For a write,
   try a new side file before falling back to the requested path. */
static int port_open_descriptor(struct port_file *file, const char *host_path, int open_flags)
{
	char newest[PORT_SAVE_PATH_SIZE];
	struct stat status;
	int descriptor;
	/* the game's lists on z: and n: (the players it met, what it downloaded)
	   may stay open until the program ends: no end waits for those */
	const int write_only = (open_flags & (O_RDONLY | O_WRONLY | O_RDWR)) == O_WRONLY;
	if (write_only && file->drive != 'z' && file->drive != 'n')
	{
		port_writing_begin(1);
		file->write_counted = 1;
	}
	newest[0] = 0;
	descriptor = port_file_of_save(host_path) ? port_save_open(file, host_path, open_flags, write_only, newest) : -1;
	if (descriptor < 0)
	{
		const int read_only = newest[0] && (open_flags & (O_RDONLY | O_WRONLY | O_RDWR | O_TRUNC)) == O_RDONLY;
		descriptor = open(read_only ? newest : host_path, open_flags | O_CLOEXEC, 0666);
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
#ifdef _WIN32
		/* Windows does one call at a time on an opened file: the write
		   would wait for the flush. So the flushes have an opening of
		   their own, and are the writes' again where there is none */
		file->beside = open(host_path, O_RDWR | O_CLOEXEC);
#else
		file->beside = descriptor;
#endif
	if (file->copy_length && (open_flags & O_RDWR))
		port_copy_promise(file);
	if (file->save_target && !file->side_target && file->before != PORT_WAS_ABSENT &&
		!(open_flags & O_TRUNC))
		port_save_gather(file, newest);
	return 0;
}

PORT_EXPORT(CreateFileA, "_CreateFileA@28");
HANDLE WINAPI port_CreateFileA(const char *path, DWORD access, DWORD share_mode, void *security,
	DWORD creation_disposition, DWORD flags, HANDLE template_file)
{
	char host_path[PORT_PATH_SIZE];
	int open_flags;
	long start;
	DWORD error;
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
	open_flags = port_open_flags(access, creation_disposition);
	if (open_flags < 0)
		return INVALID_HANDLE_VALUE;
	/* the handle and the memory first, the host's file last: a call that
	   finds no room for them must not have made a file, or emptied one */
	file = (struct port_file *)calloc(1, sizeof(*file));
	if (file)
	{
		file->descriptor = file->beside = -1;
		file->drive = port_path_drive(path);
		file->unbuffered = (flags & FILE_FLAG_NO_BUFFERING) != 0;
		file->copy_length = file->unbuffered ? (off_t)port_copy_length(path) : 0;
		file->work = port_file_work_of(file, path);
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
	if (port_open_descriptor(file, host_path, open_flags) != 0)
	{
		if (errno != EISDIR)
			port_drive_fault(file->drive, errno, open_flags & (O_WRONLY | O_RDWR) ? PORT_DRIVE_WRITE : PORT_DRIVE_READ);
		error = errno == EEXIST ? PORT_ERROR_ALREADY_EXISTS : port_error_from_errno(errno, port_parent_exists(host_path));
		port_handle_close(handle);
		port_set_error(error);
		return INVALID_HANDLE_VALUE;
	}
	/* the game reads a map pack's patch.lvl once, from where it opens to its known length (level_load_map_patch) */
	start = port_map_pack_start ? port_map_pack_start(path) : 0;
	if (start)
		lseek(file->descriptor, start, SEEK_SET);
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
	port_work_begin(file->work);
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
		{
			if (file->promised)
				total += port_promised_read(file, (char *)buffer + total, size - total);
			break; /* the end of the file: a short count, and success */
		}
		total += (DWORD)n;
	}
	port_work_end();
	port_handle_drop(handle);
	if (bytes_read)
		*bytes_read = total;
	return result;
}

/* a write failed, with errno's reason: the player is told, and so is the game */
static BOOL port_write_fails(struct port_file *file)
{
	if (file->unbuffered)
	{
		/* The game abandons this copy. Its flush may still be running
		   when the next copy starts in the same slot. */
		pthread_mutex_lock(&port_flusher_lock);
		file->owed = 0;
		if (port_flusher_file == file)
			port_flusher_discard = 1;
		pthread_mutex_unlock(&port_flusher_lock);
	}
	port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
	port_set_error(port_error_from_errno(errno, 1));
	return FALSE;
}

/* a flush of the file that failed since its last write is this write's
   failure (port_flush_failed, which has told the player) */
static BOOL port_write_owes_nothing(struct port_file *file)
{
	int owed;
	pthread_mutex_lock(&port_flusher_lock);
	owed = file->owed;
	file->owed = 0;
	pthread_mutex_unlock(&port_flusher_lock);
	if (owed)
		port_set_error(port_error_from_errno(owed, 1));
	return !owed;
}

/* SIZE bytes to the host's file. *TOTAL: how many it took */
static BOOL port_write_host(struct port_file *file, const char *buffer, DWORD size, DWORD *total)
{
	while (*total < size)
	{
		const ssize_t n = write(file->descriptor, buffer + *total, size - *total);
		if (n > 0)
			*total += (DWORD)n;
		else
		{
			if (!n)
				errno = EIO;
			if (errno == EINTR || (errno == ENOSPC && port_save_release_room(file)))
				continue;
			__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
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
	(void)overlapped;
	if (bytes_written)
		*bytes_written = 0;
	if (!file)
		return FALSE;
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
		else if (done < 0)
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
		if (errno != EINTR && (errno != ENOSPC || !port_save_release_room(file)))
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
	struct stat status;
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
	file->promised = 0;
	if (file->copy_length && position == file->copy_length && fstat(file->descriptor, &status) == 0 && status.st_size < position &&
		port_length_costs(file->descriptor, status.st_size))
	{
		file->promised = position;
		port_position_drop(handle, file);
		return TRUE;
	}
	if ((file->gathered && port_save_gathered_out(file) != 0) || position < 0 || ftruncate(file->descriptor, position) != 0 ||
		((file->save_target || position <= PORT_FILE_ROOM_AT_ONCE) && port_file_reserve(file, position) != 0))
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

/* the game flushes a saved file after writing it (async_file_tasks.cpp) */
PORT_EXPORT(FlushFileBuffers, "_FlushFileBuffers@4");
void WINAPI port_FlushFileBuffers(HANDLE handle)
{
	struct port_file *file = port_file_hold(handle);
	if (file)
	{
		int e;
		port_file_write_begin(file);
		if (file->unbuffered)
		{
			pthread_mutex_lock(&port_flusher_lock);
			file->behind = 0;
			pthread_mutex_unlock(&port_flusher_lock);
		}
		/* A disk may report a write error only once. A later successful
		   close must not put that save in place. */
		e = port_file_flush(file->descriptor);
		if (file->unbuffered)
		{
			/* After a map's copy the game writes the header that calls it
			   whole: by then all of it has to be on the disk, or the
			   header's write has to fail. This flush was for all of it, but
			   an error may have gone to the one that ran beside it. */
			pthread_mutex_lock(&port_flusher_lock);
			port_flusher_finish(file);
			pthread_mutex_unlock(&port_flusher_lock);
		}
		if (e)
		{
			__atomic_store_n(&file->failed, 1, __ATOMIC_RELAXED);
			if (file->unbuffered)
				port_flush_failed(file, e, 0);
			else
				port_drive_fault(file->drive, e, PORT_DRIVE_WRITE);
		}
		port_work_end();
		port_handle_drop(handle);
	}
}

/* ---- names ---- */

PORT_EXPORT(DeleteFileA, "_DeleteFileA@4");
BOOL WINAPI port_DeleteFileA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	port_save_remove_waiting(host_path);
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

/* where the name in a console path begins: past the drive, and past the last
   separator of either kind, as port_host_path takes both */
static const char *port_find_name(const char *console_pattern)
{
	const char *name = console_pattern[0] && console_pattern[1] == ':' ? console_pattern + 2 : console_pattern;
	const char *letter;
	for (letter = name; *letter; letter++)
		if (*letter == '\\' || *letter == '/')
			name = letter + 1;
	return name;
}

/* a search of a folder for a pattern, with its first name; NULL (last
   error set) when the folder is missing or nothing matches. Shared with the
   saved-game search (save_folders.c). */
void *port_find_open(const char *console_pattern, WIN32_FIND_DATA *data)
{
	char console_folder[PORT_PATH_SIZE];
	const char *name;
	struct port_find *find;
	size_t folder_length;
	if (!console_pattern)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	name = port_find_name(console_pattern);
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
