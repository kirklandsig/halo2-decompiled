/* port/runtime/map_copies.c: the game's copies of the player's maps.

   The game plays no map from its disc. It copies each to the console's hard
   disk first, into six files on z: and n:, and reads it there; on a PC these
   are files in the drives' folders. files.c opens, reads and writes them as
   any other. This file has what is different about them:

   - as the game starts: which of the copies it may find;
   - their length, 1.5 GB in all, which some disks would write out as zeros;
   - their way to the disk, a flush at a time beside the game.

   Start at port_copies_start for the startup checks. For file lengths,
   see port_copy_promise when the game opens a copy and
   port_copy_length_promised when it sets the length. For writes, start
   at port_behind_add. port_behind_flush handles the game's own flush. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "game_waits.h"
#include "host_faults.h" /* port_host_fault_stack */
#include "host_paths.h"
#include "host_settings.h"
#include "runtime.h"
#include "monotonic.h"
#include "save_files.h"
#include "map_copies.h"
#include "lost_files.h"

const struct port_map_copy port_map_copies[PORT_MAP_COPIES] = {
	{'z', "cache000.map", 0xb400000ul},
	{'z', "cache001.map", 0x20800000ul},
	{'n', "cache002.map", 0x5000000ul},
	{'n', "cache003.map", 0x5000000ul},
	{'n', "cache004.map", 0x11800000ul},
	{'n', "cache005.map", 0x11800000ul}
};

unsigned long port_copy_length(const char *path)
{
	const char drive = port_path_drive(path);
	size_t i;
	if (!path || path[0] == 0 || path[1] != ':' || path[2] != '\\')
		return 0;
	for (i = 0; i < PORT_MAP_COPIES; i++)
		if (port_map_copies[i].drive == drive && strcasecmp(path + 3, port_map_copies[i].name) == 0)
			return port_map_copies[i].length;
	return 0;
}

/* ---- as the game starts ---- */

#define PORT_MENU_COPY "n:\\cache002.map"

/* the game's header of a map, at the start of a copy: written last, so one of
   zeros is no copy to the game (cache_files_open_slots,
   src/maps/cache_file_reads.cpp) */
#define PORT_COPY_HEADER 0x800
/* what a copy's header has of its own beside the map's: the map's path, and
   when the game made the copy (s_copy_header_view, include/maps/cache_copy_globals.h) */
#define PORT_COPY_PATH 0x20
#define PORT_COPY_PATH_SIZE 0x100
#define PORT_COPY_USED 0x14c
#define PORT_COPY_USED_SIZE 8

/* Tries to invalidate a copy by clearing its header without changing its length.
   At the first size mismatch the game tries to delete all later slots too.
   Truncates a file too short for a header and tries removal if the operation fails. */
static void port_copy_empty(const char *host_path)
{
	static const char none[PORT_COPY_HEADER];
	struct stat status;
	int file, done;
	if (stat(host_path, &status) != 0)
		return;
	file = port_open_own(host_path, O_WRONLY | O_CLOEXEC);
	done = file >= 0 && (status.st_size < PORT_COPY_HEADER ? ftruncate(file, 0) == 0 :
		write(file, none, sizeof(none)) == (ssize_t)sizeof(none));
	if (file >= 0)
		close(file);
	if (!done)
		unlink(host_path); /* one that may not be written to */
}

/* The map header starts with the four bytes of "head" in little-endian order. */
static int port_copy_has_signature(const void *header)
{
	static const char signature[] = "daeh";
	return memcmp(header, signature, sizeof(signature) - 1) == 0;
}

/* Resolves a map or copy's console path into host_path and reads its
   header into header. Returns 1 only if the full header is read and
   begins with "daeh". Otherwise returns 0. */
static int port_copy_header(const char *path, char *host_path, char *header)
{
	struct port_disc_file file;
	int good;
	if (port_host_path(path, host_path, PORT_PATH_SIZE) != 0 || port_disc_open(host_path, &file) != 0)
		return 0;
	good = port_disc_read(&file, 0, header, PORT_COPY_HEADER) == PORT_COPY_HEADER && port_copy_has_signature(header);
	port_disc_close(&file);
	return good;
}

/* Tries to invalidate copies whose headers differ from their source maps' headers
   apart from the path and copy time. Keeps the copy if either header
   cannot be read in full or lacks the "daeh" signature.
   The game identifies a cached map by its path alone (cache_file_find).
   A player can replace a map at the same path with one in another language. */
