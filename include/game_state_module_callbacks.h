/* The functions of other files that the module callbacks of the game state call before and after a save or a
   load (game_state_module_callbacks.cpp), and the callbacks that they set in tables of the game state. */

#ifndef GAME_STATE_MODULE_CALLBACKS_H
#define GAME_STATE_MODULE_CALLBACKS_H

#include "base_definitions.h"
#include "data_array.h"
#include "object_queries.h"
#include "simulation_view_records.h"

struct s_havok_body_observer_list
{
	void havok_body_add_contact_listener(long listener);
};

void objects_detach_simulation_entities(void);
void breakable_surface_forget_groups(void);
void game_engine_clear_simulation_entities(void);
void __stdcall simulation_watcher_after_game_state_load(void *watcher, dword flags);
void __stdcall simulation_world_rebuild_players(void *world_address);
__declspec(noinline) void __stdcall sound_playback_stop(long sound_index, long reason);
void sound_driver_stop_all_channels(void);
void looping_sounds_delete_all(void);
void __stdcall player_slots_list_local_players(void *player_entries, void *machine_address, void *player_count);
void __stdcall players_rebind_to_controllers(void *local_machine_address, void *player_options);
void __stdcall bink_close_decoder(void *decoder);
void bink_release_memory(void);
void sound_effect_tracks_restore(void);
void havok_bsp_remove_body(void);
void havok_bsp_create_structure_shapes(void);
void havok_objects_rebuild(void);
void __stdcall decal_vertex_cache_on_block_delete(long index);
long __stdcall decal_vertex_cache_block_is_busy(long index);

/* A revert can keep music and eligible loops playing across the load. */
void __stdcall sounds_after_load(dword flags);

/* Before a load and at the end of a map, unmarks the looping sound that is the active one of its tag. */
void __stdcall object_looping_sounds_before_load(dword flags);

void __fastcall decal_vertex_cache_initialize();

extern byte g_simulation_loading_game_state;
extern byte g_camera_observer_was_reset;
extern byte g_resource_loading_full_wait_requested;
extern byte g_main_time_vblank_sync_overridden;
extern s_record_pool *g_impacts;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
extern void *g_havok_bsp_contact_listener;

#endif
