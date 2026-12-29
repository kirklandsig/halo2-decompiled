/* port/runtime/host_waits.h: how long the game's thread waited for another
   one (game_waits.c), and the wait for a disk that is away (lost_files.c), as
   plain C calls for the port's host code.

   The game waits in loops that ask a flag again and again and give up the
   processor in between (SwitchToThread). The thread stays busy meanwhile, so
   its processor time cannot tell such a wait from work. These counts can.

   C calling convention on both sides and no platform type, so host code and a
   game object can include it alike. */
#ifndef PORT_HOST_WAITS_H
#define PORT_HOST_WAITS_H

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

/* What the file thread was doing while the game waited. It may be
   working on the requested file or finishing an earlier request. */
enum port_file_work
{
	PORT_WORK_NONE,       /* no file: memory of the texture cache, or another thread */
	PORT_WORK_CHECKPOINT, /* one of the two files with a level's last checkpoints */
	PORT_WORK_LEVEL,      /* a read from the disc drive or a map's copy */
	PORT_WORK_COPY,       /* a disc file or map's copy written, flushed or closed */
	PORT_WORK_SAVE,       /* a profile or a saved game */
	PORT_WORK_FILE,       /* any other file */
	PORT_WORKS
};

struct port_game_waits
{
	unsigned long long ns[PORT_WORKS]; /* elapsed nanoseconds by kind of file work */
	unsigned long long own_ns;         /* CPU nanoseconds spent in all waiting loops */
};

/* Call from the game's thread. The first call starts counting its waits.
   Each call copies the cumulative totals into *out without resetting them. */
void PORT_HOST_CALL port_host_game_waits(struct port_game_waits *out);

/* Whether a call on a file waits now for a disk that is away (lost_files.c), on any thread. The game makes no frame
   once it needs what that call is for, until the disk is back. */
int PORT_HOST_CALL port_host_disk_away(void);

/* A wait for a disk by host code that reads a file of the player's own copy
   of the game itself, as the film player does. All 0 at the beginning; the
   caller changes nothing in it. */
struct port_disk_wait
{
	char away_drive; /* the drive of the copies of the maps that is waited for, or 0 */
	int tries;       /* how often the file was to be tried again with no disk away */
};

enum port_disk_answer
{
	PORT_DISK_FAILS, /* the file cannot be read. The player has been told if its disk is away or fails */
	PORT_DISK_WAITS, /* the disk is away: ask once more. The call has rested for a moment */
	PORT_DISK_BACK   /* open the file anew and try again */
};

/* Return the next action after an open or read fails on drive d:.
   Pass the errno value from the failed operation as ERROR.
   Start with a zeroed wait record and keep it across retries.

   On PORT_DISK_WAITS, call this function again with the same record
   and error. On PORT_DISK_BACK, reopen the file and try again.
   On PORT_DISK_FAILS, give up.

   The call starts a wait if the error indicates that drive d: is
   missing or failing and a drive that holds map copies is also missing.
   After two retries without a wait, the next failure ends the attempts.
   If its folder is still visible but a trial write fails with ENOENT
   or a disk error, the runtime treats it as missing for up to 12 seconds.
   Other write errors count as an answer from the disk.
   Otherwise the call decides at once.
   On the thread that draws the frames, the window stays responsive
   during the wait. */
enum port_disk_answer PORT_HOST_CALL port_host_disc_wait(struct port_disk_wait *wait, int error);

/* Ends a wait early, after the answer PORT_DISK_WAITS. After any other
   answer there is no wait, and the call does nothing. */
void PORT_HOST_CALL port_host_disc_wait_left(struct port_disk_wait *wait);

#ifdef __cplusplus
}
#endif

#endif
