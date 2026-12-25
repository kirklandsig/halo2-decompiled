// @flags /O2 /Ob1 /Gr
/* The camera of the first local player, for code that needs a single viewer. */

#include "base_definitions.h"
#include "globals.h"
#include "local_cameras.h"

enum
{
	k_local_player_count = 4
};

static inline long local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < k_local_player_count; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Returns the camera of the first local user who has a player, or null if there is none or it is not active.
// @retail 0x125360
s_local_camera *local_camera_get_first_player(void)
{
	s_local_camera *result = NULL;

	if (local_player_first_index() != NONE)
	{
		result = local_camera_get(local_player_first_index());
		if (result && !result->active)
		{
			result = NULL;
		}
	}
	return result;
}
