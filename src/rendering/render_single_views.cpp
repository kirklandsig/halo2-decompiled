// @flags /O2 /arch:SSE /Gr
/* Draws what is not a player's view of the world: the interface that covers the whole screen, frames that
   hold only the interface or what a callback draws (as the progress text while a map loads), and the scenes with
   models that menus show in a rectangle.
   Each pushes a view on the view stack, draws and pops it again. A view has two cameras that start alike.
   g_render_view_storage keeps the one that tests visibility, and the stack keeps the one that draws.
   The stack saves the camera and projection as bytes. The projection and viewport routines read that camera as
   s_camera_storage. window_manager_render takes the four edges starting at top as the window bounds. */

#include "saved_frames_storage.h"
#include "timed_effect.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "window_channels.h"
#include "object_queries.h"
#include <string.h>

#include "render_single_views.h"
#include "render_frame_views.h"
#include "depth_of_field_layers.h"
#include "frame_storage.h"
#include "render_visibility_lists.h"
#include "shader_pass_parameters.h"
#include "loading.h"
#include "view_projection_and_weather.h"
#include "render_device.h"
#include "cutscene_draw.h"
#include "interface_quads.h"
#include "window_manager.h"
#include "movie_player.h"
#include "cache_copy_requests.h"
#include "map_transfer_status.h"
#include "structure_location.h"
#include "object_lighting_cache.h"
#include "render_lights_shadows_sky.h"
#include "dynamic_lights.h"
#include "screen_widgets.h"
#include "port_differences.h"

struct s_view_camera_fields;
struct s_render_camera_viewport;


extern dword g_render_frame_number, g_render_default_near_clip, g_render_default_far_clip;
// Active frames use the positive modes in e_frame_mode.
enum { k_no_active_frame = 0 };
long g_render_active_frame_mode;
long g_render_view_stack_top = NONE;

// Draws the interface that covers the whole screen over the players' views: the cutscene overlay, the lines
// between split screens and the windows. Only the interface view of a game leaves the players' views on the
// screen; any other is cleared to black first.
// @retail 0x2c790
void __stdcall render_interface_view(s_render_frame_view const *source)
{
	g_render_view_storage.view_context.view_index = NONE;
	memcpy(&g_render_view_storage.camera, &source->camera, sizeof(g_render_view_storage.camera));
	view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera, 0,
		(byte *)&g_render_view_storage.projection);
	s_saved_frame_view frame;
	memset(&frame, 0, sizeof(frame));
	memcpy(frame.camera, &source->frame_camera, sizeof(frame.camera));
	view_compute_projection_matrices((s_view_camera_fields const *)frame.camera, 0, frame.projection);
	frame.mode = _view_mode_screen;
	if (source->is_interface_view == true)
		frame.clears_target = 0;
	else
	{
		frame.clears_target = 1;
		frame.clear_color = *g_color_rgb_black;
	}
	long saved_index = ++g_render_view_stack_top;
	frame.index = NONE;
	g_saved_frames_storage.frames[saved_index] = frame;
	view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
	long volatile unused_is_interface_view = source->is_interface_view; /* Keep this read after frame activation, to match the original's code. */
	cutscene_draw_overlay();
	split_screen_draw_dividers();
	window_manager_render(k_window_channel_shared_window, NONE, (c_render_window *)&g_render_view_storage.camera.top);
	view_stack_pop();
}

typedef void (__stdcall *t_aux_view_callback)(void *context);

// Draws a whole frame through a callback. Clears the frame to the supplied color, or to black without one, and
// then calls callback, if there is one, with context. A running screen transition forces black.
// @retail 0x2ca00
void render_frame_with_callback(point3f const *clear_color, t_aux_view_callback callback, void *context)
{
	struct s_mode_parameters : s_render_frame_parameters
	{
		s_mode_parameters(long frame_mode)
		{
			memset(this, 0, sizeof(*this));
			mode = frame_mode;
		}
	};
	++g_render_frame_number;
	frame_apply_parameters(&s_mode_parameters(_frame_mode_callback));
	s_saved_frame_view frame;
	memset(&frame, 0, sizeof(frame));
	frame.mode = _view_mode_screen;
	point3f const *source;
	if (!clear_color)
		source = g_color_rgb_black;
	else
		source = clear_color;
	frame.clear_color = *source;
	frame.clears_target = 1;
	view_camera_from_placement((s_view_camera_fields *)frame.camera, 0, 0, 0);
	memcpy(&((s_camera_storage *)frame.camera)->top, &g_render_display_setup.screen_rectangles,
		sizeof(g_render_display_setup.screen_rectangles));
	view_compute_projection_matrices((s_view_camera_fields const *)frame.camera, 0, frame.projection);
	long saved_index = ++g_render_view_stack_top;
	g_render_view_storage.camera = *(s_camera_storage const *)frame.camera;
	g_saved_frames_storage.frames[saved_index] = frame;
	view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
	if (callback)
		callback(context);
	view_stack_pop();
	render_device_unbind_resources();
}

