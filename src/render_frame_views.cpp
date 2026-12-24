// @flags /O2 /arch:SSE /Gr
/* Draws a frame of the game: sets up a view for each local player and one for the interface, draws them and
   shows the finished picture. Without a running game only the interface is drawn. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "local_players.h"
#include <string.h>
#include <math.h>

struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

struct s_render_frame_view
{
	long field_0, field_4, field_8;
	byte field_c[0x74];
	byte field_80[0x30];
	short_rect field_b0, field_b8;
	byte field_c0[0xf4 - 0xc0];
	real histogram_range[2][3]; // the current and the smoothed low, high and average brightness
	real *histogram;
	long histogram_index;
	dword frame_count;
};

struct s_camera_placement;
struct s_view_grid_size;
struct s_view_camera_fields;
struct s_render_view_setup;
struct s_render_camera_source;
struct s_cutscene_globals;
/* The view state of a local player. render_draw_game_views reads the states inside g_camera_observer_cameras
   as an array of these, which starts at the state of the first camera. */
struct s_local_player_camera_slot
{
	byte observer_state[0x358];
};
extern s_cutscene_globals *g_cutscene_globals;
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;
extern long g_texture_cache_wait_frame_count, g_geometry_cache_wait_frame_count;
extern byte g_video_widescreen_enabled;
extern real g_view_default_horizontal_fov;
typedef char assert_render_view_size[(sizeof(s_render_frame_view) == 0x118) ? 1 : -1];

#define INITIAL_RENDER_VIEW { 0, 0, 0, {0}, {0}, {0}, {0}, {0}, \
	{ { 0.0f, 0.75f, 0.4f }, { 0.0f, 0.75f, 0.4f } }, NULL, 0, 0 }
s_render_frame_view g_render_interface_only_view = INITIAL_RENDER_VIEW;
s_render_frame_view g_render_game_frame_views[5] =
{
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW,
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW
};
#undef INITIAL_RENDER_VIEW

void view_camera_from_placement(s_view_camera_fields *, s_camera_placement const *, s_view_grid_size const *, s_view_grid_size const *);
void __stdcall render_interface_frame(byte const *);
void draw_all_views(long mode, long count, long players, long layout, s_render_frame_view const *source);
void render_view_initialize(long, long, long, s_render_view_setup *, long, long, s_render_camera_source const *);
bool simulation_is_waiting_to_run(void);
void main_time_wait_for_vblank(void);
void back_buffer_swap(long, long);

// Builds a single full screen view and renders the interface without player views.
// @retail 0x2232a0
void render_draw_interface_only(void)
{
	render_view_initialize(1, NONE, NONE, (s_render_view_setup *)&g_render_interface_only_view, 0, 0, 0);
	render_interface_frame((byte const *)&g_render_interface_only_view);
}

// Chooses a screen layout, prepares the view of each local player and draws them, with a view for the
// interface as the last one. There are one to four player views, and only one in a cutscene. Layout 0 is a
// single view, 1 the split screen and 2 the split screen on a wide screen.
// @retail 0x2234e0 standard
void render_draw_game_views(void)
{
	long local_player_index = NONE;
	long player_view_count;
	long layout;
	if (g_texture_cache_wait_frame_count > 0)
		--g_texture_cache_wait_frame_count;
	if (g_geometry_cache_wait_frame_count > 0)
		--g_geometry_cache_wait_frame_count;
	if (g_cutscene_globals && ((byte const *)g_cutscene_globals)[5])
		player_view_count = 1;
	else
	{
		short local_player_count = *(short const *)((byte const *)g_local_player_assignments + 8);
		player_view_count = local_player_count < 1 ? 1 : local_player_count > 4 ? 4 : local_player_count;
	}
	long view_index = 0;
	if (player_view_count > 1)
	{
		if (!(g_current_game_options && g_current_game_options->flag && g_current_game_options->index != NONE &&
			g_current_game_options->state == 3) && g_video_widescreen_enabled)
			layout = 2;
		else
			layout = 1;
	}
	else
		layout = 0;
	long view_count = player_view_count + 1;
	byte const *camera_state = 0;
	while (view_index < player_view_count)
	{
		camera_state = 0;
		for (++local_player_index; local_player_index < 4; ++local_player_index)
		{
			if (local_player_exists(local_player_index))
				break;
		}
		if (local_player_index >= 4)
		{
			local_player_index = NONE;
		}
		else
		{
			camera_state = 0;
			if (g_scenario_loaded_structure != NONE)
				camera_state = ((s_local_player_camera_slot *)&g_camera_observer_cameras[0].state)[local_player_index].observer_state;
		}
		render_view_initialize(0, view_index, local_player_index, (s_render_view_setup *)&g_render_game_frame_views[view_index],
			player_view_count, layout, (s_render_camera_source const *)camera_state);
		++view_index;
	}
	render_view_initialize(1, NONE, NONE, (s_render_view_setup *)&g_render_game_frame_views[view_count - 1], 0, 0, 0);
	draw_all_views(3, view_count, player_view_count, layout, g_render_game_frame_views);
}

// Draws the game's views or just the interface and waits for the vertical blank. The picture is shown only
// when no frames are left to wait for the texture and geometry caches.
// @retail 0x223240
void render_draw_and_present_frame(void)
{
	if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->index != NONE && !simulation_is_waiting_to_run())
		render_draw_game_views();
	else
		render_draw_interface_only();
	bool can_present = g_texture_cache_wait_frame_count <= 0 && g_geometry_cache_wait_frame_count <= 0;
	main_time_wait_for_vblank();
	if (can_present)
		back_buffer_swap(0, 0);
}
