// @flags /O2 /Gr
/* The start-up callback of the camera observer, which moves the view of each local player. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"

// Allocates the record of where the local cameras are, in the game state: the level part, then the cluster of
// each of the four players. local_cameras_store_clusters fills it before a save.
// @retail 0x16efb0
void camera_observer_initialize(void)
{
	g_camera_observer_saved_clusters = (long *)game_state_reserve_block("unknown", "unknown", 0x14);
}
