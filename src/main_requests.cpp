// @flags /O2 /Gr
/* Requests made during play can stop the current frame's game ticks.
   The main loop handles them before the next update and tells campaign
   players when a save or a change of structure BSP starts and finishes. */

#include "base_definitions.h"
#include "main_globals.h"
#include "party_and_match_sessions.h"
#include "async.h"
#include "globals.h"
#include <xtl.h>
#include "main_messages.h"
#include "cache_copy_globals.h"
#include "saved_game_storage.h"
#include "hud_message_display.h"
#include "cutscene_state.h"
#include "loading.h"
#include "main_map_transitions.h"
#include "local_player_lookup.h"
#include "game_state_memory.h"
#include "sound_play_requests.h"
#include "player_slot_state.h"
#include "string_compare_ignore_case.h"
#include "user_interface_attract_mode.h"
#include "movie_player.h"
#include "game_loop.h"

enum
{
	_session_manager_in_game = 3,
	_session_manager_in_match = 8,
	_cache_copy_state_cleanup = 0x11,
	_cache_copy_result_cancelled = 2,
	k_local_player_count = 4,
	_hud_string_checkpoint_saving = 0x120006a0,
	_hud_string_checkpoint_saved = 0x100006a1,
	_hud_string_bsp_switch_started = 0x110006a2,
	_hud_string_profile_saving = 0x100006a4,
	_hud_string_profile_saved = 0xe0006a5,
	k_movie_path_length = 256,
	k_intro_movie_flags = 0x1c6
};

extern long g_geometry_cache_wait_frame_count;

s_main_globals main_globals;

bool g_main_map_change_pending;
bool g_main_map_unload_requested;
dword g_main_map_change_request_time;
long g_texture_cache_wait_frame_count;

// The tick loop checks this before each tick. Pending game requests and frames reserved
// for loading textures or geometry stop the remaining ticks for this frame.
// @retail 0x12be90
bool main_has_pending_request(void)
{
	bool result = false;

	if (g_main_map_change_pending)
	{
		result = true;
	}
	if (main_globals.switch_structure_bsp || main_globals.reset_map || main_globals.revert_pending || main_globals.player_revert_pending || main_globals.save_map || main_globals.quit_game || main_globals.profile_save_pending || g_texture_cache_wait_frame_count > 0 || g_geometry_cache_wait_frame_count > 0)
	{
		result = true;
	}
	return result;
}

/* The cutscene script sets revert_requested to allow a player revert.
   Setting revert_checked also requires the loop to check the next map. */
struct s_hs_cutscene_state
{
	byte unknown00[6];
	bool revert_requested;
	byte unknown07[0x22 - 7];
	bool revert_checked;
};

__declspec(noinline) void main_perform_level_restart(void);

// A restart stays pending while the game is paused or no game is running.
// @retail 0x12ba90
void main_perform_level_restart(void)
{
	if (g_current_game && g_current_game->is_running && (!g_game_time_globals->active || !g_game_time_globals->is_paused))
	{
		main_restart_current_map();
		main_globals.reset_map = false;
	}
}

/* A required map check rejects the revert if the next map is missing, queued or still copying.
   An accepted request preserves revert sounds and clears the request to keep cinematic music.
   main_loop_run_frame ignores the return value and acts on revert_pending instead. */
// @retail 0x12bad0
bool main_start_player_revert(void)
{
	s_hs_cutscene_state *state = (s_hs_cutscene_state *)g_cutscene_globals;
	bool revert = state->revert_requested;
	if (revert)
	{
		if (state->revert_checked)
			revert = !campaign_next_map_is_pending();
		if (revert)
		{
			main_globals.player_revert_pending = false;
			main_globals.preserves_cinematic_music = false;
			revert = true;
			main_globals.revert_pending = true;
			main_globals.preserves_revert_sounds = true;
		}
		else
		{
			main_globals.player_revert_pending = false;
		}
	}
	else
	{
		main_globals.player_revert_pending = false;
	}
	return revert;
}

// A load error requests an unload with no replacement map. The session manager resets
// if a game or a match is in progress.
// @retail 0x12bf00
void main_request_map_unload(void)
{
	main_globals.has_load_error = true;
	g_main_map_unload_requested = true;
	g_main_map_change_pending = true;
	g_main_map_change_request_time = GetTickCount();
	if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == _session_manager_in_game || g_session_lifecycle_state.state == _session_manager_in_match))
	{
		network_session_manager_reset();
	}
}

// Before another program starts, the game cancels any active map copy and waits for storage to go idle.
// @retail 0x12bf40
void main_finish_background_work(void)
{
	if (g_cache_copy_globals.state && g_cache_copy_globals.state < _cache_copy_state_cleanup)
	{
		g_cache_copy_globals.result = _cache_copy_result_cancelled;
		g_cache_copy_globals.state = _cache_copy_state_cleanup;
	}
	async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
}

