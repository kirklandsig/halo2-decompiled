// @flags /O2 /arch:SSE /Gr
/* The geometry of view frustums: building one behind a rectangle of a camera, and projecting spheres, line
   segments and other frustums onto a view. The file also holds the cells of the scoreboard
   and the item list of the visibility query. */

#include "angles.h"
#include "projection_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "globals.h"
#include "unicode_characters.h"
#include "matrix_transform.h"
#include <stdarg.h>
#include <string.h>
#include <wchar.h>
#include <math.h>

#include "text_drawing_buffer.h"
#include "vector_products.h"
#include "frustum_projection.h"
#include "new_hud_player_icon.h"
#include "box3f_points_and_edges.h"
#include "matrix_products.h"
#include "render_light_setup.h"
#include "collision_queries.h"
#include "object_transforms.h"
#include "polygon2d_geometry.h"
#include "shader_external_vector.h"
#include "render_device.h"

enum
{
	_score_icon_player = 0,
	_score_icon_dead = 1,
	k_text_buffer_maximum_length = 0x4f,
	k_connection_minimum_bars = 1,
	k_connection_fair_bars = 2,
	k_connection_good_bars = 4,
	k_connection_maximum_bars = 6
};

enum
{
	_pyramid_top_left = 0,
	_pyramid_bottom_left,
	_pyramid_top_right,
	_pyramid_bottom_right,
	_pyramid_tip
};

enum
{
	_frustum_plane_left = 0,
	_frustum_plane_right,
	_frustum_plane_bottom,
	_frustum_plane_top,
	_frustum_plane_near,
	_frustum_plane_far,
	k_frustum_plane_count
};

enum
{
	k_pyramid_edge_count = 8,
	k_frustum_box_point_count = 8,
	k_frustum_box_edge_count = 12,
	k_frustum_maximum_segment_points = 24,
	k_frustum_minimum_projected_points = 4,
	k_projected_frustum_maximum_hull_points = 12,
	k_maximum_clip_segments = 16,
	k_maximum_clip_points = 32
};

enum
{
	_clip_plane_near = 0,
	_clip_plane_far,
	k_clip_plane_count
};

#define k_text_widget_horizontal_margin 2
#define k_connection_border_inset 1
#define k_connection_field_top_offset 0x12
#define k_connection_first_bar_top_offset 3
#define k_connection_bar_step 3
#define k_frustum_corner_count 4
#define k_pyramid_point_count 5
#define k_projection_bound_limit 10000.0f
#define k_projection_minimum_depth 1.52588e-5f
#define k_frustum_plane_tolerance 0.01f
#define k_real_epsilon 0.0001f

struct s_bitmap_quad_bounds { short top, left, bottom, right; };

// The scoreboard stores an icon code in text[0] and the player whose colors to use in icon_player_index.
// _score_icon_player and _score_icon_dead each select a shader and bitmap from the multiplayer globals.
// Other codes draw nothing. The widget bounds are relative to the camera's rectangle.
// @retail 0x163400
void score_row_draw_icon(s_text_widget_a const *widget)
{
	if (g_globals_tag && g_globals_tag->index != NONE && widget->valid)
	{
		s_bitmap_quad_bounds bounds = *(s_bitmap_quad_bounds const *)&widget->bounds;
		byte *definition = g_tag_instances[g_globals_tag->index & 0xffff].bytes;
		byte *runtime_globals = *(byte **)(definition + 0xc);
		bounds.left += g_render_view_storage.camera.left;
		bounds.right += g_render_view_storage.camera.left;
		bounds.top += g_render_view_storage.camera.top;
		bounds.bottom += g_render_view_storage.camera.top;
		if (widget->text[0] == _score_icon_player)
			new_hud_draw_player_icon((s_bitmap_quad_bounds const *)&bounds, *(long *)(runtime_globals + 0x54c),
				*(long *)(runtime_globals + 0x554), 0, *(long *)widget->icon_player_index, widget->text_color.alpha);
		else if (widget->text[0] == _score_icon_dead)
			new_hud_draw_player_icon((s_bitmap_quad_bounds const *)&bounds, *(long *)(runtime_globals + 0x55c),
				*(long *)(runtime_globals + 0x564), 0, *(long *)widget->icon_player_index, widget->text_color.alpha);
	}
}

