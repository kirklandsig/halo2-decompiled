/* port/runtime/save_files.h: the open file and the save operations that use
   it. Include after the host file and thread declarations and runtime.h. */
#ifndef PORT_RUNTIME_SAVE_FILES_H
#define PORT_RUNTIME_SAVE_FILES_H

#include "disc_files.h"

#define PORT_PATH_SIZE 1024
#define PORT_SAVE_PATH_SIZE (PORT_PATH_SIZE + 32)

/* savename.port holds the save's display name. When the runtime writes
   a replacement to a side file, it adds .port-new- and a number to the
   game's file name.
   The suffix .port-whole marks a complete replacement that still waits
   to take the game's file name (saves.c). */
#define PORT_SAVE_NAME_FILE "savename.port"
#define PORT_SAVE_SIDE ".port-new-"
#define PORT_SAVE_WHOLE ".port-whole"
/* the game's file for the campaign in a profile's folder */
#define PORT_SAVE_CAMPAIGN_FILE "auxilary.bin"

/* Return the suffix after eight uppercase hex digits, or NULL if
   NAME does not begin with a save number. */
static inline const char *port_save_number_end(const char *name)
{
	int i;
	for (i = 0; i < 8; i++)
		if (!((name[i] >= '0' && name[i] <= '9') || (name[i] >= 'A' && name[i] <= 'F')))
			return NULL;
	return name + 8;
}

/* Return 1 for a folder name the runtime gives a save. A player's
   copy can have a different name and still be a save. */
static inline int port_save_folder_named(const char *name)
{
	const char *suffix = port_save_number_end(name);
	return suffix && !*suffix;
}

/* How far the game has come with an open file. To rename a save it gives the new main file its length and closes it, deletes
   the old save and writes the bytes last. DONE: it has written bytes or heard of a fault, and no later write is to come. */
enum port_game_step { PORT_GAME_OPENED, PORT_GAME_SET_LENGTH, PORT_GAME_DONE };

struct port_file
{
	int write_counted; /* shutdown waits for this handle to close */
	int descriptor; /* -1 until CreateFileA has the host's file */
	struct port_disc_file disc; /* in_image: a file in the disc's image, by the same descriptor, which is only read, */
	long long disc_position;    /* and the game's place in it, */
	pthread_mutex_t disc_lock;  /* under this lock */
	unsigned char *made;        /* a map pack's record that the port has made (map_packs.c). A read gives its bytes
	                               in the place of the file's. NULL for any other file */
	size_t made_size, made_read; /* how many bytes that record has, and how many of them the game has read */
	char drive; /* the console drive it is on, a small letter */
	char *delete_path; /* FILE_FLAG_DELETE_ON_CLOSE: removed at close */
	int is_save_write; /* flush this file before closing it */
	int failed;      /* a write did not work */
	enum port_game_step game_step;
	int unbuffered;  /* FILE_FLAG_NO_BUFFERING: never far ahead of the disk (map_copies.c) */
	int work;        /* what it holds, while the game waits for it (enum port_file_work) */
	off_t copy_length; /* a map's copy: the length the game gives its file; else 0 */
	off_t promised;  /* that length, where the file itself is shorter (port_length_costs) */
	int beside;      /* such a file's descriptor for the flushes beside the game, or -1 */
	char *lasting_path; /* any file but a save that is written: its name on the host, */
	int lasting_flags;  /* how to open it anew after its disk was away (lost_files.c), */
	int returns;     /* and how often a disk had come back when it was opened */
	uint64_t sum;    /* of what the game wrote to it from its beginning on, */
	off_t summed;    /* so many bytes; -1: not written in order, or not in whole words of 8 bytes */
	int in_doubt;    /* it was opened anew, and what was written last may be lost */
	int flush_failed; /* it is to be opened anew, since its disk took no flush */
	DWORD behind;    /* under port_flusher_lock: its bytes written since its last flush began, */
	int owed;        /* the errno of a flush that failed, for the next write to give, */
	int no_wait;     /* and how many flushes skip the initial wait (PORT_FLUSH_NO_WAIT) */
	char *side_target; /* set only while a side file claims this name */
	char *save_target; /* final path, also for a save written in place */
	/* What an in-place write replaces. WHOLE includes a file that may be
	   whole but cannot be checked. WAITING means a complete replacement
	   still waits beside the file. INCOMPLETE means the file fails the
	   signature check. ABSENT means there is no file. */
	enum { PORT_WAS_WHOLE, PORT_WAS_WAITING, PORT_WAS_INCOMPLETE, PORT_WAS_ABSENT } before;
	int may_have_room; /* the room kept for a full disk is for this file */
	char *gathered;  /* what one written in place is to hold, until written out; NULL without */
	off_t gathered_size; /* stays positive until close if the lock was made */
	pthread_mutex_t gathered_lock;
	char *kept;      /* what a file of a save is to hold, for a disk that goes away before it is whole; NULL without */
	off_t kept_size;
	struct port_file *next_save; /* the open files with a side file */
};

