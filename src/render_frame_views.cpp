// @flags /O2 /arch:SSE /Gr
/* Draws a frame of the game: sets up the player views and one for the interface, draws them and
   shows the finished picture. Without a running game the interface can appear over a movie. */

#include "base_definitions.h"
#include "globals.h"
#include "timed_effect.h"
#include "local_players.h"
#include "render_frame_views.h"
#include "cutscene_state.h"
#include "shader_pass_parameters.h"
#include "render_single_views.h"
#include "fullscreen_passes.h"
#include "loading_text_and_views.h"
#include "simulation_world_and_updates.h"
#include "main_frame_timing.h"
#include "render_device.h"
#include "layout_checks.h"

enum
{
	_player_view = 0,
	_interface_view = 1
};

// The stride between camera states includes the rest of each observer record.
struct s_local_player_camera_slot
{
	byte observer_state[sizeof(s_camera_observer_state_view)];
};

extern long g_texture_cache_wait_frame_count, g_geometry_cache_wait_frame_count;

#define INITIAL_HISTOGRAM_RANGE { 0.0f, 0.75f, 0.4f }
#define INITIAL_RENDER_VIEW { 0, 0, 0, {0}, {0}, \
	{ INITIAL_HISTOGRAM_RANGE, INITIAL_HISTOGRAM_RANGE }, NULL, 0, 0 }
s_render_frame_view g_render_interface_only_view = INITIAL_RENDER_VIEW;
s_render_frame_view g_render_game_frame_views[k_local_player_limit + 1] =  // one for each player and one for the interface
{
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW,
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW
};
#undef INITIAL_RENDER_VIEW
#undef INITIAL_HISTOGRAM_RANGE

// Builds a single full screen view and renders the interface without player views.
// @retail 0x2232a0
void render_draw_interface_only(void)
{
	render_view_initialize(_interface_view, NONE, NONE,
		(s_render_view_setup *)&g_render_interface_only_view, 0, _split_screen_none, 0);
	render_interface_frame(&g_render_interface_only_view);
}

// Prepares one to four player views followed by the interface view. A cutscene uses one player view.
// Split first into rows, or into columns on widescreen outside the main menu. With three players
// the first view fills one half. With four, each view fills a quarter.
// @retail 0x2234e0 standard
void render_draw_game_views(void)
{
	long local_player_index = NONE;
	long player_view_count;
	long layout;

	// Count down the frames held back while textures and geometry load.
	if (g_texture_cache_wait_frame_count > 0)
		--g_texture_cache_wait_frame_count;
	if (g_geometry_cache_wait_frame_count > 0)
		--g_geometry_cache_wait_frame_count;

	// A cutscene shares one view across all players.
	if (g_cutscene_globals && g_cutscene_globals->is_playing)
		player_view_count = 1;
	else
	{
		// by its offset, to match the original's code
		short local_player_count =
			*(short const *)((byte const *)g_local_player_assignments + offsetof(s_local_player_assignments, user_count));
		player_view_count = local_player_count < 1 ? 1 :
			local_player_count > k_local_player_limit ? k_local_player_limit : local_player_count;
	}

	// Choose the split before computing the bounds of individual views.
	long view_index = 0;
	if (player_view_count > 1)
	{
		if (!(g_current_game && g_current_game->map_active && g_current_game->active_bsp_index != NONE &&
			g_current_game->game_type == _game_loop_state_main_menu) && g_video_widescreen_enabled)
			layout = _split_screen_columns;
		else
			layout = _split_screen_rows;
	}
	else
		layout = _split_screen_none;

	// Skip empty local slots as each view gets its camera.
	long view_count = player_view_count + 1;
	byte const *camera_state = 0;
	while (view_index < player_view_count)
	{
		camera_state = 0;
		for (++local_player_index; local_player_index < k_local_player_limit; ++local_player_index)
		{
			if (local_player_exists(local_player_index))
				break;
		}
		if (local_player_index >= k_local_player_limit)
		{
			local_player_index = NONE;
		}
		else
		{
			// Keep the second reset for the original compiler.
			camera_state = 0;
			if (g_scenario_loaded_structure != NONE)
				camera_state = ((s_local_player_camera_slot *)&g_camera_observer_cameras[0].view)[local_player_index].observer_state;
		}
		render_view_initialize(_player_view, view_index, local_player_index,
			(s_render_view_setup *)&g_render_game_frame_views[view_index], player_view_count, layout,
			(s_render_camera_source const *)camera_state);
		++view_index;
	}

	// Draw the interface over the player views.
	render_view_initialize(_interface_view, NONE, NONE,
		(s_render_view_setup *)&g_render_game_frame_views[view_count - 1], 0, _split_screen_none, 0);
	draw_all_views(_frame_mode_game, view_count, player_view_count, layout, g_render_game_frame_views);
}

// Draws the game's views or just the interface and waits for the vertical blank. The picture is shown only
// when no frames are left to wait for the texture and geometry caches.
// @retail 0x223240
void render_draw_and_present_frame(void)
{
	if (g_current_game && g_current_game->is_running &&
		g_current_game->active_bsp_index != NONE && !simulation_is_waiting_to_run())
		render_draw_game_views();
	else
		render_draw_interface_only();
	bool can_present = g_texture_cache_wait_frame_count <= 0 && g_geometry_cache_wait_frame_count <= 0;
	main_time_wait_for_vblank();
	if (can_present)
		back_buffer_swap(0, 0);
}