// Formats a text into a buffer, which cuts it off after 79 characters.
// @retail 0x163110
s_text_buffer *text_buffer_format(s_text_buffer *buffer, const word *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnwprintf((wchar_t *)buffer->text, k_text_buffer_maximum_length, (const wchar_t *)format, arguments);
	buffer->text[k_text_buffer_maximum_length] = 0;
	return buffer;
}

// The four kinds of scoreboard cell differ only in their text capacity. The copy limit includes the
// terminating zero. Text is left-aligned unless centered is set.
// @retail 0x163140
void s_text_widget_a::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_text_widget_horizontal_margin;
	text_bounds.right -= k_text_widget_horizontal_margin;
	valid = 1;
}

// @retail 0x1631f0
void s_text_widget_b::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_text_widget_horizontal_margin;
	text_bounds.right -= k_text_widget_horizontal_margin;
	valid = 1;
}

// @retail 0x1632a0
void s_text_widget_c::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_text_widget_horizontal_margin;
	text_bounds.right -= k_text_widget_horizontal_margin;
	valid = 1;
}

// @retail 0x163350
void s_text_widget_d::initialize(const short_rectangle2d *rectangle, const color4f *background_color, const color4f *text_color, const word *text, long copy_limit, bool centered)
{
	short_rectangle2d bounds = *rectangle;
	bounds.right--;
	bounds.bottom--;
	this->bounds = bounds;
	this->background_color = *background_color;
	this->text_color = *text_color;
	unicode_string_copy(this->text, text, copy_limit);
	this->centered = centered;
	text_bounds = bounds;
	text_bounds.top--;
	text_bounds.left += k_text_widget_horizontal_margin;
	text_bounds.right -= k_text_widget_horizontal_margin;
	valid = 1;
}

/* The visibility query keeps each item's index, flags and cluster mask index in parallel arrays.
   longs_c is unused_values in visible_item_list.h. Callers fill it with zeros. The last slot stays free. */
class c_entry_list
{
public:
	c_entry_list(long maximum_count);
	bool add(long item_index, short flags, long unused_value, short cluster_mask_index);
	short find(long item_index);
	void swap(short index0, short index1);

private:
	long maximum_count;
	word count;
	short *entry_flags;
	long *item_indices;
	long *longs_c;
	short *cluster_mask_indices;
};

// The count is not set here; the visibility query clears it before it fills the list.
// @retail 0x163c40
c_entry_list::c_entry_list(long maximum_count)
{
	item_indices = new long[maximum_count];
	entry_flags = new short[maximum_count];
	this->maximum_count = maximum_count;
	longs_c = new long[maximum_count];
	cluster_mask_indices = new short[maximum_count];
}

// Returns false if the list is full.
// @retail 0x163c80
bool c_entry_list::add(long item_index, short flags, long unused_value, short cluster_mask_index)
{
	bool result = false;

	if (count < maximum_count - 1)
	{
		item_indices[count] = item_index;
		entry_flags[count] = flags;
		longs_c[count] = unused_value;
		cluster_mask_indices[count] = cluster_mask_index;
		count++;
		result = true;
	}
	return result;
}

// @retail 0x163d20
short c_entry_list::find(long item_index)
{
	for (long i = 0; i < count; i++)
	{
		if (item_indices[i] == item_index)
			return (short)i;
	}
	return NONE;
}

// @retail 0x163d50
void c_entry_list::swap(short index0, short index1)
{
	long item_index = item_indices[index0];
	item_indices[index0] = item_indices[index1];
	item_indices[index1] = item_index;
	short flags = entry_flags[index0];
	entry_flags[index0] = entry_flags[index1];
	entry_flags[index1] = flags;
	long unused_value = longs_c[index0];
	longs_c[index0] = longs_c[index1];
	longs_c[index1] = unused_value;
	short cluster_mask_index = cluster_mask_indices[index0];
	cluster_mask_indices[index0] = cluster_mask_indices[index1];
	cluster_mask_indices[index1] = cluster_mask_index;
}

/* A view of s_planar_camera in visible_clusters.h. Here matrix is the camera's inverse, from world to
   camera space. The camera looks down its negative z axis. The two origins are the first far corner
   and the eye of its volume. margin is the volume's distance, added to the caller's near clip distance. */
