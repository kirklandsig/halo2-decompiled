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

/* what the thread that does the game's file work had in hand while the game
   waited. (Often what the game waits for, and else what stands before it) */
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
	unsigned long long ns[PORT_WORKS]; /* by the clock, since the first call */
	unsigned long long own_ns;         /* the processor time the loops took of it */
};

/* The waits of the calling thread, which is the game's from its first call
   on: before that, nothing is counted. */
void PORT_HOST_CALL port_host_game_waits(struct port_game_waits *out);

#ifdef __cplusplus
}
#endif

#endif
