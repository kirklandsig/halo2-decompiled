// @flags /O2 /Gr
/* A structure BSP switch notifies the game subsystems and replaces the current section's geometry,
   collision data and baked lighting. */

#include "game_subsystem_callbacks.h"
#include "base_definitions.h"
#include "globals.h"
#include "layout_checks.h"
#include "link_connection.h"
#include "counters_storage.h"
#include "scenario_structure_change.h"
#include "structure_location.h"
#include "breakable_surface_groups.h"
#include "scenario_object_placement.h"
#include "game_bsp_end.h"
#include "game_bsp_begin.h"
#include "map_tags_and_load_progress.h"
#include "resource_requests.h"

#define k_structure_bsp_reference_size ((long)sizeof(s_structure_bsp_reference))

struct s_structure_bsp_reference;
struct s_bsp3d;

/* Switches the game to the requested BSP or leaves the current BSP if given NONE.
   The game tracks the active BSP separately from the loaded geometry. game_bsp_end clears the
   active index, so read it again before deciding whether to begin. A failed load leaves no BSP loaded. */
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

		/* Notify subsystems of the pending switch and leave the active BSP. */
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

		/* Clear and optionally unload the previously loaded structure BSP. */
		if (g_scenario_loaded_structure != NONE && g_scenario_loaded_structure != requested_index)
		{
			if (unload_previous)
			{
				cache_files_unload_structure_bsp((s_structure_bsp_reference *)(g_scenario->structures +
					g_scenario_loaded_structure * k_structure_bsp_reference_size));
			}
			g_scenario_loaded_structure = NONE;
			g_loaded_level_section = NULL;
			g_level_baked_lighting = NULL;
			g_structure_collision_bsp = NULL;
			g_structure_bsp3d = NULL;
		}

		/* Load the requested structure BSP and bind its lightmap and collision data. */
		bool loaded = true;
		if (g_scenario_loaded_structure != requested_index)
		{
			byte *reference = g_scenario->structures + requested_index * k_structure_bsp_reference_size;
			g_loaded_level_section = NULL;
			g_level_baked_lighting = NULL;
			g_structure_collision_bsp = NULL;
			g_structure_bsp3d = NULL;
			g_scenario_loaded_structure = requested_index;
			if (cache_files_load_structure_bsp((s_structure_bsp_reference *)reference))
			{
				structure_bsp_build_instance_shapes(*(long *)(reference + (long)offsetof(s_structure_bsp_reference, bsp_tag_index)));
				long lightmap_index = *(long *)(reference + (long)offsetof(s_structure_bsp_reference, lightmap_tag_index));
				if (lightmap_index != NONE)
					g_level_baked_lighting = (s_lightmap_tag_view *)g_tag_instances[lightmap_index & 0xffff].bytes;
				else
					g_level_baked_lighting = NULL;
				g_loaded_level_section = (s_structure_bsp_tag *)g_tag_instances[
					*(long *)(reference + (long)offsetof(s_structure_bsp_reference, bsp_tag_index)) & 0xffff].bytes;
				g_structure_collision_bsp = *(s_collision_surface_list **)
					((byte *)g_loaded_level_section + (long)offsetof(s_structure_bsp_tag, bsp));
				g_structure_bsp3d = (s_bsp3d *)g_structure_collision_bsp;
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
		// Exclude the time spent switching BSPs from the next frame, even if loading failed.
		g_main_time_last_frame_vblank_count = g_counters_storage.current;
		result = loaded;
	}
	return result;
}
