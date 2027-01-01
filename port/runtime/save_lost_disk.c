/* port/runtime/save_lost_disk.c: writes a save out again whose disk went away
   while the game wrote it, such as a stick that was pulled out.

   The game saves a solo campaign once, as the player leaves the level, and goes
   on to the menus whether that worked or not. So a write that failed there
   would lose all that was played since the last save. When the disk of the
   maps' copies is away the game stands still until it is back (lost_files.c),
   and a save waits with it. When the saves have a disk of their own and only
   that one is away, the game goes on, and the player hears of the save that
   failed.

   What was written just before may have gone with the disk. So the runtime
   keeps in memory what the game's new file of a save holds (the side file of
   saves.c) until it is closed. Once the disk is back it makes that file anew.
   The old save stays on the disk until the new one is whole there.

   The save's folder alone can go too, as by a delete on another PC that
   shares it (save_known.c). When the new file cannot take its place for that
   reason, it is made anew in the same way.

   A disk with no room for a second file has the new save written over the old
   one (save_full_disk.c). Then neither is whole when the disk goes away, and
   what is kept in memory is written over it once more. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "save_files.h"
#include "lost_files.h"

/* so often a save is made anew before it counts as failed: a loose stick comes and goes */
#define PORT_SAVE_ANEW_MOST 5

/* Gives up what is kept of the file. A disk that goes away then costs the save. */
static void port_save_keep_no_more(struct port_file *file)
{
	free(file->kept);
	file->kept = NULL;
}

/* Begins to keep what the file holds: the bytes of the open file FROM, or none (-1). */
void port_save_keep(struct port_file *file, int from)
{
	file->kept_size = 0;
	file->kept = from < 0 ? (char *)malloc(1) : port_save_read_whole(from, &file->kept_size);
}

/* Gives what is kept the file's new length, with zeros at a longer end. Gives it up if it is more than PORT_SAVE_IN_MEMORY or
   there is no memory for it. */
void port_save_kept_length(struct port_file *file, off_t length)
{
	char *kept;
	if (!file->kept)
		return;
	kept = length <= PORT_SAVE_IN_MEMORY ? (char *)realloc(file->kept, length ? (size_t)length : 1) : NULL;
	if (!kept)
	{
		port_save_keep_no_more(file);
		return;
	}
	if (length > file->kept_size)
		memset(kept + file->kept_size, 0, (size_t)(length - file->kept_size));
	file->kept = kept;
	file->kept_size = length;
}

/* Keep the bytes just written to the file. The file position is immediately after those bytes. */
void port_save_kept_write(struct port_file *file, const void *bytes, DWORD size)
{
	const off_t end = file->kept ? lseek(file->descriptor, 0, SEEK_CUR) : 0;
	if (end > file->kept_size)
		port_save_kept_length(file, end);
	if (file->kept && end >= (off_t)size)
		memcpy(file->kept + end - size, bytes, size);
}

/* Opens the file of a save that is written in place, and writes the bytes kept of it over it. Returns its descriptor, or -1
   with errno set. */
static int port_save_over_again(const struct port_file *file)
{
	const int descriptor = open(file->save_target, O_WRONLY | O_CLOEXEC);
	int e;
	if (descriptor < 0)
		return -1;
	e = port_write_whole(descriptor, file->kept, (size_t)file->kept_size);
	if (!e)
		return descriptor;
	close(descriptor);
	errno = e;
	return -1;
}

/* Tries to restore a missing save folder or its files (save_known.c).
   The side file's rename can fail with ENOENT while the system still shows
   the folders. Ask the disk itself before giving up the bytes kept at close.
   Returns 1 if the repair succeeds or the disk comes back. Preserves errno. */
static int port_save_folder_is_back(const struct port_file *file, int *checks)
{
	const int error = errno;
	const int back = error == ENOENT && file->descriptor < 0 && file->drive == 'u' &&
		(port_save_bring_back(file->save_target) || port_name_again('u', error, checks));
	errno = error;
	return back;
}

/* Makes the new file of a save once more from what is kept of it, after a call that failed as the save's disk or folder was
   lost. Waits for the disk if that of the maps' copies is away too (port_copies_waited). Else the save's own has to be back
   already.
   Returns 1 if the call may be tried again; else 0, with errno as it was. */
int port_save_written_again(struct port_file *file)
{
	const int error = errno;
	const off_t position = file->descriptor >= 0 ? lseek(file->descriptor, 0, SEEK_CUR) : 0;
	int descriptor = -1, tries, checks = 0;
	for (tries = 0; descriptor < 0 && file->kept && tries < PORT_SAVE_ANEW_MOST; tries++)
	{
		/* (a disk that is there may have failed for another reason, and the game hears of that) */
		if (!port_save_folder_is_back(file, &checks) && (!port_copies_waited(file->drive, PORT_DRIVE_WRITE) ||
			(file->descriptor >= 0 && !port_file_is_dead(file))))
			break;
		descriptor = file->side_target ? port_side_make_anew(file) : port_save_over_again(file);
	}
	if (descriptor < 0)
	{
		errno = error;
		return 0;
	}
	if (file->descriptor >= 0)
		close(file->descriptor);
	file->descriptor = descriptor;
	port_file_lasts(file, O_WRONLY);
	lseek(descriptor, position, SEEK_SET);
	return 1;
}
