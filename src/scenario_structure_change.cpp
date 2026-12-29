// @flags /O2 /Gr
/* Switching level sections (structure BSPs) notifies the game subsystems and replaces
   the current section's geometry, collision data and baked lighting. A tree of planes
   divides the geometry of each section. */

#include "game_subsystem_callbacks.h"
#include "base_definitions.h"
#include "globals.h"
#include "tag_links.h"
#include "link_connection.h"
#include "vertical_blank_counts.h"
#include "scenario_structure_change.h"
#include "structure_location.h"
#include "breakable_surface_groups.h"
#include "scenario_object_placement.h"
#include "game_bsp_end.h"
#include "game_bsp_begin.h"
#include "map_tags_and_load_progress.h"
#include "resource_requests.h"

/* Switches to the requested BSP or leaves the current BSP for NONE, and returns true on success.
   If the requested BSP is already loaded and active, it returns true without notifying subsystems.
   The game tracks the active BSP separately from the loaded geometry. game_bsp_end clears the
   active index, so read it again before deciding whether to begin. A failed load leaves no BSP loaded.
   requested_index keeps the request. bsp_index is reused for the active BSP. */
// @retail 0x11c1b0 standard
bool __stdcall structure_change(short bsp_index, bool unload_previous)
{
	short requested_index = bsp_index;
	bsp_index = g_current_game->active_bsp_index;
	short previous_index = bsp_index;
	bool result = false;
	if (requested_index == NONE || (requested_index >= 0 && requested_index < g_scenario->structure_count))
	{
		if (g_scenario_loaded_structure == requested_index && previous_index == requested_index)
			return true;

		/* Subsystems hear about the switch before the game leaves the active BSP. */
		for (dword subsystem_index = 0; subsystem_index < k_game_subsystem_count; subsystem_index++)
		{
			if (g_game_subsystem_callback_table[subsystem_index].before_bsp_change)
				g_game_subsystem_callback_table[subsystem_index].before_bsp_change(requested_index);
		}
		if (previous_index != NONE && previous_index != requested_index)
		{
			game_bsp_end();
			bsp_index = g_current_game->active_bsp_index;
		}

		/* The old BSP can stay in the cache after the game clears its pointers. */
		if (g_scenario_loaded_structure != NONE && g_scenario_loaded_structure != requested_index)
		{
			if (unload_previous)
			{
				cache_files_unload_structure_bsp(&g_scenario->structure_references[g_scenario_loaded_structure]);
			}
			g_scenario_loaded_structure = NONE;
			g_loaded_level_section = NULL;
			g_level_baked_lighting = NULL;
			g_structure_collision_bsp = NULL;
			g_structure_bsp3d = NULL;
		}

		/* The new BSP supplies the lightmap and collision data. */
		bool loaded = true;
		if (g_scenario_loaded_structure != requested_index)
		{
			// TABLE_ENTRY keeps the byte stride for the incoming section to match the original's code.
			s_structure_bsp_reference *reference =
				TABLE_ENTRY(s_structure_bsp_reference, g_scenario->structure_references, requested_index);
			g_loaded_level_section = NULL;
			g_level_baked_lighting = NULL;
			g_structure_collision_bsp = NULL;
			g_structure_bsp3d = NULL;
			g_scenario_loaded_structure = requested_index;
			if (cache_files_load_structure_bsp(reference))
			{
				structure_bsp_build_instance_shapes(reference->bsp_tag_index);
				long lightmap_index = reference->lightmap_tag_index;
				if (lightmap_index != NONE)
					g_level_baked_lighting = (s_lightmap_tag_view *)g_tag_instances[lightmap_index & k_tag_index_mask].bytes;
				else
					g_level_baked_lighting = NULL;
				g_loaded_level_section = (s_structure_bsp_tag *)g_tag_instances[reference->bsp_tag_index & k_tag_index_mask].bytes;
				// Collision and spatial queries keep separate pointers to the same tree.
				g_structure_collision_bsp = g_loaded_level_section->bsp;
				g_structure_bsp3d = g_loaded_level_section->bsp;
			}
			else
			{
				g_scenario_loaded_structure = NONE;
				loaded = false;
				goto finish_change;
			}
		}

		if (bsp_index != requested_index)
			game_bsp_begin();
	finish_change:
		// Time spent switching BSPs never counts toward the next frame, even if loading failed.
		g_main_time_last_frame_target_vblank = g_vertical_blank_counts.current;
		result = loaded;
	}
	return result;
}
