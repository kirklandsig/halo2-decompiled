// @flags /O2 /arch:SSE /Gr
/* The loading screen uses the console language for its progress label.
   The renderer sets up a view for each local player and a full-screen view for the interface. */

#include "allocator_storage.h"
#include "base_definitions.h"
#include "language.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "globals.h"
#include "camera_storage.h"
#include "object_queries.h"
#include "layout_checks.h"
#include "loading_text_and_views.h"
#include "vector_basis_and_quaternion.h"
#include "shader_pass_parameters.h"
#include "window_manager_events.h"
#include "view_projection_and_weather.h"
#include "render_lights_shadows_sky.h"
#include "render_visibility_lists.h"

// Unlisted languages use the English label.
// @retail 0x223320
wchar_t const *loading_text_get(void)
{
	switch (get_current_language())
	{
	case _language_japanese:
		return L"\x8aad\x307f\x8fbc\x3093\x3067\x3044\x307e\x3059";
	case _language_german:
		return L"LADEN";
	case _language_french:
		return L"CHARGEMENT EN COURS";
	case _language_spanish:
		return L"CARGANDO";
	case _language_italian:
		return L"CARICAMENTO";
	case _language_korean:
		return L"\xbd88\xb7ec\xc624\xb294 \xc911";
	case _language_chinese:
		return L"\x8f09\x5165\x4e2d";
	default:
		return L"LOADING";
	}
}

// The label and formatted percentage share a limit. A zero at its end closes the string even when the formatted text
// fills every available slot.
// @retail 0x223720
wchar_t *ustrnzcatf(
	wchar_t *buffer,
	wchar_t const *format,
	...)
{
	wchar_t *line_start = buffer;
	unsigned long length = 0;
	while (length < k_loading_line_length)
	{
		if (!buffer[length])
			break;
		if (!buffer[length + 1])
		{
			++length;
			break;
		}
		length += 2;
	}
	long remaining = k_loading_line_length + 1 - length;
	wchar_t *append_at = buffer + length;
	va_list arguments;

	va_start(arguments, format);
	_vsnwprintf(append_at, remaining - 1, format, arguments);
	append_at[remaining - 1] = 0;
	va_end(arguments);
	return line_start;
}

struct s_grid_pair
{
	short x, y;
};

/* The start of s_render_frame_view up to the histogram. Keep both camera addresses
   as byte arrays for the original compiler. The frame camera extends through unknownc0. */
struct s_render_view_setup
{
	long is_interface_view, view_index, local_player_index;
	byte camera[sizeof(s_camera_storage)];
	byte frame_camera[offsetof(s_camera_storage, top)];
	short_rectangle2d viewport, safe_area;
	byte unknownc0[0x34];
};
CHECK_OFFSET(s_render_view_setup, camera, 0xc);
CHECK_OFFSET(s_render_view_setup, frame_camera, 0x80);
CHECK_OFFSET(s_render_view_setup, viewport, 0xb0);
CHECK_OFFSET(s_render_view_setup, safe_area, 0xb8);
CHECK_SIZE(s_render_view_setup, 0xf4);

/* The view of a local player (s_view_setup in camera_observer_motion.h) */
struct s_render_camera_source
{
	point3f position;
	s_location location;
	vector3f velocity;
	vector3f forward, up;
	byte unknown38[0x54 - 0x38];
};
CHECK_SIZE(s_render_camera_source, 0x54);

extern long g_geometry_cache_wait_frame_count;

// A player's grid cells determine the screen bounds and the scale of the field of view.
// The interface always uses the full display and its safe area.
// @retail 0x223080
void render_view_initialize(long for_interface, long view_number, long player_slot, s_render_view_setup *view,
	long view_count, long layout, s_render_camera_source const *source)
{
	s_render_camera_source menu_camera;
	s_grid_pair grid, span, grid_position;

	// Player views are numbered from zero. The local player slots can have gaps.
	view->is_interface_view = for_interface;
	view->view_index = view_number;
	view->local_player_index = player_slot;
	if (!for_interface)
	{
		s_render_camera_source const *placement = source;
		// In the menu scenario the camera looks down from the origin once the main menu
		// has been out of focus for 200 milliseconds.
		if (g_current_game && g_current_game->is_running && g_current_game->game_type == _game_loop_state_main_menu &&
			(byte)window_manager_away_from_main_menu())
		{
			menu_camera = *source;
			menu_camera.position = *g_real_math_origin3d;
			menu_camera.forward = *g_real_math_down3d;
			menu_camera.up = *g_real_math_forward3d;
			placement = &menu_camera;
		}

		// With three players the first view takes two cells of the two-by-two grid.
		split_screen_choose_grid(view_count, layout, &grid);
		split_screen_place_view(view_number, &grid, &span, view_count, layout, &grid_position);
		split_screen_get_view_bounds((s_view_grid_point *)&grid_position, (s_view_grid_point *)&grid,
			(s_view_grid_point *)&span, &view->viewport, &view->safe_area);
		view_camera_from_placement((s_view_camera_fields *)view->frame_camera, (s_camera_placement *)placement,
			(s_view_grid_size *)&span, (s_view_grid_size *)&grid);
		render_set_split_screen_detail(view_count);

		// After a profile load, the source camera's cluster determines which resources to request.
		if (g_geometry_cache_wait_frame_count <= 0)
			g_allocator_storage.state.was_loaded_from_profile = false;
		else if (g_allocator_storage.state.was_loaded_from_profile)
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