static inline void port_writing_pause(int milliseconds)
{
	struct timespec time = {milliseconds / 1000, milliseconds % 1000 * 1000000L};
	nanosleep(&time, NULL);
}

/* Write LENGTH bytes at the current file position, retrying interrupted
   writes and continuing after short writes. Return 0 on success, ENOSPC
   if write returns zero, or the error number from a failed write. */
static inline int port_write_whole(int file, const char *data, size_t length)
{
	while (length)
	{
		const ssize_t now = write(file, data, length);
		if (now < 0 && errno == EINTR)
			continue;
		if (now <= 0)
			return now < 0 ? errno : ENOSPC;
		data += now;
		length -= (size_t)now;
	}
	return 0;
}

/* Flushes a file to disk and returns zero or the error number.
   It ignores EINVAL because some file systems lack the call, and EBADF
   because the Windows C library uses it for failures it has no word for. */
static inline int port_file_flush(int descriptor)
{
	return fsync(descriptor) != 0 && errno != EINVAL && errno != EBADF ? errno : 0;
}

/* Opens a file that is to be written: one of z: or n:, or the side file of
   a save. One with a mark against writing loses it (port_make_writable). */
int port_open_own(const char *host_path, int open_flags);

/* ---- what cannot be told just now ----

   Another program may hold a file, and a disk or a server may fail for a
   moment. Some checks distinguish a missing file from one that cannot be
   checked now (-1 or NULL, with errno set). Recovery leaves an
   unchecked replacement for a later attempt. A write can still proceed
   in place. Some checks fail without a log entry. */

/* What a stat, lstat or open says of its path: 1 where something is there, 0 where nothing is, -1 where it cannot be
   told. Ask with errno still as the call left it. */
static inline int port_is_there(int result)
{
	return result >= 0 ? 1 : errno == ENOENT || errno == ENOTDIR ? 0 : -1;
}

/* All names except "." and "..", each terminated by a zero. An empty name ends the list. NULL with errno
   set where the folder cannot be read to its end, since a part of the names would pass for all of them. The caller frees
   them (save_contents.c). */
char *port_folder_names(const char *folder);

/* the name immediately after NAME in the list */
static inline const char *port_next_name(const char *name)
{
	return name + strlen(name) + 1;
}

/* Log what stays in a save's folder and why. The line starts with
   "port runtime: saves: the save in the folder ", followed by the
   folder name, a space and WHAT. Log up to 64
   distinct pairs, comparing the first 31 bytes of the folder name and
   the message pointer. Any thread may call this function (save_contents.c). */
void port_save_say(const char *folder, const char *what);

/* ---- what files.c asks the files about the saves ---- */

int port_file_of_save(const char *host_path);
/* Restore a missing display name or main file from the copy in memory
   for a save the game knows. Return 1 if the restore succeeds, else 0.
   Call this for a file on u: before the game writes it or when a
   replacement cannot take its place (save_known.c). */
int port_save_bring_back(const char *host_path);
/* Return a side file descriptor for a write, or -1 for the caller to
   open the file directly. Provide PORT_SAVE_PATH_SIZE bytes in newest.
   For a read-only open without truncation use newest, which may name a waiting
   replacement. For any other direct open, use host_path. */
int port_save_open(struct port_file *file, const char *host_path, int open_flags, int write_only, char *newest);
/* a save that has to be written in place: its bytes in memory, for the game to
   write over. Without the memory it writes to the file */
void port_save_gather(struct port_file *file, const char *host_path);
/* Store the write in memory and return 1 if it fits in the gathered bytes
   and the file position can advance. Otherwise write the gathered bytes
   to the file first. Return 0 if the caller must now write the current
   buffer to the file, or -1 if writing the gathered bytes fails. */
int port_save_gathered_write(struct port_file *file, const void *buffer, DWORD size);
/* what was gathered, into the file; later writes go there too. 0, or errno's
   number: then the file is not whole unless port_save_written_again helps */
