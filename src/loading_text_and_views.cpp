// @flags /O2 /arch:SSE /Gr
#include "allocator_storage.h"
/* LOADING_TEXT_AND_VIEWS.CPP: the loading screen (the progress text in the
   language of the console) */

#include "base_definitions.h"
#include <xtl.h>
#include "language.h"
#include <stdio.h>
#include <stdarg.h>

/* the length of a wide string, at most maximum_count characters */
PRIVATE inline long ustrnlen(wchar_t const *string, long maximum_count)
{
	long length;

	for (length = 0; length < maximum_count && string[length]; length++)
	{
	}
	return length;
}

// @retail 0x223320
wchar_t const *loading_text_get(void)
{
	switch (get_current_language())
	{
	case 1:
		return L"\x8aad\x307f\x8fbc\x3093\x3067\x3044\x307e\x3059";
	case 2:
		return L"LADEN";
	case 3:
		return L"CHARGEMENT EN COURS";
	case 4:
		return L"CARGANDO";
	case 5:
		return L"CARICAMENTO";
	case 6:
		return L"\xbd88\xb7ec\xc624\xb294 \xc911";
	case 7:
		return L"\x8f09\x5165\x4e2d";
	default:
		return L"LOADING";
	}
}

// @retail 0x223720
wchar_t *ustrnzcatf(
	wchar_t *buffer,
	wchar_t const *format,
	...)
{
	wchar_t *local_0 = buffer;
	unsigned long length = 0;
	while (length < 62)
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
	long remaining = 63 - length;
	wchar_t *local_1 = buffer + length;
	va_list arguments;

	va_start(arguments, format);
	_vsnwprintf(local_1, remaining - 1, format, arguments);
	local_1[remaining - 1] = 0;
	va_end(arguments);
	return local_0;
}

#include "globals.h"
#include <string.h>

struct s_grid_pair
{
	short x, y;
};

struct s_view_grid_point
{
	short x, y;
};

struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

struct s_camera_placement;
struct s_view_grid_size;
struct s_view_camera_fields;

struct s_render_view_setup
{
	long is_interface_view, view_index, local_player_index;
	byte view_camera[0x74];
	byte camera[0x30];
	short_rect outer_bounds, inner_bounds;
	byte field_c0[0x34];
};

struct s_render_camera_source
{
	point3f position;
	byte field_c[0x14];
	vector3f forward, up;
	byte field_38[0x1c];
};

extern vector3f *g_real_math_down3d;
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;
extern long g_geometry_cache_wait_frame_count;

long window_manager_away_from_main_menu(void);
void split_screen_choose_grid(long arg_0, long arg_1, s_grid_pair *arg_2);
void split_screen_place_view(long arg_0, s_grid_pair const *arg_1, s_grid_pair *arg_2,
	long arg_3, long arg_4, s_grid_pair *arg_5);
void split_screen_get_view_bounds(s_view_grid_point const *arg_0, s_view_grid_point const *arg_1,
	s_view_grid_point const *arg_2, short_rect *arg_3, short_rect *arg_4);
void view_camera_from_placement(s_view_camera_fields *arg_3, s_camera_placement const *arg_0, s_view_grid_size const *arg_1, s_view_grid_size const *arg_2);
void render_set_split_screen_detail(long arg_0);
void cluster_predict_visible_resources(long arg_0);

// Builds the camera and screen rectangles for a player in the chosen layout or for the full interface.
// @retail 0x223080
void render_view_initialize(long arg_0, long arg_1, long arg_2, s_render_view_setup *arg_3,
	long arg_4, long arg_5, s_render_camera_source const *arg_6)
{
	s_render_camera_source local_0;
	s_grid_pair local_1, local_2, local_3;
	arg_3->is_interface_view = arg_0;
	arg_3->view_index = arg_1;
	arg_3->local_player_index = arg_2;
	if (!arg_0)
	{
		s_render_camera_source const *local_4 = arg_6;
		if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 3 && (byte)window_manager_away_from_main_menu())
		{
			local_0 = *arg_6;
			local_0.position = *g_real_math_origin3d;
			local_0.forward = *g_real_math_down3d;
			local_0.up = *g_real_math_forward3d;
			local_4 = &local_0;
		}
		split_screen_choose_grid(arg_4, arg_5, &local_1);
		split_screen_place_view(arg_1, &local_1, &local_2, arg_4, arg_5, &local_3);
		split_screen_get_view_bounds((s_view_grid_point *)&local_3, (s_view_grid_point *)&local_1,
			(s_view_grid_point *)&local_2, &arg_3->outer_bounds, &arg_3->inner_bounds);
		view_camera_from_placement((s_view_camera_fields *)arg_3->camera, (s_camera_placement *)local_4, (s_view_grid_size *)&local_2, (s_view_grid_size *)&local_1);
		render_set_split_screen_detail(arg_4);
		if (g_geometry_cache_wait_frame_count <= 0)
			g_allocator_storage.state.was_loaded_from_profile = false;
		else if (g_allocator_storage.state.was_loaded_from_profile)
			cluster_predict_visible_resources(*(short const *)((byte const *)arg_6 + 0x10));
	}
	else
	{
		arg_3->outer_bounds = g_render_display_setup.screen_rectangles.a;
		arg_3->inner_bounds = g_render_display_setup.screen_rectangles.b;
		view_camera_from_placement((s_view_camera_fields *)arg_3->camera, (s_camera_placement *)arg_6, 0, 0);
	}
	memcpy(arg_3->view_camera, arg_3->camera, sizeof(arg_3->view_camera));
}
