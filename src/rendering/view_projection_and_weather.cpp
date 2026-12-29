// @flags /O2 /arch:SSE /Gr
/* Places each player's view on the screen, builds its camera and projects the world onto it. Also moves the fog
   sheets and the weather particles that are drawn over that view.
   For a view, read split_screen_choose_grid, split_screen_place_view, view_camera_from_placement,
   render_camera_get_clip_bounds and view_compute_projection_matrices in that order. The last three also serve
   camera_request_visible_resources, which asks for the resources of the regions of the level that a camera can see.
   layered_fog_update moves four textured sheets of fog. weather_particles_update and weather_particles_render
   move and draw each local user's share of the particles. lens_flares_submit_for_view queues lens flares.
   The other functions are shared math helpers for rounding, absolute values, vector lengths, distances
   and points inside a volume. */
#include "bitmap_sequences.h"
#include "bitstream_vectors.h"
#include "view_projection_and_weather.h"
#include "layout_checks.h"
#include "random_fraction.h"
#include "visible_clusters.h"
#include "structure_geometry.h"
#include "layered_fog.h"
#include "render_globals_definition.h"
#include "render_targets.h"
#include "render_frame_views.h"
#include "depth_of_field_layers.h"
#include "geometry_cache.h"
#include <string.h>
#include <xmmintrin.h>
#include <xtl.h>
#include "weather_particles.h"
#include "timed_effect.h"
#include "visibility_query_record.h"

#include "base_definitions.h"
#include "frame_storage.h"
#include "shader_input_state.h"
#include "real_math_types.h"
#include <math.h>
#include "globals.h"
#include "cache_tag_instances.h"
#include "render_view_storage.h"
#include "vector_products.h"
#include "matrix_transform.h"

#include "dynamic_lights.h"
#include "render_lights_shadows_sky.h"
#include "shader_pass_parameters.h"
#include "cutscene_state.h"
#include "matrix4x3.h"
#include "render_queue.h"
#include "camera_observer_motion.h"
#include "resource_requests.h"
#include "physlib_memory_pools.h"
#include "ai.h"
#include "character_physics_walking.h"
#include "matrix_products.h"
#include "new_hud_player_icon.h"
#include "render_device.h"
#include "render_mode_pass.h"
#include "render_filters_and_visibility.h"
#include "map_types.h"
#include "value_limits.h"
#include "estimate_instructions.h"
#include "port_differences.h"

enum
{
	k_masked_list_all_flags = 0xffff,

	_clip_bound_left = 0,
	_clip_bound_right = 1,
	_clip_bound_bottom = 2,
	_clip_bound_top = 3,

	k_view_double_aspect_percent = 200,
	k_view_half_aspect_percent = 50,

	k_resource_search_camera_count = 1,

	k_layered_fog_scaled_view = k_local_player_limit,
	k_layered_fog_view_state_count = k_layered_fog_scaled_view + 1,
	k_layered_fog_cut_sheets_separately_flag = 1,
	k_first_fog_sheet_row = 1,

	_weather_particle_line = 2,
	k_nearby_weather_volume_limit = 32,
	k_default_vertex_shader_mode = 0, /* Selects program zero regardless of the variant index. */
	k_weather_bitmap_stage = 3,
	k_weather_color_attribute = 1,
	k_weather_alpha_shift = 24,
	k_weather_rgb_mask = 0xffffff
};

#define k_default_screen_width_real 640.0f
#define k_default_screen_height_real 480.0f
#define k_view_aspect_percent_scale 100
#define k_view_default_fov_scale 0.785f
#define k_view_wide_split_fov_scale 0.5f
#define k_view_tall_split_fov_scale 0.8f
#define k_standard_aspect_height_over_width 0.75f
#define k_widescreen_aspect_scale (4.0f / 3.0f)
#define k_widescreen_cutscene_tangent_scale 0.5625f
#define k_resource_search_viewport_inset 48.0f

#define k_ieee_float_exponent_shift 23
#define k_ieee_float_exponent_mask 255
#define k_ieee_float_exponent_bias 127
#define k_ieee_float_mantissa_bits_bias 150
#define k_ieee_float_mantissa_mask 0x7fffff
#define k_ieee_float_implicit_bit 0x800000
#define k_ieee_float_sign_shift 31
#define k_exponent_sign_shift 31 /* Sign of the integer exponent after removing the bias. */

#define k_random_sign_bit 0x80000000

#define k_layered_fog_sheet_count 4
#define k_layered_fog_step_fraction 0.25f
#define k_layered_fog_half_turn 3.1415927f

#define k_weather_inactive_age -1.0f
#define k_weather_minimum_speed_squared 9.99999905104687e-09f
#define k_weather_fade_radius_squared 0.040000003f
#define k_weather_inverse_fade_radius_squared 24.999998f
#define k_weather_alpha_scale 256.0f
#define k_weather_opaque_white 0xffffffff
/* The greatest unsigned 24-bit number. A point passes its size to the vertex program in the position's fourth
   component, multiplied by this. */
#define k_weather_point_size_scale 16777215.0f

typedef void (__stdcall *masked_list_proc)(long light_index, short mask);
void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc);

// Queues the lens flares and beams of the visible lights that are lit and allowed in this view, and the lens flares
// of the sky's lights. Does nothing unless enabled. A light can have a beam even if it has no lens flare.
// @retail 0x2c340
void lens_flares_submit_for_view(bool enabled)
{
	if (enabled)
	{
		// The light callback ignores the mask passed as its second argument.
		masked_list_iterate(g_visibility_camera_query.masked_lists.lights, k_masked_list_all_flags,
			(masked_list_proc)light_submit_lens_flare);
		sky_queue_light_flares();
	}
}

/* Where a camera stands (s_view_setup) and the camera of a rendered view (s_camera_storage), under the names that the
   header and the calling files use for them. The observer has already converted the placement's field of view to a
   vertical angle before the split-screen adjustment. */
struct s_camera_placement : s_view_setup
{
};

struct s_view_camera_fields : s_camera_storage
{
};

CHECK_SIZE(s_camera_placement, sizeof(s_view_setup));
CHECK_SIZE(s_view_camera_fields, sizeof(s_camera_storage));

real g_view_default_horizontal_fov;
// The default angle is copied here when the program starts.
static bool const initialize_default_view_angle = (g_view_default_horizontal_fov = g_view_fallback_horizontal_fov, true);

/* A camera with the part of the screen it draws into. The rectangle starting at top is the viewport in pixels.
   safe_area sets the center and vertical span. On a split screen it lies within the viewport.
   A crop selects a fraction (crop_scale) of the viewport around center_x and center_y, each from -1 to 1.
   Without a crop, has_offset shifts the view in pixels of a 640 by 480 screen. */
struct s_render_camera_viewport : s_camera_storage
{
};

// Writes the left, right, bottom and top edges of the rectangle that the projection shows on screen
// and always returns true. These coordinates are in clip space, with the origin at the center of safe_area.
// The bottom and top of safe_area are at -1 and 1. The viewport aspect sets the horizontal scale.
// Cropped and offset views and all views in the main menu scenario set the detail override.
// This favors more detailed materials and textures.
// @retail 0x2f970
bool render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *clip_bounds)
{
	real center_x = (view->safe_area.right + view->safe_area.left) * 0.5f;
	real center_y = (view->safe_area.top + view->safe_area.bottom) * 0.5f;
	real vertical_scale = 2.0f / (view->safe_area.bottom - view->safe_area.top);
	real horizontal_scale = (real)(view->bottom - view->top) / (view->right - view->left) * vertical_scale;
	clip_bounds[_clip_bound_left] = (view->left - center_x) * horizontal_scale;
	clip_bounds[_clip_bound_right] = (view->right - center_x) * horizontal_scale;
	clip_bounds[_clip_bound_bottom] = (center_y - view->bottom) * vertical_scale;
	clip_bounds[_clip_bound_top] = (center_y - view->top) * vertical_scale;
	g_render_view_storage.uses_detail_override = view->has_crop || view->has_offset;
	if (g_scenario)
		g_render_view_storage.uses_detail_override |= g_scenario->type == _map_type_main_menu;
	if (view->has_crop)
	{
		real width = clip_bounds[_clip_bound_right] - clip_bounds[_clip_bound_left];
		real new_width = view->crop_scale * width;
		real crop_center_x = ((view->center_x + 1.0f) * 0.5f) * width + clip_bounds[_clip_bound_left];
		real height = clip_bounds[_clip_bound_top] - clip_bounds[_clip_bound_bottom];
		real new_height = view->crop_scale * height;
		real crop_center_y = ((view->center_y + 1.0f) * 0.5f) * height + clip_bounds[_clip_bound_bottom];
		clip_bounds[_clip_bound_left] = crop_center_x - new_width * 0.5f;
		clip_bounds[_clip_bound_right] = new_width * 0.5f + crop_center_x;
		clip_bounds[_clip_bound_bottom] = crop_center_y - new_height * 0.5f;
		clip_bounds[_clip_bound_top] = new_height * 0.5f + crop_center_y;
	}
	else if (view->has_offset)
	{
		real shift_x = (real)((clip_bounds[_clip_bound_right] - clip_bounds[_clip_bound_left]) *
			(1.0f / k_default_screen_width_real)) * view->offset_x;
		real shift_y = (real)((clip_bounds[_clip_bound_top] - clip_bounds[_clip_bound_bottom]) *
			(1.0f / k_default_screen_height_real)) * view->offset_y;
		clip_bounds[_clip_bound_left] += shift_x;
		clip_bounds[_clip_bound_right] += shift_x;
		clip_bounds[_clip_bound_bottom] -= shift_y;
		clip_bounds[_clip_bound_top] -= shift_y;
	}
	return true;
}

