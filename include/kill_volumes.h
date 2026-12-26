/* Kill volumes start enabled on each map. Scripts can disable individual volumes and turn them back on. */

#ifndef KILL_VOLUMES_H
#define KILL_VOLUMES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "trigger_volumes.h"

enum
{
	k_kill_volume_word_shift = 5,
	k_kill_volume_bit_mask = 31,
	k_kill_volume_word_count = 8
};

/* Game state holds one disable bit per kill volume. A trigger volume's kill_volume_index selects the bit,
   or is NONE if the trigger has no kill volume. */
struct s_kill_volume_globals
{
	dword bits[k_kill_volume_word_count];
	/* Set from kill_volumes_begin_map to kill_volumes_end_map. The object test checks only the bits above. */
	bool enabled;
};

extern s_kill_volume_globals *g_kill_volume_globals;

#endif
