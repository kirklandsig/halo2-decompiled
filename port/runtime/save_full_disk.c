/* port/runtime/save_full_disk.c: saves a game when the disk has no room for
   a second file (saves.c). The runtime reserves room for one more campaign
   and releases it when a campaign or a nonempty save file needs it.
   If that is not enough, the game writes over the old file. The runtime
   tries to collect changes in memory until close so an earlier interruption
   leaves the old file intact. If it cannot collect them, writes go directly
   to disk. A write outside the buffer or a change in file length can also
   send the collected bytes to disk before close. The runtime still keeps them
   in memory until the file closes, to write them again if the disk goes away
   meanwhile (save_lost_disk.c). */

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

#include "runtime.h"
#include "save_files.h"

#define PORT_SAVE_ROOM_FILE "port~saves.room"
#define PORT_SAVE_ROOM 0x3ff000 /* a campaign's 0x3fe014 bytes, in whole blocks */
#define PORT_SAVE_ROOM_WRITE_BYTES 0x10000 /* bytes per write to the reserve */
/* what the game looks for before a player signs in: 281 blocks of 16 KB
   (minimal_storage_size_in_blocks, window_manager.cpp). With less it shows a
   page whose first choice ends the program */
#define PORT_SAVE_ROOM_WANTED 0x464000

/* ---- room for one more campaign ---- */

static int port_save_room_missing; /* no room kept yet, or given up and not made again */

/* Puts the folder that holds all saves in ROOT. HOST_PATH is a file of one save, and ROOT is that path without its last two
   parts. */
static void port_save_root_of(const char *host_path, char *root, size_t size)
{
	int part;
	snprintf(root, size, "%s", host_path);
	for (part = 0; part < 2; part++)
	{
		char *slash = strrchr(root, '/');
		if (slash)
			*slash = 0;
	}
}

/* Gives the room up for a file of a save. 1 when there was any. */
int port_save_room_give(const char *host_path)
{
	char root[PORT_PATH_SIZE], path[PORT_SAVE_PATH_SIZE];
	port_save_root_of(host_path, root, sizeof(root));
	snprintf(path, sizeof(path), "%s/" PORT_SAVE_ROOM_FILE, root);
	if (unlink(path) != 0)
		return 0;
	__atomic_store_n(&port_save_room_missing, 1, __ATOMIC_RELAXED);
	return 1;
}

/* Write the reserve in full and remove it if a write or the close fails.
   Most systems reserve no space for a length alone. */
static void port_save_write_reserve(const char *path)
{
	int left = PORT_SAVE_ROOM;
	const int file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	char *block = (char *)calloc(1, PORT_SAVE_ROOM_WRITE_BYTES);
	while (file >= 0 && block && left > 0)
	{
		const ssize_t n = write(file, block, left < PORT_SAVE_ROOM_WRITE_BYTES ? (size_t)left : PORT_SAVE_ROOM_WRITE_BYTES);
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
			__atomic_store_n(&port_save_room_missing, 0, __ATOMIC_RELAXED);
	}
}

/* Creates the reserve if there is room and doing so does not prevent sign-in.
   Releases an existing reserve if that gives the player enough room to sign in. */
void port_save_room_keep(const char *host_root)
{
	char path[PORT_SAVE_PATH_SIZE];
	struct statvfs disk;
	struct stat status;
	int room_is_reserved;
	const int e = errno;
	snprintf(path, sizeof(path), "%s/" PORT_SAVE_ROOM_FILE, host_root);
	room_is_reserved = lstat(path, &status) == 0 && status.st_size == PORT_SAVE_ROOM;
	__atomic_store_n(&port_save_room_missing, !room_is_reserved, __ATOMIC_RELAXED);
	if (statvfs(host_root, &disk) == 0)
	{
		const uint64_t room = (uint64_t)disk.f_bavail * disk.f_frsize;
		if (room_is_reserved)
		{
			if (room < PORT_SAVE_ROOM_WANTED && room + PORT_SAVE_ROOM >= PORT_SAVE_ROOM_WANTED && unlink(path) == 0)
				__atomic_store_n(&port_save_room_missing, 1, __ATOMIC_RELAXED);
		}
		/* A partial reserve would fill the disk until we removed it. If sign-in
		   is possible now, leave enough room for it after making the reserve. */
		else if (room >= PORT_SAVE_ROOM && (room < PORT_SAVE_ROOM_WANTED || room >= PORT_SAVE_ROOM_WANTED + PORT_SAVE_ROOM))
			port_save_write_reserve(path);
	}
	errno = e;
}