// Builds a view's camera from a placement, or a camera at the origin if source is NULL. Clears the crop and leaves
// the offsets as they are. The placement's vertical angle and field of view ratio shrink by a factor that depends
// on the shape of the view, which covers cell_extent cells of the grid. The factor is 0.5 for a view with twice the
// screen's aspect ratio, 0.8 for one with half of it and 0.785 for any other or without a grid.
// @retail 0x2f800
void view_camera_from_placement(s_view_camera_fields *view, s_camera_placement const *source,
	s_view_grid_point const *cell_extent, s_view_grid_point const *grid_size)
{
	// Taking the address keeps the grid pointer in its argument slot, as in the original's code.
	(void)&grid_size;
	if (source)
	{
		view->position = source->position;
		view->forward = source->forward;
		view->up = source->up;
		view->angle = source->vertical_field_of_view;
		view->scale = source->field_of_view_ratio;
		real factor = k_view_default_fov_scale;
		if (cell_extent && grid_size)
		{
			long aspect_percent = cell_extent->x * grid_size->y * k_view_aspect_percent_scale / (cell_extent->y * grid_size->x);
			if (aspect_percent == k_view_double_aspect_percent)
				factor = k_view_wide_split_fov_scale;
			else if (aspect_percent == k_view_half_aspect_percent)
				factor = k_view_tall_split_fov_scale;
		}
		view->angle *= factor;
		view->scale *= factor;
	}
	else
	{
		view->position = *g_real_math_origin3d;
		view->forward = *g_real_math_forward3d;
		view->up = *g_real_math_up3d;
		view->scale = 1.0f;
		view->angle = (real)(2.0 * atan2((double)(tan(g_view_default_horizontal_fov * 0.5f) *
			k_standard_aspect_height_over_width), 1.0));
	}
	view->unused24 = false;
	view->near_distance = g_render_clip_distances.lo;
	view->far_distance = g_render_clip_distances.hi;
	view->has_crop = false;
}

/* The numbers from which a view's projection is built. The scales and offsets map the edges of the frustum, the region
   of space that the camera can see, to -1 at the left and bottom and to 1 at the right and top. */
struct s_projection_scalars
{
	box2f clip;  /* the rectangle to show, in clip space (render_camera_get_clip_bounds) */
	real viewport_width, viewport_height;  /* in pixels */
	real clip_half_width, clip_half_height;  /* half the size of clip */
	real offset_x, offset_y;
	real scale_x, scale_y;
	real left, right, bottom, top;  /* the edges of the frustum one unit ahead of the camera */
};

// Computes the scales, offsets and frustum edges of a camera from its angle, aspect and clip rectangle. While
// a cutscene plays a widescreen view shows less at the top and bottom.
// @retail 0x2fb70
void render_camera_get_projection_terms(s_view_camera_fields const *view, box2f const *clip, s_projection_scalars *terms)
{
	// The four edges from view->top on, read as one rectangle. The pointer stands to match the original's code.
	short_rectangle2d const *viewport = (short_rectangle2d const *)&view->top;
	terms->viewport_width = (real)(viewport->right - viewport->left);
	terms->viewport_height = (real)(viewport->bottom - viewport->top);
	if (!clip)
	{
		terms->clip.x0 = terms->clip.y0 = -1.0f;
		terms->clip.x1 = terms->clip.y1 = 1.0f;
	}
	else
		terms->clip = *clip;
	terms->clip_half_width = (terms->clip.x1 - terms->clip.x0) * 0.5f;
	terms->clip_half_height = (terms->clip.y1 - terms->clip.y0) * 0.5f;
	terms->offset_x = (terms->clip.x1 + terms->clip.x0) / terms->clip_half_width * -0.5f;
	terms->offset_y = (terms->clip.y0 + terms->clip.y1) / terms->clip_half_height * -0.5f;
	real tangent = (real)tan((double)(view->angle * 0.5f));
	real aspect = terms->viewport_width / terms->viewport_height;
	if (render_is_widescreen())
	{
		aspect *= k_widescreen_aspect_scale;
		if (g_cutscene_globals && g_cutscene_globals->is_playing)
			tangent = k_widescreen_cutscene_tangent_scale * (tangent * k_widescreen_aspect_scale);
	}
	else if (g_cutscene_globals && g_cutscene_globals->is_playing)
	{
		// Only the stored clip rectangle changes here. The half-height and offset are already fixed.
		real scale = terms->viewport_height * (1.0f / k_default_screen_height_real);
		terms->clip.y0 = terms->clip.y0 * scale;
		terms->clip.y1 = scale * terms->clip.y1;
	}
	terms->scale_x = 1.0f / (terms->clip_half_width * aspect * tangent);
	terms->scale_y = 1.0f / (terms->clip_half_height * tangent);
	terms->left = 0.0f - (terms->offset_x + 1.0f) * (1.0f / terms->scale_x);
	terms->right = 0.0f - (terms->offset_x - 1.0f) * (1.0f / terms->scale_x);
	terms->bottom = 0.0f - (terms->offset_y + 1.0f) * (1.0f / terms->scale_y);
	terms->top = 0.0f - (terms->offset_y - 1.0f) * (1.0f / terms->scale_y);
}

/* Rounds a number up to a whole one by working on its bits. Its magnitude must be below 2^24. A magnitude below 2^-8
   asks for a shift of 32 or more, which C++ leaves undefined, but the mask in result then gives zero whatever the
   shift gave. This is inline to match the original's code in light_shadow_set_constants and
   breakable_surface_play_effects. */
// @retail 0x48e70
inline long real_ceiled_to_long(real value)
{
	long bits = *(long *)&value;
	long exponent = (bits >> k_ieee_float_exponent_shift) & k_ieee_float_exponent_mask;
	long shift = k_ieee_float_mantissa_bits_bias - exponent;
	long mantissa = ((bits & k_ieee_float_mantissa_mask) | k_ieee_float_implicit_bit) >> shift;
	long sign = bits >> k_ieee_float_sign_shift;
	long result = ((mantissa ^ sign) - sign) & ~((exponent - k_ieee_float_exponent_bias) >> k_exponent_sign_shift);
	long increment;
	if (!sign && bits && (((exponent - k_ieee_float_exponent_bias) >> k_exponent_sign_shift) ||
		(((1 << shift) - 1) & bits & k_ieee_float_mantissa_mask)))
		increment = 1;
	else
		increment = 0;
	return result + increment;
}

/* The part of a sphere that lies behind all of the planes. A level lists such volumes in weather_exclusions to keep
   weather particles out of them. */
struct s_sphere_plane_volume
{
	point3f center;
	real radius;
	long count;
	plane3f *planes;
};

CHECK_SIZE(s_sphere_plane_volume, 0x18);

