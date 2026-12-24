// @flags /O2 /Gr
/* CAMERA_OBSERVER_INITIALIZE.CPP: a lifecycle callback (entry 36, initialize) */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"

// Allocates the record of the structure and the cluster of each local camera in the game state.
// @retail 0x16efb0
void camera_observer_initialize(void)
{
	g_camera_observer_saved_clusters = (long *)game_state_reserve_block("unknown", "unknown", 0x14);
}
