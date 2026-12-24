/* The game state reserves one bit for each of 256 kill volumes. Each map starts with all bits clear.
   The script handler hs_evaluate_kill_volume_disable sets a bit to disable the corresponding volume.
   The script that enables it again calls kill_volume_clear_disable_flag. */

#ifndef KILL_VOLUMES_H
#define KILL_VOLUMES_H

#include "base_definitions.h"

struct s_kill_volume_globals
{
	dword bits[8];
	/* This flag stays set from kill_volumes_begin_map to kill_volumes_end_map. */
	bool enabled;
};

extern s_kill_volume_globals *g_kill_volume_globals;

#endif