// Returns true if a point lies inside the sphere and behind every plane of a volume.
// Up to 0.0001 in front of a plane still counts as behind it.
// @retail 0x38390
bool sphere_plane_volume_contains_point(point3f const *point, s_sphere_plane_volume const *volume)
{
	vector3f delta;
	delta.i = point->x - volume->center.x;
	delta.j = point->y - volume->center.y;
	delta.k = point->z - volume->center.z;
	real distance_squared = delta.i * delta.i;
	distance_squared += delta.k * delta.k;
	distance_squared += delta.j * delta.j;
	bool result = false;
	if (distance_squared < volume->radius * volume->radius)
	{
		bool outside = false;
		for (long i = 0; i < volume->count; ++i)
		{
			plane3f const *plane = &volume->planes[i];
			real distance_to_plane = point->x * plane->i + plane->j * point->y + plane->k * point->z - plane->d;
			if (distance_to_plane > k_real_epsilon)
			{
				outside = true;
				break;
			}
		}
		result = !outside;
	}
	return result;
}

// Returns the absolute value of a number.
// @retail 0x1c1a0
double __cdecl real_absolute_value(real value)
{
	return fabs(value);
}

// Returns the smallest whole number that is not below a value.
// @retail 0x1d6d0
double __stdcall real_ceiling(real value)
{
	return ceil(value);
}

// Returns the largest whole number that is not above a value.
// @retail 0x2b460
double __cdecl real_floor(real value)
{
	return floor(value);
}

// This declaration keeps the call out of line in the depth ramp of fullscreen_passes.cpp.
__declspec(noinline) double __stdcall real_whole_part_below(real value);

// Returns the largest whole number no greater than the value. It uses a different calling convention from real_floor.
// @retail 0x2b480
double __stdcall real_whole_part_below(real value)
{
	return floor(value);
}

/* Scales a 2D vector to length one and returns its old length. A vector shorter than 0.0001 stays unchanged
   and gives 0. It stays a call to match the original's code in path_is_right_corner_preferred. */
__declspec(noinline) inline real normalize2d(point2f *vector);

// Scales a 2D vector to length one and returns its old length. A vector shorter than 0.0001 stays as it is
// and gives 0.
// @retail 0x2b400
inline real normalize2d(point2f *vector)
{
	real length = (real)sqrt(vector->x * vector->x + vector->y * vector->y);
	if (!(fabs(length) < k_real_epsilon))
	{
		real inverse_length = 1.f / length;
		vector->x = vector->x * inverse_length;
		vector->y = inverse_length * vector->y;
		return length;
	}
	return 0.f;
}

// Scales a vector to length one, unless it is zero, and returns it.
// @retail 0x4efb0
inline vector3f *vector3f_normalize_in_place(vector3f *vector)
{
	real length_squared = vector->i * vector->i + vector->j * vector->j + vector->k * vector->k;
	if (length_squared != 0.0f)
	{
		real inverse = (real)(1.0f / sqrt(length_squared));
		vector->i = (real)(vector->i * inverse);
		vector->j = (real)(vector->j * inverse);
		vector->k = (real)(vector->k * inverse);
	}
	return vector;
}

// Returns one if two points are no farther apart than a radius, else zero. The comparison squares the radius,
// so its sign makes no difference.
// @retail 0x461c0
long points_are_within_distance(point3f const *first_point, point3f const *second_point, real radius)
{
	/* The radius is read through a pointer to match the original's code. */
	real const *radius_reference = &radius;
	vector3f delta;
	vector3d_from_points3d(first_point, second_point, &delta);
	real distance_squared = delta.i * delta.i;
	distance_squared += delta.k * delta.k;
	distance_squared += delta.j * delta.j;
	if (distance_squared <= *radius_reference * *radius_reference)
		return 1;
	return 0;
}

// Finds a grid of columns (x) and rows (y) that holds a number of views. The layout _split_screen_rows puts two views
// one above the other, and any other layout puts them side by side. Three or four views get two columns and two rows.
// @retail 0x2f600
void split_screen_choose_grid(long view_count, long layout, s_view_grid_point *grid)
{
	long columns = 1;
	long rows = 1;
	bool stack_two_views = layout == _split_screen_rows;
	while (columns * rows < view_count)
	{
		bool needs_column;
		if (stack_two_views)
			needs_column = columns < rows;
		else
			needs_column = columns <= rows;
		if (needs_column)
			++columns;
		else
		{
			columns = 1;
			++rows;
		}
	}
	grid->x = (short)columns;
	grid->y = (short)rows;
}

// Finds the grid cell of a view and the number of cells it covers. If a cell is left over, the first view covers
// two, next to each other with _split_screen_rows and one above the other with any other layout.
// @retail 0x2f640
void split_screen_place_view(long view_index, s_view_grid_point const *dimensions, s_view_grid_point *extent,
	long view_count, long layout, s_view_grid_point *cell)
{
	extent->x = extent->y = 1;
	long column_count = dimensions->x;
	long cell_count = column_count * dimensions->y;
	long skipped_cells = 0;
	if (view_count < cell_count)
	{
		if (layout == _split_screen_rows)
		{
			if (!view_index)
				extent->x = 2;
			else
				skipped_cells = 1;
		}
		else if (!view_index)
			extent->y = 2;
		else
			skipped_cells = view_index / column_count;
	}
	long position = view_index + skipped_cells;
	cell->x = (short)(position % dimensions->x);
	cell->y = (short)(position / dimensions->x);
}

// Scales an axis of the camera to length one. An axis shorter than 0.0001 stays as it is.
PRIVATE __forceinline void normalize_projection_axis(vector3f *axis)
{
	real length = (real)sqrt(axis->k * axis->k + axis->j * axis->j + axis->i * axis->i);
	if (!(fabs(length) < k_real_epsilon))
	{
		real inverse = 1.0f / length;
		axis->i *= inverse;
		axis->j *= inverse;
		axis->k *= inverse;
	}
}

/* The projection of a view, as view_compute_projection_matrices writes it into an s_projection_storage. */
struct s_view_projection_matrices
{
	transform4x3f world_to_camera;
	transform4x3f camera_to_world;
	real bounds[4];  /* the left, right, bottom and top edges of the view one unit ahead of the camera */
	real matrix[16];  /* four rows of four, one after the other. A point is multiplied as a row on the left. */
	real screen_scale_x, screen_scale_y;  /* pixels per world unit one unit ahead, s_frame_storage::screen_scale */
};

CHECK_SIZE(s_view_projection_matrices, sizeof(s_projection_storage));
CHECK_OFFSET(s_view_projection_matrices, matrix, 0x78);

// Builds the transforms between the world and a camera, the frustum's edges and the projection matrix, and writes them
// to projection_buffer, an s_projection_storage. The camera looks down its negative z axis. The near plane need not
// face the camera. A near distance of 0 puts the camera's near_clip_plane in its place, and the depths in the matrix
// are then measured from that plane.
// @retail 0x2fd90
void view_compute_projection_matrices(s_view_camera_fields const *view, box2f const *clip, byte *projection_buffer)
{
	s_view_projection_matrices *projection = (s_view_projection_matrices *)projection_buffer;
	s_projection_scalars scalars;
	render_camera_get_projection_terms(view, clip, &scalars);

	// Build an orthonormal camera frame and its inverse. Axes shorter than 0.0001 stay unnormalized.
	vector3f right, up, backward;
	cross3f(&view->forward, &view->up, &right);
	cross3f(&right, &view->forward, &up);
	vector3f_negate_inline(&view->forward, &backward);
	normalize_projection_axis(&right);
	normalize_projection_axis(&up);
	normalize_projection_axis(&backward);
	// The x, y and z columns of this transform are camera right, up and backward.
	projection->camera_to_world.forward = right;
	projection->camera_to_world.left = up;
	projection->camera_to_world.up = backward;
	projection->camera_to_world.position = view->position;
	projection->camera_to_world.scale = 1.0f;
	matrix4x3_invert(&projection->camera_to_world, &projection->world_to_camera);
	projection->screen_scale_x = scalars.viewport_width * scalars.scale_x * 0.5f;
	projection->screen_scale_y = scalars.viewport_height * scalars.scale_y * 0.5f;
	memcpy(projection->bounds, &scalars.left, sizeof(projection->bounds));

	// Express the near plane in camera space before scaling depth.
	plane3f plane;
	if (view->near_distance == 0.0f)
	{
		// The camera stores the four plane coefficients as raw words.
		matrix_transform_plane(&projection->world_to_camera, (plane3f const *)view->near_clip_plane, &plane);
	}
	else
	{
		plane.i = 0.0f;
		plane.j = 0.0f;
		plane.k = 1.0f;
		plane.d = 0.0f - view->near_distance;
	}
	// How far ahead of the camera the plane crosses its viewing axis. This is negative for a plane that crosses it
	// behind the camera.
	real near_axis_distance = 0.0f - plane.d / plane.k;
	real far_distance = view->far_distance;
	real depth_scale = (real)(far_distance / ((far_distance - near_axis_distance) *
		(fabs(plane.i / plane.k) + fabs(plane.j / plane.k) + 1.0f)));
	plane.i = depth_scale * plane.i / plane.k;
	plane.j = depth_scale * plane.j / plane.k;
	plane.k = depth_scale;
	plane.d = 0.0f - depth_scale * near_axis_distance;
	// A clip plane that crosses the axis behind the camera is turned around.
	if (plane.d > 0.0f && view->near_distance == 0.0f)
	{
		plane.i = 0.0f - plane.i;
		plane.j = 0.0f - plane.j;
		plane.k = 0.0f - plane.k;
		plane.d = 0.0f - plane.d;
	}

	// Each index is four times the row plus the column. Column 2 gives the depth and carries the tilt of the
	// clip plane.
	memset(projection->matrix, 0, sizeof(projection->matrix));
	projection->matrix[0] = scalars.scale_x;
	projection->matrix[2] = 0.0f - plane.i;
	projection->matrix[5] = scalars.scale_y;
	projection->matrix[6] = 0.0f - plane.j;
	projection->matrix[8] = 0.0f - scalars.offset_x;
	projection->matrix[9] = 0.0f - scalars.offset_y;
	projection->matrix[10] = 0.0f - plane.k;
	projection->matrix[11] = -1.0f;
	projection->matrix[14] = plane.d;
}

