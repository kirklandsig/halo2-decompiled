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

void network_session_manager_reset(void);
void simulation_leave_map(void);
void simulation_begin_map(void);
void simulation_world_disconnect(c_simulation_world_state *world);
void objects_detach_simulation_entities(void);
void breakable_surface_forget_groups(void);
void game_engine_clear_simulation_entities(void);
void __stdcall game_engine_on_authority_change(void *p);
void __stdcall simulation_watcher_after_game_state_load(void *a, dword b);
void __stdcall simulation_world_rebuild_players(void *a);
__declspec(noinline) void __stdcall sound_playback_stop(long datum, long count);
void sound_effects_delete_all(void);
void sound_driver_stop_all_channels(void);
void sound_system_update_while_waiting(void);
void looping_sounds_delete_all(void);
void __stdcall player_slots_list_local_players(void *c, void *a, void *b);
void __stdcall players_rebind_to_controllers(void *a, void *c);
void camera_modes_reset(void);
void __stdcall camera_scripting_set_enabled(byte value);
void __stdcall bink_close_decoder(void *p);
void bink_release_memory(void);
void location_find_for_position(s_location *location, point3f const *point);
void __stdcall camera_observer_reset(void *player);
long __stdcall looping_sound_find_by_tag(long value);
bool __fastcall looping_sound_has_detached_track(long value);
void looping_sound_set_active_instance(long tag_index, long looping_sound_index);
struct s_tag_iterator;
long cache_list_find_next(s_tag_iterator *iterator);
struct s_sound_driver_volumes;
void sound_driver_set_volumes(s_sound_driver_volumes const *volumes);
void sound_effect_tracks_restore(void);
void __stdcall sound_listener_update_environments(real value);
void havok_objects_detach_all(void);
void havok_bsp_remove_body(void);
void havok_bsp_release_references(void);
void havok_bsp_create_structure_shapes(void);
void __stdcall havok_world_add_entity(void *p, bool value);
void havok_objects_rebuild(void);
void __stdcall player_request_state_save_profiles(dword value);
void __stdcall callback_ignore_argument(dword value);
void __stdcall decal_vertex_cache_on_block_delete(long index);
long __stdcall decal_vertex_cache_block_is_busy(long index);
long __stdcall firing_position_hash_owner_key(long key);
bool __stdcall firing_position_is_same_key(long a, long b);
void __fastcall hud_messages_clear_all(void);

#endif
