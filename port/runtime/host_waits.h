/* port/runtime/host_waits.h: how long the game's thread waited for another
   one, as a plain C call for the port's host code (game_waits.c).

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
	PORT_WORK_LEVEL,      /* a map read: textures, shapes, sounds, animations */
	PORT_WORK_COPY,       /* a map's copy written, or on its way to the disk */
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

#ifdef __cplusplus
}
#endif

#endif