CHECK_OFFSET(s_view_setup, location.cluster_index, 0x10);
CHECK_OFFSET(s_visible_cluster_collection, clusters, 0xa6e);

// Requests the resources of the clusters (regions of the level) visible from a camera. Insetting safe_area by 48
// pixels on each edge expands the search beyond the 640 by 480 viewport. The search needs the buffer that the
// physics scratch pool uses. If that pool is open, the search closes it, which also releases any physical overflow
// pool, and opens only the scratch pool again.
// @retail 0x3f660
void camera_request_visible_resources(transform4x3f const *matrix)
{
	bool restore = g_physlib_scratch_pool != NULL;
	if (restore)
		physlib_overflow_pools_dispose();
	s_visible_cluster_collection *collection = (s_visible_cluster_collection *)g_visibility_query_buffer;
	g_visibility_query_buffer_borrowed = true;
	s_view_setup setup;
	camera_view_build_from_axes(&setup, &matrix->position,
		&matrix->forward, &matrix->up);
	// The projection and portal queries use different views of the same camera.
	s_render_camera_viewport view;
	view_camera_from_placement((s_view_camera_fields *)&view, (s_camera_placement const *)&setup, NULL, NULL);
	view.top = view.left = 0;
	view.right = k_screen_width;
	view.bottom = k_screen_height;
	view.safe_area = *(short_rectangle2d const *)&view.top;
	view.safe_area.left = (short)(view.safe_area.left + k_resource_search_viewport_inset);
	view.safe_area.top = (short)(view.safe_area.top + k_resource_search_viewport_inset);
	view.safe_area.right = (short)(view.safe_area.right - k_resource_search_viewport_inset);
	view.safe_area.bottom = (short)(view.safe_area.bottom - k_resource_search_viewport_inset);
	view.has_crop = false;
	view.center_x = view.center_y = 0.0f;
	view.has_offset = false;
	view.offset_x = view.offset_y = 0.0f;
	// The clip bounds are returned as four consecutive reals.
	box2f clip;
	render_camera_get_clip_bounds(&view, (real *)&clip);
	byte projection[sizeof(s_projection_storage)];
	view_compute_projection_matrices((s_view_camera_fields *)&view, &clip, projection);
	s_planar_camera camera;
	long cluster_index = setup.location.cluster_index;
	// A local reference holds the starting cluster index across the camera conversion to match the original's code.
	long const &start_cluster = cluster_index;
	planar_camera_from_view((s_planar_camera_source const *)&view, &camera, projection);
	visibility_find_clusters_through_portals(k_resource_search_camera_count, &camera, start_cluster, collection);
	s_structure_bsp_tag *structure = g_loaded_level_section;
	for (long i = 0; i < collection->cluster_count; ++i)
	{
		short cluster = collection->clusters[i].index;
		s_level_cluster *entry = &structure->clusters[cluster];
		predicted_resources_request(&entry->expected_resources, _predicted_resources_all);
	}
	g_visibility_query_buffer_borrowed = false;
	if (restore)
		physlib_scratch_pool_initialize();
}

/* The fog sheets and the wind of one view, kept from one update to the next. The four sheets stand at even spacings
   between the near and the far bound. As the camera moves ahead they come nearer, and a sheet that passes the near
   bound starts again as the farthest one. */
struct s_layered_fog_state
{
	bool initialized;
	byte pad_01[3];
	transform4x3f previous_world_to_camera;
	long nearest_sheet;  /* index of the sheet nearest to the camera. The others follow in order. */
	real angle;  /* how far the textures have turned, in radians */
	real phase;  /* distance of the nearest sheet from the near bound, in spacings, from 0 up to but excluding 1 */
	real previous_time;
	point2f texture_offsets[k_layered_fog_sheet_count];
	/* The wind. Its targets last duration seconds from changed_time. */
	point2f direction;
	point2f target_direction;
	real speed;
	real target_speed;
	real changed_time;
	real duration;
};

/* The settings of the fog sheets in the map: how they follow the camera, their texture and its animation, and the
   wind that moves them. The wind picks a new speed and duration between the low and high values. */
struct s_layered_fog_definition
{
	byte flags;  /* k_layered_fog_cut_sheets_separately_flag */
	byte unknown01[0x3];
	real heading_scale;  /* scales how far the textures turn with the camera */
	real motion_scale;  /* scales how far the textures slide as the camera and the wind move sideways */
	real phase_scale;  /* scales how far the sheets come nearer as the camera moves ahead */
	real size;  /* repeats of the texture across the view at the far bound */
	byte unknown14[0x4];
	long bitmap_index;
	/* The aspect stretches the sheets and the weight multiplier makes them stronger or fainter. Both change as the
	   camera tilts from level to vertical, straight up or down. The weight multiplier is 1 looking level. */
	real aspect_looking_level;
	real aspect_looking_vertical;
	real weight_multiplier_looking_vertical;
	/* Seconds for each frame of the animation. Zero draws the middle channel of a still texture and a negative value
	   the first channel. */
	real frame_duration;
	real speed_low;  /* world units per second */
	real speed_high;  /* The wind stays as it is unless this is positive. */
	real duration_low;  /* seconds */
	real duration_high;
	real blend;  /* share of the target speed and direction that each update takes on */
	real turn;  /* Higher values up to 1 favor sharper turns of the wind. */
	vector3f offset;  /* added to the wind's displacement at each update */
};
CHECK_SIZE(s_layered_fog_definition, 0x50);
CHECK_OFFSET(s_layered_fog_definition, flags, 0x0);
CHECK_OFFSET(s_layered_fog_definition, heading_scale, 0x4);
CHECK_OFFSET(s_layered_fog_definition, motion_scale, 0x8);
CHECK_OFFSET(s_layered_fog_definition, phase_scale, 0xc);
CHECK_OFFSET(s_layered_fog_definition, size, 0x10);
CHECK_OFFSET(s_layered_fog_definition, bitmap_index, 0x18);
CHECK_OFFSET(s_layered_fog_definition, aspect_looking_level, 0x1c);
CHECK_OFFSET(s_layered_fog_definition, aspect_looking_vertical, 0x20);
CHECK_OFFSET(s_layered_fog_definition, weight_multiplier_looking_vertical, 0x24);
CHECK_OFFSET(s_layered_fog_definition, frame_duration, 0x28);
CHECK_OFFSET(s_layered_fog_definition, speed_low, 0x2c);
CHECK_OFFSET(s_layered_fog_definition, speed_high, 0x30);
CHECK_OFFSET(s_layered_fog_definition, duration_low, 0x34);
CHECK_OFFSET(s_layered_fog_definition, duration_high, 0x38);
CHECK_OFFSET(s_layered_fog_definition, blend, 0x3c);
CHECK_OFFSET(s_layered_fog_definition, turn, 0x40);
CHECK_OFFSET(s_layered_fog_definition, offset, 0x44);

