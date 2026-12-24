// @flags /O2 /Gr
/* A structure BSP switch notifies the game subsystems and replaces the current section's geometry,
   collision data and baked lighting. */

#include "game_subsystem_callbacks.h"
#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
#include "counters_storage.h"

struct s_structure_bsp_reference;
struct s_bsp3d;
struct s_slot_entry_list;
extern s_bsp3d *g_structure_bsp3d;
extern s_slot_entry_list *g_structure_collision_bsp;
extern s_connection_counter g_main_time_last_frame_vblank_count;

void __stdcall object_placement_on_bsp_change(short bsp_index);
void game_bsp_end();
void game_bsp_begin();
bool cache_files_load_structure_bsp(s_structure_bsp_reference *bsp);
void cache_files_unload_structure_bsp(s_structure_bsp_reference *bsp);
void structure_bsp_build_instance_shapes(long tag_index);

/* Pass NONE to leave the current BSP. The game index can change during game_bsp_end, so read it again
   before deciding whether to start the requested BSP. */
// @retail 0x11c1b0 standard
bool __stdcall structure_change(short bsp_index, bool unload_previous)
{
    short requested_index = bsp_index;
    bsp_index = g_current_game_options->index;
    short previous_index = bsp_index;
    bool result = false;
    if (requested_index == NONE || (requested_index >= 0 && requested_index < *(long *)((byte *)g_scenario + 0x210)))
    {
        if (g_scenario_loaded_structure == requested_index && previous_index == requested_index)
            return true;
        for (dword subsystem_index = 0; subsystem_index < 68; subsystem_index++)
        {
            if (g_game_subsystem_callback_table[subsystem_index].before_bsp_change)
                g_game_subsystem_callback_table[subsystem_index].before_bsp_change(requested_index);
        }
        if (previous_index != NONE && previous_index != requested_index)
        {
            game_bsp_end();
            bsp_index = g_current_game_options->index;
        }
        if (g_scenario_loaded_structure != NONE && g_scenario_loaded_structure != requested_index)
        {
            if (unload_previous)
            {
                cache_files_unload_structure_bsp((s_structure_bsp_reference *)(*(byte **)((byte *)g_scenario + 0x214) + g_scenario_loaded_structure * 0x44));
            }
            g_scenario_loaded_structure = NONE;
            g_loaded_level_section = NULL;
            g_level_baked_lighting = NULL;
            g_structure_collision_bsp = NULL;
            g_structure_bsp3d = NULL;
        }
        bool loaded = true;
        if (g_scenario_loaded_structure != requested_index)
        {
            byte *reference = *(byte **)((byte *)g_scenario + 0x214) + requested_index * 0x44;
            g_loaded_level_section = NULL;
            g_level_baked_lighting = NULL;
            g_structure_collision_bsp = NULL;
            g_structure_bsp3d = NULL;
            g_scenario_loaded_structure = requested_index;
            if (cache_files_load_structure_bsp((s_structure_bsp_reference *)reference))
            {
                structure_bsp_build_instance_shapes(*(long *)(reference + 0x14));
                long lightmap_index = *(long *)(reference + 0x1c);
                if (lightmap_index != NONE)
                    g_level_baked_lighting = (s_structure_bsp_globals *)g_tag_instances[lightmap_index & 0xffff].bytes;
                else
                    g_level_baked_lighting = NULL;
                g_loaded_level_section = (s_match_globals *)g_tag_instances[*(long *)(reference + 0x14) & 0xffff].bytes;
                g_structure_collision_bsp = *(s_slot_entry_list **)((byte *)g_loaded_level_section + 0x18);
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
        g_main_time_last_frame_vblank_count = g_counters_storage.current;
        result = loaded;
    }
    return result;
}
