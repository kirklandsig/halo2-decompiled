/* Checkpoints and network joins use the same callbacks to prepare the game state for copying
   and to reconnect physics, players, cameras and sounds after a load. */

#ifndef GAME_STATE_MODULES_H
#define GAME_STATE_MODULES_H

#include "base_definitions.h"

/* The save callbacks come first in g_game_state_module_callback_table. The single callback
   after a save puts the physics bodies back. globals.h gives the two load ranges. */
enum
{
	k_before_save_callback_count = 4,
	_after_save_callback = k_before_save_callback_count
};

/* The same flags go to every callback in a pass. Names ending in _bit give bit positions.
   The other values are masks. */
enum
{
	k_save_default_flags = 0, /* checkpoints and network joins */
	k_save_load_skip_objects_and_sync_flag = 1, /* leave object bodies in place and skip the save notice to peers */
	k_save_load_detach_bsp_flag = 2, /* remove the level's physics body and rebuild it afterward */
	k_load_local_machine_only = 4, /* disconnect from the network and resume locally */
	k_load_rebind_players_flag = 8, /* use the controllers and profiles signed in now */
	k_load_local_game_flags = k_load_local_machine_only | k_load_rebind_players_flag, /* profile and core files */
	_save_keep_camera_clusters_bit = 4, /* leave the saved BSP and camera clusters unchanged */
	_load_keep_sounds_bit = 5,
	_load_keep_cinematic_music_bit = 6,
	/* With the first flag some sounds play on through a load. Music does, but cinematic music needs
	   both flags. Other loops qualify if their sound class uses the split mix,
	   with separate effect levels for the front and rear speakers. */
	k_load_keep_sounds_flag = 1 << _load_keep_sounds_bit,
	k_load_keep_cinematic_music_flag = 1 << _load_keep_cinematic_music_bit, /* cinematic music needs both flags */
	k_load_keep_pending_checkpoint_flag = 0x80 /* leave a checkpoint waiting for a safe moment */
};

/* Runs the callbacks in table order before overwriting the game state. They prepare physics and memory,
   clear active sound links, stop movie playback and suspend player change reports. */
void __fastcall game_state_modules_call_before_load(dword flags);

/* Runs the callbacks that reconnect the game to the loaded state. Pass the same flags as before
   the load. The callbacks rebuild the allocator and physics, restore sound and camera state,
   rebuild the simulation's player list and resume player change reports. */
void __fastcall game_state_modules_call_after_load(dword flags);

#endif