// Advances the supplied seed and returns its high 16 bits. The step stays inline here
// and is written out again for the wind direction to match the original code.
static __forceinline dword weather_random_next_word(dword *seed)
{
	*seed = *seed * k_random_multiplier + k_random_increment;
	return *seed >> (long)k_random_result_shift;
}

// Returns a random number from 0 through 1, including both endpoints. Advances local_seed.
static __forceinline real weather_random_unit_real(void)
{
	return (real)weather_random_next_word(&g_random_seeds->local_seed) * (1.0f / k_random_word_maximum_real);
}

/* Moves a point to a random place on the diagonal, where both coordinates are the same number from 0 through 1.
   Each use draws two random numbers and drops the first. The console form passes both to point2f_set, and the code
   that the original's compiler makes from it stores the second one in both coordinates. Another compiler would give
   each coordinate its own number, so the PC form drops the first with a comma operator and stores the second twice. */
#define layered_fog_randomize_point(point) PORT_OR_CONSOLE( \
	(point)->x = (point)->y = (weather_random_unit_real(), weather_random_unit_real()), \
	point2f_set(point, weather_random_unit_real(), weather_random_unit_real()))

// Interpolates between the bounds with a random fraction from 0 through 1.
static __forceinline real weather_sample_between_bounds(real lower, real upper)
{
	real random = weather_random_unit_real();
	return lower + (upper - lower) * random;
}

/* Four states belong to the player views. A fifth is shared by scaled views. */
long g_layered_fog_view_index;
s_layered_fog_state g_layered_fog_view_states[k_layered_fog_view_state_count];

// Updates the wind of this view and writes how far it has moved the fog since its last update. The wind blends toward
// its target speed and direction and picks new targets when their time is up. Its direction becomes (1, 0) if it is
// too short to normalize. A highest speed that is not positive leaves the wind and its targets as they are.
// @retail 0x28580
void layered_fog_update_wind(long sheets_tag_index, real time, vector3f *wind_displacement)
{
	s_layered_fog_definition const *definition =
		(s_layered_fog_definition const *)g_tag_instances[sheets_tag_index & k_tag_index_mask].bytes;
	long view_index = g_layered_fog_view_index;
	point2f *direction = &g_layered_fog_view_states[view_index].direction;
	real delta = time - g_layered_fog_view_states[view_index].previous_time;
	g_layered_fog_view_states[view_index].previous_time = time;
	if (definition->speed_high > 0.0f)
	{
		// Ease toward the target, then restore unit length.
		real direction_x = direction->x;
		point2f *target = &g_layered_fog_view_states[view_index].target_direction;
		real direction_y = direction->y;
		real keep = 1.0f - definition->blend;
		direction_x *= keep;
		direction_y *= keep;
		direction->x = direction_x;
		direction->y = direction_y;
		real blend = definition->blend;
		direction->x = (target->x * blend) + direction_x;
		direction->y = target->y * blend + direction_y;
		real length = (real)sqrt(direction->x * direction->x +
			direction->y * direction->y);
		if (!(fabs(length) < k_real_epsilon))
		{
			real inverse = 1.0f / length;
			direction->x *= inverse;
			direction->y *= inverse;
		}
		else
			length = 0.0f;
		real magnitude = length;
		if (magnitude == 0.0f)
		{
			direction->x = 1.0f;
			direction->y = 0.0f;
		}
		real speed_blend = definition->blend;
		g_layered_fog_view_states[view_index].speed = (1.0f - speed_blend) * g_layered_fog_view_states[view_index].speed +
			speed_blend * g_layered_fog_view_states[view_index].target_speed;
		if (time - g_layered_fog_view_states[view_index].changed_time >= g_layered_fog_view_states[view_index].duration)
		{
			// Mix the current heading with a random turn to either side.
			real turn = (real)pow(weather_random_unit_real(), 1.0f - definition->turn);
			g_random_seeds->local_seed = g_random_seeds->local_seed * k_random_multiplier + k_random_increment;
			real sign = (g_random_seeds->local_seed & k_random_sign_bit) > 0 ? -1.0f : 1.0f;
			point2f perpendicular;
			perpendicular.x = 0.0f - direction->y;
			real *perpendicular_y = &perpendicular.y;
			*perpendicular_y = direction->x;
			real side = sign * turn;
			perpendicular.x *= side;
			perpendicular.y *= side;
			real straight = 1.0f - turn;
			target->x = direction->x * straight + perpendicular.x;
			target->y = direction->y * straight + perpendicular.y;
			if (normalize2d(target) == 0.0f)
			{
				target->x = 1.0f;
				target->y = 0.0f;
			}
			g_layered_fog_view_states[view_index].target_speed =
				weather_sample_between_bounds(definition->speed_low, definition->speed_high);
			g_layered_fog_view_states[view_index].changed_time = time;
			g_layered_fog_view_states[view_index].duration =
				weather_sample_between_bounds(definition->duration_low, definition->duration_high);
		}
	}

	// Speed is per second, while the blend above runs once per update.
	wind_displacement->i = direction->x * g_layered_fog_view_states[view_index].speed * delta;
	wind_displacement->j = direction->y * g_layered_fog_view_states[view_index].speed * delta;
	wind_displacement->k = 0.0f;
}

/* The sheets as the full screen passes read them (layered_fog.h). The flag is set once the animation gives a negative
   frame. Nothing else reads it. */
s_layered_fog g_layered_fog;
byte g_layered_fog_negative_frame_seen;

/* One of the four fog sheets. The address is calculated at each use to match the original's code. */
#define FOG_SHEET(index) (((s_layered_fog_sheet *)g_layered_fog.rows + k_first_fog_sheet_row)[index])

/* Sets four values in a row. The function and the extra parentheses in layered_fog_update are there to match
   the original's code. */
PRIVATE __forceinline void vector4f_set(real *vector, real first, real second, real third, real fourth)
{
	vector[0] = first;
	vector[1] = second;
	vector[2] = third;
	vector[3] = fourth;
}

