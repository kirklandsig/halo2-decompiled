#ifndef KILL_VOLUMES_H
#define KILL_VOLUMES_H

#include "base_definitions.h"

/* the enabled kill volumes: a bit vector of 256 bits, allocated from the game
   state (src/biped_lunge_and_ragdoll.cpp); the scripts set bits (2a0d70) */
struct s_kill_volume_globals
{
	dword bits[8];
	bool enabled;
};

extern s_kill_volume_globals *g_kill_volume_globals;

#endif
