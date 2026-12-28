/* A file whose disk went away while the game had it open (lost_files.c), for
   files.c. Include after the host's declarations and runtime.h. */
#ifndef PORT_RUNTIME_LOST_FILES_H
#define PORT_RUNTIME_LOST_FILES_H

struct port_file; /* save_files.h */

/* a file with a lasting_path is open, with these flags: notes what it takes to open it again */
void port_file_lasts(struct port_file *file, int open_flags);
/* Adds SIZE bytes that were just written to the sum of what the file holds. The file's position is behind them. */
void port_file_wrote(struct port_file *file, const void *bytes, DWORD size);
/* whether a read or a write may use the file as it is now; else errno is EIO after a flush that failed, or EBADF, which
   is no fault of the disk's */
int port_file_usable(struct port_file *file, enum port_drive_use use);
/* A flush of the file failed with this error. If its disk is lost, the last writes may be too: the next read or write
   opens the file anew. */
void port_file_flush_failed(struct port_file *file, int error);
/* After a call on the file that failed with errno because its disk was lost: opens the file anew. For a file of z: or n:
   it waits until the disk is back; on another drive it tries once, after port_copies_waited. Returns 1 when the call may
   be tried again; else 0, with errno for the caller to report: as it was, or EBADF. */
int port_file_found_again(struct port_file *file, enum port_drive_use use);
/* Returns whether a call that failed with errno on one of the player's own maps may be tried again: when the disk of the
   copies was away too, for which it waits, or when the map's own disk is back by now. 0 for the files of other drives
   and for a call that failed for another reason than a lost disk. errno stays. */
int port_copies_waited(char drive, enum port_drive_use use);
/* a disk that is there and fails answers each new opening the same way: so many tries for one call */
#define PORT_FOUND_AGAIN_MOST 2

#endif