// Moves the four fog sheets of a view and sets the animation, weights and texture coordinates with which the full
// screen passes draw them. Does nothing for a view without a fog tag. The sheets use the state of the view updated
// before this one. Only the wind uses the state of the current view.
// @retail 0x27aa0 standard
void layered_fog_update(void)
{
	if (g_frame_storage.sheets_tag_index == NONE || !g_frame_storage.sheets_tag_index)
		return;
	// g_layered_fog_view_index is still that of the last update with a fog tag, initially zero.
	real time = (real)g_frame_parameters.time;
	s_layered_fog_state *state = g_layered_fog_view_states + g_layered_fog_view_index;
	s_layered_fog_sheet *sheets = (s_layered_fog_sheet *)g_layered_fog.rows + k_first_fog_sheet_row;
	s_layered_fog_definition const *definition =
		(s_layered_fog_definition const *)g_tag_instances[g_frame_storage.sheets_tag_index & k_tag_index_mask].bytes;
	s_bitmap_tag *bitmap = g_tag_instances[definition->bitmap_index & k_tag_index_mask].bitmap;
	g_layered_fog_view_index = g_frame_storage.index;
	if (g_frame_storage.scaled)
		g_layered_fog_view_index = k_layered_fog_scaled_view;

	// The blend is 1 looking level and 0 looking straight up or down.
	// The call to cosf uses the unrounded product to match the original's code.
	real blend = (cosf(g_frame_storage.camera.forward.k * k_layered_fog_half_turn) + 1.0f) * 0.5f;
	g_layered_fog.render_target_index = _render_target_fog_sheets;
	g_layered_fog.scale = 0.5f;
	g_layered_fog.aspect = definition->aspect_looking_vertical * (1.0f - blend) + definition->aspect_looking_level * blend;
	g_layered_fog.multiplier = definition->weight_multiplier_looking_vertical * (1.0f - blend) + blend;
	g_layered_fog.cuts_sheets_separately = (definition->flags & k_layered_fog_cut_sheets_separately_flag) != 0;

	// Each view starts with four random texture offsets.
	transform4x3f fog_translation = *g_real_math_identity_matrix4x3;
	transform4x3f *previous = &state->previous_world_to_camera;
	if (!state->initialized)
	{
		memset(state, 0, sizeof(*state));
		layered_fog_randomize_point(&state->texture_offsets[0]);
		layered_fog_randomize_point(&state->texture_offsets[1]);
		layered_fog_randomize_point(&state->texture_offsets[2]);
		layered_fog_randomize_point(&state->texture_offsets[3]);
		*previous = g_frame_storage.world_to_camera;
		state->initialized = true;
	}

	// Wind and camera motion combine in the new view.
	vector3f motion;
	layered_fog_update_wind(g_frame_storage.sheets_tag_index, time, &motion);
	// Read definition->offset.i by byte address to preserve the original load order.
	fog_translation.position.x = *(real *)((byte const *)definition + (long)offsetof(s_layered_fog_definition, offset.i)) + motion.i;
	fog_translation.position.y = definition->offset.j + motion.j;
	fog_translation.position.z = definition->offset.k + motion.k;
	transform4x3f relative;
	matrix4x3_invert(previous, &relative);
	matrix4x3_concatenate(&fog_translation, &relative, &relative);
	matrix4x3_concatenate(&g_frame_storage.world_to_camera, &relative, &relative);
	*previous = g_frame_storage.world_to_camera;

	// The far distance sets the texture scale for the whole stack.
	real_bounds const *bounds = &g_frame_storage.sheet_distances;
	if (!(bounds->hi > bounds->lo))
		return;
	real step = (bounds->hi - bounds->lo) * k_layered_fog_step_fraction;
	real inverse_span = 1.0f / (k_real_epsilon > bounds->hi - bounds->lo ? k_real_epsilon : bounds->hi - bounds->lo);
	real aspect = ((real)(short)g_frame_storage.bottom - (real)(short)g_frame_storage.top) /
		((real)(short)g_frame_storage.right - (real)(short)g_frame_storage.left);
	real largest_distance = k_real_epsilon > bounds->hi ? k_real_epsilon : bounds->hi;
	real texture_motion_scale = (real)(definition->size * 0.5f /
		(tan(g_frame_storage.camera.angle * 0.5f) * largest_distance * aspect));

	// The textures turn as the previous camera's right axis changes direction in the new view.
	// The phase tracks the fraction of a sheet interval.
	// The previous camera's positive x axis points right. Its angle in the new view
	// sets how far the fog textures turn, scaled by heading_scale.
	vector3f camera_right_axis = { 1.0f, 0.0f, 0.0f };
	vector3f previous_camera_right;
	matrix_transform_vector(&relative, &camera_right_axis, &previous_camera_right);
	real *angle = &state->angle;
	// The cosine and sine take the angle before it is rounded, as in the original.
	double turned = *angle - -(atan2(previous_camera_right.j, previous_camera_right.i) * definition->heading_scale);
	*angle = (real)turned;
	real cosine = (real)cos(turned);
	real sine = (real)sin(turned);
	real stepped_phase = state->phase - definition->phase_scale / (step < k_real_epsilon ? k_real_epsilon : step) * relative.position.z;
	state->phase = stepped_phase;
	real crossing = (real)(floor((double)stepped_phase));
	state->phase = (real)((double)state->phase - crossing);

	// Each whole spacing crossed rotates the sheet order by one.
	long *nearest_sheet = &state->nearest_sheet;
	*nearest_sheet -= (long)crossing;
	while (*nearest_sheet < 0)
		*nearest_sheet += k_layered_fog_sheet_count;
	while (*nearest_sheet >= k_layered_fog_sheet_count)
		*nearest_sheet -= k_layered_fog_sheet_count;
	// Even a jump of several sheets resets just one texture offset.
	if (crossing < 0.0f)
	{
		long wrapped = (*nearest_sheet + (k_layered_fog_sheet_count - 1)) % k_layered_fog_sheet_count;
		layered_fog_randomize_point(&state->texture_offsets[wrapped]);
	}
	else if (crossing > 0.0f)
		layered_fog_randomize_point(&state->texture_offsets[*nearest_sheet]);
	if (state->phase < 0.0f || state->phase >= 1.0f)
		return;

	// Stagger animated sheets through the cycle. Each static sheet keeps its own bitmap.
	long i = 0;
	real offsets[k_layered_fog_sheet_count] = { 0.0f, 0.7135f, 0.3422f, 0.5798f };
	for (; i < k_layered_fog_sheet_count; ++i)
	{
		if (definition->frame_duration > 0.0f)
		{
			real animation_frame = bitmap->bitmap_count * offsets[i] +
				state->previous_time / definition->frame_duration;
			double frame = animation_frame;
			sheets[i].bitmap = (long)floor(frame) % bitmap->bitmap_count;
			sheets[i].fraction = PIN(animation_frame - (real)(floor(frame)), 0.0f, 1.0f);
			if (sheets[i].bitmap < 0)
			{
				if (!g_layered_fog_negative_frame_seen)
					g_layered_fog_negative_frame_seen = 1;
				sheets[i].bitmap = 0;
			}
		}
		else
		{
			sheets[i].bitmap = i % bitmap->bitmap_count;
			sheets[i].fraction = 0.0f;
		}
	}

	// The sheets run from near to far and fade at both ends.
	for (long j = 0; j < k_layered_fog_sheet_count; ++j)
	{
		long index = (*nearest_sheet + j) % k_layered_fog_sheet_count;
		real distance = (j + state->phase) * step + bounds->lo;
		real fraction = (distance - bounds->lo) * inverse_span;
		real centered = fraction * 2.0f - 1.0f;
		real offset_from_center = centered >= 0.0f ? centered : 0.0f - centered;
		real cubed_offset = (real)pow((double)offset_from_center, 3.0);
		real weight = (real)pow((double)(1.0f - cubed_offset), 2.0);
		weight *= g_layered_fog.multiplier;
		real size = definition->size / (bounds->hi < k_real_epsilon ? k_real_epsilon : bounds->hi) * distance;

		// The texture moves with the sheet center.
		point3f center;
		real_point3d_set(&center, 0.0f, 0.0f, 0.0f - distance);
		real x = center.x, y = center.y, z = center.z;
		if (relative.scale != 1.0f)
		{
			x *= relative.scale;
			y *= relative.scale;
			z *= relative.scale;
		}
		real dx = relative.up.i * z + relative.left.i * y + relative.forward.i * x + relative.position.x;
		real dy = relative.up.j * z + relative.left.j * y + relative.forward.j * x + relative.position.y;
		state->texture_offsets[index].x -= (dy * sine * g_layered_fog.aspect + dx * cosine) *
			definition->motion_scale * texture_motion_scale * 0.5f;
		state->texture_offsets[index].y -= (dy * cosine * g_layered_fog.aspect - dx * sine) *
			definition->motion_scale * texture_motion_scale * 0.5f;

		// Positive duration blends channels, zero selects the middle and negative selects the first.
		if (definition->frame_duration != 0.0f)
		{
			real frame_fraction = FOG_SHEET(index).fraction;
			real bounded = PIN(fraction, 0.0f, 1.0f);
			real weight_third = PIN(frame_fraction * frame_fraction * weight, 0.0f, 1.0f);
			real weight_second = PIN((frame_fraction * 2.0f) * (1.0f - frame_fraction) * weight, 0.0f, 1.0f);
			real weight_first = PIN(((1.0f - frame_fraction) * (1.0f - frame_fraction)) * weight, 0.0f, 1.0f);
			vector4f_set(FOG_SHEET(index).weights, weight_first, weight_second, weight_third, bounded);
		}
		else
		{
			real bounded = PIN(fraction, 0.0f, 1.0f);
			real clamped = PIN(weight, 0.0f, 1.0f);
			vector4f_set(FOG_SHEET(index).weights, 0.0f, clamped, 0.0f, bounded);
		}
		vector4f_set(&FOG_SHEET(index).coordinates[0], size * cosine * 0.5f,
			size * sine * aspect * 0.5f, 0.0f, state->texture_offsets[index].x);
		vector4f_set(&FOG_SHEET(index).coordinates[4], size * sine * -0.5f,
			size * cosine * aspect * 0.5f, 0.0f, state->texture_offsets[index].y);
	}
}

/* weather_update_and_render sets these for view zero. All views share the seconds since view zero's last update
   and the strength of the weather, 1 when full. The interval counts as zero if the previous update time
   is zero or the clock goes backward. */
extern real g_weather_elapsed_seconds, g_weather_fade_current;

/* Returns 1 over the square root, by the processor's fast estimate. */
PRIVATE __forceinline real particle_inverse_sqrt(real magnitude)
{
	real result;
	__asm
	{
		ESTIMATE_INVERSE_ROOT_XMM0_FROM(magnitude)
		movss result, xmm0
	}
	return result;
}

