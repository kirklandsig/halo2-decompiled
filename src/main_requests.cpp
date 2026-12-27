// @flags /O2 /Gr
/* Scripts, menus and the game ask the main loop to change or restart the map, switch to another section of
   it (a structure BSP), go back to a checkpoint or save. main_loop_run_frame in main_loop_frame.cpp checks
   the request flags before each update. Some requests also notify players or reset the network session
   immediately. Start at main_has_pending_request to see which requests end a frame's game ticks early.
   Campaign players are told when a save or a switch starts and finishes.
   The file also checks for a launch from the demo menu and plays the opening movie.
   Before another program starts, it marks any active map copy for cleanup and waits for saved game
   storage to go idle. */

#include "base_definitions.h"
#include "main_globals.h"
#include "main_requests.h"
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
#include "gamepad_change_grace.h"

extern long g_geometry_cache_wait_frame_count;

s_main_globals main_globals;

bool g_main_map_change_pending;
bool g_main_map_unload_requested;
dword g_main_map_change_request_time;
long g_texture_cache_wait_frame_count;

// Tells the tick loop whether to skip the remaining ticks for this frame.
// Pending game requests and frames reserved for loading textures or geometry stop ticks.
// A pending core load, which restores the game's memory from a file, does not stop ticks by itself.
// @retail 0x12be90
bool main_has_pending_request(void)
{
	bool result = false;

	if (g_main_map_change_pending)
	{
		result = true;
	}
	if (main_globals.switch_structure_bsp || main_globals.reset_map || main_globals.revert_pending ||
		main_globals.player_revert_pending || main_globals.save_map || main_globals.quit_game ||
		main_globals.profile_save_pending || g_texture_cache_wait_frame_count > 0 ||
		g_geometry_cache_wait_frame_count > 0)
	{
		result = true;
	}
	return result;
}

__declspec(noinline) void main_perform_level_restart(void);

// Restarts the current map if a game is running and its clock is inactive or not paused.
// Otherwise the restart stays pending.
// @retail 0x12ba90
void main_perform_level_restart(void)
{
	if (g_current_game && g_current_game->is_running && (!g_game_time_globals->active ||
		!g_game_time_globals->is_paused))
	{
		main_restart_current_map();
		main_globals.reset_map = false;
	}
}

/* Checks the player's request and returns true if it queues a revert.
   The cutscene must allow the revert. If it requires a check of the next campaign map,
   the check rejects the request while the map is pending. The map stops being pending
   when it is cached or three copy attempts fail.
   A missing map counts as pending even before its copy enters the queue.
   The original player request is always cleared. An accepted request keeps ordinary music
   and looping sounds whose class uses separate front and rear effect levels.
   It clears the request to keep cinematic music.
   main_loop_run_frame acts on revert_pending and ignores the return value. */
// @retail 0x12bad0
bool main_start_player_revert(void)
{
	s_cutscene_globals *state = g_cutscene_globals;
	bool revert = state->allows_player_revert;
	if (revert)
	{
		if (state->requires_revert_check)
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

// Records a load error and requests an unload with no replacement map.
// Resets the session manager if a game or a match is in progress.
// @retail 0x12bf00
void main_request_map_unload(void)
{
	main_globals.has_load_error = true;
	g_main_map_unload_requested = true;
	g_main_map_change_pending = true;
	g_main_map_change_request_time = GetTickCount();
	if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == _session_manager_state_in_game ||
		g_session_lifecycle_state.state == _session_manager_state_in_match))
	{
		network_session_manager_reset();
	}
}

// Marks the active map copy for cleanup and waits for saved game storage to go idle.
// Before starting another program, the game waits only for storage to finish.
// @retail 0x12bf40
void main_finish_background_work(void)
{
	if (g_cache_copy_globals.state && g_cache_copy_globals.state < _cache_copy_state_clean_up)
	{
		g_cache_copy_globals.result = _cache_copy_result_stopped;
		g_cache_copy_globals.state = _cache_copy_state_clean_up;
	}
	async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
}

/* The sound of a checkpoint save, which s_hud_globals_definition does not name. */
struct s_hud_globals_save_view
{
	byte unknown00[0x394];
	long save_sound;
};

// Requests a checkpoint save and notifies the local campaign players before the write.
// A map change or player revert can cancel the pending save.
// @retail 0x12b790
void main_request_checkpoint_save(void)
{
	main_globals.save_map = true;
	if (g_current_game->game_type == _game_state_campaign)
	{
		hud_messages_clear_all();
		if (((s_hud_globals_save_view *)g_hud_tag_settings)->save_sound != NONE)
			sound_play_nonspatial(1.0f, ((s_hud_globals_save_view *)g_hud_tag_settings)->save_sound);
		for (long local_player_index = 0; local_player_index < k_local_player_limit; local_player_index++)
		{
			if (local_player_is_active(local_player_index))
				main_print_message(local_player_index, _hud_string_checkpoint_saving);
		}
	}
}

// Requests a switch to another BSP, replacing any pending destination.
// Invalid indices have no effect. Requesting the current BSP cancels a pending switch
// and gives the first local campaign player the usual completion message.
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
					main_print_message(local_player_first_index(), _hud_string_bsp_switch_or_cache_recovery);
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

// Requests a profile save. In a running campaign, the first local player gets a notice that saving has started.
// Repeated requests share the pending save and its notice.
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

// Starts writing the checkpoint to the next slot if the game is still running and clears the save request.
// It requests the completion message for every active local campaign player even if the write never starts or fails.
// @retail 0x12bb20
void main_perform_checkpoint_save(void)
{
	if (g_current_game && g_current_game->is_running)
		game_state_write_next_copy();
	if (g_current_game->game_type == _game_state_campaign)
	{
		hud_messages_clear_all();
		for (long local_player_index = 0; local_player_index < k_local_player_limit; local_player_index++)
		{
			if (local_player_is_active(local_player_index))
				main_print_message(local_player_index, _hud_string_checkpoint_saved);
		}
	}
	main_globals.save_map = false;
}

// Saves changed profiles and clears the pending request.
// In a running campaign, the first local player gets the completion message.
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

/* launch_data_check_demo appends "xdemo " with a trailing space for a demo disc launch. */
char g_launch_argument_string[k_launch_argument_capacity];

static inline bool main_bink_playback_active(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

/* Handles a pending intro request and returns true if the menu must wait for a playing movie.
   The menu tries the intro only if the loading screen has left the request pending
   and no movie is playing. Only "xdemo" without the trailing space skips the intro here.
   The comparison ignores case. */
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

// Records a launch from the demo menu in the launch arguments and always returns true.
// The appended text is "xdemo " with a trailing space. main_play_intro_movie compares
// against "xdemo" without the space.
// @retail 0x12200
bool launch_data_check_demo(void)
{
	DWORD launch_type;
	LAUNCH_DATA launch_payload_blob;

	if (XGetLaunchInfo(&launch_type, &launch_payload_blob) == ERROR_SUCCESS && launch_type == LDT_TITLE &&
		strcmp((char const *)&launch_payload_blob, "XDEMOS") == 0)
	{
		char const *cursor = g_launch_argument_string;
		unsigned long length = 0;

		while (length < sizeof(g_launch_argument_string) && *cursor++)
		{
			++length;
		}
		strncpy(g_launch_argument_string + length, "xdemo ", sizeof(g_launch_argument_string) - length);
		g_launch_argument_string[sizeof(g_launch_argument_string) - 1] = 0;
	}
	return true;
}
