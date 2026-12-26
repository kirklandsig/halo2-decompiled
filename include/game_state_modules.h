/* The two passes over the module callbacks of the game state, one before a load and one after it. */

#ifndef GAME_STATE_MODULES_H
#define GAME_STATE_MODULES_H

#include "base_definitions.h"

/* The first callbacks of g_game_state_module_callback_table get the game ready for a save, and the one after them brings
   it back. */
enum
{
	k_before_save_callback_count = 4,
	_after_save_callback = 4
};

/* Profile and core loads start a local game with the controllers signed in now.
   Reverts can keep sounds from the game that was running. */
enum
{
	k_save_load_skip_objects_and_sync_flag = 1,
	k_save_load_detach_bsp_flag = 2,
	k_load_local_machine_only = 4,
	k_load_rebind_players_flag = 8,
	k_load_local_game_flags = k_load_local_machine_only | k_load_rebind_players_flag,
	_save_keep_camera_clusters_bit = 4,
	_load_keep_sounds_bit = 5,
	_load_keep_cinematic_music_bit = 6,
	k_load_keep_sounds_flag = 1 << _load_keep_sounds_bit,
	k_load_keep_cinematic_music_flag = 1 << _load_keep_cinematic_music_bit,
	k_load_keep_pending_checkpoint_flag = 0x80
};

/* Prepare for the game state to be overwritten. */
void __fastcall game_state_modules_call_before_load(dword flags);

/* Bring the rest of the game in line with the loaded state. */
void __fastcall game_state_modules_call_after_load(dword flags);

#endif