/* Both particle passes divide the particles among local users. They read g_local_player_assignments->user_count,
   which counts assigned local user slots. player_count also includes players without a local slot.
   The byte address preserves the original's load order. */
#define WEATHER_USER_COUNT() (*(short *)((byte *)g_local_player_assignments + (long)offsetof(s_local_player_assignments, user_count)))

/* Moves a point by a transform. The original has the calculation of transform4x3f_apply_point inline here. */
static inline void transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = matrix->forward.i * x + matrix->left.i * y + matrix->up.i * z + matrix->position.x;
	out->y = matrix->forward.j * x + matrix->left.j * y + matrix->up.j * z + matrix->position.y;
	out->z = matrix->forward.k * x + matrix->left.k * y + matrix->up.k * z + matrix->position.z;
}

// Moves this view's share of the particles of a volume, an s_weather_particle_volume, and always returns true.
// Live particles wrap in a box ahead of the camera and retire near the camera and in the level's exclusion volumes.
// New particles start around the camera at age zero and skip these tests. If the particles cannot be loaded, only
// the elapsed time advances. particle_volume and definition are cast at each use to match the original's code.
// @retail 0x38450
bool __stdcall weather_particles_update(byte *particle_volume, byte const *definition, real portal_distance)
{
	s_weather_particle_extent extent = ((s_weather_particle_volume *)particle_volume)->extent;
	real fade = 1.0f;
	point3f camera = g_frame_storage.camera.position;
	long nearby_count = 0;
	// A portal is an opening between clusters. A positive portal distance further fades nearby unwrapped points.
	if (portal_distance > 0.0f)
	{
		if (((s_weather_definition const *)definition)->fade_distance > 0.0f)
			fade = 1.0f - (portal_distance / ((s_weather_definition const *)definition)->fade_distance < 1.0f ?
				portal_distance / ((s_weather_definition const *)definition)->fade_distance : 1.0f);
		else
			fade = 0.0f;
	}
	((s_weather_particle_volume *)particle_volume)->elapsed += g_weather_elapsed_seconds;
	if (geometry_cache_block_acquire(&((s_weather_particle_volume *)particle_volume)->geometry, k_geometry_block_read_and_wait))
	{
		s_weather_particle_block *block = ((s_weather_particle_volume *)particle_volume)->blocks;
		short user_count = WEATHER_USER_COUNT();
		// Each local user gets an equal share. The count of particles that live on can reach limit + 1.
		// New particles do not count until the next update, so many can start while the count is low.
		long count = block->count / PIN(user_count, 1, (long)k_local_player_limit);
		long start = g_frame_storage.index * count;
		long limit = (long)(count * g_weather_fade_current);
		s_structure_bsp_tag *structure = g_loaded_level_section;
		real radius = MAX(MAX(((s_weather_particle_volume *)particle_volume)->extent.width,
			((s_weather_particle_volume *)particle_volume)->extent.height),
			((s_weather_particle_volume *)particle_volume)->extent.depth);

		// Keep exclusion volumes whose spheres overlap a sphere centered on the camera.
		// Its radius is the largest dimension of the particle box.
		// The console has room for 32 volumes and does not check the append. The PC version has room for 256.
		s_sphere_plane_volume *nearby[k_nearby_weather_volume_limit PORT_ONLY(* 8)];
		if (structure->weather_exclusion_count > 0)
		{
			for (long i = 0; i < structure->weather_exclusion_count; ++i)
			{
				s_sphere_plane_volume *volume = &structure->weather_exclusions[i];
				real dx = volume->center.x - g_frame_storage.camera.position.x;
				real dy = volume->center.y - g_frame_storage.camera.position.y;
				real dz = volume->center.z - g_frame_storage.camera.position.z;
				real combined = volume->radius + radius;
				real distance_squared = dz * dz + dy * dy + dx * dx;
				if (distance_squared < combined * combined)
				{
					PORT_BREAK_WITH_NOTE_IF(nearby_count == (long)NUMBEROF(nearby),
						"this level has more than 256 dry places close together: it rains or snows in the rest");
					nearby[nearby_count++] = volume;
				}
			}
		}

		// Update the live particles in this view's slice of the block.
		long active = 0;
		for (long j = start; j < start + count; ++j)
		{
			s_weather_particle_vertex *vertex = block->vertices + j;
			s_weather_particle_motion *particle = block->particles + j;
			if (particle->age >= 0.0f)
			{
				particle->age += g_weather_elapsed_seconds;
				real drift = ((s_weather_definition const *)definition)->wind.jitter_step;
				{
					real *jitter = &particle->jitter_z;
					real varied = particle->jitter_z;
					varied += weather_sample_between_bounds(-1.0f, 1.0f) * drift;
					*jitter = PIN(varied, -1.0f, 1.0f);
				}
				{
					real *jitter = &particle->jitter_x;
					real varied = particle->jitter_x;
					varied += weather_sample_between_bounds(-1.0f, 1.0f) * drift;
					*jitter = PIN(varied, -1.0f, 1.0f);
				}
				{
					real *jitter = &particle->jitter_y;
					real varied = particle->jitter_y;
					varied += weather_sample_between_bounds(-1.0f, 1.0f) * drift;
					*jitter = PIN(varied, -1.0f, 1.0f);
				}

				// Add the jitter to the wind before applying the particle's response and gravity.
				// One variable holds the vertical jitter force here and the reciprocal of a new wind divisor below.
				// It stays one because the original's code was matched in this form.
				vector3f force;
				force.i = ((s_weather_definition const *)definition)->wind.jitter_force.i * particle->jitter_x +
					((s_weather_definition const *)definition)->wind.velocity.i;
				force.j = ((s_weather_definition const *)definition)->wind.jitter_force.j * particle->jitter_y +
					((s_weather_definition const *)definition)->wind.velocity.j;
				real jitter_force_or_inverse_divisor =
					((s_weather_definition const *)definition)->wind.jitter_force.k * particle->jitter_z;
				force.k = jitter_force_or_inverse_divisor + ((s_weather_definition const *)definition)->wind.velocity.k;
				vector3f accel;
				if (particle->wind_divisor > k_real_epsilon)
				{
					real inverse = 1.0f / particle->wind_divisor;
					accel.i = inverse * force.i;
					accel.j = inverse * force.j;
					accel.k = inverse * force.k;
				}
				else
				{
					real wind_divisor = weather_sample_between_bounds(k_weather_default_minimum_wind_divisor,
						k_weather_default_maximum_wind_divisor);
					jitter_force_or_inverse_divisor = 1.0f / wind_divisor;
					particle->wind_divisor = wind_divisor;
					accel.i = jitter_force_or_inverse_divisor * force.i;
					accel.j = jitter_force_or_inverse_divisor * force.j;
					accel.k = jitter_force_or_inverse_divisor * force.k;
				}
				accel.k -= ((s_weather_definition const *)definition)->wind.gravity;
				real delta = g_weather_elapsed_seconds;
				vector3f_add_scaled(&particle->velocity, &accel, delta, &particle->velocity);

				// Skip the approximate speed limit for very small velocities.
				real speed_squared = length_sq3f(&particle->velocity);
				if (speed_squared > ((s_weather_particle_volume *)particle_volume)->maximum_speed *
					((s_weather_particle_volume *)particle_volume)->maximum_speed && speed_squared > k_weather_minimum_speed_squared)
				{
					real scale = particle_inverse_sqrt(speed_squared);
					scale *= ((s_weather_particle_volume *)particle_volume)->maximum_speed;
					particle->velocity.i *= scale;
					particle->velocity.j *= scale;
					particle->velocity.k *= scale;
				}
				point_offset_along_vector(&vertex->position, &particle->velocity, delta, &vertex->position);

				// In camera space, x and y extend half a box width and height from zero, and z runs from -depth to
				// zero. Removing whole box lengths alone can leave wrapped false and the world position unchanged.
				point3f local;
				transform_point(&g_frame_storage.world_to_camera, &vertex->position, &local);
				if (extent.width > k_real_epsilon && extent.height > k_real_epsilon && extent.depth > k_real_epsilon)
				{
					local.x /= extent.width;
					local.x -= (long)local.x;
					bool wrapped = false;
					if (local.x < -0.5f)
					{
						local.x += 1.0f;
						wrapped = true;
					}
					else if (local.x > 0.5f)
					{
						local.x -= 1.0f;
						wrapped = true;
					}
					local.x *= extent.width;
					local.y /= extent.height;
					local.y -= (long)local.y;
					if (local.y < -0.5f)
					{
						local.y += 1.0f;
						wrapped = true;
					}
					else if (local.y > 0.5f)
					{
						local.y -= 1.0f;
						wrapped = true;
					}
					local.y *= extent.height;
					if (local.z < 0.0f - extent.depth)
						wrapped = true;
					local.z /= extent.depth;
					local.z -= (long)local.z;
					if (local.z > 0.0f)
					{
						local.z -= 1.0f;
						wrapped = true;
					}
					local.z *= extent.depth;

					// Only nearby unwrapped points get a new color. Other points keep any earlier fade.
					if (!wrapped)
					{
						if (((s_weather_particle_volume *)particle_volume)->type != _weather_particle_line)
						{
							real distance_squared = local.z * local.z + local.y * local.y + local.x * local.x;
							if (k_weather_fade_radius_squared > distance_squared)
							{
								real ratio = distance_squared * k_weather_inverse_fade_radius_squared;
								vertex->color = ((long)(ratio * fade * k_weather_alpha_scale) << (long)k_weather_alpha_shift) | k_weather_rgb_mask;
							}
						}
					}
					else
					{
						transform_point(&g_frame_storage.camera_to_world, &local, &vertex->position);
					}
				}

				// Retire particles near the camera or inside one of the exclusion volumes.
				bool inside = false;
				real exclusion = ((s_weather_particle_volume *)particle_volume)->extent.exclusion;
				if (exclusion > 0.0f)
				{
					real dx = g_frame_storage.camera.position.x - vertex->position.x;
					real dy = g_frame_storage.camera.position.y - vertex->position.y;
					real dz = g_frame_storage.camera.position.z - vertex->position.z;
					real distance_squared = dz * dz + dy * dy + dx * dx;
					if (distance_squared < exclusion * exclusion)
						inside = true;
				}
				if (!inside)
				{
					for (long k = 0; k < nearby_count; ++k)
					{
						if (sphere_plane_volume_contains_point(&vertex->position, nearby[k]))
						{
							inside = true;
							break;
						}
					}
				}
				if (active <= limit && !inside)
					++active;
				else
					particle->age = k_weather_inactive_age;
			}
			else if (active < limit)
			{
				// A new particle stays hidden until its age is positive.
				vertex->color = k_weather_opaque_white;
				real sample = weather_random_unit_real();
				particle->wind_divisor = sample * (((s_weather_particle_volume *)particle_volume)->maximum_wind_divisor -
					((s_weather_particle_volume *)particle_volume)->minimum_wind_divisor) +
					((s_weather_particle_volume *)particle_volume)->minimum_wind_divisor;
				sample = weather_random_unit_real();
				particle->velocity.i = sample * ((s_weather_particle_volume *)particle_volume)->initial_velocity.i;
				sample = weather_random_unit_real();
				particle->velocity.j = sample * ((s_weather_particle_volume *)particle_volume)->initial_velocity.j;
				sample = weather_random_unit_real();
				particle->velocity.k = sample * ((s_weather_particle_volume *)particle_volume)->initial_velocity.k;
				sample = weather_random_unit_real();
				vertex->size = sample * (((s_weather_particle_volume *)particle_volume)->maximum_size -
					((s_weather_particle_volume *)particle_volume)->minimum_size) +
					((s_weather_particle_volume *)particle_volume)->minimum_size;
				particle->age = 0.0f;
				vertex->position.x = weather_sample_between_bounds(-1.0f, 1.0f) * extent.depth + camera.x;
				vertex->position.y = weather_sample_between_bounds(-1.0f, 1.0f) * extent.width + camera.y;
				vertex->position.z = weather_sample_between_bounds(-1.0f, 1.0f) * extent.height + camera.z;
				particle->jitter_x = weather_sample_between_bounds(-1.0f, 1.0f);
				particle->jitter_y = weather_sample_between_bounds(-1.0f, 1.0f);
				particle->jitter_z = weather_sample_between_bounds(-1.0f, 1.0f);
			}
		}
	}
	return true;
}

