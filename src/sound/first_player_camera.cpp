// @flags /O2 /Ob1 /Gr
/* The first local player's sound listener follows the player's camera.
   Sound uses the listener's cluster to place a door sound on that player's side of the portal. */

#include "base_definitions.h"
#include "main_messages.h"
#include "local_cameras.h"

// Returns the camera of the first local user who has a player, or null if there is none or it is not active.
// @retail 0x125360
s_local_camera *local_camera_get_first_player(void)
{
	s_local_camera *result = NULL;

	if (local_player_first_index() != NONE)
	{
		// Keep the second lookup for the original compiler.
		result = local_camera_get(local_player_first_index());
		if (result && !result->active)
		{
			result = NULL;
		}
	}
	return result;
}
