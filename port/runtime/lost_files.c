/* port/runtime/lost_files.c: a file whose disk went away while the game had
   it open: a stick that was pulled out, a network that was down for a while.
   Start at port_file_found_again, which decides whether to retry a failed
   read or write. port_file_wrote keeps a checksum of the written prefix.

   The game opens its copies of the maps, its settings and its two files for
   checkpoints once, as it starts, and reads textures, shapes, sounds and
   movements out of the copies for as long as it runs. Some reads during
   play go unchecked. If they fail, the game can use whatever lay in
   memory and crash. A file that was open when its disk went may still
   be dead when the disk is back. It can take a new opening, which is a
   new descriptor from the file's name.

   So a failed read or write on z: or n: can wait for a missing disk
   and try to open the file anew. drives.c decides when to tell the
   player. The player's own maps on d: and in a map pack are opened
   anew too, but not waited for by themselves. The game reads them
   to copy a map or check a cached map's header. A failed copy can
   keep the map from loading. For a map in a disc image the runtime
   opens the image again by name. If the disk of the copies is away
   too, as when one stick holds everything, these calls can wait for
   it. The game gives up a map whose copying failed three times.

   The film player reads its files by itself. It asks port_host_disc_wait what
   to do about a read that failed, and by the same rules.

   Before some searches and other calls by name the runtime waits for
   a missing disk (port_name_waits). Otherwise the game could show the
   player an empty list of profiles, or say that there is no room for
   a new one. A save call can take a while on a slow stick, so it may
   be tried up to twice more if the disk goes away (port_name_again).

   A wait can stop new frames and the window normally takes events
   with the frames. The thread that presents them can take events
   during a wait too (port_away_pause and port_away_turn), so the
   player can still close the window.

   On some disks a write to a dead file seems to work, and only a flush of it
   fails. The next read or write that checks the file tries to reopen it.
   An unbuffered write first reports any outstanding flush error and fails.

   A system can go on answering for the names of a disk that is gone, out of
   its memory: for a stick until it is unmounted, for a network folder ten
   seconds and more. So the folder alone does not tell whether the disk is
   there. For a visible drive on z: or n: the runtime tries a small write
   and flush (port_disk_is_away). It waits if the names remain but the trial
   indicates a lost disk. A read of a map's copy waits until the disk answers.
   A full disk or denied access counts as an answer. For other calls the
   wait for a visible disk to answer ends after PORT_SILENT_MOST_MS,
   since the disk may be there and fail. Attempts to reopen the file
   can continue after that.

   What was written shortly before may have gone with the disk. The game
   queues a flush of a map's data before writing its final header without
   a flush. Reads of the copy and of read-only files can go on.
   For other files that can be opened anew, such as checkpoints, the
   runtime keeps a sum of what the game wrote, as long as it writes on
   from the beginning in words of 8 bytes. If the sum is missing or
   differs on reopening, reads and writes fail until a write starts at
   the beginning. A map copy reopened for writing also needs a write at
   the beginning, but it may still be read. The game can make a new
   copy or checkpoint.

   A call can fail for other reasons on a disk that is there. A file that is no
   map's copy therefore keeps its old opening unless the new one works where
   the old one does not, or any disk has come back since the file was opened. */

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
#include "host_waits.h"
#include "monotonic.h"
#include "../window/window.h"

/* null in a test's program without the window */
#pragma weak port_window_answer

#define PORT_AWAY_LOOK_MS 100 /* between two looks for the disk */
#define PORT_HELD_MOST_MS 5000 /* how long a file may be refused after its disk is back */
#define PORT_AWAY_TURN_MS 5   /* a turn of the game's own loop, which asks for the file without a pause */
/* How long to wait after a trial indicates a lost disk with its folder still visible, except on a map copy read.
   A disk that stays silent may be there and fail. */
#define PORT_SILENT_MOST_MS 12000

/* Counts waits that ended with a disk answering, across all drives. Several waits may end on one return.
   If this count has changed since a file was opened, take a new opening without testing the old one. */
