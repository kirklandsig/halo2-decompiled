/* port/runtime/map_copies.c: the game's copies of the player's maps.

   The game plays no map from its disc. It copies each to the console's hard
   disk first, into six files on z: and n:, and reads it there; on a PC these
   are files in the drives' folders. files.c opens, reads and writes them as
   any other. This file has what is different about them:

   - as the game starts: which of the copies it may find;
   - one that another program holds just then;
   - their length, 1.5 GB in all, which some disks would write out as zeros;
   - their way to the disk, a flush at a time beside the game. */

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
   src/cache_file_reads.cpp) */
#define PORT_COPY_HEADER 0x800
/* what a copy's header has of its own beside the map's: the map's path, and
   when the copy was last used (s_copy_header_view, include/cache_copy_globals.h) */
#define PORT_COPY_PATH 0x20
#define PORT_COPY_PATH_SIZE 0x100
#define PORT_COPY_USED 0x14c
#define PORT_COPY_USED_SIZE 8

/* no copy any more, to the game: its header goes and its length stays. With
   another length the game takes all copies after it for wrong ones too, and
   deletes them */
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

/* the header of a map or of a copy, by its console path: 1, or 0 where there
   is none to read */
static int port_copy_header(const char *path, char *host_path, char *header)
{
	int file, good;
	if (port_host_path(path, host_path, PORT_PATH_SIZE) != 0 || (file = open(host_path, O_RDONLY | O_CLOEXEC)) < 0)
		return 0;
	good = read(file, header, PORT_COPY_HEADER) == PORT_COPY_HEADER && memcmp(header, "daeh", 4) == 0;
	close(file);
	return good;
}

/* The game knows a kept copy by its map's path alone: a console's disc is
   always the same one. A PC's player may put other files in its place,
   another language's or mended ones, and a copy of the old ones would then be
   played with the new ones. So a copy whose header is not that of the
   player's own map is none any more. Where that map cannot be read now, the
   copy stays. */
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
		memcpy(map + PORT_COPY_PATH, copy + PORT_COPY_PATH, PORT_COPY_PATH_SIZE);
		memcpy(map + PORT_COPY_USED, copy + PORT_COPY_USED, PORT_COPY_USED_SIZE);
		if (memcmp(copy, map, sizeof(map)) != 0)
			port_copy_empty(host_path);
	}
}

/* Every start begins without a copy of the menu's map.

   The game shows the opening film in one of two places. Where the menu's
   map has no copy yet, the film plays while the map is copied, and the map
   is opened when the copy is there and the film is over (map_request_and_wait,
   src/loading.cpp): the three seconds the game keeps the menu black, its
   fade and the start of its music all come after the film. Where a copy is
   there, the map is opened first and the film in front of it
   (main_play_intro_movie, src/main_requests.cpp): the menu fades in and
   its music plays unseen behind the film. A console shows the first of
   these at every start, so its second utility drive, where this copy is,
   has none by then.

   The levels' copies stay: whether a console's start finds them is not
   known, and without them each start would copy them again, and the opening
   scene of a level could not be skipped until the next level is copied.
   HALO2_PORT_KEEP_COPIES keeps the menu's too, for test runs that start the
   game many times. */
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

/* ---- one that another program holds ---- */

#ifdef _WIN32
/* The game opens each copy once, as it starts, and without it calls the disc
   dirty. A program that copies the folder, or keeps it the same on two PCs, may
   allow no writer beside it for as long as it reads the file, so its end is
   waited for. All six copies share the one wait, as the reason may be another
   one that stays. */
#define PORT_COPIES_PATIENCE_MS 10000
#define PORT_COPY_AGAIN_MS 20 /* between two tries */

int port_copy_open_held(const char *host_path, int open_flags)
{
	static int64_t until; /* (the game opens them all on one thread) */
	struct stat status;
	int descriptor;
	if (stat(host_path, &status) != 0)
	{
		errno = EACCES; /* none is there, and the folder takes none */
		return -1;
	}
	if (!until)
		until = port_monotonic_ms() + PORT_COPIES_PATIENCE_MS;
	do
	{
		port_writing_pause(PORT_COPY_AGAIN_MS);
		descriptor = open(host_path, open_flags, 0666);
	} while (descriptor < 0 && errno == EACCES && port_monotonic_ms() < until);
	return descriptor;
}
#endif

/* ---- their length ----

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
void port_copy_promise(struct port_file *file)
{
	int32_t header[3]; /* s_cache_header (map_tags_and_load_progress.h): its mark, its version, its map's size */
	struct stat status;
	if (fstat(file->descriptor, &status) == 0 && status.st_size < file->copy_length &&
		pread(file->descriptor, header, sizeof(header), 0) == (ssize_t)sizeof(header) &&
		(header[0] != 0x68656164 || header[2] <= status.st_size))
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

/* ---- their way to the disk, beside the game ----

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

void port_behind_add(HANDLE handle, struct port_file *file, DWORD size)
{
	int here = 0;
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

int port_behind_flush(struct port_file *file)
{
	int e;
	pthread_mutex_lock(&port_flusher_lock);
	file->behind = 0;
	pthread_mutex_unlock(&port_flusher_lock);
	e = port_file_flush(file->descriptor);
	/* After a map's copy the game writes the header that calls it whole: by
	   then all of it has to be on the disk, or the header's write has to fail.
	   This flush was for all of it, but an error may have gone to the one that
	   ran beside it. */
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
