/* Kill volumes start enabled on each map. Scripts can disable individual volumes and turn them back on. */

#ifndef KILL_VOLUMES_H
#define KILL_VOLUMES_H

#include "base_definitions.h"

enum { k_kill_volume_word_count = 8 };

/* Game state holds one disable bit per kill volume, indexed by the trigger volume's kill_volume_index. */
struct s_kill_volume_globals
{
	dword bits[k_kill_volume_word_count];
	/* This flag stays set from kill_volumes_begin_map to kill_volumes_end_map. */
	bool enabled;
};

extern s_kill_volume_globals *g_kill_volume_globals;

#endif