struct s_view
{
	byte unknown00[4];
	transform4x3f matrix;
	byte unknown38[0x54 - 0x38];
	point3f backward_direction;
	byte unknown60[0x84 - 0x60];
	byte has_far_clip;
	byte clips_segments_at_depth;
	byte unknown86[0xb0 - 0x86];
	real margin;
	vector3f far_plane_origin;
	byte unknownc0[0xe4 - 0xc0];
	vector3f near_plane_origin;
};

struct s_bounds3d
{
	real x0, x1, y0, y1, z0, z1;
};

/* The visibility search expands these initially empty bounds to include each point. */
extern s_bounds3d g_math_empty_bounds;
s_bounds3d *g_real_math_empty_bounds3d = &g_math_empty_bounds;

static void transform_point(const transform4x3f *matrix, const point3f *point, point3f *out)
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
	out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

// Projects a sphere at unit depth unless it lies wholly behind the eye. A silhouette angle past either
// 90-degree limit gives a bound of -10000 or 10000. Both bounds apply if the projected circle covers the
// eye in that axis's plane. The depth range uses camera z, capped at -1.52588e-5.
// @retail 0x1650a0
bool view_project_sphere(const s_view *view, const point3f *point, s_bounds3d *bounds, real radius)
{
	bool result = true;
	point3f camera_point;
	transform_point(&view->matrix, point, &camera_point);
	if (camera_point.z > radius)
		result = false;
	else
	{
		long axis = 0;
		real z_squared = camera_point.z * camera_point.z;
		s_bounds3d projected_bounds;
		real *axis_bounds = &projected_bounds.x0;
		for (; axis < 2; axis++)
		{
			real distance = (real)sqrt(camera_point.n[axis] * camera_point.n[axis] + z_squared);
			if (radius >= distance)
			{
				axis_bounds[axis * 2] = -k_projection_bound_limit;
				axis_bounds[axis * 2 + 1] = k_projection_bound_limit;
			}
			else
			{
				real half_angle = (real)asin(radius / distance);
				real center_angle = (real)atan2(camera_point.n[axis], -camera_point.z);
				real low_angle = center_angle - half_angle;
				if (low_angle < -k_half_pi)
					axis_bounds[axis * 2] = -k_projection_bound_limit;
				else
					axis_bounds[axis * 2] = (real)tan(low_angle);
				real high_angle = center_angle + half_angle;
				if (high_angle > k_half_pi)
					axis_bounds[axis * 2 + 1] = k_projection_bound_limit;
				else
					axis_bounds[axis * 2 + 1] = (real)tan(high_angle);
			}
		}
		real minimum_z = camera_point.z - radius;
		projected_bounds.z0 = minimum_z > -k_projection_minimum_depth ? -k_projection_minimum_depth : minimum_z;
		real maximum_z = camera_point.z + radius;
		projected_bounds.z1 = maximum_z > -k_projection_minimum_depth ? -k_projection_minimum_depth : maximum_z;
		*bounds = projected_bounds;
	}
	return result;
}

struct s_plane
{
	vector3f normal;
	real d;
};

/* A view frustum. identifier is the index of its camera, plane_index the plane of the portal it goes through
   or NONE, and rectangle its cross section at a depth of 1. The points are the far corners, in the order top
   left, bottom left, top right and bottom right, and then the eye. The planes are left, right, bottom, top,
   near and far, and their normals point outward. The directions go from the eye to the corners. */
struct s_view_frustum
{
	long identifier;
	byte unknown04[4];
	long plane_index;
	byte unknown0c[4];
	box2f rectangle;
	byte unknown20[4];
	point3f points[k_pyramid_point_count];
	s_bounds3d bounds;
	s_plane planes[k_frustum_plane_count];
	vector3f directions[k_frustum_corner_count];
};

/* The camera of s_view as frustum_build_from_camera reads it. matrix goes from the camera to the world, plane
   is the near plane, if has_plane is set, and depth the distance of the far plane. */
struct s_frustum_camera_view
{
	byte unknown00[0x38];
	transform4x3f matrix;
	bool has_plane;
	byte unknown6d[7];
	s_plane plane;
	byte unknown84[4];
	real depth;
};

bool g_frustum_plane_error_warn_once = true;

/* Rotate the normal, scale the plane distance and add the translation along the rotated normal. The order of
   additions for the top and bottom planes differs from that for the sides to match the original's code. */