/* Keeps the room again where it is missing, for the save that HOST_PATH is a file of. */
void port_save_room_again(const char *host_path)
{
	char root[PORT_PATH_SIZE];
	if (!__atomic_load_n(&port_save_room_missing, __ATOMIC_RELAXED))
		return;
	port_save_root_of(host_path, root, sizeof(root));
	port_save_room_keep(root);
}

/* ---- a save's file in memory ---- */

/* Reads all bytes of an open file into memory, which the caller frees. Returns NULL where they are too many or cannot be
   read. */
char *port_save_read_whole(int from, off_t *size)
{
	struct stat status;
	char *bytes;
	off_t got = 0;
	if (fstat(from, &status) != 0 || status.st_size > PORT_SAVE_IN_MEMORY || lseek(from, 0, SEEK_SET) != 0 ||
		(bytes = (char *)malloc(status.st_size ? (size_t)status.st_size : 1)) == NULL)
		return NULL;
	while (got < status.st_size)
	{
		const ssize_t n = read(from, bytes + got, (size_t)(status.st_size - got));
		if (n <= 0)
		{
			free(bytes);
			return NULL;
		}
		got += n;
	}
	*size = got;
	return bytes;
}

/* Writes the bytes to an open file from its position on. Returns 0 or errno's number. A write that takes nothing means a
   full disk. */
int port_save_write_whole(int to, const char *bytes, off_t size)
{
	off_t done = 0;
	while (done < size)
	{
		const ssize_t n = write(to, bytes + done, (size_t)(size - done));
		if (n > 0)
			done += n;
		else if (n == 0 || errno != EINTR)
			return n == 0 ? ENOSPC : errno;
	}
	return 0;
}

/* ---- a save written in place ---- */

/* Takes the bytes of a save that has to be written in place into memory, for the game to write over. */
void port_save_gather(struct port_file *file, const char *host_path)
{
	off_t size = 0;
	const int from = open(host_path, O_RDONLY | O_CLOEXEC);
	if (from < 0)
		return;
	file->gathered = port_save_read_whole(from, &size);
	close(from);
	if (size > 0 && pthread_mutex_init(&file->gathered_lock, NULL) == 0)
		file->gathered_size = size;
	else
	{
		free(file->gathered);
		file->gathered = NULL;
	}
}

/* Writes the collected bytes to the file and keeps them in memory for recovery
   if the disk goes away (save_lost_disk.c). Tries to restore the file position
   even if the write fails, so the game's next write can resume there.
   Returns 0 on success or the first error number after retrying interrupted
   writes. A write of zero bytes counts as ENOSPC. */
int port_save_gathered_out(struct port_file *file)
{
	const off_t position = lseek(file->descriptor, 0, SEEK_CUR);
	int e = position < 0 || lseek(file->descriptor, 0, SEEK_SET) != 0 ? errno :
		port_save_write_whole(file->descriptor, file->gathered, file->gathered_size);
	if (position >= 0 && lseek(file->descriptor, position, SEEK_SET) != position)
		e = e ? e : errno;
	file->kept = file->gathered;
	file->kept_size = file->gathered_size;
	file->gathered = NULL;
	return e;
}

/* Stores the write in memory and returns 1 if it fits and the file position
   advances. Otherwise it writes the collected bytes to disk first. It returns
   0 if the caller must now write the supplied bytes, or -1 with errno set
   if writing the collected bytes fails. */
int port_save_gathered_write(struct port_file *file, const void *buffer, DWORD size)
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
