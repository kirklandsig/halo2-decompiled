/* A file whose disk went away while the game had it open (lost_files.c), for
   files.c. Include after the host's declarations and runtime.h. */
#ifndef PORT_RUNTIME_LOST_FILES_H
#define PORT_RUNTIME_LOST_FILES_H

struct port_file; /* save_files.h */

/* the file is open now, with these flags: notes what it takes to open it again */
void port_file_lasts(struct port_file *file, int open_flags);
/* whether the file's own opening may be of no use any more: some disk has come back since, or the file cannot be flushed */
int port_file_is_dead(const struct port_file *file);
/* Adds SIZE bytes that were just written, up to the file's position, to the sum of what the file holds. Files that need no
   sum, or can have none as they are written, are left without one. */
void port_file_wrote(struct port_file *file, const void *bytes, DWORD size);
/* whether a read or a write may use the file as it is now; else errno is EIO after a flush that failed, or EBADF, which
   is no fault of the disk's */
int port_file_usable(struct port_file *file, enum port_drive_use use);
/* A flush of the file failed with this error. If its disk is lost, the last writes may be too: the next read or write
   tries to open the file anew. */
void port_file_flush_failed(struct port_file *file, int error);
/* After a read or a write that failed with errno: if the disk of the file is lost, opens the file anew. For a file of z: or
   n: it waits until the disk is back; on another drive it tries once, after port_copies_waited. Returns 1 when the call may
   be tried again; else 0, with errno for the caller to report: as it was, or EBADF. */
int port_file_found_again(struct port_file *file, enum port_drive_use use);
/* Returns whether a call that failed with errno on one of the player's own maps or on a save may be tried again: when the
   disk of the copies was away too, for which it waits, or when the file's own disk is back by now. 0 for the files of z:
   and n: and for a call that failed for another reason than a lost disk. errno stays. */
int port_copies_waited(char drive, enum port_drive_use use);
/* Before a call that names something on this drive: waits if its disk is away. On z: and n: that is a wait for their own
   disk, on any other drive for the disk of the copies, and only if that one is away too. Without the wait the call would
   find nothing, and the game would take that for the truth. errno stays. */
void port_name_waits(char drive);
/* a turn of a loop in which the game waits for a file: while a disk is away, has the window answer and rests a little */
void port_away_turn(void);
/* so often a call of the game's that failed may be made once more. A disk that is there and fails gives the same error each
   time */
#define PORT_FOUND_AGAIN_MOST 2

#endif
