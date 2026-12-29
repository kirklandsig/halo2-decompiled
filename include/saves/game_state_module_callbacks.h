/* Callbacks that prepare the simulation, local players, sounds, movies, physics and decals for
   saves and loads, and the steps they call. g_game_state_module_callback_table lists all the
   callbacks in order. game_state_module_callbacks.cpp defines only object_looping_sounds_before_load,
   sounds_after_load and the last three functions here. The other functions belong to other files.
   The last three set up the decal vertex cache and control which blocks it can evict and which
   decals it removes. */

#ifndef GAME_STATE_MODULE_CALLBACKS_H
#define GAME_STATE_MODULE_CALLBACKS_H

#include "base_definitions.h"
#include "data_array.h"
#include "object_queries.h"
#include "simulation_view_records.h"

/* The level body holds the contact listener while the structure is in the physics world. */
struct s_physlib_body_observer_list;

extern byte g_simulation_loading_game_state;
extern byte g_camera_observer_was_reset;
extern byte g_resource_loading_full_wait_requested;
extern byte g_main_time_vblank_sync_overridden;
extern s_record_pool *g_impacts;
extern s_physlib_body_observer_list *g_physlib_bsp_rigid_body;
extern void *g_physlib_bsp_contact_listener;

/* Clear the links from objects, breakable surfaces and the game engine to the old simulation.
   A profile load can turn a network game into a local one. */
void objects_detach_simulation_entities(void);
void breakable_surface_forget_groups(void);
void game_engine_clear_simulation_entities(void);

/* Sets the local machine and rebuilds the session tracker's player list.
   Clears the local machine if the world's local address is missing from the saved list.
   With k_load_local_machine_only this machine becomes the only one, in slot zero. It gets the local
   address saved in the game state, or an all-zero address if the state marks that as invalid. */
void __stdcall simulation_watcher_after_game_state_load(void *watcher_address, dword flags);

/* Replaces the world's player list with everyone who has not left. */
void __stdcall simulation_world_rebuild_players(void *world_address);

/* Lists the players signed in on this machine. Supply space for k_variant_player_limit
   s_session_player records. The function clears them all and fills the first ones with the players.
   machine_address receives an s_machine_address and player_count receives a long. */
void __stdcall player_slots_list_local_players(void *player_entries, void *machine_address, void *player_count);

/* Assigns users and controllers to loaded players. It matches them to active s_session_player
   entries from player_slots_list_local_players. Local players get first choice by identity,
   then by controller, then in any order. Any player can take a remaining entry.
   The function finds free user and controller slots for unmatched local players. */
void __stdcall players_rebind_to_controllers(void *local_machine_address, void *signed_in_players);

void __stdcall bink_close_decoder(void *movie);
void bink_release_memory(void);

/* Stops a playing sound and deletes its playback record. Frees its voice and releases any
   lock that keeps the current piece of sound data in the cache. Before deleting the record,
   reports the reason (e_sound_stop_reason) to the source if it has a stop callback. */
__declspec(noinline) void __stdcall sound_playback_stop(long sound_index, long reason);
void sound_driver_stop_all_channels(void);
void looping_sounds_delete_all(void);

/* Clears the selection that lets scripts address a looping sound by tag before a load or at map end.
   Several instances can play the same sound. Clearing is_active_for_tag leaves playback alone.
   The flags argument is unused. */
void __stdcall object_looping_sounds_before_load(dword flags);

/* Resets the sound clock. An initialized sound system always drops all effects.
   It stops playback unless k_load_keep_sounds_flag is set. That flag keeps music.
   Cinematic music also needs k_load_keep_cinematic_music_flag.
   Other sounds survive only if they loop and their class selects separate front and rear effect levels. */
void __stdcall sounds_after_load(dword flags);

/* Requests a restart of each active track's impulse if the track has a playback handle.
   Updates tracks at the loaded time without advancing their clocks. */
void sound_effect_tracks_restore(void);

void physlib_bsp_remove_body(void);
void physlib_bsp_create_structure_shapes(void);

/* Rebuilds the objects' physics components after the caller disposes of the old ones.
   Puts resting islands to sleep and records the rebuild tick. An island is a group of
   physics bodies that wake and sleep together. */
void physlib_objects_rebuild(void);

void __fastcall decal_vertex_cache_initialize();

/* Deletes all decals sharing the vertex block and clears its owner entry. Pass a valid block index. */
void __stdcall decal_vertex_cache_on_block_delete(long index);

/* Returns nonzero if the block's owner is permanent or protected. The owner must be valid. */
long __stdcall decal_vertex_cache_block_is_busy(long index);

#endif
