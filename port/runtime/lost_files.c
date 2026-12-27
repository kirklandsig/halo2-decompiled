/* port/runtime/lost_files.c: a file whose disk went away while the game had
   it open: a stick that was pulled out, a network that was down for a while.
   Start at port_file_found_again, which a read or a write calls when it has
   failed. port_file_wrote keeps what tells later whether a file is whole.

   The game opens its copies of the maps, its settings and its two files for
   checkpoints once, as it starts, and reads textures, shapes, sounds and
   movements out of the copies for as long as it runs. On the console that disk
   is always there, so the game does not ask whether such a read went well: it
   would take whatever lay in memory for the data and crash some seconds later.
   And a file that was open when its disk went stays dead when the disk is back.

   So a call on a file of z: or n: that fails for this reason waits until the
   disk is there again, however long that takes, and opens the file anew. The
   player is told what the game waits for (drives.c). The player's own maps on
   d: and in a map pack are opened anew too, but not waited for by themselves:
   the game reads them only to copy one, and plays on without. So is a map in
   the image of the player's disc, by the image's name. Where the disk of
   the copies is away with them, as when one stick holds everything, the game
   stands still in any case. Then their calls wait too: the game gives up a map
   whose copying failed three times, and would be through with that in no time.

   On some disks a write to a dead file seems to work, and only a flush of it
   fails; then the next call opens the file anew.

   What was written shortly before may have gone with the disk. A copy of a map
   is flushed before the game reads it (map_copies.c), so its reads go on. Of
   any other file, such as a checkpoint, a sum is kept of what the game wrote:
   it is used on when the disk that is back has just that. Else every read of
   it, and a write in its middle, fails until it is written from its beginning
   again. The game then makes the whole copy or the next checkpoint anew.

   A call can fail for other reasons on a disk that is there. A file that is no
   map's copy, and whose disk was not seen to be away, is therefore opened anew
   only when the new opening works where the old one does not. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "save_files.h"
#include "map_copies.h"
#include "lost_files.h"

#define PORT_AWAY_LOOK_MS 100 /* between two looks for the disk */
#define PORT_COPIES_LOOKS 10  /* a system may take away one folder of a disk a moment before the other */

/* How often a lost disk was seen to come back, of all drives together. A file that was opened before the last time may be
   dead: if a call on it fails, it is opened anew without a look at whether the old opening still works. */
static int port_returns;

/* what a file's sum is multiplied by at each word: the prime of the 64-bit FNV hash, which takes bytes instead */
#define PORT_SUM_MULTIPLIER 0x100000001b3ull

/* Notes the flags that open the file again, and how often a disk had come back by now. */
void port_file_lasts(struct port_file *file, int open_flags)
{
	file->lasting_flags = (open_flags & (O_RDONLY | O_WRONLY | O_RDWR)) | O_CLOEXEC;
	file->returns = __atomic_load_n(&port_returns, __ATOMIC_RELAXED);
}

/* the sum goes on over SIZE more bytes, a whole number of 8 */
static uint64_t port_sum_on(uint64_t sum, const void *bytes, size_t size)
{
	size_t i;
	for (i = 0; i < size; i += sizeof(uint64_t))
	{
		uint64_t word;
		memcpy(&word, (const char *)bytes + i, sizeof(word));
		sum = (sum ^ word) * PORT_SUM_MULTIPLIER;
		sum ^= sum >> 32;
	}
	return sum;
}

/* Adds the bytes just written to the file's sum. A write at the beginning starts the sum anew. Any other one has to go on
   where the last one ended, in whole words of 8 bytes; else the file has no sum any more. A map's copy needs none. */
void port_file_wrote(struct port_file *file, const void *bytes, DWORD size)
{
	off_t place;
	if (!file->lasting_path || file->copy_length || !size)
		return;
	place = lseek(file->descriptor, 0, SEEK_CUR) - (off_t)size;
	if (place == 0)
		file->sum = file->summed = 0;
	if (place != file->summed || size % sizeof(uint64_t))
	{
		file->summed = -1;
		return;
	}
	file->sum = port_sum_on(file->sum, bytes, size);
	file->summed += size;
}

/* whether a new opening of the file has what the game wrote to it. Nothing is known of a map's copy in the making, nor of
   a file that was written in another order than from its beginning on */
static int port_file_is_whole(const struct port_file *file, int descriptor)
{
	char block[4096];
	uint64_t sum = 0;
	off_t at = 0;
	if (file->copy_length || file->summed < 0)
		return 0;
	while (at < file->summed)
	{
		const size_t size = file->summed - at < (off_t)sizeof(block) ? (size_t)(file->summed - at) : sizeof(block);
		if (pread(descriptor, block, size, at) != (ssize_t)size)
			return 0;
		sum = port_sum_on(sum, block, size);
		at += size;
	}
	return sum == file->sum;
}

/* Returns 1 if the file as it is open now may be read or written. After a doubtful return only a write
   from its beginning on makes it good again. */
int port_file_usable(struct port_file *file, enum port_drive_use use)
{
	if (__atomic_load_n(&file->flush_failed, __ATOMIC_RELAXED))
	{
		errno = EIO;
		return 0;
	}
	if (file->in_doubt && use == PORT_DRIVE_WRITE && lseek(file->descriptor, 0, SEEK_CUR) == 0)
		file->in_doubt = 0; /* its new contents begin here */
	if (!file->in_doubt || (use == PORT_DRIVE_READ && file->copy_length))
		return 1;
	errno = EBADF;
	return 0;
}

/* Marks the file to be opened anew if its flush failed because the disk is lost. */
void port_file_flush_failed(struct port_file *file, int error)
{
	if (file->lasting_path && port_drive_lost(file->drive, error))
		__atomic_store_n(&file->flush_failed, 1, __ATOMIC_RELAXED);
}