PRIVATE inline void plane_transform_by_matrix(transform4x3f const *matrix, s_plane const *source, s_plane *plane)
{
	matrix_transform_vector(matrix, &source->normal, &plane->normal);
	real scale = matrix->scale;
	real x = matrix->position.x;
	real y = matrix->position.y;
	real z = matrix->position.z;
	real i = plane->normal.i;
	real j = plane->normal.j;
	real k = plane->normal.k;
	real distance = y * j;
	distance += source->d * scale;
	distance += z * k;
	distance += x * i;
	plane->d = distance;
}

PRIVATE inline void plane_transform_by_reference(transform4x3f const *matrix, s_plane const *source, s_plane *plane)
{
	matrix_transform_vector(matrix, &source->normal, &plane->normal);
	point3f const *position = &matrix->position;
	vector3f const *normal = &plane->normal;
	real scale = matrix->scale;
	real distance = position->y * normal->j;
	distance += source->d * scale;
	distance += position->z * normal->k;
	distance += position->x * normal->i;
	plane->d = distance;
}

/* This version transforms the top and bottom planes. */
PRIVATE inline void plane_transform_vertical(transform4x3f const *matrix, s_plane const *source, s_plane *plane)
{
	matrix_transform_vector(matrix, &source->normal, &plane->normal);
	point3f const *position = &matrix->position;
	vector3f const *normal = &plane->normal;
	real scale = matrix->scale;
	real distance = position->z * normal->k;
	distance += position->y * normal->j;
	distance += source->d * scale;
	distance += position->x * normal->i;
	plane->d = distance;
}

PRIVATE inline real plane_get_absolute_distance(s_plane const *plane, point3f const *point)
{
	return (real)fabs(plane->normal.k * point->z + plane->normal.j * point->y + plane->normal.i * point->x - plane->d);
}

