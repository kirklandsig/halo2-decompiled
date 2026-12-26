/* Saving and restoring the simulation, local players, sounds, movies, physics and decals around a checkpoint. */

#ifndef GAME_STATE_MODULE_CALLBACKS_H
#define GAME_STATE_MODULE_CALLBACKS_H

#include "base_definitions.h"
#include "data_array.h"
#include "object_queries.h"
#include "simulation_view_records.h"

/* The level body holds the contact listener while the structure is in the physics world. */
struct s_havok_body_observer_list
{
	void havok_body_add_contact_listener(long listener);
};

extern byte g_simulation_loading_game_state;
extern byte g_camera_observer_was_reset;
extern byte g_resource_loading_full_wait_requested;
extern byte g_main_time_vblank_sync_overridden;
extern s_record_pool *g_impacts;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
extern void *g_havok_bsp_contact_listener;

/* A profile load can turn a network game into a local one. Clear links to the old simulation. */
void objects_detach_simulation_entities(void);
void breakable_surface_forget_groups(void);
void game_engine_clear_simulation_entities(void);

/* Finds the local machine in the loaded state and rebuilds the player list.
   With k_load_local_machine_only set, discards the other machines. */
void __stdcall simulation_watcher_after_game_state_load(void *watcher_address, dword flags);

/* Replaces the world's player list with everyone who has not left. */
void __stdcall simulation_world_rebuild_players(void *world_address);

/* Fills space for k_game_player_limit local entries and returns the machine address and signed-in count. */
void __stdcall player_slots_list_local_players(void *player_entries, void *machine_address, void *player_count);

/* Matches loaded players to options, preferring local matches by identity and then by controller. */
void __stdcall players_rebind_to_controllers(void *local_machine_address, void *player_options);

void __stdcall bink_close_decoder(void *movie);
void bink_release_memory(void);

/* Releases the voice and chunk, reports the stop reason to the source and deletes the sound. */
__declspec(noinline) void __stdcall sound_playback_stop(long sound_index, long reason);
void sound_driver_stop_all_channels(void);
void looping_sounds_delete_all(void);

/* Clears the active marker on each looping sound's tag before a load or at map end. */
void __stdcall object_looping_sounds_before_load(dword flags);

/* A revert can keep music and loops with split sends. Cinematic music needs its own keep flag too. */
void __stdcall sounds_after_load(dword flags);

/* Restarts active sound effect tracks at the loaded time. */
void sound_effect_tracks_restore(void);

void havok_bsp_remove_body(void);
void havok_bsp_create_structure_shapes(void);

/* Replaces old components, puts resting islands to sleep and records the rebuild tick. */
void havok_objects_rebuild(void);

void __fastcall decal_vertex_cache_initialize();

/* Evicts all decals sharing the block's vertices. */
void __stdcall decal_vertex_cache_on_block_delete(long index);

/* Returns nonzero if the decal owning the block is permanent or protected from eviction. */
long __stdcall decal_vertex_cache_block_is_busy(long index);

#endif