int port_save_gathered_out(struct port_file *file);
/* Returns 1 if the reserve was released for a retry. Preserves errno. */
int port_save_release_room(struct port_file *file);
/* Update the copy in memory with the bytes just written. The file position is immediately after those bytes
   (save_lost_disk.c) */
void port_save_kept_write(struct port_file *file, const void *bytes, DWORD size);
/* gives what is kept of the file in memory the file's new length, with zeros at a longer end. Gives it up if it is more than
   PORT_SAVE_IN_MEMORY or there is no memory for it (save_lost_disk.c) */
void port_save_kept_length(struct port_file *file, off_t length);
/* Writes a save out again from what is kept of it in memory after the loss of its disk or folder.
   A successful repair of a missing folder on u: skips the disk wait. Otherwise the failure must indicate
   a lost disk. The function then waits if the disk of the maps' copies is away too.
   If that disk is present, the save's own disk has to be back already. All that
   the game has written so far goes to a new side file, or over a file that is written in place, and that one is open then
   at the same position. Returns 1 if the call may be tried again; else 0, with errno as it was. */
int port_save_written_again(struct port_file *file);
int port_side_finish(struct port_file *file, int error);
void port_side_forget(struct port_file *file);
void port_save_file_end(struct port_file *file, int error);
int port_unlink_file(const char *host_path, char drive);
void port_save_flush_names(const char *folder, char drive);
/* forgets the new save that this thread could not make: what it asks to delete
   from here on is what the player chose (save_folders.c) */
void port_save_not_made_forget(void);

/* ---- what the files about the saves ask each other ---- */

/* the largest file of a save that is taken into memory: more than a campaign */
#define PORT_SAVE_IN_MEMORY 0x400000
/* An open file's bytes from its beginning, and their number: NULL where they are too many or cannot be read. The caller
   frees them (save_full_disk.c). */
char *port_save_read_whole(int from, off_t *size);
/* begins to keep in memory what a new side file holds: the bytes of the open file FROM, or none (-1) (save_lost_disk.c) */
void port_save_keep(struct port_file *file, int from);
/* the side file made anew with the bytes kept of it: its descriptor, or -1 with errno set (saves.c) */
int port_side_make_anew(const struct port_file *file);

/* a save's folder on the host: the newer files that a program that ended has
   left beside the save's own put in their places (saves.c). 0, or -1 where a
   newer one may still wait beside them: another program holds it, or the
   folder cannot be read. What is there under the save's own names is not the
   last word then */
int port_save_settle(const char *folder);
/* room for one more campaign on the disk of the saves, kept for the day the
   disk is full (save_full_disk.c) */
void port_save_room_keep(const char *host_root);
/* Release the reserved space for a save file. Return 1 if the reserve
   file was removed or 0 if it was missing or could not be removed. */
int port_save_room_give(const char *host_path);
/* keeps it again where it is missing, once a file of a save is closed */
void port_save_room_again(const char *host_path);
/* whether a file of a save ends in the signature of the rest of it, with
   either value of the non-roamable flag: 1, 0, or -1 where it cannot be read
   just now (save_signatures.c) */
int port_save_file_signed(const char *host_path);
/* AFTER, a changed copy of the bytes BEFORE of a profile's or a game type's file, gets a signature of its own: 1, or 0
   where BEFORE was not whole. SIZE counts the signature too (save_signatures.c) */
#define PORT_SAVE_SIGNATURE 20
int port_save_sign_change(const unsigned char *before, unsigned char *after, size_t size);
/* Rename FROM to TO. Retry while another program may be in the way.
   UNTIL is a deadline in milliseconds on the monotonic clock.
   Return 0 on success or the error number from errno (saves.c). */
int port_rename_until(const char *from, const char *to, int64_t until);
/* Record that a save file has reached disk. During a rename, remove
   the old save once the new main file has a valid signature and the
   campaign check allows removal. If the campaign still needs to move
   and cannot, leave the old save for a later call.
   Takes port_save_lock itself (save_renames.c). */
void port_save_file_done(const char *host_path);
/* Record that a save file could not be opened, written or put in its place.
   If it is the main file of a new save whose old one waits for it, the old
   one gets its name back and stays. STEP: how far the game has come with the file.
   At PORT_GAME_DONE the new save puts off no delete from then on. At
   PORT_GAME_SET_LENGTH the game has not heard of the fault and may delete the old
   save next, which has to wait then, even if the new file is empty.
   Takes port_save_lock itself (save_renames.c). */
void port_save_file_failed(const char *host_path, enum port_game_step step);

#endif