static int port_returns;
static int port_away_waits; /* the calls that wait for a disk now */

/* Whether the game waits for a disk, for the window (host_waits.h). */
int PORT_HOST_CALL port_host_disk_away(void)
{
	return __atomic_load_n(&port_away_waits, __ATOMIC_RELAXED) > 0;
}

/* When each of z: and n: first failed a trial with its folder visible, by port_silent_now.
   A trial that counts as an answer clears the time to 0, even on a full disk. */
static unsigned int port_silent_since[2];
#define PORT_SILENT_PLACE(drive) (&port_silent_since[(drive) == 'n'])

/* The time in milliseconds, never 0. */
static unsigned int port_silent_now(void)
{
	return (unsigned int)port_monotonic_ms() | 1;
}

/* Whether the timeout for a silent disk on z: or n: has expired. */
static int port_disk_is_silent_long(char drive)
{
	const unsigned int since = __atomic_load_n(PORT_SILENT_PLACE(drive), __ATOMIC_RELAXED);
	return since && (int)(port_silent_now() - since) >= PORT_SILENT_MOST_MS;
}

/* Whether the disk of z: or n: is away after a failure. With NEEDED set a failed trial that indicates
   a lost disk counts as a loss even after the timeout. */
static int port_disk_is_away(char drive, int needed)
{
	unsigned int none = 0;
	if (port_drive_lost(drive, 0))
		return 1;
	if (port_drive_answers(drive))
	{
		__atomic_store_n(PORT_SILENT_PLACE(drive), 0, __ATOMIC_RELAXED);
		return 0;
	}
	__atomic_compare_exchange_n(PORT_SILENT_PLACE(drive), &none, port_silent_now(), 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
	return needed || !port_disk_is_silent_long(drive);
}

/* Rests for a while in a wait. The presenting thread can handle window events first if they are due. */
static void port_away_pause(int milliseconds)
{
	if (port_window_answer)
		port_window_answer();
	port_writing_pause(milliseconds);
}

/* Gives the window a chance to answer in the game's own loop while a disk is away. */
void port_away_turn(void)
{
	if (port_host_disk_away())
		port_away_pause(PORT_AWAY_TURN_MS);
}

static void port_away_begins(void)
{
	__atomic_add_fetch(&port_away_waits, 1, __ATOMIC_RELAXED);
}

/* Ends the wait. Counts the disk's return unless it still takes no file and is given up.
   Tells the player of the return if a loss or failure was reported for this drive. */
static void port_away_ends(char drive)
{
	__atomic_sub_fetch(&port_away_waits, 1, __ATOMIC_RELAXED);
	if (__atomic_load_n(PORT_SILENT_PLACE(drive), __ATOMIC_RELAXED))
		return;
	__atomic_add_fetch(&port_returns, 1, __ATOMIC_RELAXED);
	port_drive_back(drive);
}

/* what a file's sum is multiplied by at each word: the prime of the 64-bit FNV hash, which takes bytes instead */
#define PORT_SUM_MULTIPLIER 0x100000001b3ull

/* Saves the access mode for reopening and the current count of waits that saw a disk return. */
void port_file_lasts(struct port_file *file, int open_flags)
{
	file->lasting_flags = (open_flags & (O_RDONLY | O_WRONLY | O_RDWR)) | O_CLOEXEC;
	file->returns = __atomic_load_n(&port_returns, __ATOMIC_RELAXED);
}

/* Whether any disk, the file's own or another, has come back since the file was opened. */
static int port_disk_returned_since(const struct port_file *file)
{
	return file->returns != __atomic_load_n(&port_returns, __ATOMIC_RELAXED);
}

/* Whether the file's descriptor may be dead: some disk, its own or another, has come back since the file was opened, or the
   file cannot be flushed. */
int port_file_is_dead(const struct port_file *file)
{
	return port_disk_returned_since(file) || port_file_flush(file->descriptor);
}

/* Returns the sum carried on over SIZE more bytes. SIZE is a multiple of 8. */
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

/* Adds the bytes just written to the file's sum. A write at the beginning starts the sum anew, and any other has to go on
   where the last one ended. A write out of this order, or one that is not of whole words of 8 bytes, leaves the file
   without a sum. A map's copy needs none. */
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

/* Returns 1 if the start of the reopened file matches the checksum of the bytes the game wrote.
   Bytes beyond that range do not affect the result. Returns 0 for a map copy opened
   without buffering or a file whose writes left no checksum. */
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

/* Returns 1 if the file as it is open now may be read or written. After a flush that failed for a lost disk
   (port_file_flush_failed) neither may be until port_file_found_again has opened the file anew, or has found that the old
   opening serves as well. While what the file holds is in doubt only a map's copy may be read, and a write from its beginning
   on ends the doubt. */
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

/* Rests between two looks for a disk that is away. Report a missing name until the timeout for a silent
   disk expires, then report an I/O error. drives.c decides whether to warn the player. */
static void port_away_rest(char drive, enum port_drive_use use)
{
	port_drive_fault(drive, port_disk_is_silent_long(drive) ? EIO : ENOENT, use);
	port_away_pause(PORT_AWAY_LOOK_MS);
}

/* Waits for a disk that is away. NEEDED as for port_disk_is_away. */
static void port_away_until_back(char drive, enum port_drive_use use, int needed)
{
	port_away_begins();
	do
		port_away_rest(drive, use);
	while (port_disk_is_away(drive, needed));
	port_away_ends(drive);
}

/* One turn of the wait for the disk of the copies, for a call on this drive that failed as its disk was lost. The wait is
   over with the first answer but PORT_DISK_WAITS. */
static enum port_disk_answer port_copies_wait_turn(struct port_disk_wait *wait, char drive, enum port_drive_use use)
{
	const char away_before = wait->away_drive;
	const char first = away_before ? away_before : 'z';
	const char other = first == 'z' ? 'n' : 'z';
	wait->away_drive = port_disk_is_away(first, 0) ? first : port_disk_is_away(other, 0) ? other : 0;
	if (wait->away_drive != away_before)
	{
		if (wait->away_drive)
			port_away_begins();
		if (away_before)
			port_away_ends(away_before);
	}
	if (!wait->away_drive) /* (the whole disk may have gone and come back by now) */
		return !away_before && port_drive_lost(drive, 0) ? PORT_DISK_FAILS : PORT_DISK_BACK;
	port_away_rest(wait->away_drive, use);
	return PORT_DISK_WAITS;
}

/* Waits for the disk of the copies if that is away too, for a call on one of the player's own maps or on a save that failed
   as its disk was lost. Returns 1 if the call may be tried again: after such a wait, or when the file's own disk is there by
   now. */
int port_copies_waited(char drive, enum port_drive_use use)
{
	const int error = errno;
	struct port_disk_wait wait = {0};
	enum port_disk_answer answer;
	if (port_drive_waits(drive) || !port_drive_lost(drive, error))
		return 0;
	while ((answer = port_copies_wait_turn(&wait, drive, use)) == PORT_DISK_WAITS)
		;
	errno = error;
	return answer == PORT_DISK_BACK;
}

/* Takes one step of the wait after host code fails to open or read a file on d: (host_waits.h).
   PORT_DISK_WAITS means to call again with the same wait. PORT_DISK_BACK means to reopen the file and try again.
   PORT_DISK_FAILS means to give up. The call preserves errno. */
enum port_disk_answer PORT_HOST_CALL port_host_disc_wait(struct port_disk_wait *wait, int error)
{
	const int saved = errno, was_away = wait->away_drive != 0;
	enum port_disk_answer answer = PORT_DISK_FAILS;
	if (was_away || (wait->tries < PORT_FOUND_AGAIN_MOST && port_drive_lost('d', error)))
		answer = port_copies_wait_turn(wait, 'd', PORT_DRIVE_READ);
	if (answer == PORT_DISK_BACK && !was_away)
		wait->tries++;
	if (answer == PORT_DISK_FAILS)
		port_drive_fault('d', error, PORT_DRIVE_READ);
	errno = saved;
	return answer;
}

/* Leaves such a wait before the disk is back. */
void PORT_HOST_CALL port_host_disc_wait_left(struct port_disk_wait *wait)
{
	if (wait->away_drive)
		__atomic_sub_fetch(&port_away_waits, 1, __ATOMIC_RELAXED);
	wait->away_drive = 0;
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

/* Before a lookup, wait for a missing disk on z: or n:. On other drives, wait only if a cache drive is away too. */
void port_name_waits(char drive)
{
	const int error = errno;
	if (!port_drive_waits(drive))
	{
		errno = 0;
		port_copies_waited(drive, PORT_DRIVE_READ);
	}
	else if (port_drive_lost(drive, 0))
		port_away_until_back(drive, PORT_DRIVE_READ, 0);
	errno = error;
}

/* Returns 1 if the game may retry a failed call that names a file, folder or save.
   Waits for a lost disk as port_name_waits does. Start *tries at zero for each game call.
   Each check increments it. At most PORT_FOUND_AGAIN_MOST checks can allow a retry. */
int port_name_again(char drive, int error, int *tries)
{
	if ((*tries)++ >= PORT_FOUND_AGAIN_MOST || (!port_drive_lost(drive, error) && port_drive_answers(drive)))
		return 0;
	if (port_drive_waits(drive))
	{
		port_away_until_back(drive, PORT_DRIVE_READ, 0);
		return 1;
	}
	errno = EIO; /* ask port_copies_waited to check for a loss even if the call gave another error */
	return port_copies_waited(drive, PORT_DRIVE_READ);
}

/* Opens the file by name and returns its descriptor, or -1 on failure. On drives other than z: and n: it tries once.
   On z: and n: it waits while the disk is away. Before any wait, two failed attempts with the disk present end the search.
   After a wait, a scanner may hold the file for a moment as the disk returns. So any error but ENOENT causes a pause and
   another try, for PORT_HELD_MOST_MS in all, before it counts toward those two failures. */
static int port_open_again(const struct port_file *file, enum port_drive_use use)
{
	/* The game checks some reads, such as a map's header. During play it can crash if a read fails unchecked. */
	const int needed = use == PORT_DRIVE_READ && file->copy_length;
	int held_for = PORT_HELD_MOST_MS, failures_in_a_row = 0, descriptor; /* failures with the disk there */
	for (;;)
	{
		descriptor = port_open_once(file);
		if (!port_drive_waits(file->drive))
			return descriptor;
		if (port_disk_is_away(file->drive, needed))
		{
			/* (the opening may work too, for a file that the system still has a part of) */
			if (descriptor >= 0)
				close(descriptor);
			port_away_until_back(file->drive, use, needed);
			held_for = 0;
			failures_in_a_row = 0;
			continue;
		}
		if (descriptor >= 0)
			return descriptor;
		if (errno != ENOENT && held_for < PORT_HELD_MOST_MS)
		{
			port_away_pause(PORT_AWAY_LOOK_MS);
			held_for += PORT_AWAY_LOOK_MS;
		}
		else if (failures_in_a_row++)
			return -1;
	}
}

/* Whether a flush or a one-byte read works on the new opening and fails on the old.
   If both give the same result, this test cannot tell whether the old opening is dead. */
static int port_works_better(int descriptor, const struct port_file *file, enum port_drive_use use)
{
	const off_t place = file->disc.in_image ? file->disc.start + file->disc_position : lseek(file->descriptor, 0, SEEK_CUR);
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
		returned = port_disk_returned_since(file);
	}
	/* A new opening suits a map copy even if the old one seems to work. The game can request another copy
	   after a failed write, and the system may still have parts of a dead file in memory. */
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
	/* After a wait recorded a return, let the caller see why the replacement cannot be used. */
	if (!returned)
		errno = error;
	return 0;
}
