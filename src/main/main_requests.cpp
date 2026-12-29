// @flags /O2 /Gr
/* Handles requests to change or restart the map, switch map sections (BSPs), go back to a checkpoint (a revert)
   or save.
   main_loop_run_frame checks the flags before each update. See main_has_pending_request
   for requests that end a frame's ticks early. Some requests reset the network session at once.
   Campaign checkpoint notices go to all active local players. Profile and BSP notices go to the first.
   A save completion notice can be requested even if the write fails or never starts.
   This file also checks for a demo launch, plays the intro and prepares to launch another program
   by marking active map copies for cleanup and waiting for saved game storage to go idle. */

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

// Returns true if a request to the main loop is pending or the game is waiting for textures or geometry.
// The tick loop then skips the remaining ticks of the frame. Player input is dropped except for a new confirm
// press. In a running campaign, a true result delays the fade back in after a revert.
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

// This second declaration keeps the compiler from expanding the function inside its caller.
__declspec(noinline) void main_perform_level_restart(void);

// Tries to restart a running game unless its clock is active and paused.
// This function leaves the request pending unless it attempts a restart. An attempt clears it even on failure.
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

/* Turns the player's request to go back to a checkpoint into a pending revert if the cutscene allows it.
   Clears the player's request in any case and returns true if it queues a revert.
   The cutscene can forbid a revert or block it while the next campaign map is pending.
   A missing map counts as pending even before it enters the queue. The wait ends when the map is cached
   or its copy fails three times.
   An accepted revert asks to keep ordinary music and loops with separate front and rear effect levels.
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
// Resets the initialized session manager during a game or match.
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

/* The HUD settings up to the sound of a checkpoint save, which s_hud_globals_definition does not name. */
struct s_hud_globals_save_view
{
	byte fields_before_save_sound[0x394];
	long save_sound;
};

// Requests a checkpoint save. In a campaign, clears the HUD messages, requests the save sound if there is
// one and asks for a saving notice for each active local player before the write.
// A map change or player revert can cancel the pending save.
// @retail 0x12b790
void main_request_checkpoint_save(void)
{
	main_globals.save_map = true;
	if (g_current_game->game_mode == _game_mode_campaign_level)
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

// Requests a BSP switch, replacing any pending destination. Invalid indices have no effect.
// The first local campaign player gets a start notice. Requesting the current BSP cancels
// a pending switch and requests the completion message instead.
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
				if (g_current_game->game_mode == _game_mode_campaign_level)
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
			if (g_current_game->game_mode == _game_mode_campaign_level)
			{
				hud_messages_clear_all();
				main_print_message(local_player_first_index(), _hud_string_bsp_switch_started);
			}
		}
	}
}

// Requests a profile save unless one is already pending.
// In a running campaign, only a new request triggers a saving notice for the first local player.
// @retail 0x12b980
void main_request_profile_save(void)
{
	if (!main_globals.profile_save_pending)
	{
		main_globals.profile_save_pending = true;
		if (g_current_game && g_current_game->is_running && g_current_game->game_mode == _game_mode_campaign_level)
		{
			hud_messages_clear_all();
			main_print_message(local_player_first_index(), _hud_string_profile_saving);
		}
	}
}

// Starts writing to the other checkpoint slot if the game is running and clears the request.
// Requires a current game. Each active local campaign player gets a completion notice
// request even if the write never starts or fails.
// @retail 0x12bb20
void main_perform_checkpoint_save(void)
{
	if (g_current_game && g_current_game->is_running)
		game_state_write_next_copy();
	if (g_current_game->game_mode == _game_mode_campaign_level)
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

// Tries to save changed profiles and clears the request. The unsaved flags stay set.
// A running campaign requests the completion notice even if nothing is saved.
// @retail 0x12bdf0
void main_perform_profile_save(void)
{
	player_slots_save_changed_profiles();
	main_globals.profile_save_pending = false;
	if (g_current_game && g_current_game->is_running && g_current_game->game_mode == _game_mode_campaign_level)
	{
		hud_messages_clear_all();
		main_print_message(local_player_first_index(), _hud_string_profile_saved);
	}
}

/* The arguments this program was started with. They stay empty unless launch_data_check_demo finds a launch
   from the demo menu and appends as much of "xdemo " as fits. */
char g_launch_argument_string[k_launch_argument_capacity];

// Tells whether the movie player is set up and has a movie open. bink_playback_has_open_movie makes the same test.
static inline bool main_bink_playback_active(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

/* Consumes a pending intro request and returns true if the menu must wait for a movie.
   The menu tries the intro only if the loading screen leaves it pending and no movie is playing.
   An intro that does not open gives false.
   No request or "xdemo" gives false even during playback. Case is ignored but a trailing space counts. */
// @retail 0x12bf90
bool main_play_intro_movie(void)
{
	bool result = false;
	char path[k_movie_path_length];

	if (main_globals.intro_movie_pending)
	{
		if (string_compare_ignore_case(g_launch_argument_string, "xdemo") != 0)
		{
			// The request is tested here and cleared below a second time, as in the original.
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

// Checks for a demo menu launch and always returns true.
// Appends as much of "xdemo " as fits. The intro test expects "xdemo" without the space,
// so the text appended here never skips the intro.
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
