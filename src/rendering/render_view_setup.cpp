// @flags /O2 /arch:SSE /Gr
/* Sets up one view of a frame: its two cameras and its part of the screen. A local player's view lies in the grid
   of the split screen. The view for the interface covers the full screen. render_frame_views.cpp chooses the
   views. During a cutscene the players share one. */

#include "game_state_memory.h"
#include "base_definitions.h"
#include <stdarg.h>
#include <string.h>
#include "globals.h"
#include "camera_storage.h"
#include "object_queries.h"
#include "layout_checks.h"
#include "render_view_setup.h"
#include "vector_basis_and_quaternion.h"
#include "shader_pass_parameters.h"
#include "window_manager_events.h"
#include "view_projection_and_weather.h"
#include "render_lights_shadows_sky.h"
#include "render_visibility_lists.h"

/* The start of s_render_frame_view up to the histogram. Keep both camera addresses
   as byte arrays for the original compiler. The frame camera extends through
   clipping_crop_and_screen_offsets. The projection code calls this camera s_view_camera_fields. */
struct s_render_view_setup
{
	long is_interface_view, view_index, local_player_index;
	byte camera[sizeof(s_camera_storage)];
	byte frame_camera[offsetof(s_camera_storage, top)];
	short_rectangle2d viewport, safe_area;
	byte clipping_crop_and_screen_offsets[0x34];
};
CHECK_OFFSET(s_render_view_setup, camera, 0xc);
CHECK_OFFSET(s_render_view_setup, frame_camera, 0x80);
CHECK_OFFSET(s_render_view_setup, viewport, 0xb0);
CHECK_OFFSET(s_render_view_setup, safe_area, 0xb8);
CHECK_SIZE(s_render_view_setup, 0xf4);

/* The view of a local player (s_view_setup in camera_observer_motion.h).
   view_camera_from_placement takes the same layout as s_camera_placement. */
struct s_render_camera_source
{
	point3f position;
	s_location location;
	vector3f velocity;
	vector3f forward, up;
	byte field_of_view_and_screen_shift[0x54 - 0x38];
};
CHECK_SIZE(s_render_camera_source, 0x54);

extern long g_geometry_cache_wait_frame_count;

// Sets up the camera and screen bounds for a local player or the interface.
// A player's grid cells determine the bounds and the scale of the field of view.
// The interface always uses the full display and its safe area.
// @retail 0x223080
void render_view_initialize(long for_interface, long view_number, long player_slot, s_render_view_setup *view,
	long view_count, long layout, s_render_camera_source const *source)
{
	s_render_camera_source menu_camera;
	s_view_grid_point grid, span, grid_position;

	// Player views are numbered from zero. The local player slots can have gaps.
	view->is_interface_view = for_interface;
	view->view_index = view_number;
	view->local_player_index = player_slot;
	if (!for_interface)
	{
		s_render_camera_source const *placement = source;
		// In the menu scenario the camera looks down from the origin once the main menu
		// has been out of focus for 200 milliseconds.
		if (g_current_game && g_current_game->is_running && g_current_game->game_mode == _game_mode_main_menu &&
			(byte)window_manager_away_from_main_menu())
		{
			menu_camera = *source;
			menu_camera.position = *g_real_math_origin3d;
			menu_camera.forward = *g_real_math_down3d;
			menu_camera.up = *g_real_math_forward3d;
			placement = &menu_camera;
		}

		// With three player views the first takes two cells of the two-by-two grid.
		split_screen_choose_grid(view_count, layout, &grid);
		split_screen_place_view(view_number, &grid, &span, view_count, layout, &grid_position);
		split_screen_get_view_bounds(&grid_position, &grid, &span, &view->viewport, &view->safe_area);
		view_camera_from_placement((s_view_camera_fields *)view->frame_camera, (s_camera_placement *)placement,
			&span, &grid);
		render_set_split_screen_detail(view_count);

		// After a profile load, request the resources for the source camera's cluster and those visible from it
		// while frames are held back for geometry. Once none are held back, forget the load.
		if (g_geometry_cache_wait_frame_count <= 0)
			g_game_state_globals.was_loaded_from_profile = false;
		else if (g_game_state_globals.was_loaded_from_profile)
			cluster_predict_visible_resources(source->location.cluster_index);
	}
	else
	{
		view->viewport = g_render_display_setup.screen_rectangles.display;
		view->safe_area = g_render_display_setup.screen_rectangles.safe_area;
		view_camera_from_placement((s_view_camera_fields *)view->frame_camera, (s_camera_placement *)source, NULL, NULL);
	}

	// Visibility starts with the same camera as the frame to be drawn.
	memcpy(view->camera, view->frame_camera, sizeof(view->camera));
}