// Builds the corners, bounds, planes and edge directions of the frustum behind a rectangle of a camera. The
// rectangle is given at a depth of 1. Returns false if it is empty.
// @retail 0x163db0
bool frustum_build_from_camera(s_frustum_camera_view const *camera, long identifier, box2f const *rectangle, s_view_frustum *result)
{
	bool valid = false;
	if (rectangle->x1 > rectangle->x0 && rectangle->y1 > rectangle->y0)
	{
		// Build the four far corners and the eye in world space, then bound them.
		point3f *points = &result->points[_pyramid_top_left];
		box2f const *rect = &result->rectangle;
		result->rectangle = *rectangle;
		result->identifier = identifier;
		real depth = camera->depth;
		real x0 = rect->x0 * depth;
		real x1 = rect->x1 * depth;
		real y0 = rect->y0 * depth;
		real y1 = rect->y1 * depth;
		real_point3d_set(&result->points[_pyramid_bottom_left], x0, y0, 0.0f - camera->depth);
		real_point3d_set(&result->points[_pyramid_bottom_right], x1, y0, 0.0f - camera->depth);
		real_point3d_set(points, x0, y1, 0.0f - camera->depth);
		real_point3d_set(&result->points[_pyramid_top_right], x1, y1, 0.0f - camera->depth);
		matrix4x3_apply_to_point_array(&camera->matrix, k_frustum_corner_count, points, points);
		result->points[_pyramid_tip] = camera->matrix.position;
		result->bounds = *g_real_math_empty_bounds3d;
		box3f_include_points((box3f *)&result->bounds, k_pyramid_point_count, result->points);

		// Build the four outward-facing side planes and transform them into world space.
		vector3f_assign(&result->planes[_frustum_plane_left].normal, -1.0f, 0.0f, 0.0f - result->rectangle.x0);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_left].normal);
		result->planes[_frustum_plane_left].d = 0.0f;
		plane_transform_by_matrix(&camera->matrix, &result->planes[_frustum_plane_left], &result->planes[_frustum_plane_left]);
		vector3f_assign(&result->planes[_frustum_plane_right].normal, 1.0f, 0.0f, result->rectangle.x1);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_right].normal);
		result->planes[_frustum_plane_right].d = 0.0f;
		plane_transform_by_reference(&camera->matrix, &result->planes[_frustum_plane_right], &result->planes[_frustum_plane_right]);
		vector3f_assign(&result->planes[_frustum_plane_bottom].normal, 0.0f, -1.0f, 0.0f - result->rectangle.y0);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_bottom].normal);
		result->planes[_frustum_plane_bottom].d = 0.0f;
		plane_transform_vertical(&camera->matrix, &result->planes[_frustum_plane_bottom], &result->planes[_frustum_plane_bottom]);
		vector3f_assign(&result->planes[_frustum_plane_top].normal, 0.0f, 1.0f, result->rectangle.y1);
		vector3f_normalize_get_length(&result->planes[_frustum_plane_top].normal);
		result->planes[_frustum_plane_top].d = 0.0f;
		plane_transform_vertical(&camera->matrix, &result->planes[_frustum_plane_top], &result->planes[_frustum_plane_top]);

		// Build the outward-facing near and far planes.
		if (camera->has_plane)
		{
			result->planes[_frustum_plane_near].normal.i = 0.0f - camera->plane.normal.i;
			result->planes[_frustum_plane_near].normal.j = 0.0f - camera->plane.normal.j;
			result->planes[_frustum_plane_near].normal.k = 0.0f - camera->plane.normal.k;
			result->planes[_frustum_plane_near].d = 0.0f - camera->plane.d;
		}
		else
		{
			vector3f_assign(&result->planes[_frustum_plane_near].normal, 0.0f, 0.0f, 1.0f);
			result->planes[_frustum_plane_near].d = 0.0f;
			plane_transform_by_matrix(&camera->matrix, &result->planes[_frustum_plane_near], &result->planes[_frustum_plane_near]);
		}
		vector3f_assign(&result->planes[_frustum_plane_far].normal, 0.0f, 0.0f, -1.0f);
		result->planes[_frustum_plane_far].d = camera->depth;
		plane_transform_by_matrix(&camera->matrix, &result->planes[_frustum_plane_far], &result->planes[_frustum_plane_far]);

		// Keep the full edge lengths so a ray parameter of 1 reaches the far corner.
		vector3d_from_points3d(&result->points[_pyramid_tip], &result->points[_pyramid_top_left],
			&result->directions[_pyramid_top_left]);
		vector3d_from_points3d(&result->points[_pyramid_tip], &result->points[_pyramid_bottom_left],
			&result->directions[_pyramid_bottom_left]);
		vector3d_from_points3d(&result->points[_pyramid_tip], &result->points[_pyramid_top_right],
			&result->directions[_pyramid_top_right]);
		vector3d_from_points3d(&result->points[_pyramid_tip], &result->points[_pyramid_bottom_right],
			&result->directions[_pyramid_bottom_right]);

		/* Checks that each corner lies on its three planes and the eye on the four sides. The messages are
		   not shown: a failure only clears g_frustum_plane_error_warn_once. */
		char const *error = NULL;
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_left],
				&result->points[_pyramid_bottom_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_bottom],
				&result->points[_pyramid_bottom_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->points[_pyramid_bottom_left]) < k_frustum_plane_tolerance))
			error = "_pyramid_bottom_left world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_right],
				&result->points[_pyramid_bottom_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_bottom],
				&result->points[_pyramid_bottom_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->points[_pyramid_bottom_right]) < k_frustum_plane_tolerance))
			error = "_pyramid_bottom_right world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_left],
				&result->points[_pyramid_top_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_top],
				&result->points[_pyramid_top_left]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->points[_pyramid_top_left]) < k_frustum_plane_tolerance))
			error = "_pyramid_top_left world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_right],
				&result->points[_pyramid_top_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_top],
				&result->points[_pyramid_top_right]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_far],
				&result->points[_pyramid_top_right]) < k_frustum_plane_tolerance))
			error = "_pyramid_top_right world-vertex off planes";
		if (!(plane_get_absolute_distance(&result->planes[_frustum_plane_left],
				&result->points[_pyramid_tip]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_right],
				&result->points[_pyramid_tip]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_bottom],
				&result->points[_pyramid_tip]) < k_frustum_plane_tolerance &&
			plane_get_absolute_distance(&result->planes[_frustum_plane_top],
				&result->points[_pyramid_tip]) < k_frustum_plane_tolerance))
			error = "_pyramid_tip world-vertex off planes";
		if (g_frustum_plane_error_warn_once && error)
			g_frustum_plane_error_warn_once = false;
		valid = true;
	}
	return valid;
}

/* The query's s_view_volume supplies the clip rectangle and the distance of its window from the eye.
   That distance becomes the margin for near clipping. */
struct s_projection_clip_bounds
{
	byte unknown00[0x10];
	real x0, x1, y0, y1;
	real margin;
};