static void port_copies_compare(void)
{
	static char copy[PORT_COPY_HEADER], map[PORT_COPY_HEADER];
	char host_path[PORT_PATH_SIZE], map_path[PORT_PATH_SIZE], path[PORT_COPY_PATH_SIZE];
	size_t i;
	for (i = 0; i < PORT_MAP_COPIES; i++)
	{
		snprintf(path, sizeof(path), "%c:\\%s", port_map_copies[i].drive, port_map_copies[i].name);
		if (!port_copy_header(path, host_path, copy))
			continue;
		memcpy(path, copy + PORT_COPY_PATH, sizeof(path));
		path[sizeof(path) - 1] = 0;
		if (!port_copy_header(path, map_path, map))
			continue;
		/* Ignore the two fields the game fills in when it copies a map. */
		memcpy(map + PORT_COPY_PATH, copy + PORT_COPY_PATH, PORT_COPY_PATH_SIZE);
		memcpy(map + PORT_COPY_USED, copy + PORT_COPY_USED, PORT_COPY_USED_SIZE);
		if (memcmp(copy, map, sizeof(map)) != 0)
			port_copy_empty(host_path);
	}
}

/* Normally discards the menu copy at startup to match the console's opening.
   Without a copy, map_copy_request_by_mode in src/maps/loading.cpp tries to play the intro
   if it is pending. The game waits for the copy and the film before loading the menu map.
   Three seconds of black, the fade and the music follow the film. With a copy, the menu's map
   already runs when main_play_intro_movie in src/main/main_requests.cpp tries the pending intro.
   The black and the fade can be over before the film is. The title and the music still wait for its end.

   Level copies stay so the game need not copy them again before the player can skip an opening
   scene. A nonempty HALO2_PORT_KEEP_COPIES value other than "0" skips the menu reset for repeated tests.
   The header comparison still applies. */
static void port_menu_copy_empty(void)
{
	const char *keep = port_setting("HALO2_PORT_KEEP_COPIES");
	char host_path[PORT_PATH_SIZE];
	if ((!keep || strcmp(keep, "0") == 0) && port_host_path(PORT_MENU_COPY, host_path, sizeof(host_path)) == 0)
		port_copy_empty(host_path);
}

void port_copies_start(void)
{
	port_menu_copy_empty();
	port_copies_compare();
}

/* ---- their length ----

   Before its first picture the game gives the six files for its copies of
   the maps their whole length, 1.5 GB together, and later fills each only
   as far as its map needs. A file system may leave unwritten space free,
   reserve it at once or write it out as zeros. Writing zeros on a slow
   memory stick can hold up the game before its first picture. If a slot
   cannot be resized, the game closes it. A failed map copy can make the
   game call the disc dirty.

   On SetEndOfFile the runtime defers allocation only when a short copy
   is extended to its expected length and port_length_costs says that
   extension is costly. Reopening a short copy needs no such test.
   On Windows this means FAT or too little space for all six copies. Elsewhere
   the runtime tries a small extension first. When allocation is deferred,
   reads between the actual and reported lengths return zeros. */

/* Try a large extension since the disk gives space in whole clusters. */
#define PORT_ROOM_TRIAL 0x100000

/* Returns 1 if the runtime should keep the copy's extra length in memory
   to save disk space. */
#ifdef _WIN32
/* Asks the file system, and whether the disk has space for all the copies. */
static int port_length_costs(int descriptor, off_t size)
{
	(void)size;
	return port_host_disk_fills_room(descriptor) || !port_copies_fit();
}
#else
/* Tries to extend the file. The length costs if the disk is full, or if the
   extension uses at least half its length in disk space and the original
   file size is restored. */
static int port_length_costs(int descriptor, off_t size)
{
	enum { BYTES_PER_STAT_BLOCK = 512 };
	struct stat before, after;
	int fills;
	if (fstat(descriptor, &before) != 0)
		return 0;
	if (ftruncate(descriptor, size + PORT_ROOM_TRIAL) != 0)
		return errno == ENOSPC;
	fills = fstat(descriptor, &after) == 0 &&
		(int64_t)(after.st_blocks - before.st_blocks) * BYTES_PER_STAT_BLOCK >= PORT_ROOM_TRIAL / 2;
	return ftruncate(descriptor, size) == 0 && fills;
}
#endif

/* Records the expected length of a short map copy from an earlier run.
   Otherwise the game tries to resize the file and write a fresh header.
   Before the first resize it tries to delete every copy after this one.

   Leave the actual length visible if the first three header words cannot
   be read or if a recognized header says the map exceeds the file's size.
   The game must make an incomplete copy again. */