/* Whether the game waits for this drive's disk: the one of the maps' copies, the settings and the checkpoints. */
static int port_drive_waits(char drive)
{
	return drive == 'z' || drive == 'n';
}

/* Counts the return of a drive's disk, and has the player told of it. */
static void port_disk_returned(char drive)
{
	__atomic_add_fetch(&port_returns, 1, __ATOMIC_RELAXED);
	port_drive_back(drive);
}

/* Waits for the disk of the copies, for a call on one of the player's own maps that failed as its disk was
   lost. Returns 1 if the call may be tried again. */
int port_copies_waited(char drive, enum port_drive_use use)
{
	const int error = errno;
	char away_drive = 0;
	int looks, retry;
	if (port_drive_waits(drive) || drive == 'u' || !port_drive_lost(drive, error))
		return 0;
	for (looks = 0; !away_drive && looks < PORT_COPIES_LOOKS; looks++)
	{
		if (looks)
			port_writing_pause(PORT_AWAY_LOOK_MS);
		away_drive = port_drive_lost('z', 0) ? 'z' : port_drive_lost('n', 0) ? 'n' : 0;
	}
	if (away_drive)
	{
		port_drive_fault(away_drive, ENOENT, use);
		while (port_drive_lost(away_drive, 0))
			port_writing_pause(PORT_AWAY_LOOK_MS);
		port_disk_returned(away_drive);
	}
	/* (or the whole disk went and came back during the first look) */
	retry = away_drive || !port_drive_lost(drive, 0);
	errno = error;
	return retry;
}

/* one try to open the file at its name: its new descriptor, or -1 with errno set. In the disc's image it is that of the
   same image, where the file still begins at the same place */
static int port_open_once(const struct port_file *file)
{
	struct port_disc_file disc;
	if (!file->disc.in_image)
		return open(file->lasting_path, file->lasting_flags);
	return port_disc_open(file->lasting_path, &disc) == 0 ? disc.descriptor : -1;
}

/* Opens the file at its name and returns its descriptor, or -1. A file of z: or n: is tried until its lost disk is back,
   and after that until the opening works or the name has no file. On any other drive there is one try. */
static int port_open_again(const struct port_file *file, enum port_drive_use use)
{
	int away = 0, missing = 0, descriptor;
	while ((descriptor = port_open_once(file)) < 0)
	{
		if (!port_drive_waits(file->drive))
			return -1;
		/* (as a disk comes back a scanner may hold a file for a moment: then only a missing file ends the tries) */
		if (!port_drive_lost(file->drive, errno) && (!away || errno == ENOENT))
		{
			/* the disk may have come back since this try, so one more has to fail as well */
			if (missing++)
				return -1;
			continue;
		}
		missing = 0;
		if (!away)
			port_drive_fault(file->drive, errno, use);
		away = 1;
		port_writing_pause(PORT_AWAY_LOOK_MS);
	}
	if (away)
		port_disk_returned(file->drive);
	return descriptor;
}

/* whether a new opening works where the file's own does not. Where both do, or neither, the call has failed for another
   reason than a dead file */
static int port_works_better(int descriptor, const struct port_file *file, enum port_drive_use use)
{
	const off_t place = lseek(file->descriptor, 0, SEEK_CUR);
	char byte;
	if (use == PORT_DRIVE_WRITE || file->flush_failed)
		return port_file_flush(file->descriptor) && !port_file_flush(descriptor);
	return pread(file->descriptor, &byte, 1, place) != 1 && pread(descriptor, &byte, 1, place) == 1;
}

/* puts a new opening of the file in the place of the dead one, at the same position */
static void port_file_replace(struct port_file *file, int descriptor)
{
	if (file->disc.in_image)
	{
		pthread_mutex_lock(&file->disc_lock); /* (another thread may read there now) */
		file->disc.descriptor = descriptor;
		port_behind_move(file, descriptor);
		pthread_mutex_unlock(&file->disc_lock);
		port_file_lasts(file, file->lasting_flags);
		return;
	}
	lseek(descriptor, lseek(file->descriptor, 0, SEEK_CUR), SEEK_SET);
	port_behind_move(file, descriptor);
	port_file_lasts(file, file->lasting_flags);
	file->flush_failed = 0;
	file->in_doubt = (file->lasting_flags & (O_WRONLY | O_RDWR)) && !port_file_is_whole(file, descriptor);
	file->promised = 0;
	if (file->copy_length)
		port_copy_promise(file);
}

/* Opens the file anew if its disk was lost, waiting for the disk where the game cannot go on without it.
   Returns 1 if the failed call may be tried again. */
int port_file_found_again(struct port_file *file, enum port_drive_use use)
{
	const int error = errno;
	int descriptor = -1, returned = 0;
	if (file->lasting_path && port_drive_lost(file->drive, error))
	{
		port_copies_waited(file->drive, use);
		descriptor = port_open_again(file, use);
		returned = file->returns != __atomic_load_n(&port_returns, __ATOMIC_RELAXED);
	}
	/* (a map's copy is made anew after any write that failed, so a new opening always suits it. And a dead file may seem to
	   work: the system still has parts of some in its memory) */
	if (descriptor >= 0 && !returned && !file->copy_length && !port_works_better(descriptor, file, use))
	{
		const int only_a_flush = file->flush_failed;
		file->flush_failed = 0;
		close(descriptor);
		errno = error;
		return only_a_flush;
	}
	if (descriptor < 0)
	{
		errno = error;
		return 0;
	}
	port_file_replace(file, descriptor);
	if (port_file_usable(file, use))
		return 1;
	/* the player has heard of a disk that was away, and not yet of one that is there and fails */
	if (!returned)
		errno = error;
	return 0;
}