/* The optional hull uses the projected points before the rectangle limits the bounds. */
struct s_projected_frustum
{
	s_bounds3d bounds;
	s_bounds3d unknown18;
	point2f hull[k_projected_frustum_maximum_hull_points];
	short hull_count;
};

struct s_structure_plane_block_view
{
	byte unknown00[0xc];
	s_plane *planes;
};

struct s_structure_planes_view
{
	byte unknown00[0x18];
	s_structure_plane_block_view *block;
};

/* Returns the signed distance in units of the ray direction, or zero for a parallel ray. */
PRIVATE inline real ray_get_plane_distance(point3f const *origin, vector3f const *direction,
	s_plane const *plane)
{
	real dot = direction->i * plane->normal.i + direction->j * plane->normal.j + direction->k * plane->normal.k;
	real distance;
	if (dot != 0.0f)
	{
		real offset = origin->y * plane->normal.j + origin->z * plane->normal.k;
		offset += plane->normal.i * origin->x;
		distance = (offset - plane->d) * (-1.0f / dot);
	}
	else
		distance = 0.0f;
	return distance;
}

// Projects the source pyramid's eight edges. For a portal, the four rays from the eye meet the portal
// plane at four new corners. Project the two four-sided outlines and the four edges joining them.
// At least two segments must survive clipping and their projected bounds must overlap or touch the clip
// rectangle. Only the x and y bounds are trimmed to that rectangle.
// @retail 0x1648d0
bool frustum_project_onto_view(s_view_frustum const *source, s_view *view,
	s_projection_clip_bounds const *clip, s_projected_frustum *result, bool make_hull)
{
	bool success = false;
	/* The two arguments are used through pointers to match the original's code. */
	s_projection_clip_bounds const * *clip_reference = &clip;
	s_view * *view_reference = &view;

	/* Indices 0..3 are the far corners. The pyramid uses 4 for the eye and the box uses 4..7 for the
	   corresponding intersections with the portal plane. */
	long pyramid_edges[k_pyramid_edge_count][2] = {
		{0, 1}, {1, 3}, {3, 2}, {2, 0},
		{4, 0}, {4, 1}, {4, 2}, {4, 3} };
	long box_edges[k_frustum_box_edge_count][2] = {
		{0, 1}, {1, 3}, {3, 2}, {2, 0},
		{4, 5}, {5, 7}, {7, 6}, {6, 4},
		{4, 0}, {5, 1}, {6, 2}, {7, 3} };

	point3f points[k_frustum_box_point_count];
	long (*edges)[2];
	long edge_count;
	if (source->plane_index != NONE)
	{
		s_plane const *plane = &((s_structure_planes_view *)g_loaded_level_section)->block->planes[source->plane_index];
		for (long i = 0; i < k_frustum_corner_count; i++)
		{
			real fraction = ray_get_plane_distance(&source->points[_pyramid_tip], &source->directions[i], plane);
			points[i] = source->points[i];
			vector3f_add_scaled((vector3f const *)&source->points[_pyramid_tip],
				&source->directions[i], fraction, (vector3f *)&points[i + k_frustum_corner_count]);
		}
		edge_count = k_frustum_box_edge_count;
		edges = box_edges;
	}
	else
	{
		memcpy(points, source->points, k_pyramid_point_count * sizeof(point3f));
		edge_count = k_pyramid_edge_count;
		edges = pyramid_edges;
	}

	// Expand the edge indices into endpoint pairs for clipping.
	long point_count = 0;
	real margin = k_projection_minimum_depth > (*clip_reference)->margin ? k_projection_minimum_depth : (*clip_reference)->margin;
	s_bounds3d bounds = *g_real_math_empty_bounds3d;
	point3f segments[k_frustum_maximum_segment_points];
	point3f projected[k_frustum_maximum_segment_points];
	short projected_count;
	for (long i = 0; i < edge_count; ++i)
	{
		segments[point_count++] = points[edges[i][0]];
		segments[point_count++] = points[edges[i][1]];
	}
	view_clip_and_project_segments((*view_reference), margin, segments, point_count,
		projected, &projected_count, &bounds, true, true);

	result->bounds = *g_real_math_empty_bounds3d;
	result->unknown18 = *g_real_math_empty_bounds3d;
	result->hull_count = 0;
	if (projected_count >= k_frustum_minimum_projected_points)
	{
		box2f clipped;
		clipped.x0 = bounds.x0 > (*clip_reference)->x0 ? bounds.x0 : (*clip_reference)->x0;
		clipped.x1 = bounds.x1 > (*clip_reference)->x1 ? (*clip_reference)->x1 : bounds.x1;
		clipped.y0 = bounds.y0 > (*clip_reference)->y0 ? bounds.y0 : (*clip_reference)->y0;
		clipped.y1 = bounds.y1 > (*clip_reference)->y1 ? (*clip_reference)->y1 : bounds.y1;
		if (!(clipped.x0 > clipped.x1 || clipped.y0 > clipped.y1))
		{
			*(box2f *)&result->bounds = clipped;
			if (make_hull)
				result->hull_count = (short)polygon2d_build_xy_hull(projected_count, projected, result->hull);
			result->bounds.z0 = bounds.z0;
			result->bounds.z1 = bounds.z1;
			success = true;
		}
	}
	return success;
}

