#include "game_subsystem_callbacks.h"
#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
// @flags /O2 /Gr
#include "counters_storage.h"

struct s_structure_bsp_reference;
struct s_bsp3d;
struct s_slot_entry_list;
extern s_bsp3d *g_structure_bsp3d;
extern s_slot_entry_list *g_structure_collision_bsp;
extern s_connection_counter g_main_time_last_frame_vblank_count;

void __stdcall object_placement_on_bsp_change(short arg_0);
void game_bsp_end();
void game_bsp_begin();
bool cache_files_load_structure_bsp(s_structure_bsp_reference *arg_0);
void cache_files_unload_structure_bsp(s_structure_bsp_reference *arg_0);
void structure_bsp_build_instance_shapes(long arg_0);

/* switches the loaded structure bsp to bsp_index (NONE unloads it); bsp_index then holds the
   game's current bsp index, read again after game_bsp_end */
// @retail 0x11c1b0 standard
bool __stdcall structure_change(short bsp_index, bool arg_1)
{
    short requested_index = bsp_index;
    bsp_index = g_current_game_options->index;
    short local_0 = bsp_index;
    bool result = false;
    if (requested_index == NONE || (requested_index >= 0 && requested_index < *(long *)((byte *)g_scenario + 0x210)))
    {
        if (g_scenario_loaded_structure == requested_index && local_0 == requested_index)
            return true;
        for (dword local_2 = 0; local_2 < 68; local_2++)
        {
            if (g_game_subsystem_callback_table[local_2].before_bsp_change)
                g_game_subsystem_callback_table[local_2].before_bsp_change(requested_index);
        }
        if (local_0 != NONE && local_0 != requested_index)
        {
            game_bsp_end();
            bsp_index = g_current_game_options->index;
        }
        if (g_scenario_loaded_structure != NONE && g_scenario_loaded_structure != requested_index)
        {
            if (arg_1)
            {
                cache_files_unload_structure_bsp((s_structure_bsp_reference *)(*(byte **)((byte *)g_scenario + 0x214) + g_scenario_loaded_structure * 0x44));
            }
            g_scenario_loaded_structure = NONE;
            g_loaded_level_section = NULL;
            g_level_baked_lighting = NULL;
            g_structure_collision_bsp = NULL;
            g_structure_bsp3d = NULL;
        }
        bool local_1 = true;
        if (g_scenario_loaded_structure != requested_index)
        {
            byte *local_4 = *(byte **)((byte *)g_scenario + 0x214) + requested_index * 0x44;
            g_loaded_level_section = NULL;
            g_level_baked_lighting = NULL;
            g_structure_collision_bsp = NULL;
            g_structure_bsp3d = NULL;
            g_scenario_loaded_structure = requested_index;
            if (cache_files_load_structure_bsp((s_structure_bsp_reference *)local_4))
            {
                structure_bsp_build_instance_shapes(*(long *)(local_4 + 0x14));
                long local_6 = *(long *)(local_4 + 0x1c);
                if (local_6 != NONE)
                    g_level_baked_lighting = (s_structure_bsp_globals *)g_tag_instances[local_6 & 0xffff].bytes;
                else
                    g_level_baked_lighting = NULL;
                g_loaded_level_section = (s_match_globals *)g_tag_instances[*(long *)(local_4 + 0x14) & 0xffff].bytes;
                g_structure_collision_bsp = *(s_slot_entry_list **)((byte *)g_loaded_level_section + 0x18);
                g_structure_bsp3d = (s_bsp3d *)g_structure_collision_bsp;
            }
            else
            {
                g_scenario_loaded_structure = NONE;
                local_1 = false;
                goto local_5;
            }
        }
        if (bsp_index != requested_index)
            game_bsp_begin();
    local_5:
        g_main_time_last_frame_vblank_count = g_counters_storage.current;
        result = local_1;
    }
    return result;
}