struct s_hud_globals_save_view
{
	byte unknown00[0x394];
	long save_sound;
};

// In a campaign, the save sound and the message for every local player precede the
// checkpoint write. The next pass writes it if the game is still running.
// @retail 0x12b790
void main_request_checkpoint_save(void)
{
	main_globals.save_map = true;
	if (g_current_game->game_type == _game_state_campaign)
	{
		hud_messages_clear_all();
		if (((s_hud_globals_save_view *)g_hud_tag_settings)->save_sound != NONE)
			sound_play_nonspatial(1.0f, ((s_hud_globals_save_view *)g_hud_tag_settings)->save_sound);
		for (long local_player_index = 0; local_player_index < k_local_player_count; local_player_index++)
		{
			if (local_player_is_active(local_player_index))
				main_print_message(local_player_index, _hud_string_checkpoint_saving);
		}
	}
}

// If bsp_index names a valid BSP, it replaces the pending destination.
// Requesting the current BSP cancels a pending switch and gives the first local campaign
// player the usual completion message.
// @retail 0x12b850
void main_ask_to_change_bsp(short bsp_index)
{
	if (bsp_index >= 0 && bsp_index < g_scenario->structure_count)
	{
		if (bsp_index == g_scenario_loaded_structure)
		{
			if (main_globals.switch_structure_bsp)
			{
				main_globals.requested_bsp_index = bsp_index;
				main_globals.switch_structure_bsp = false;
				if (g_current_game->game_type == _game_state_campaign)
				{
					hud_messages_clear_all();
					main_print_message(local_player_first_index(), 0xf0006a3);
				}
			}
		}
		else
		{
			main_globals.switch_structure_bsp = true;
			main_globals.requested_bsp_index = bsp_index;
			if (g_current_game->game_type == _game_state_campaign)
			{
				hud_messages_clear_all();
				main_print_message(local_player_first_index(), _hud_string_bsp_switch_started);
			}
		}
	}
}

// Repeated requests share one profile save and one notice for the first local campaign player.
// @retail 0x12b980
void main_request_profile_save(void)
{
	if (!main_globals.profile_save_pending)
	{
		main_globals.profile_save_pending = true;
		if (g_current_game && g_current_game->is_running && g_current_game->game_type == _game_state_campaign)
		{
			hud_messages_clear_all();
			main_print_message(local_player_first_index(), _hud_string_profile_saving);
		}
	}
}

// The game alternates between two checkpoint slots. In a campaign the completion message
// replaces the save notice for every active local player.
// @retail 0x12bb20
void main_perform_checkpoint_save(void)
{
	if (g_current_game && g_current_game->is_running)
		game_state_write_next_copy();
	if (g_current_game->game_type == _game_state_campaign)
	{
		hud_messages_clear_all();
		for (long local_player_index = 0; local_player_index < k_local_player_count; local_player_index++)
		{
			if (local_player_is_active(local_player_index))
				main_print_message(local_player_index, _hud_string_checkpoint_saved);
		}
	}
	main_globals.save_map = false;
}

// Only changed profiles are written. The first local campaign player gets the completion message.
// @retail 0x12bdf0
void main_perform_profile_save(void)
{
	player_slots_save_changed_profiles();
	main_globals.profile_save_pending = false;
	if (g_current_game && g_current_game->is_running && g_current_game->game_type == _game_state_campaign)
	{
		hud_messages_clear_all();
		main_print_message(local_player_first_index(), _hud_string_profile_saved);
	}
}

#if !GAME_BUILD // The PC version keeps the grace period start time with the gamepad state.
extern dword g_input_gamepad_change_grace_start_time;
#endif

/* launch_data_check_demo appends "xdemo " with a trailing space for a demo disc launch. */
char g_launch_argument_string[8];

static inline bool main_bink_playback_active(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

/* The menu tries the intro only if the loading screen has left the request pending.
   Only "xdemo" without the trailing space skips it here. The comparison ignores case.
   A true result tells the menu to wait because a movie is playing. */
// @retail 0x12bf90
bool main_play_intro_movie(void)
{
	bool result = false;
	char path[k_movie_path_length];

	if (main_globals.intro_movie_pending)
	{
		if (string_compare_ignore_case(g_launch_argument_string, "xdemo") != 0)
		{
			if (!main_bink_playback_active() && main_globals.intro_movie_pending)
			{
				path[0] = 0;
				if (attract_mode_movie_path(path, "intro"))
					bink_playback_open_movie(path, k_intro_movie_flags);
				main_globals.intro_movie_pending = 0;
			}
			result = main_bink_playback_active();
		}
		// Even a skipped intro resets the two-second grace period for gamepad changes.
		g_input_gamepad_change_grace_start_time = GetTickCount();
		main_globals.intro_movie_pending = 0;
	}
	return result;
}