/* Clips up to 16 endpoint pairs and bounds their projections. clip_near enables near clipping. clip_far
   enables far clipping only if the view has a far clip or clips segments at depth. The projected points
   and count are optional outputs. Returns false if no segment survives. */
// @retail 0x1652e0
bool view_clip_and_project_segments(s_view *view, real margin, const point3f *points, long point_count,
	point3f *projected_points, short *projected_count, s_bounds3d *bounds, bool clip_near, bool clip_far)
{
	point3f local_points[k_maximum_clip_points];
	byte inside[k_maximum_clip_points];
	byte segment_culled[k_maximum_clip_segments];
	plane3f planes[k_clip_plane_count];
	bool culled = true;

	clip_far &= (view->has_far_clip || view->clips_segments_at_depth);
	*bounds = *g_real_math_empty_bounds3d;

	memset(segment_culled, 0, sizeof(segment_culled));

	// Build the near and far clipping planes with normals pointing into the view volume.
	real near_sum = view->margin + margin;
	real near_distance = k_projection_minimum_depth > near_sum ? k_projection_minimum_depth : near_sum;

	vector3f const *near_origin = &view->near_plane_origin;
	planes[_clip_plane_near].n = *(vector3f const *)&view->backward_direction;
	planes[_clip_plane_near].d = near_origin->i * planes[_clip_plane_near].n.i +
		near_origin->k * planes[_clip_plane_near].n.k +
		near_origin->j * planes[_clip_plane_near].n.j;
	plane_flip(&planes[_clip_plane_near], &planes[_clip_plane_near]);
	planes[_clip_plane_near].d += near_distance;

	vector3f negated;
	vector3f_negate((vector3f const *)&view->backward_direction, &negated);
	vector3f const *far_origin = &view->far_plane_origin;
	planes[_clip_plane_far].n = negated;
	planes[_clip_plane_far].d = far_origin->i * planes[_clip_plane_far].n.i +
		far_origin->k * planes[_clip_plane_far].n.k +
		far_origin->j * planes[_clip_plane_far].n.j;
	plane_flip(&planes[_clip_plane_far], &planes[_clip_plane_far]);

	// Copy the endpoints and clip each segment against the enabled planes.
	memcpy(local_points, points, point_count * sizeof(point3f));

	for (long pass = 0; pass < k_clip_plane_count; pass++)
	{
		plane3f *plane;
		if (pass == _clip_plane_near)
		{
			if (!clip_near)
				continue;
			plane = &planes[_clip_plane_near];
		}
		else
		{
			if (pass == _clip_plane_far && !clip_far)
				continue;
			plane = &planes[_clip_plane_far];
		}

		long i;
		for (i = 0; i < point_count; i++)
		{
			inside[i] = plane->n.i * local_points[i].x + plane->n.k * local_points[i].z +
				plane->n.j * local_points[i].y - plane->d > -k_real_epsilon ? 1 : 0;
		}

		long segment_count = point_count / 2;
		long segment = 0;
		if (segment_count > 0)
		{
			do
			{
				segment_culled[segment] |= (!inside[segment * 2] && !inside[segment * 2 + 1]);
				if (!segment_culled[segment] && inside[segment * 2] != inside[segment * 2 + 1])
				{
					point3f *p0 = &local_points[segment * 2];
					point3f *p1 = &local_points[segment * 2 + 1];
					vector3f delta;
					vector3d_from_points3d(p0, p1, &delta);
					real fraction = ray_get_plane_distance(p0, &delta, (s_plane const *)plane);
					point3f intersection;
					vector3f_add_scaled((vector3f const *)p0, &delta, fraction, (vector3f *)&intersection);
					if (!inside[segment * 2])
						*p0 = intersection;
					else
						*p1 = intersection;
				}
				segment++;
			} while (segment < segment_count);
		}
	}

	// Project x and y at unit depth. Clamp z only for the division, keeping the camera-space z
	// in both the projected points and the bounds.
	long total = 0;
	long segment = 0;
	long segment_count = point_count / 2;
	if (segment_count > 0)
	{
		do
		{
			if (!segment_culled[segment])
			{
				culled = false;
				point3f *out = &projected_points[total];
				for (long endpoint = 0; endpoint < 2; endpoint++)
				{
					point3f camera_point;
					transform_point(&view->matrix, &local_points[segment * 2 + endpoint], &camera_point);
					real clamped_z = camera_point.z > -k_projection_minimum_depth ? -k_projection_minimum_depth : camera_point.z;
					real inverse_depth = -1.0f / clamped_z;
					point3f projected_point;
					projected_point.x = camera_point.x * inverse_depth;
					projected_point.y = camera_point.y * inverse_depth;
					projected_point.z = camera_point.z;
					if (projected_points)
						*out = projected_point;
					if (bounds->x0 > projected_point.x)
						bounds->x0 = projected_point.x;
					if (projected_point.x > bounds->x1)
						bounds->x1 = projected_point.x;
					if (bounds->y0 > projected_point.y)
						bounds->y0 = projected_point.y;
					if (projected_point.y > bounds->y1)
						bounds->y1 = projected_point.y;
					if (bounds->z0 > projected_point.z)
						bounds->z0 = projected_point.z;
					if (projected_point.z > bounds->z1)
						bounds->z1 = projected_point.z;
					out++;
					total++;
				}
			}
			segment++;
		} while (segment < segment_count);
	}

	if (projected_count)
		*projected_count = (short)total;
	return !culled;
}

