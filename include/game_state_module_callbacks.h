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
	void havok_body_add_contact_listener(long value);
};

void simulation_world_disconnect(c_simulation_world_state *world);
void objects_detach_simulation_entities(void);
void breakable_surface_forget_groups(void);
void game_engine_clear_simulation_entities(void);
void __stdcall simulation_watcher_after_game_state_load(void *a, dword b);
void __stdcall simulation_world_rebuild_players(void *a);
__declspec(noinline) void __stdcall sound_playback_stop(long datum, long count);
void sound_driver_stop_all_channels(void);
void looping_sounds_delete_all(void);
void __stdcall player_slots_list_local_players(void *c, void *a, void *b);
void __stdcall players_rebind_to_controllers(void *a, void *c);
void __stdcall bink_close_decoder(void *p);
void bink_release_memory(void);
struct s_tag_iterator;
struct s_sound_driver_volumes;
void sound_effect_tracks_restore(void);
void havok_bsp_remove_body(void);
void havok_bsp_release_references(void);
void havok_bsp_create_structure_shapes(void);
void havok_objects_rebuild(void);
void __stdcall decal_vertex_cache_on_block_delete(long index);
long __stdcall decal_vertex_cache_block_is_busy(long index);

/* Resets the sound clock and stops playback unless flag 0x20 allows it to continue. That flag keeps class
   0x20 and, with flag 0x40, class 0x26. Other classes need a 1 at offset 0x4c and playback state 1 to
   4. */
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