// Draws a whole frame that holds only the interface, with the movie behind it when one plays.
// @retail 0x2c8a0 standard
void __stdcall render_interface_frame(s_render_frame_view const *source)
{
	s_render_frame_parameters parameters;
	g_render_active_frame_mode = _frame_mode_interface;
	++g_render_frame_number;
	memset(&parameters, 0, sizeof(parameters));
	parameters.mode = _frame_mode_interface;
	frame_apply_parameters(&parameters);
	s_saved_frame_view frame;
	memset(&frame, 0, sizeof(frame));
	memcpy(&g_render_view_storage.camera, &source->camera, sizeof(g_render_view_storage.camera));
	view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera, 0,
		(byte *)&g_render_view_storage.projection);
	memcpy(frame.camera, &source->frame_camera, sizeof(frame.camera));
	view_compute_projection_matrices((s_view_camera_fields const *)frame.camera, 0, frame.projection);
	frame.clear_color = *g_color_rgb_black;
	frame.mode = _view_mode_screen;
	frame.clears_target = 1;
	long saved_index = ++g_render_view_stack_top;
	g_saved_frames_storage.frames[saved_index] = frame;
	view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
	if (g_movie_player_state.movie)
		bink_playback_present_frame();
	*(long *)g_window_manager.render_window_index = NONE;
	window_manager_render(k_window_channel_shared_window, NONE, (c_render_window *)&source->frame_camera.top);
	// Check the progress of the awaited map copy. This frame discards the returned fraction.
	if (g_loading_awaited_map_name)
	{
		long location = map_location_get(g_loading_awaited_map_name);
		if (location != _map_location_cached && location != _map_location_failed)
			cache_copy_progress_for_map(g_loading_awaited_map_name);
	}
	view_stack_pop();
	render_device_unbind_resources();
	g_render_active_frame_mode = k_no_active_frame;
}

// Draws a menu's scene of models into a rectangle of the screen, seen from position along forward. The menu has
// already collected its objects and lights.
// @retail 0x2c560
void render_scene_in_rectangle(short left, short top, short right, short bottom,
	vector3f const *forward, real vertical_fov_radians, vector3f const *up, point3f const *position)
{
	s_location location;
	location_find_for_position(&location, position);
	// Nothing here reads the location found above. The view context below gets cluster 0 and leaf 0.
	// The camera, with the rectangle for its picture
	s_saved_frame_view frame;
	s_camera_storage *camera = (s_camera_storage *)frame.camera;
	camera->up = *up;
	camera->forward = *forward;
	camera->position = *position;
	camera->unused24 = false;
	/* The two clip distances hold reals, though they are declared as dwords. */
	camera->near_distance = *(real const *)&g_render_default_near_clip;
	camera->far_distance = *(real const *)&g_render_default_far_clip;
	camera->angle = vertical_fov_radians;
	camera->scale = 1.0f;
	camera->left = left;
	camera->top = top;
	camera->right = right;
	camera->bottom = bottom;
	memcpy(&camera->safe_area, &camera->top, sizeof(short_rectangle2d));
	camera->has_crop = false;
	camera->has_offset = false;
	// Request no target clear, exposure or screen flash. Supply an empty fog state.
	frame.effects.exposure = NULL;
	frame.index = NONE;
	frame.mode = _view_mode_screen;
	frame.unused_view_flag = false;
	frame.clears_target = 0;
	memset(frame.fog_state, 0, sizeof(frame.fog_state));
	frame.effects.flash_blend_mode = _screen_flash_off;
	frame.effects.unknown1c = 0;
	frame.effects.unused_effect_flag = false;
	// The console leaves both unset. If the fog flag reads as true, the empty fog state clears the previous view's
	// fog. Otherwise the menu scene can keep that fog. With the scaling flag set, the shaders get no copy of the screen.
	PORT_SET(frame.effects.sets_fog, true);
	PORT_SET(frame.scaled, false);
	// Left, right, bottom and top have the same order as the two ranges of a box2f.
	real clip[4];
	render_camera_get_clip_bounds((s_render_camera_viewport const *)frame.camera, clip);
	view_compute_projection_matrices((s_view_camera_fields const *)frame.camera, (box2f const *)clip, frame.projection);
	// Count the menu scene as a world view and give it its own camera and higher detail.
	// Its view index stays NONE. It has no player or sky.
	g_render_view_storage.uses_detail_override = true;
	++g_render_world_view_count;
	g_render_view_storage.view_context.view_index = frame.index;
	g_render_view_storage.view_context.cluster = 0;
	g_render_view_storage.view_context.leaf = 0;
	g_render_view_storage.view_context.camera_lookup_failed = false;
	g_render_view_storage.view_context.local_user = NONE;
	g_render_view_storage.view_context.controller_index = NONE;
	g_render_view_storage.view_context.sky_index = NONE;
	g_render_view_storage.view_context.sky_has_render_model = false;
	memcpy(g_render_view_storage.view_context.frame_records, frame.fog_state, sizeof(frame.fog_state));
	g_render_view_storage.is_interface_scene = true;
	memcpy(&g_render_view_storage.camera, frame.camera, sizeof(g_render_view_storage.camera));
	view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera,
		(box2f const *)clip, (byte *)&g_render_view_storage.projection);
	first_person_render_models_update();
	sky_model_build_nodes();
	lights_update_distance_fades();
	long saved_index = ++g_render_view_stack_top;
	g_saved_frames_storage.frames[saved_index] = frame;
	view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
	render_view_passes(_view_passes_interface_scene, true, false, false, _depth_layer_none, _depth_layer_none, 0.0f);
	view_stack_pop();
	g_render_view_storage.is_interface_scene = false;
}

s_render_view_storage g_render_view_storage;

s_saved_frames_storage g_saved_frames_storage;