/* The colors of the connection widget: black behind the bars, and the bars red for a poor, yellow for a fair
   and green for a good connection. */
struct s_default_color_view;
color4f *g_color_argb_red = (color4f *)&g_color_opaque_red;
color4f *g_color_argb_green = (color4f *)&g_color_opaque_green;
color4f *g_color_argb_yellow = (color4f *)&g_color_opaque_yellow;

/* Draws the quality of a player's connection as 1 to 6 bars on a black field. The first character of the
   widget's text is the number of bars: from 4 on they are green, 2 and 3 are yellow and 1 is red. */
// @retail 0x1634d0
void connection_widget_draw(s_text_widget_c const *widget)
{
	if (widget->valid)
	{
		long bar_count;
		color4f color;
		short_rectangle2d bounds;
		color4f const *bar_color;
		long i;

		if (widget->text[0] < k_connection_minimum_bars)
		{
			bar_count = k_connection_minimum_bars;
		}
		else if (widget->text[0] > k_connection_maximum_bars)
		{
			bar_count = k_connection_maximum_bars;
		}
		else
		{
			bar_count = widget->text[0];
		}
		color = *(color4f *)g_color_argb_black;
		bounds.left = widget->bounds.left + k_connection_border_inset;
		bounds.right = widget->bounds.right - k_connection_border_inset;
		color.alpha = widget->text_color.alpha;
		bounds.top = widget->bounds.bottom - k_connection_field_top_offset;
		bounds.bottom = widget->bounds.bottom - k_connection_border_inset;
		solid_rectangle_draw(&bounds, &color);

		bounds.left = widget->bounds.left + k_connection_border_inset;
		bounds.right = widget->bounds.right - k_connection_border_inset;
		bounds.top = widget->bounds.bottom - k_connection_first_bar_top_offset;
		bounds.bottom = widget->bounds.bottom - k_connection_border_inset;
		if (bar_count >= k_connection_good_bars)
		{
			color = *g_color_argb_green;
		}
		else if (bar_count >= k_connection_fair_bars)
		{
			color = *g_color_argb_yellow;
		}
		else
		{
			color = *g_color_argb_red;
		}
		color.alpha = widget->text_color.alpha;
		for (i = bar_count; i > 0; i--)
		{
			solid_rectangle_draw(&bounds, &color);
			bounds.top -= k_connection_bar_step;
			bounds.bottom -= k_connection_bar_step;
		}
	}
}
