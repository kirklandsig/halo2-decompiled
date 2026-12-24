// @flags /O2 /arch:SSE /Gr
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
	real histogram_range[2][3]; // current and smoothed low, high and average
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
struct s_local_player_camera_slot
{
	byte observer_state[0x358];
};
/* retail 0x4e9c8c is g_camera_observer_cameras + 0xb8: the local players' view state (g_camera_observer_cameras[i].state,
   0x358 bytes apart), read here as an array of its own. One object, so a name for it, not a
   second definition (a separate array is never written, so view 0's camera stays zero). */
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

// Chooses a screen layout, prepares each local player view and draws them with a final interface view.
// @retail 0x2234e0 standard
void render_draw_game_views(void)
{
	long local_1 = NONE;
	long local_2;
	long local_3;
	if (g_texture_cache_wait_frame_count > 0)
		--g_texture_cache_wait_frame_count;
	if (g_geometry_cache_wait_frame_count > 0)
		--g_geometry_cache_wait_frame_count;
	if (g_cutscene_globals && ((byte const *)g_cutscene_globals)[5])
		local_2 = 1;
	else
	{
		short local_4 = *(short const *)((byte const *)g_local_player_assignments + 8);
		local_2 = local_4 < 1 ? 1 : local_4 > 4 ? 4 : local_4;
	}
	long local_0 = 0;
	if (local_2 > 1)
	{
		if (!(g_current_game_options && g_current_game_options->flag && g_current_game_options->index != NONE &&
			g_current_game_options->state == 3) && g_video_widescreen_enabled)
			local_3 = 2;
		else
			local_3 = 1;
	}
	else
		local_3 = 0;
	long view_count = local_2 + 1;
	byte const *local_5 = 0;
	while (local_0 < local_2)
	{
		local_5 = 0;
		for (++local_1; local_1 < 4; ++local_1)
		{
			if (local_player_exists(local_1))
				break;
		}
		if (local_1 >= 4)
		{
			local_1 = NONE;
		}
		else
		{
			local_5 = 0;
			if (g_scenario_loaded_structure != NONE)
				local_5 = ((s_local_player_camera_slot *)&g_camera_observer_cameras[0].state)[local_1].observer_state;
		}
		render_view_initialize(0, local_0, local_1, (s_render_view_setup *)&g_render_game_frame_views[local_0],
			local_2, local_3, (s_render_camera_source const *)local_5);
		++local_0;
	}
	render_view_initialize(1, NONE, NONE, (s_render_view_setup *)&g_render_game_frame_views[view_count - 1], 0, 0, 0);
	draw_all_views(3, view_count, local_2, local_3, g_render_game_frame_views);
}

// Draws game views or just the interface, waits for vertical blank and presents when the delays expire.
// @retail 0x223240
void render_draw_and_present_frame(void)
{
	if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->index != NONE && !simulation_is_waiting_to_run())
		render_draw_game_views();
	else
		render_draw_interface_only();
	bool local_0 = g_texture_cache_wait_frame_count <= 0 && g_geometry_cache_wait_frame_count <= 0;
	main_time_wait_for_vblank();
	if (local_0)
		back_buffer_swap(0, 0);
}
