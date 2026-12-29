// @flags /O2 /Gr
/* Lists the functions that release and set up each subsystem's memory in the heap that they share.
   A memory stage is a division of that heap among the subsystems. The kind of game determines the stage.
   Maps with the same stage share the allocations.
   When the stage changes, game_memory_switch_stage calls the dispose functions and frees the old heap
   if there was one. It creates a new heap and calls the initialize functions with the stage from
   game_memory_select_stage. */

#include "base_definitions.h"
#include "game_memory_stage_callbacks.h"
#include "network_memory_dispose.h"
#include "network_memory_initialize.h"
#include "ui_heap_setup.h"
#include "saved_game_locations.h"
#include "online_storage.h"
#include "sound_wma_memory.h"
#include "animation_cache.h"
#include "geometry_cache_memory.h"

void voice_memory_dispose(void);
void __stdcall voice_memory_initialize(long stage);

// How one subsystem gives its memory back and gets it anew for a stage (e_game_memory_stage).
// main_map_resources.cpp has a declaration of its own, which preserves the compiler's function order.
struct s_callback_pair
{
	void (*dispose)(void);
	void (__stdcall *initialize)(long stage);
};

// All subsystems that share the heap, in the order in which both passes visit them.
s_callback_pair g_game_memory_stage_callback_table[] =
{
	{ network_memory_dispose, network_memory_initialize },
	{ user_interface_memory_pool_release, user_interface_memory_pool_create },
	{ saved_game_memory_dispose, saved_game_memory_initialize },
	{ voice_memory_dispose, voice_memory_initialize },
	{ online_result_upload_memory_dispose, online_result_upload_memory_initialize },
	{ sound_wma_memory_dispose, sound_wma_memory_initialize },
	{ animation_cache_memory_dispose, animation_cache_memory_initialize },
	{ geometry_cache_memory_dispose, geometry_cache_memory_initialize },
};