void port_copy_promise(struct port_file *file)
{
	int32_t header[3]; /* s_cache_header (map_tags_and_load_progress.h): its mark, its version, its map's size */
	struct stat status;
	if (fstat(file->descriptor, &status) == 0 && status.st_size < file->copy_length &&
		pread(file->descriptor, header, sizeof(header), 0) == (ssize_t)sizeof(header) &&
		(!port_copy_has_signature(header) || header[2] <= status.st_size))
		file->promised = file->copy_length;
}

int port_copy_length_promised(struct port_file *file, off_t length)
{
	struct stat status;
	file->promised = 0;
	if (file->copy_length && length == file->copy_length && fstat(file->descriptor, &status) == 0 &&
		status.st_size < length && port_length_costs(file->descriptor, status.st_size))
		file->promised = length;
	return file->promised != 0;
}

/* Fills a read past the file's end with zeros up to its promised length and returns the number of bytes filled. */
DWORD port_promised_read(struct port_file *file, char *buffer, DWORD size)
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

/* ---- background flushes ----

   On the console, unbuffered writes reach the disk as the game copies a map.
   On a PC the final flush alone could take seconds. The game's only file
   thread would be unable to read textures, sounds or checkpoints meanwhile.

   A background thread normally flushes the copy in batches. Bytes written
   during a flush count toward the next batch. If no background flush is
   available, the writer flushes the file itself at PORT_BEHIND_MANY.

   If the game itself is waiting, let the file thread resume work while the
   background flush finishes. The game's final flush waits for completion. */

/* Minimum bytes per batch for a background flush request. */
#define PORT_BEHIND_LEAST (4u << 20)
/* Give a new flush time to finish before reads move the disk head away.
   After a timeout, skip this wait for the file's next four background flushes. */
#define PORT_FLUSH_WAIT_MS 150
#define PORT_FLUSH_NO_WAIT 4
/* At this many bytes behind, wait briefly for a flush already in progress. */
#define PORT_BEHIND_MANY (16u << 20)
#define PORT_BEHIND_WAIT_MS 50
/* At this many, wait without a time limit unless the game needs the file thread. */
#define PORT_BEHIND_MOST (32u << 20)
/* How often to check whether the game is waiting. */
#define PORT_FLUSH_LOOK_MS 2

static pthread_mutex_t port_flusher_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_flusher_asked = PTHREAD_COND_INITIALIZER, port_flusher_done = PTHREAD_COND_INITIALIZER;
static struct port_file *port_flusher_file; /* the file it flushes, held by its handle, or NULL */
static HANDLE port_flusher_handle;
static int port_flusher_discard; /* its failure is not the next copy's: a write of this one failed before, or the file has a new opening */
static int port_flusher_closes = -1; /* the old opening that the thread still flushes and then closes, once port_behind_move has given the file another one; -1: none */
static int port_flusher_state; /* 0 not begun, 1 runs, -1 the host gave no thread */

/* Reports a failed flush to port_drive_fault and saves the error for the
   next write. The error of a background flush is not saved while
   port_flusher_discard is set: a write of the same copy has failed already, or
   the file has a new opening.

   The game ignores the result of a flush. On the console the write of the
   lost piece fails. Here port_WriteFile fails the next write so the game
   requests another copy unless it has reached its failure limit. */
static void port_flush_failed(struct port_file *file, int e, int background_flush)
{
	pthread_mutex_lock(&port_flusher_lock);
	if (!background_flush || !port_flusher_discard)
	{
		file->owed = e;
		port_file_flush_failed(file, e);
	}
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
		int e, beside;
		while (!port_flusher_file)
			pthread_cond_wait(&port_flusher_asked, &port_flusher_lock);
		file = port_flusher_file;
		handle = port_flusher_handle;
		beside = file->beside;
		pthread_mutex_unlock(&port_flusher_lock);
		e = port_file_flush(beside);
		if (e)
			port_flush_failed(file, e, 1);
		/* The handle is dropped before port_flusher_done is signaled. The game may close the file right after its wait
		   for this flush. With the handle still held the host's file would stay open, which can delay deletion on
		   Windows. */
		port_handle_drop(handle);
		pthread_mutex_lock(&port_flusher_lock);
		if (port_flusher_closes >= 0)
			close(port_flusher_closes);
		port_flusher_closes = -1;
		port_flusher_file = NULL;
		pthread_cond_broadcast(&port_flusher_done);
	}
	return NULL;
}

