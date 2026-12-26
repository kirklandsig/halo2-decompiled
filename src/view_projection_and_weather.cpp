// @flags /O2 /arch:SSE /Gr
/* The camera of a view: its field of view, its clip rectangle and its projection, and the place of each view
   on a split screen. The file also moves the sheets of the layered fog, moves and draws the particles of the
   weather, and holds small math helpers that many other files use. */
#include "bitmap_sequences.h"
#include "weather_particles.h"
#include "shader_storage.h"
#include "timed_effect.h"
#include "visibility_storage.h"

#include "base_definitions.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "real_math_types.h"
#include <math.h>
#include "globals.h"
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
#include "havok_memory_pools.h"
#include "ai.h"
#include "character_physics_walking.h"
#include "matrix_products.h"
#include "new_hud_player_icon.h"
#include "render_device.h"
#include "flexible_surface.h"
#include "selected_source_pass.h"
#include "render_filters_and_visibility.h"

enum
{
	k_masked_list_all_flags = 0xffff,

	_clip_bound_left = 0,
	_clip_bound_right = 1,
	_clip_bound_bottom = 2,
	_clip_bound_top = 3,

	_scenario_type_main_menu = 2,
	_split_screen_layout_standard = 1,

	k_view_double_aspect_percent = 200,
	k_view_half_aspect_percent = 50,

	k_default_viewport_width = 640,
	k_default_viewport_height = 480,

	_predicted_resource_request_all = 0,

	k_layered_fog_view_state_count = 5
};

#define k_real_epsilon 0.0001f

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

#define k_tag_index_mask 0xffff
#define k_random_lcg_multiplier 1664525
#define k_random_lcg_increment 1013904223
#define k_random_word_shift 16
#define k_random_word_maximum_real 65535.0f
#define k_random_sign_bit 0x80000000

#define k_layered_fog_sheet_count 4

struct s_masked_list;
typedef void (__stdcall *masked_list_proc)(long value, short mask);
void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc);

// Adds the lens flares of the visible lights and of the sky to the view, if world effects are on.
// @retail 0x2c340
void lens_flares_submit_for_view(bool enabled)
{
	if (enabled)
	{
		masked_list_iterate(g_visibility_camera_query.legacy_lists.filtered, k_masked_list_all_flags, (masked_list_proc)light_submit_lens_flare);
		sky_queue_light_flares();
	}
}

/* A camera as the game hands it over. angle is its horizontal field of view in radians. */
struct s_camera_placement
{
	point3f position;
	byte unknown0c[0x14];
	vector3f forward;
	vector3f up;
	byte unknown38[0x14];
	real angle;
	real scale;
};

/* The camera of a view. angle is the vertical field of view in radians. A near_distance of 0 means that
   near_clip_plane, a plane in the world, cuts the view off in front. */
struct s_view_camera_fields
{
	point3f position;
	vector3f forward;
	vector3f up;
	bool flag24;
	byte unknown25[3];
	real angle;
	real scale;
	byte viewport_rectangles[0x10];
	real near_distance;
	real far_distance;
	byte near_clip_plane[0x10];
	bool is_cropped;
};

/* Width counts columns and height counts rows in the split screen grid. */
struct s_view_grid_size
{
	short width, height;
};

real g_view_default_horizontal_fov;
// Copied when the program starts.
static bool const initialize_default_view_angle = (g_view_default_horizontal_fov = g_view_fallback_horizontal_fov, true);

/* The inner rectangle is the viewport in pixels. The outer rectangle sets the center and vertical span.
   A crop selects a fraction (crop_scale) of the viewport around center_x and center_y, each from -1 to 1.
   Without a crop, offset shifts the view in pixels of a 640 by 480 screen. */
struct s_render_camera_viewport
{
	byte unknown00[0x30];
	short top, left, bottom, right;
	short outer_top, outer_left, outer_bottom, outer_right;
	byte unknown40[0x18];
	bool crop;
	byte unknown59[3];
	real center_x, center_y, crop_scale;
	bool offset;
	byte unknown69[3];
	real offset_x, offset_y;
};

struct s_viewport_bounds
{
	short top, left, bottom, right;
};

// Returns true and writes left, right, bottom and top in clip space. The outer height spans -1 to 1
// vertically. The viewport aspect sets the horizontal scale. Cropped and offset views and all views
// in the main menu scenario use the detail override.
// @retail 0x2f970
bool render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *clip_bounds)
{
	real center_x = (view->outer_right + view->outer_left) * 0.5f;
	real center_y = (view->outer_top + view->outer_bottom) * 0.5f;
	real vertical_scale = 2.0f / (view->outer_bottom - view->outer_top);
	real horizontal_scale = (real)(view->bottom - view->top) / (view->right - view->left) * vertical_scale;
	clip_bounds[_clip_bound_left] = (view->left - center_x) * horizontal_scale;
	clip_bounds[_clip_bound_right] = (view->right - center_x) * horizontal_scale;
	clip_bounds[_clip_bound_bottom] = (center_y - view->bottom) * vertical_scale;
	clip_bounds[_clip_bound_top] = (center_y - view->top) * vertical_scale;
	g_render_view_storage.uses_detail_override = view->crop || view->offset;
	if (g_scenario)
		g_render_view_storage.uses_detail_override |= g_scenario->type == _scenario_type_main_menu;
	if (view->crop)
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
	else if (view->offset)
	{
		real shift_x = (real)((clip_bounds[_clip_bound_right] - clip_bounds[_clip_bound_left]) * (1.0f / k_default_screen_width_real)) * view->offset_x;
		real shift_y = (real)((clip_bounds[_clip_bound_top] - clip_bounds[_clip_bound_bottom]) * (1.0f / k_default_screen_height_real)) * view->offset_y;
		clip_bounds[_clip_bound_left] += shift_x;
		clip_bounds[_clip_bound_right] += shift_x;
		clip_bounds[_clip_bound_bottom] -= shift_y;
		clip_bounds[_clip_bound_top] -= shift_y;
	}
	return true;
}