/* Returns the bits of a real, in which form the graphics device takes it. */
static __forceinline dword weather_render_float_bits(real value)
{
	return *(dword *)&value;
}

/* Draws this view's share of the particles of a volume, an s_weather_particle_volume. Always returns true, since the
   shader setup does. Drawing proceeds without testing that result. Particles of positive age appear as textured
   points or, for type 2, as trails with separate opacities at each end. If the particles cannot be loaded,
   nothing is drawn. */
// @retail 0x391f0
bool __stdcall weather_particles_render(void *particle_volume)
{
	s_weather_particle_volume *volume = (s_weather_particle_volume *)particle_volume;
	bool result = true;
	bool lines = volume->type == _weather_particle_line;
	bool geometry_ready = geometry_cache_block_acquire(&volume->geometry, k_geometry_block_read_and_wait);
	if (geometry_ready)
	{
		s_weather_particle_block *block = volume->blocks;
		g_render_shader_state_dirty = 1;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
		vertex_shader_select_global_variant(k_default_vertex_shader_mode, 0, _global_vertex_shader_weather_particles);
		render_view_set_constants(false, (byte *)&g_frame_storage.camera, g_frame_storage.projection, g_render_main_target_index);
		result = weather_particles_set_shader(lines);

		// Point sprites shrink with distance. Lines keep their width in pixels.
		if (!lines)
		{
			D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
			D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, TRUE);
			D3DDevice_SetRenderState(D3DRS_POINTSCALE_A, weather_render_float_bits(0.0f));
			D3DDevice_SetRenderState(D3DRS_POINTSCALE_B, weather_render_float_bits(0.0f));
			// Point scale and line width pass to the device as the raw bits of a real.
			real scale = 1.0f;
			D3DDevice_SetRenderState(D3DRS_POINTSCALE_C, *(dword *)&scale);
		}

		// Blend against the scene without changing its depth.
		dword first_alpha = (dword)(long)(volume->first_alpha * k_weather_alpha_scale) << (long)k_weather_alpha_shift;
		dword second_alpha = (dword)(long)(volume->second_alpha * k_weather_alpha_scale) << (long)k_weather_alpha_shift;
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
		D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		if (!lines)
			texture_stage_bind_tag_bitmap(volume->bitmap_index, 0, k_weather_bitmap_stage, 0.0f);
		texture_stages_apply_all();
		if (volume->type != _weather_particle_line)
		{
			D3DDevice::Begin(D3DPT_POINTLIST);
		}
		else
		{
			real width = volume->width;
			D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)&width);
			D3DDevice::Begin(D3DPT_LINELIST);
		}
		// Draw this view's share of the particles even if the update could not acquire the block.
		short user_count = WEATHER_USER_COUNT();
		long divisor = user_count < 1 ? 1 : user_count > k_local_player_limit ? (long)k_local_player_limit : user_count;
		long count = block->count / divisor;
		long first = g_frame_storage.index * count;
		for (long i = first; i < first + count; ++i)
		{
			s_weather_particle_vertex *vertex = block->vertices + i;
			s_weather_particle_motion *particle = block->particles + i;
			if (!(particle->age > 0.0f))
				continue;
			if (!lines)
			{
				D3DDevice_SetVertexDataColor(k_weather_color_attribute, vertex->color);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y,
					vertex->position.z, vertex->size * k_weather_point_size_scale);
			}
			else
			{
				// Extend the trail backward using current velocity, elapsed seconds and trail_length.
				real scale = g_weather_elapsed_seconds;
				point3f trail_start;
				trail_start.x = vertex->position.x - (particle->velocity.i * scale) * volume->trail_length;
				trail_start.y = vertex->position.y - (particle->velocity.j * scale) * volume->trail_length;
				trail_start.z = vertex->position.z - (particle->velocity.k * scale) * volume->trail_length;
				D3DDevice_SetVertexDataColor(k_weather_color_attribute, (vertex->color & k_weather_rgb_mask) | first_alpha);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, trail_start.x, trail_start.y, trail_start.z, 1.0f);
				D3DDevice_SetVertexDataColor(k_weather_color_attribute, (vertex->color & k_weather_rgb_mask) | second_alpha);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
			}
		}

		// Turn off point sprites, point scaling, alpha blending and alpha testing for the next draw.
		D3DDevice_End();
		D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
		D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, FALSE);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		g_render_shader_state_dirty = 1;
		shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
	}
	return result;
}
