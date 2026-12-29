/* A file whose disk went away while the game had it open (lost_files.c): for
   the runtime's files that open, flush or name files and saves, and for the
   game's waiting loops (clock_threads.c). Include after the host's
   declarations and runtime.h. */
#ifndef PORT_RUNTIME_LOST_FILES_H
#define PORT_RUNTIME_LOST_FILES_H

struct port_file; /* save_files.h */

/* Notes what it takes to open the file anew later: these flags, and how often a disk had come back by now. Call it each time
   the file has been opened. */
void port_file_lasts(struct port_file *file, int open_flags);
/* Returns whether the file's descriptor may be of no use any more: some disk, its own or another, has come back since it was
   opened, or the file cannot be flushed. */
int port_file_is_dead(const struct port_file *file);
/* Adds SIZE bytes that were just written, up to the file's position, to the checksum of the bytes written from the
   start.
   The sum checks those bytes when the disk comes back. Bytes beyond them do not affect the result.
   Files that need no sum, or can have none as they are written, are left without one. */
void port_file_wrote(struct port_file *file, const void *bytes, DWORD size);
/* Returns 1 if the requested read or write may use the file now. Otherwise returns 0 and sets errno.
   A recorded flush failure gives EIO. If the contents are in doubt, the game can still read a map copy.
   A write at the beginning clears the doubt. Other operations while in doubt give EBADF, which does not
   indicate a disk fault. */
int port_file_usable(struct port_file *file, enum port_drive_use use);
/* Marks a file that can be reopened if this flush error indicates a lost disk.
   The last writes may be lost too. The next read or write that reaches port_file_usable
   tries to reopen the file. An unbuffered write first reports any outstanding flush error and fails. */
void port_file_flush_failed(struct port_file *file, int error);
/* Opens the file anew if its disk is lost. Call it after a read or a write that failed with errno.
   On z: or n: it waits for the disk. If the folder remains visible but the disk does not answer,
   only a map copy read keeps treating the disk as lost after PORT_SILENT_MOST_MS.
   On another drive it tries once after port_copies_waited.
   Returns 1 when the call may be tried again, else 0 with the original errno or EBADF. */
int port_file_found_again(struct port_file *file, enum port_drive_use use);
/* Waits for the disk of the maps' copies if that is away too. Call it after a call on one of the player's own maps or on a
   save that failed with errno. Returns 1 if the failed call may be tried again: after such a wait, or when the file's own
   disk is there by now. Returns 0 for the files of z: and n: and for a call that failed for another reason than a lost disk.
   errno stays. */
int port_copies_waited(char drive, enum port_drive_use use);
/* Before a call that names something on this drive: waits if its disk is away. On z: and n: that is a wait for their own
   disk, on any other drive for the disk of the copies, and only if that one is away too. Without the wait the call would
   find nothing, and the game would take that for the truth. errno stays. */
void port_name_waits(char drive);
/* After a call that names something on this drive and failed with this error: if the disk was lost in the middle of the call,
   waits as port_name_waits does. Returns 1 if the call may be made once more. *TRIES, 0 at first, counts these questions
   within one call of the game's. */
int port_name_again(char drive, int error, int *tries);
/* a turn of a loop in which the game waits for a file: while a disk is away, has the window answer and rests a little */
void port_away_turn(void);
/* so often a call of the game's that failed may be made once more. A disk that is there and fails gives the same error each
   time */
#define PORT_FOUND_AGAIN_MOST 2

#endif