// Builds a camera from a placement, defaulting to the origin if none is supplied. cell_extent gives the
// cells covered and grid_size the grid size. To approximate vertical field of view, multiply horizontal
// angle and scale by 0.5 for twice the screen aspect ratio, 0.8 for half or 0.785 otherwise.
// @retail 0x2f800
void view_camera_from_placement(s_view_camera_fields *view, s_camera_placement const *source, s_view_grid_size const *cell_extent, s_view_grid_size const *grid_size)
{
	(void)&grid_size;
	if (source)
	{
		view->position = source->position;
		view->forward = source->forward;
		view->up = source->up;
		view->angle = source->angle;
		view->scale = source->scale;
		real factor = k_view_default_fov_scale;
		if (cell_extent && grid_size)
		{
			long ratio = cell_extent->width * grid_size->height * k_view_aspect_percent_scale / (cell_extent->height * grid_size->width);
			if (ratio == k_view_double_aspect_percent)
				factor = k_view_wide_split_fov_scale;
			else if (ratio == k_view_half_aspect_percent)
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
		view->angle = (real)(2.0 * atan2((double)(tan(g_view_default_horizontal_fov * 0.5f) * k_standard_aspect_height_over_width), 1.0));
	}
	view->flag24 = false;
	view->near_distance = g_render_clip_distances.lo;
	view->far_distance = g_render_clip_distances.hi;
	view->is_cropped = false;
}

/* The terms of a projection. scale and offset map a direction to the clip rectangle, and left, right, bottom
   and top are the edges of the frustum at a depth of 1. */
struct s_projection_scalars
{
	box2f clip;
	real width, height;
	real half_width, half_height;
	real offset_x, offset_y;
	real scale_x, scale_y;
	real left, right, bottom, top;
};

// Computes the scales, offsets and frustum edges of a camera from its angle, aspect and clip rectangle. While
// a cutscene plays (byte 5 of the cutscene state) a widescreen view shows less at the top and bottom.
// @retail 0x2fb70
void render_camera_get_projection_terms(s_view_camera_fields const *view, box2f const *clip, s_projection_scalars *terms)
{
	s_viewport_bounds const *viewport = (s_viewport_bounds const *)view->viewport_rectangles;
	terms->width = (real)(viewport->right - viewport->left);
	terms->height = (real)(viewport->bottom - viewport->top);
	if (!clip)
	{
		terms->clip.x0 = terms->clip.y0 = -1.0f;
		terms->clip.x1 = terms->clip.y1 = 1.0f;
	}
	else
		terms->clip = *clip;
	terms->half_width = (terms->clip.x1 - terms->clip.x0) * 0.5f;
	terms->half_height = (terms->clip.y1 - terms->clip.y0) * 0.5f;
	terms->offset_x = (terms->clip.x1 + terms->clip.x0) / terms->half_width * -0.5f;
	terms->offset_y = (terms->clip.y0 + terms->clip.y1) / terms->half_height * -0.5f;
	real tangent = (real)tan((double)(view->angle * 0.5f));
	real aspect = terms->width / terms->height;
	if (render_is_widescreen())
	{
		aspect *= k_widescreen_aspect_scale;
		if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
			tangent = k_widescreen_cutscene_tangent_scale * (tangent * k_widescreen_aspect_scale);
	}
	else if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
	{
		real scale = terms->height * (1.0f / k_default_screen_height_real);
		terms->clip.y0 = terms->clip.y0 * scale;
		terms->clip.y1 = scale * terms->clip.y1;
	}
	terms->scale_x = 1.0f / (terms->half_width * aspect * tangent);
	terms->scale_y = 1.0f / (terms->half_height * tangent);
	terms->left = 0.0f - (terms->offset_x + 1.0f) * (1.0f / terms->scale_x);
	terms->right = 0.0f - (terms->offset_x - 1.0f) * (1.0f / terms->scale_x);
	terms->bottom = 0.0f - (terms->offset_y + 1.0f) * (1.0f / terms->scale_y);
	terms->top = 0.0f - (terms->offset_y - 1.0f) * (1.0f / terms->scale_y);
}

/* Rounds a real up to a whole number, from its bits. It works for sizes below 2^24. It is inline to match the
   original's code in light_shadow_set_constants and breakable_surface_play_effects, which call it. */
// @retail 0x48e70
inline long real_ceiled_to_long(real value)
{
	long bits = *(long *)&value;
	long exponent = (bits >> k_ieee_float_exponent_shift) & k_ieee_float_exponent_mask;
	long shift = k_ieee_float_mantissa_bits_bias - exponent;
	long mantissa = ((bits & k_ieee_float_mantissa_mask) | k_ieee_float_implicit_bit) >> shift;
	long sign = bits >> k_ieee_float_sign_shift;
	long result = ((mantissa ^ sign) - sign) & ~((exponent - k_ieee_float_exponent_bias) >> 31);
	long increment;
	if (!sign && bits && (((exponent - k_ieee_float_exponent_bias) >> 31) || (((1 << shift) - 1) & bits & k_ieee_float_mantissa_mask)))
		increment = 1;
	else
		increment = 0;
	return result + increment;
}

/* The planes cut a volume out of the interior of a sphere. */
struct s_sphere_plane_volume
{
	point3f center;
	real radius;
	long count;
	plane3f *planes;
};

// Tells whether a point lies in the volume. Up to 0.0001 in front of a plane still counts as behind it.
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

__declspec(noinline) double __stdcall real_whole_part_below(real value);

// Does the same as real_floor, with another calling convention.
// @retail 0x2b480
double __stdcall real_whole_part_below(real value)
{
	return floor(value);
}

/* It stays a call to match the original's code in path_is_left_corner_preferred. */
__declspec(noinline) inline real normalize2d(point2f *v);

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

// Returns one if two points are no farther apart than a radius, else zero.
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

struct s_grid_pair
{
	short x;
	short y;
};

// Finds the smallest grid of columns (x) and rows (y) that holds a number of views. The standard split layout
// puts two views one above the other, and the other layouts put them side by side.
// @retail 0x2f600
void split_screen_choose_grid(long view_count, long layout, s_grid_pair *grid)
{
	long columns = 1;
	long rows = 1;
	bool narrow = layout == _split_screen_layout_standard;
	while (columns * rows < view_count)
	{
		bool grow;
		if (narrow)
			grow = columns < rows;
		else
			grow = columns <= rows;
		if (grow)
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

// Finds the grid cell of a view and the number of cells it covers. If a cell is left over, the first view
// covers two: next to each other in the standard split layout, one above the other in the other layouts.
// @retail 0x2f640
void split_screen_place_view(long view_index, s_grid_pair const *dimensions, s_grid_pair *extent,
	long view_count, long layout, s_grid_pair *cell)
{
	extent->x = extent->y = 1;
	long width = dimensions->x;
	long area = width * dimensions->y;
	long offset = 0;
	if (view_count < area)
	{
		if (layout == _split_screen_layout_standard)
		{
			if (!view_index)
				extent->x = 2;
			else
				offset = 1;
		}
		else if (!view_index)
			extent->y = 2;
		else
			offset = view_index / width;
	}
	long position = view_index + offset;
	cell->x = (short)(position % dimensions->x);
	cell->y = (short)(position / dimensions->x);
}


#include <string.h>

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

/* The projection of a view, laid out like s_projection_storage: inverse goes from the world to the camera,
   camera from the camera to the world, bounds are the left, right, bottom and top edges at a depth of 1.
   half_width and half_height are half the size of the viewport in pixels times the scale of the
   projection. */
struct s_view_projection_matrices
{
	transform4x3f inverse;
	transform4x3f camera;
	real bounds[4];
	real matrix[16];
	real half_width, half_height;
};

// Builds the view transform, its inverse, the frustum edges and the projection matrix of a camera. The camera
// looks down its negative z axis. The near plane need not face the camera: a near distance of 0 puts the clip
// plane of the camera in its place, and the depths in the matrix are then measured from that plane.
// @retail 0x2fd90
void view_compute_projection_matrices(s_view_camera_fields const *view, box2f const *clip, byte *projection_buffer)
{
	s_view_projection_matrices *projection = (s_view_projection_matrices *)projection_buffer;
	s_projection_scalars scalars;
	render_camera_get_projection_terms(view, clip, &scalars);
	vector3f right, up, backward;
	cross3f(&view->forward, &view->up, &right);
	cross3f(&right, &view->forward, &up);
	vector3f_negate_inline(&view->forward, &backward);
	normalize_projection_axis(&right);
	normalize_projection_axis(&up);
	normalize_projection_axis(&backward);
	projection->camera.forward = right;
	projection->camera.left = up;
	projection->camera.up = backward;
	projection->camera.position = view->position;
	projection->camera.scale = 1.0f;
	matrix4x3_invert(&projection->camera, &projection->inverse);
	projection->half_width = scalars.width * scalars.scale_x * 0.5f;
	projection->half_height = scalars.height * scalars.scale_y * 0.5f;
	memcpy(projection->bounds, &scalars.left, sizeof(projection->bounds));
	plane3f plane;
	if (view->near_distance == 0.0f)
	{
		matrix_transform_plane(&projection->inverse, (plane3f const *)view->near_clip_plane, &plane);
	}
	else
	{
		plane.i = 0.0f;
		plane.j = 0.0f;
		plane.k = 1.0f;
		plane.d = 0.0f - view->near_distance;
	}
	real near_value = 0.0f - plane.d / plane.k;
	real far_distance = view->far_distance;
	real scale = (real)(far_distance / ((far_distance - near_value) *
		(fabs(plane.i / plane.k) + fabs(plane.j / plane.k) + 1.0f)));
	plane.i = scale * plane.i / plane.k;
	plane.j = scale * plane.j / plane.k;
	plane.k = scale;
	plane.d = 0.0f - scale * near_value;
	if (plane.d > 0.0f && view->near_distance == 0.0f)
	{
		plane.i = 0.0f - plane.i;
		plane.j = 0.0f - plane.j;
		plane.k = 0.0f - plane.k;
		plane.d = 0.0f - plane.d;
	}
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

struct s_view_setup;
struct s_visible_cluster_collection;
struct s_predicted_resource_block;
struct s_planar_camera_source;
struct s_planar_camera
{
	bool disabled;
	byte unknown01[3];
	transform4x3f inverse;
	transform4x3f matrix;
	bool has_plane;
	byte unknown6d[3];
	real offset;
	plane3f plane;
	byte unknown84[4];
	real depth;
	bool valid;
	byte unknown8d[3];
	byte frustum[0x108];
	long count;
	point2f corners[4];
};

// Requests resources for clusters visible from the given camera. Insetting the outer rectangle by 48
// pixels on each edge expands the search beyond the 640 by 480 viewport. The search temporarily closes
// the physics scratch pool if it occupies the shared visibility buffer.
// @retail 0x3f660
void camera_request_visible_resources(transform4x3f const *matrix)
{
	bool restore = g_havok_scratch_pool != NULL;
	if (restore)
		havok_overflow_pools_dispose();
	byte *collection = g_visibility_query_buffer;
	g_visibility_query_buffer_borrowed = true;
	byte setup[0x54];
	camera_view_build_from_axes((s_view_setup *)setup, &matrix->position,
		&matrix->forward, &matrix->up);
	s_render_camera_viewport view;
	view_camera_from_placement((s_view_camera_fields *)&view, (s_camera_placement const *)setup, NULL, NULL);
	view.top = view.left = 0;
	view.right = k_default_viewport_width;
	view.bottom = k_default_viewport_height;
	*(s_viewport_bounds *)&view.outer_top = *(s_viewport_bounds const *)&view.top;
	view.outer_left = (short)(view.outer_left + k_resource_search_viewport_inset);
	view.outer_top = (short)(view.outer_top + k_resource_search_viewport_inset);
	view.outer_right = (short)(view.outer_right - k_resource_search_viewport_inset);
	view.outer_bottom = (short)(view.outer_bottom - k_resource_search_viewport_inset);
	view.crop = false;
	view.center_x = view.center_y = 0.0f;
	view.offset = false;
	view.offset_x = view.offset_y = 0.0f;
	box2f clip;
	render_camera_get_clip_bounds(&view, (real *)&clip);
	byte projection[sizeof(s_projection_storage)];
	view_compute_projection_matrices((s_view_camera_fields *)&view, &clip, projection);
	s_planar_camera camera;
	long cluster_index = *(short *)(setup + 0x10);
	long const &kept = cluster_index;
	planar_camera_from_view((s_planar_camera_source const *)&view, &camera, projection);
	visibility_find_clusters_through_portals(1, (byte *)&camera, kept, (s_visible_cluster_collection *)collection);
	byte *structure = (byte *)g_loaded_level_section;
	for (long i = 0; i < *(short *)(collection + 0xa6c); ++i)
	{
		short cluster = *(short *)(collection + 0xa6e + i * 0x1a);
		byte *entry = *(byte **)(structure + 0xa0) + cluster * 0xb0;
		predicted_resources_request((s_predicted_resource_block *)(entry + 0x84), _predicted_resource_request_all);
	}
	g_visibility_query_buffer_borrowed = false;
	if (restore)
		havok_scratch_pool_initialize();
}

/* The layered fog as one view sees it. The fog has four sheets at even distances from the camera, which are
   used in turn: ring is the nearest sheet, and phase tells how far all have moved by the distance between
   two, 0 to 1. points are the offsets of the sheets' textures, angle the turn of the camera, and the
   directions and speeds belong to the wind, which gets new targets once duration seconds have passed since
   changed_time. */
struct s_layered_fog_state
{
	bool initialized;
	byte field_01[3];
	transform4x3f previous;
	long ring;
	real angle;
	real phase;
	real previous_time;
	point2f points[k_layered_fog_sheet_count];
	point2f direction;
	point2f target_direction;
	real speed;
	real target_speed;
	real changed_time;
	real duration;
};

/* The wind in the definition of a layered fog. blend is the part of the way to their targets by which
   direction and speed move in one update, and a higher turn, up to 1, makes sharp turns more likely. */
struct s_layered_fog_definition
{
	byte flags;
	byte unknown01[0x3];
	real heading_scale;
	real motion_scale;
	real phase_scale;
	real size;
	byte unknown14[0x4];
	long bitmap_index;
	real aspect_high;
	real aspect_low;
	real multiplier;
	real frame_duration;
	real speed_low;
	real speed_high;
	real duration_low;
	real duration_high;
	real blend;
	real turn;
	vector3f offset;
};
CHECK_SIZE(s_layered_fog_definition, 0x50);
CHECK_OFFSET(s_layered_fog_definition, flags, 0x0);
CHECK_OFFSET(s_layered_fog_definition, heading_scale, 0x4);
CHECK_OFFSET(s_layered_fog_definition, motion_scale, 0x8);
CHECK_OFFSET(s_layered_fog_definition, phase_scale, 0xc);
CHECK_OFFSET(s_layered_fog_definition, size, 0x10);
CHECK_OFFSET(s_layered_fog_definition, bitmap_index, 0x18);
CHECK_OFFSET(s_layered_fog_definition, aspect_high, 0x1c);
CHECK_OFFSET(s_layered_fog_definition, aspect_low, 0x20);
CHECK_OFFSET(s_layered_fog_definition, multiplier, 0x24);
CHECK_OFFSET(s_layered_fog_definition, frame_duration, 0x28);
CHECK_OFFSET(s_layered_fog_definition, speed_low, 0x2c);
CHECK_OFFSET(s_layered_fog_definition, speed_high, 0x30);
CHECK_OFFSET(s_layered_fog_definition, duration_low, 0x34);
CHECK_OFFSET(s_layered_fog_definition, duration_high, 0x38);
CHECK_OFFSET(s_layered_fog_definition, blend, 0x3c);
CHECK_OFFSET(s_layered_fog_definition, turn, 0x40);
CHECK_OFFSET(s_layered_fog_definition, offset, 0x44);


static __forceinline dword weather_random_next_word(dword *seed)
{
	*seed = *seed * k_random_lcg_multiplier + k_random_lcg_increment;
	return *seed >> k_random_word_shift;
}

static __forceinline real weather_random_unit_real(void)
{
	return (real)weather_random_next_word(&g_random_seeds->seed) * (1.0f / k_random_word_maximum_real);
}

/* Moves a point to a random place. The original draws two random numbers and gives the second one to both
   coordinates, so the point always lies on the diagonal. */
#if GAME_BUILD // The same, written out: another compiler would give each coordinate its own number.
static __forceinline void layered_fog_randomize_point(point2f *point)
{
    weather_random_next_word(&g_random_seeds->seed);
    real both = weather_random_unit_real();
    point->x = both;
    point->y = both;
}
#else
#define layered_fog_randomize_point(point) point2f_set(point, weather_random_unit_real(), weather_random_unit_real())
#endif

static __forceinline real weather_sample_between_bounds(real lower, real upper)
{
	real random = weather_random_unit_real();
	return lower + (upper - lower) * random;
}

/* The four players' views have a state each, and the last one is for a scaled view. */
long g_layered_fog_view_index;
s_layered_fog_state g_layered_fog_view_states[k_layered_fog_view_state_count];

// Changes the direction and speed of the layered fog's wind at random and gives the way it moved the fog
// since the last call.
// @retail 0x28580
void layered_fog_update_wind(long tag, real time, vector3f *wind_displacement)
{
	s_layered_fog_definition const *definition =
		(s_layered_fog_definition const *)g_tag_instances[tag & k_tag_index_mask].data;
	long view_index = g_layered_fog_view_index;
	point2f *direction = &g_layered_fog_view_states[view_index].direction;
	real delta = time - g_layered_fog_view_states[view_index].previous_time;
	g_layered_fog_view_states[view_index].previous_time = time;
	if (definition->speed_high > 0.0f)
	{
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
		g_layered_fog_view_states[view_index].speed = (1.0f - speed_blend) * g_layered_fog_view_states[view_index].speed + speed_blend * g_layered_fog_view_states[view_index].target_speed;
		if (time - g_layered_fog_view_states[view_index].changed_time >= g_layered_fog_view_states[view_index].duration)
		{
			real turn = (real)pow(weather_random_unit_real(), 1.0f - definition->turn);
			g_random_seeds->seed = g_random_seeds->seed * k_random_lcg_multiplier + k_random_lcg_increment;
			real sign = (g_random_seeds->seed & k_random_sign_bit) > 0 ? -1.0f : 1.0f;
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
			g_layered_fog_view_states[view_index].target_speed = weather_sample_between_bounds(definition->speed_low, definition->speed_high);
			g_layered_fog_view_states[view_index].changed_time = time;
			g_layered_fog_view_states[view_index].duration = weather_sample_between_bounds(definition->duration_low, definition->duration_high);
		}
	}
	wind_displacement->i = direction->x * g_layered_fog_view_states[view_index].speed * delta;
	wind_displacement->j = direction->y * g_layered_fog_view_states[view_index].speed * delta;
	wind_displacement->k = 0.0f;
}

#include <string.h>

/* A sheet of the layered fog, as a row of g_filter_kernel_storage. bitmap is the picture of the fog's
   animation and fraction the way to the next one. The first three weights blend three pictures, and the last
   is the sheet's place between the near and far bounds, 0 to 1. */
struct s_layered_fog_sheet
{
	long bitmap;
	real fraction;
	real weights[4];
	real coordinates[8];
};
#include "filter_kernel_storage.h"
s_filter_kernel_storage g_filter_kernel_storage;
byte g_layered_fog_negative_frame_seen;

PRIVATE __forceinline double filter_random_fraction(void)
{
	g_random_seeds->seed = g_random_seeds->seed * k_random_lcg_multiplier + k_random_lcg_increment;
	return (double)(g_random_seeds->seed >> k_random_word_shift) * (1.0f / k_random_word_maximum_real);
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* Sets four values in a row. The function and the extra parentheses in layered_fog_update are there to match
   the original's code. */
PRIVATE __forceinline void vector4f_set(real *vector, real i, real j, real k, real l)
{
	vector[0] = i;
	vector[1] = j;
	vector[2] = k;
	vector[3] = l;
}

// Moves four fog sheets and sets their animation, weights and texture coordinates for full screen passes.
// The original uses the previous fog view index for the sheets and the current index for the wind.
// @retail 0x27aa0 standard
void layered_fog_update(void)
{
    if (g_frame_storage.tag_index == NONE || !g_frame_storage.tag_index) return;
    real time = (real)g_frame_parameters.time;
    s_layered_fog_state *state = g_layered_fog_view_states + g_layered_fog_view_index;
    s_layered_fog_sheet *records = (s_layered_fog_sheet *)g_filter_kernel_storage.rows + 1;
    s_layered_fog_definition const *definition = (s_layered_fog_definition const *)g_tag_instances[g_frame_storage.tag_index & 0xffff].bytes;
    s_bitmap_tag *bitmap = g_tag_instances[definition->bitmap_index & 0xffff].group;
    g_layered_fog_view_index = g_frame_storage.index;
    if (g_frame_storage.scaled) g_layered_fog_view_index = 4;
    /* cosf takes the product before it is rounded, as in the original. */
    real blend = (cosf(g_frame_storage.camera.forward.k * 3.1415927f) + 1.0f) * 0.5f;
    g_filter_kernel_storage.render_target_index = 19;
    g_filter_kernel_storage.scale = 0.5f;
    g_filter_kernel_storage.aspect = definition->aspect_low * (1.0f - blend) + definition->aspect_high * blend;
    g_filter_kernel_storage.multiplier = definition->multiplier * (1.0f - blend) + blend;
    g_filter_kernel_storage.cuts_sheets_separately = (definition->flags & 1) != 0;
    transform4x3f identity = *g_real_math_identity_matrix4x3;
    transform4x3f *previous = &state->previous;
    if (!state->initialized)
    {
        memset(state, 0, sizeof(*state));
        layered_fog_randomize_point(&state->points[0]);
        layered_fog_randomize_point(&state->points[1]);
        layered_fog_randomize_point(&state->points[2]);
        layered_fog_randomize_point(&state->points[3]);
        *previous = *(transform4x3f *)g_frame_storage.projection;
        state->initialized = true;
    }
    vector3f motion;
    layered_fog_update_wind(g_frame_storage.tag_index, time, &motion);
    identity.position.x = *(real *)((byte const *)definition + 0x44) + motion.i;
    identity.position.y = definition->offset.j + motion.j;
    identity.position.z = definition->offset.k + motion.k;
    transform4x3f relative;
    matrix4x3_invert(previous, &relative);
    matrix4x3_concatenate(&identity, &relative, &relative);
    matrix4x3_concatenate((transform4x3f *)g_frame_storage.projection, &relative, &relative);
    *previous = *(transform4x3f *)g_frame_storage.projection;
    real_bounds const *bounds = &g_frame_storage.bounds;
    if (!(bounds->hi > bounds->lo)) return;
    real step = (bounds->hi - bounds->lo) * 0.25f;
    real inverse_span = 1.0f / (0.0001f > bounds->hi - bounds->lo ? 0.0001f : bounds->hi - bounds->lo);
    real aspect = ((real)(short)g_frame_storage.bottom - (real)(short)g_frame_storage.top) /
        ((real)(short)g_frame_storage.right - (real)(short)g_frame_storage.left);
    real largest_distance = 0.0001f > bounds->hi ? 0.0001f : bounds->hi;
    real radius = (real)(definition->size * 0.5f /
        (tan(g_frame_storage.camera.angle * 0.5f) * largest_distance * aspect));
    vector3f forward_axis = { 1.0f, 0.0f, 0.0f };
    vector3f heading;
    matrix_transform_vector(&relative, &forward_axis, &heading);
    real *angle = &state->angle;
    /* The cosine and sine take the angle before it is rounded, as in the original. */
    double turned = *angle - -(atan2(heading.j, heading.i) * definition->heading_scale);
    *angle = (real)turned;
    real cosine = (real)cos(turned);
    real sine = (real)sin(turned);
    real stepped_phase = state->phase - definition->phase_scale / (step < 0.0001f ? 0.0001f : step) * relative.position.z;
    state->phase = stepped_phase;
    real crossing = (real)(floor((double)stepped_phase));
    state->phase = (real)((double)state->phase - crossing);
    long *ring = &state->ring;
    *ring -= (long)crossing;
    while (*ring < 0) *ring += 4;
    while (*ring >= 4) *ring -= 4;
    /* A sheet wraps between the near and far bounds. Only one offset resets even on a larger jump. */
    if (crossing < 0.0f)
    {
        long wrapped = (*ring + 3) % 4;
        layered_fog_randomize_point(&state->points[wrapped]);
    }
    else if (crossing > 0.0f) layered_fog_randomize_point(&state->points[*ring]);
    if (state->phase < 0.0f || state->phase >= 1.0f) return;
    long i = 0;
    real offsets[4] = { 0.0f, 0.7135000228881836f, 0.34220001101493835f, 0.579800009727478f };
    for (; i < 4; ++i)
    {
        if (definition->frame_duration > 0.0f)
        {
            real rounded = bitmap->bitmap_count * offsets[i] +
                state->previous_time / definition->frame_duration;
            double value = rounded;
            records[i].bitmap = (long)floor(value) % bitmap->bitmap_count;
            records[i].fraction = PIN(rounded - (real)(floor(value)), 0.0f, 1.0f);
            if (records[i].bitmap < 0)
            {
                if (!g_layered_fog_negative_frame_seen) g_layered_fog_negative_frame_seen = 1;
                records[i].bitmap = 0;
            }
        }
        else
        {
            records[i].bitmap = i % bitmap->bitmap_count;
            records[i].fraction = 0.0f;
        }
    }
    for (long j = 0; j < 4; ++j)
    {
        long index = (*ring + j) % 4;
        real distance = (j + state->phase) * step + bounds->lo;
        real fraction = (distance - bounds->lo) * inverse_span;
        real centered = fraction * 2.0f - 1.0f;
        real offset_from_center = centered >= 0.0f ? centered : 0.0f - centered;
        real cubed_offset = (real)pow((double)offset_from_center, 3.0);
        real weight = (real)pow((double)(1.0f - cubed_offset), 2.0);
        weight *= g_filter_kernel_storage.multiplier;
        real size = definition->size / (bounds->hi < 0.0001f ? 0.0001f : bounds->hi) * distance;
        point3f pt;
        real_point3d_set(&pt, 0.0f, 0.0f, 0.0f - distance);
        real x = pt.x, y = pt.y, z = pt.z;
        if (relative.scale != 1.0f) { x *= relative.scale; y *= relative.scale; z *= relative.scale; }
        real dx = relative.up.i * z + relative.left.i * y + relative.forward.i * x + relative.position.x;
        real dy = relative.up.j * z + relative.left.j * y + relative.forward.j * x + relative.position.y;
        state->points[index].x -= (dy * sine * g_filter_kernel_storage.aspect + dx * cosine) * definition->motion_scale * radius * 0.5f;
        state->points[index].y -= (dy * cosine * g_filter_kernel_storage.aspect - dx * sine) * definition->motion_scale * radius * 0.5f;
        if (definition->frame_duration != 0.0f)
        {
            real t = ((s_layered_fog_sheet *)g_filter_kernel_storage.rows + 1)[index].fraction;
            real bounded = PIN(fraction, 0.0f, 1.0f);
            real weight_third = PIN(t * t * weight, 0.0f, 1.0f);
            real weight_second = PIN((t * 2.0f) * (1.0f - t) * weight, 0.0f, 1.0f);
            real weight_first = PIN(((1.0f - t) * (1.0f - t)) * weight, 0.0f, 1.0f);
            vector4f_set(((s_layered_fog_sheet *)g_filter_kernel_storage.rows + 1)[index].weights, weight_first, weight_second, weight_third,
                bounded);
        }
        else
        {
            real bounded = PIN(fraction, 0.0f, 1.0f);
            real clamped = PIN(weight, 0.0f, 1.0f);
            vector4f_set(((s_layered_fog_sheet *)g_filter_kernel_storage.rows + 1)[index].weights, 0.0f, clamped, 0.0f, bounded);
        }
        vector4f_set(&((s_layered_fog_sheet *)g_filter_kernel_storage.rows + 1)[index].coordinates[0], size * cosine * 0.5f,
            size * sine * aspect * 0.5f, 0.0f, state->points[index].x);
        vector4f_set(&((s_layered_fog_sheet *)g_filter_kernel_storage.rows + 1)[index].coordinates[4], size * sine * -0.5f,
            size * cosine * aspect * 0.5f, 0.0f, state->points[index].y);
    }
}

#include <xmmintrin.h>
#include "geometry_cache.h"
extern real g_weather_elapsed_seconds, g_weather_fade_current;

/* Returns 1 over the square root, by the processor's fast estimate. */
PRIVATE __forceinline real particle_inverse_sqrt(real magnitude)
{
    real result;
    __asm
    {
#if GAME_BUILD && defined(PORT_RSQRTSS_XMM0_FROM)
        PORT_RSQRTSS_XMM0_FROM(magnitude)
#else
        rsqrtss xmm0, magnitude
#endif
        movss result, xmm0
    }
    return result;
}

/* Particles inside these level volumes are retired during movement. */
struct s_volume_list
{
	long count;
	s_sphere_plane_volume *volumes;
};

#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* The original uses the calculation from transform4x3f_apply_point inline here. */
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

// Moves particles in a box ahead of the camera and wraps them at its edges. Particles inside the camera
// exclusion radius or a nearby exclusion volume go out of use. New particles start around the camera
// at age zero and become visible once their age is positive.
// state and definition are cast at each use: with typed locals the original compiler makes other code.
// @retail 0x38450
bool __stdcall weather_particles_update(byte *state, byte const *definition, real portal_distance)
{
    s_weather_particle_extent extent = ((s_weather_particle_volume *)state)->extent;
    real fade = 1.0f;
    point3f camera = g_frame_storage.camera.position;
    long nearby_count = 0;
    /* remaining is -1 for weather in the camera cluster. Positive portal distances reduce the opacity
       applied to unwrapped point particles within 0.2 units of the camera. */
    if (portal_distance > 0.0f)
    {
        if (((s_weather_definition const *)definition)->fade_distance > 0.0f)
            fade = 1.0f - (portal_distance / ((s_weather_definition const *)definition)->fade_distance < 1.0f ?
                portal_distance / ((s_weather_definition const *)definition)->fade_distance : 1.0f);
        else fade = 0.0f;
    }
    ((s_weather_particle_volume *)state)->elapsed += g_weather_elapsed_seconds;
    if (geometry_cache_block_acquire(&((s_weather_particle_volume *)state)->geometry, 3))
    {
        s_weather_particle_block *records = ((s_weather_particle_volume *)state)->blocks;
        short players = *(short *)((byte *)g_local_player_assignments + 8);
        /* The 1 to 4 players share the particles evenly. g_weather_fade_current scales the active
           limit. Existing particles can exceed it by one, and new ones do not count until next update. */
        long count = records->count / PIN(players, 1, 4);
        long start = g_frame_storage.index * count;
        long limit = (long)(count * g_weather_fade_current);
        byte *structure = (byte *)g_loaded_level_section;
        real radius = MAX(MAX(((s_weather_particle_volume *)state)->extent.width,
            ((s_weather_particle_volume *)state)->extent.height), ((s_weather_particle_volume *)state)->extent.depth);
        s_sphere_plane_volume *nearby[32];
        if (((s_volume_list const *)(structure + 0x8c))->count > 0)
        {
            for (long i = 0; i < ((s_volume_list const *)(structure + 0x8c))->count; ++i)
            {
                s_sphere_plane_volume *volume = &((s_volume_list const *)(structure + 0x8c))->volumes[i];
                real dx = volume->center.x - g_frame_storage.camera.position.x;
                real dy = volume->center.y - g_frame_storage.camera.position.y;
                real dz = volume->center.z - g_frame_storage.camera.position.z;
                real combined = volume->radius + radius;
                real distance = dz * dz + dy * dy + dx * dx;
                if (distance < combined * combined)
                    nearby[nearby_count++] = volume;
            }
        }
        long active = 0;
        for (long j = start; j < start + count; ++j)
        {
            s_weather_particle_vertex *vertex = records->vertices + j;
            s_weather_particle_motion *particle = records->particles + j;
            if (particle->age >= 0.0f)
            {
                particle->age += g_weather_elapsed_seconds;
                real drift = ((s_weather_definition const *)definition)->wind.step;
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
                vector3f force;
                force.i = ((s_weather_definition const *)definition)->wind.jitter_force.i * particle->jitter_x +
                    ((s_weather_definition const *)definition)->wind.velocity.i;
                force.j = ((s_weather_definition const *)definition)->wind.jitter_force.j * particle->jitter_y +
                    ((s_weather_definition const *)definition)->wind.velocity.j;
                real scale = ((s_weather_definition const *)definition)->wind.jitter_force.k * particle->jitter_z;
                force.k = scale + ((s_weather_definition const *)definition)->wind.velocity.k;
                vector3f accel;
                if (particle->lifetime > 0.0001f)
                {
                    real inverse = 1.0f / particle->lifetime;
                    accel.i = inverse * force.i;
                    accel.j = inverse * force.j;
                    accel.k = inverse * force.k;
                }
                else
                {
                    real life = weather_sample_between_bounds(0.1f, 0.8f);
                    scale = 1.0f / life;
                    particle->lifetime = life;
                    accel.i = scale * force.i;
                    accel.j = scale * force.j;
                    accel.k = scale * force.k;
                }
                accel.k -= ((s_weather_definition const *)definition)->wind.gravity;
                real delta = g_weather_elapsed_seconds;
                vector3f_add_scaled(&particle->velocity, &accel, delta, &particle->velocity);
                real magnitude = length_sq3f(&particle->velocity);
                if (magnitude > ((s_weather_particle_volume *)state)->maximum_speed *
                    ((s_weather_particle_volume *)state)->maximum_speed && magnitude > 9.99999905104687e-09f)
                {
                    real scale = particle_inverse_sqrt(magnitude);
                    scale *= ((s_weather_particle_volume *)state)->maximum_speed;
                    particle->velocity.i *= scale;
                    particle->velocity.j *= scale;
                    particle->velocity.k *= scale;
                }
                point_offset_along_vector(&vertex->position, &particle->velocity, delta, &vertex->position);
                point3f local;
                transform_point((transform4x3f const *)g_frame_storage.projection, &vertex->position, &local);
                if (extent.width > 0.0001f && extent.height > 0.0001f && extent.depth > 0.0001f)
                {
                    local.x /= extent.width;
                    local.x -= (long)local.x;
                    bool wrapped = false;
                    if (local.x < -0.5f) { local.x += 1.0f; wrapped = true; }
                    else if (local.x > 0.5f) { local.x -= 1.0f; wrapped = true; }
                    local.x *= extent.width;
                    local.y /= extent.height;
                    local.y -= (long)local.y;
                    if (local.y < -0.5f) { local.y += 1.0f; wrapped = true; }
                    else if (local.y > 0.5f) { local.y -= 1.0f; wrapped = true; }
                    local.y *= extent.height;
                    if (local.z < 0.0f - extent.depth) wrapped = true;
                    local.z /= extent.depth;
                    local.z -= (long)local.z;
                    if (local.z > 0.0f) { local.z -= 1.0f; wrapped = true; }
                    local.z *= extent.depth;
                    if (!wrapped)
                    {
                        if (((s_weather_particle_volume *)state)->type != 2)
                        {
                            real distance = local.z * local.z + local.y * local.y + local.x * local.x;
                            if (0.04000000283122063f > distance)
                            {
                                real ratio = distance * 24.999998092651367f;
                                vertex->color = ((long)(ratio * fade * 256.0f) << 24) | 0xffffff;
                            }
                        }
                    }
                    else
                    {
                        transform_point(&g_frame_storage.transform, &local, &vertex->position);
                    }
                }
                bool inside = false;
                real exclusion = ((s_weather_particle_volume *)state)->extent.exclusion;
                if (exclusion > 0.0f)
                {
                    real dx = g_frame_storage.camera.position.x - vertex->position.x;
                    real dy = g_frame_storage.camera.position.y - vertex->position.y;
                    real dz = g_frame_storage.camera.position.z - vertex->position.z;
                    real distance = dz * dz + dy * dy + dx * dx;
                    if (distance < exclusion * exclusion)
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
                if (active <= limit && !inside) ++active;
                else particle->age = -1.0f;
            }
            else if (active < limit)
            {
                vertex->color = 0xffffffff;
                real r = weather_random_unit_real();
                particle->lifetime = r * (((s_weather_particle_volume *)state)->maximum_lifetime -
                    ((s_weather_particle_volume *)state)->minimum_lifetime) + ((s_weather_particle_volume *)state)->minimum_lifetime;
                r = weather_random_unit_real();
                particle->velocity.i = r * ((s_weather_particle_volume *)state)->initial_velocity.i;
                r = weather_random_unit_real();
                particle->velocity.j = r * ((s_weather_particle_volume *)state)->initial_velocity.j;
                r = weather_random_unit_real();
                particle->velocity.k = r * ((s_weather_particle_volume *)state)->initial_velocity.k;
                r = weather_random_unit_real();
                vertex->size = r * (((s_weather_particle_volume *)state)->maximum_size -
                    ((s_weather_particle_volume *)state)->minimum_size) + ((s_weather_particle_volume *)state)->minimum_size;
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



#include <xtl.h>
#include "geometry_cache.h"
#include "shader_storage.h"


/* Returns the bits of a real, in which form the graphics device takes it. */
static __forceinline dword weather_render_float_bits(real value)
{
	return *(dword *)&value;
}

/* Draws the weather particles of the current view as points with a bitmap or, for type 2, as lines. A line
   runs from a place back along the particle's path to the particle, with an opacity for each end. */
// @retail 0x391f0
bool __stdcall weather_particles_render(void *state_address)
{
    s_weather_particle_volume *volume = (s_weather_particle_volume *)state_address;
    bool result = true;
    bool lines = volume->type == 2;
    bool geometry_ready = geometry_cache_block_acquire(&volume->geometry, 3);
    if (geometry_ready)
    {
        s_weather_particle_block *records = volume->blocks;
        g_render_shader_state_dirty = 1;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
        vertex_shader_select_global_variant(0, 0, 22);
        render_view_set_constants(false, (byte *)&g_frame_storage.camera, g_frame_storage.projection, g_render_main_target_index);
        result = weather_particles_set_shader(lines);
        if (!lines)
        {
            D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
            D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, TRUE);
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_A, weather_render_float_bits(0.0f));
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_B, weather_render_float_bits(0.0f));
            real scale = 1.0f;
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_C, *(dword *)&scale);
        }
        dword first_alpha = (dword)(long)(volume->first_alpha * 256.0f) << 24;
        dword second_alpha = (dword)(long)(volume->second_alpha * 256.0f) << 24;
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
        D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
        D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
        D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        if (!lines) texture_stage_bind_tag_bitmap(volume->bitmap_index, 0, 3, 0.0f);
        texture_stages_apply_all();
        if (volume->type != 2)
        {
            D3DDevice::Begin(D3DPT_POINTLIST);
        }
        else
        {
            real width = volume->width;
            D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)&width);
            D3DDevice::Begin(D3DPT_LINELIST);
        }
        short players = *(short *)((byte *)g_local_player_assignments + 8);
        long divisor = players < 1 ? 1 : players > 4 ? 4 : players;
        long count = records->count / divisor;
        long first = g_frame_storage.index * count;
        for (long i = first; i < first + count; ++i)
        {
            s_weather_particle_vertex *vertex = records->vertices + i;
            s_weather_particle_motion *particle = records->particles + i;
            if (!(particle->age > 0.0f)) continue;
            if (!lines)
            {
                D3DDevice_SetVertexDataColor(1, vertex->color);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y,
                    vertex->position.z, vertex->size * 16777215.0f);
            }
            else
            {
                real scale = g_weather_elapsed_seconds;
                point3f previous;
                previous.x = vertex->position.x - (particle->velocity.i * scale) * volume->trail_length;
                previous.y = vertex->position.y - (particle->velocity.j * scale) * volume->trail_length;
                previous.z = vertex->position.z - (particle->velocity.k * scale) * volume->trail_length;
                D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | first_alpha);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, previous.x, previous.y, previous.z, 1.0f);
                D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | second_alpha);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
            }
        }
        D3DDevice_End();
        D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        g_render_shader_state_dirty = 1;
        shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    }
    return result;
}