#ifdef _WIN32
/* Opens the file again for the flushes beside the game. Windows handles one call at a time on an open file, so a write
   would otherwise wait for the flush. If this open fails, the writer flushes the file itself when enough bytes have come
   together (port_behind_add). */
int port_behind_open(const char *host_path, int descriptor)
{
	(void)descriptor;
	return open(host_path, O_RDWR | O_CLOEXEC);
}
#else
/* On other systems the file's own descriptor will do. */
int port_behind_open(const char *host_path, int descriptor)
{
	(void)host_path;
	return descriptor;
}
#endif

/* Returns 1 if the background flush thread is running.
   The first call tries to start it. Later calls do not retry a failed start.
   The caller holds port_flusher_lock. */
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

/* Waits without a time limit for the background flush of FILE to finish.
   The caller holds port_flusher_lock. */
static void port_flusher_finish(struct port_file *file)
{
	while (port_flusher_file == file)
		pthread_cond_wait(&port_flusher_done, &port_flusher_lock);
}

/* Waits for this file's background flush with port_flusher_lock held.
   The deadline is ms milliseconds away, with zero meaning no deadline.
   Returns 1 if the game thread has been polling long enough, 0 on completion or timeout. */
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

/* Counts bytes written to an unbuffered file and requests a flush when enough have accumulated. */
void port_behind_add(HANDLE handle, struct port_file *file, DWORD size)
{
	int flush_in_caller = 0;
	pthread_mutex_lock(&port_flusher_lock);
	file->behind += size;
	if (file->behind >= PORT_BEHIND_MANY)
		port_flusher_wait(file, file->behind >= PORT_BEHIND_MOST ? 0 : PORT_BEHIND_WAIT_MS);
	if (file->behind >= PORT_BEHIND_LEAST && !port_flusher_file && file->beside >= 0 && port_flusher_runs() &&
		port_handle_hold(handle, PORT_HANDLE_FILE))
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
		/* no background flush available for this file */
		file->behind = 0;
		flush_in_caller = 1;
	}
	pthread_mutex_unlock(&port_flusher_lock);
	if (flush_in_caller)
	{
		const int e = port_file_flush(file->descriptor);
		if (e)
			port_flush_failed(file, e, 0);
	}
}

/* Gives the file its new opening and closes the old one, or leaves that to the thread that still flushes it. */
void port_behind_move(struct port_file *file, int descriptor)
{
	const int before = file->descriptor, beside = file->beside;
	int flusher_closes_beside;
	pthread_mutex_lock(&port_flusher_lock);
	/* A flush of the old opening may take long, so its thread closes that one. A failure still goes to
	   port_drive_fault but does not count against the new opening (port_flush_failed). */
	flusher_closes_beside = port_flusher_file == file && port_flusher_closes < 0;
	if (flusher_closes_beside)
	{
		port_flusher_closes = beside;
		port_flusher_discard = 1;
	}
	file->descriptor = descriptor;
	if (beside >= 0)
		file->beside = port_behind_open(file->lasting_path, descriptor);
	file->behind = 0;
	file->owed = 0;
	pthread_mutex_unlock(&port_flusher_lock);
	if (beside >= 0 && beside != before && !flusher_closes_beside)
		close(beside);
	if (beside != before || !flusher_closes_beside)
		close(before);
}

int port_behind_flush(struct port_file *file)
{
	int e;
	pthread_mutex_lock(&port_flusher_lock);
	file->behind = 0;
	pthread_mutex_unlock(&port_flusher_lock);
	e = port_file_flush(file->descriptor);
	/* The background flush may be the only one to report a write error.
	   Wait for it so that either flush can prevent the next write from
	   marking the copy complete in its header. */
	pthread_mutex_lock(&port_flusher_lock);
	port_flusher_finish(file);
	if (e)
		file->owed = e;
	pthread_mutex_unlock(&port_flusher_lock);
	return e;
}

void port_behind_abandon(struct port_file *file)
{
	pthread_mutex_lock(&port_flusher_lock);
	file->owed = 0;
	if (port_flusher_file == file)
		port_flusher_discard = 1;
	pthread_mutex_unlock(&port_flusher_lock);
}

int port_behind_owed(struct port_file *file)
{
	int owed;
	pthread_mutex_lock(&port_flusher_lock);
	owed = file->owed;
	file->owed = 0;
	pthread_mutex_unlock(&port_flusher_lock);
	return owed;
}
