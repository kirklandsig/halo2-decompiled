// @flags /O2 /Gr
/* MAIN_REQUESTS.CPP: the main loop's checks of whether something is busy
   (loading, saving, a menu or a movie up) and its reset of the game time
   when the game loses focus */

#include "base_definitions.h"
#include "main_globals.h"
#include "party_and_match_sessions.h"
#include "async.h"
#include "globals.h"
#include <xtl.h>
#include "main_messages.h"
#include "cache_copy_globals.h"
#include "saved_game_storage.h"

/* geometry_cache_blocks.cpp: the geometry cache's pending loads */
extern long g_geometry_cache_wait_frame_count;

s_main_globals main_globals;

bool g_main_map_change_pending;
bool g_main_map_unload_requested;
dword g_main_map_change_request_time;
long g_texture_cache_wait_frame_count;

void network_session_manager_reset(void);

// Tells whether the main loop has a request to carry out or a cache is being refilled, so that ticks must wait.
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

/* the game's state flags (cutscene_state.cpp), as these functions read them */
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

struct s_hs_cutscene_state
{
	byte unknown00[6];
	bool revert_requested;
	byte unknown07[0x22 - 7];
	bool revert_checked;
};

bool campaign_next_map_is_pending(void);
void main_restart_current_map(void);

__declspec(noinline) void main_perform_level_restart(void);

// Restarts the level as asked, once a game is in progress and its time is not paused.
// @retail 0x12ba90
void main_perform_level_restart(void)
{
	if (g_current_game_options && g_current_game_options->is_running && (!g_game_time_globals->active || !g_game_time_globals->is_paused))
	{
		main_restart_current_map();
		main_globals.reset_map = false;
	}
}

/* retail's only caller (main_loop_run_frame) ignores the result; main_start_player_revert is near: the
   register pattern matches (bl enregistered for the comparisons and the false
   stores, mov al,1 doubling as result=true), but our build materializes
   result for the return on the false paths (mov al, bl) where retail's
   shared epilogue returns the loaded revert value already in al. Returning
   revert instead kills the bl register entirely (test al, al and immediate
   stores), so the two constraints can't both be met from this source shape;
   the permuter's floor is this one instruction. */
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

// Asks the main loop to unload the map without loading another, after a failure, and leaves the session.
// @retail 0x12bf00
void main_request_map_unload(void)
{
	main_globals.has_load_error = true;
	g_main_map_unload_requested = true;
	g_main_map_change_pending = true;
	g_main_map_change_request_time = GetTickCount();
	if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == 3 || g_session_lifecycle_state.state == 8))
	{
		network_session_manager_reset();
	}
}

// Cancels the copy of a map to the cache and waits for the saved game work, before another image starts.
// @retail 0x12bf40
void main_finish_background_work(void)
{
	if (g_cache_copy_globals.state && g_cache_copy_globals.state < 0x11)
	{
		g_cache_copy_globals.result = 2;
		g_cache_copy_globals.state = 0x11;
	}
	async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
}
/* ---- the main loop's messages to the local players (loading, saving,
   switching structure bsps) ---- */

bool local_player_is_active(long local_player_index);
void game_state_write_next_copy(void);
long sound_play_nonspatial(real scale, long tag_index);
void player_slots_save_changed_profiles(void);

/* the hud globals' sound played when the game is saved */
struct s_hud_globals_save_view
{
	byte unknown00[0x394];
	long save_sound;
};

/* the scenario's structure bsps */
struct s_scenario_structure_bsps_view
{
	byte unknown00[0x210];
	long structure_bsp_count;
};

// Asks the main loop to save a checkpoint and tells the players of a campaign.
// @retail 0x12b790
void main_request_checkpoint_save(void)
{
	main_globals.save_map = true;
	if (g_current_game_options->state == 1)
	{
		hud_messages_clear_all();
		if (((s_hud_globals_save_view *)g_hud_tag_settings)->save_sound != NONE)
			sound_play_nonspatial(1.0f, ((s_hud_globals_save_view *)g_hud_tag_settings)->save_sound);
		for (long i = 0; i < 4; i++)
		{
			if (local_player_is_active(i))
				main_print_message(i, 0x120006a0);
		}
	}
}

// Asks the main loop to change to a structure bsp, or drops the request if that one is loaded.
// @retail 0x12b850
void main_ask_to_change_bsp(short field_0_3)
{
	if (field_0_3 >= 0 && field_0_3 < ((s_scenario_structure_bsps_view *)g_scenario)->structure_bsp_count)
	{
		if (field_0_3 == g_scenario_loaded_structure)
		{
			if (main_globals.switch_structure_bsp)
			{
				main_globals.requested_bsp_index = field_0_3;
				main_globals.switch_structure_bsp = false;
				if (g_current_game_options->state == 1)
				{
					hud_messages_clear_all();
					main_print_message(local_player_first_index(), 0xf0006a3);
				}
			}
		}
		else
		{
			main_globals.switch_structure_bsp = true;
			main_globals.requested_bsp_index = field_0_3;
			if (g_current_game_options->state == 1)
			{
				hud_messages_clear_all();
				main_print_message(local_player_first_index(), 0x110006a2);
			}
		}
	}
}

// Asks the main loop to store the player profiles and tells the player of a campaign.
// @retail 0x12b980
void main_request_profile_save(void)
{
	if (!main_globals.profile_save_pending)
	{
		main_globals.profile_save_pending = true;
		if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 1)
		{
			hud_messages_clear_all();
			main_print_message(local_player_first_index(), 0x100006a4);
		}
	}
}

// Saves the state of the game as a checkpoint and tells the players of a campaign.
// @retail 0x12bb20
void main_perform_checkpoint_save(void)
{
	if (g_current_game_options && g_current_game_options->is_running)
		game_state_write_next_copy();
	if (g_current_game_options->state == 1)
	{
		hud_messages_clear_all();
		for (long i = 0; i < 4; i++)
		{
			if (local_player_is_active(i))
				main_print_message(i, 0x100006a1);
		}
	}
	main_globals.save_map = false;
}

// Stores the profiles of the signed in players and tells the player of a campaign.
// @retail 0x12bdf0
void main_perform_profile_save(void)
{
	player_slots_save_changed_profiles();
	main_globals.profile_save_pending = false;
	if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 1)
	{
		hud_messages_clear_all();
		main_print_message(local_player_first_index(), 0xe0006a5);
	}
}

int string_compare_ignore_case(char const *s1, char const *s2);
bool attract_mode_movie_path(char *path, char const *name);
void bink_playback_open_movie(char const *name, dword flags);
#if !GAME_BUILD // a field of the input record in the whole game (globals.h)
extern dword g_input_gamepad_change_grace_start_time;
#endif

/* the name of the map being loaded (g_launch_argument_string) */
char g_launch_argument_string[8];

static inline bool main_bink_playback_active(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

/* plays the intro movie when the main loop asked for it (except in the demo
   map); true while it plays */
// @retail 0x12bf90
bool main_play_intro_movie(void)
{
	bool result = false;
	char path[256];

	if (main_globals.intro_movie_pending)
	{
		if (string_compare_ignore_case(g_launch_argument_string, "xdemo") != 0)
		{
			if (!main_bink_playback_active() && main_globals.intro_movie_pending)
			{
				path[0] = 0;
				if (attract_mode_movie_path(path, "intro"))
					bink_playback_open_movie(path, 0x1c6);
				main_globals.intro_movie_pending = 0;
			}
			result = main_bink_playback_active();
		}
		g_input_gamepad_change_grace_start_time = GetTickCount();
		main_globals.intro_movie_pending = 0;
	}
	return result;
}
