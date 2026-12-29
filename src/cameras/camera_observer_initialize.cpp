// @flags /O2 /Gr
/* The start-up callback of the camera observer, which moves the view of each local player. */

#include "game_state_memory.h"
#include "globals.h"
#include "camera_observer_initialize.h"

// Reserves space in the saved game state for the index of the loaded structure (part of the level),
// followed by one cluster index for each of the four local cameras. A cluster is a room-sized region
// used for visibility. In the same structure, a player who has spawned but has no unit can request
// resources near the cluster saved by local_cameras_store_clusters.
// @retail 0x16efb0
void camera_observer_initialize(void)
{
	g_camera_observer_saved_clusters = (long *)game_state_reserve_block("unknown", "unknown",
		(1 + k_local_player_limit) * (long)sizeof(long));
}
