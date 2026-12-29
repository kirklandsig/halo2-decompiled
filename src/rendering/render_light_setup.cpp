// @flags /O2 /Ob1 /Gr /arch:SSE
/* Prepares lights and shadows for drawing, and projects positions to the screen for other files.
   For the lights, start at light_mark_shadow_casters near the end.
   It marks what a light reaches as lit, as a shadow caster, as both or as neither.
   The functions whose names end in _pass_variant choose the shader variant, one of the versions of
   a shader, for the shadow and color passes. light_pass_flag_set changes the flags they read.
   object_shadow_bounds_extend fits a cylinder around a family of attached objects.
   object_shadow_marker_set handles requests for finer shadows around object markers, which are named
   places on a model.
   The functions whose names begin with render_ are the second subject and do not deal with lights.
   They project spheres for the list of visible geometry, points for the display and displacements
   for sprites.
   Two vector functions serve other files too. One gives a vector unit length and the other makes it
   perpendicular to an axis. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"
#include "shader_input_state.h"
#include "render_pass_states.h"
#include <math.h>
#include "normalize3d.h"
#include "vector_products.h"
#include "vector_split.h"

#include "object_shadow_markers.h"
#include "object_datum.h"
#include "visibility_query_record.h"
#include "render_view_storage.h"
#include "render_light_setup.h"
#include "projection_storage.h"
#include "dynamic_lights.h"
#include "vector_magnitudes.h"

#define k_real_epsilon 0.0001f
#define k_sphere_least_depth 0.01f  /* At or below this depth the side is unbounded. */

/* Gives the length of a vector. The squares are added in this order to match the original's code. */
PRIVATE inline real bounds_vector_length(vector3f const *vector)
{
	return (real)sqrt(vector->k * vector->k + vector->j * vector->j + vector->i * vector->i);
}

// Expands a cylinder centered at origin along a unit axis to enclose the bounding spheres of this object,
// its following siblings and their descendants. The caller supplies the initial radius and half length.
// The function increases each only as needed.
// @retail 0x31f50
void __stdcall object_shadow_bounds_extend(
	long object_index, point3f const *origin, vector3f const *axis, real *radius, real *half_length)
{
	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		vector3f perpendicular;
		vector3f parallel;
		vector3f delta;

		vector3d_from_points3d(origin, &object->bounds_center, &delta);
		vector3f_split_by_normal(&delta, axis, &perpendicular, &parallel);

		real distance_from_axis = bounds_vector_length(&perpendicular);
		real distance_along_axis = bounds_vector_length(&parallel);
		if (object->bounds_radius + distance_from_axis > *radius)
			*radius = object->bounds_radius + distance_from_axis;
		if (object->bounds_radius + distance_along_axis > *half_length)
			*half_length = object->bounds_radius + distance_along_axis;
		if (object->next_sibling_index != NONE)
			object_shadow_bounds_extend(object->next_sibling_index, origin, axis, radius, half_length);
		if (object->first_child_index != NONE)
			object_shadow_bounds_extend(object->first_child_index, origin, axis, radius, half_length);
	}
}

/* A flag of the light that is drawn (_view_light_*_bit, render_view_storage.h) */
#define VIEW_LIGHT_FLAG(bit) ((bool)((g_render_view_storage.flags >> (bit)) & 1))

/* The number of entries in use in g_object_shadow_markers, which stands at the end of this file. */
long g_object_shadow_marker_count;

/* Scales the vector and turns it into the camera's axes; the camera's position is left out. */
__inline void transform_vector(s_camera const *camera, vector3f const *vector, vector3f *out)
{
	real x = vector->i, y = vector->j, z = vector->k;
	if (camera->scale != 1.f)
	{
		x = camera->scale * x;
		y = camera->scale * y;
		z = camera->scale * z;
	}
	out->i = camera->world_x_axis.i * x + camera->world_y_axis.i * y + camera->world_z_axis.i * z;
	out->j = camera->world_x_axis.j * x + camera->world_y_axis.j * y + camera->world_z_axis.j * z;
	out->k = camera->world_x_axis.k * x + camera->world_y_axis.k * y + camera->world_z_axis.k * z;
}

/* Gives the rectangle of pixels that a sphere covers in the view. The rectangle is upside down, because
   y is not flipped here as it is in render_project_point_to_screen. The only use of these rectangles is
   to test whether two of them overlap, where that makes no difference.
   Each edge comes from a tangent point, where a line from the eye touches the sphere. The original divides
   the position of each tangent point by the depth of the opposite one. That is right for a sphere straight
   ahead and gives too small a rectangle for one away from the middle of the view. In each plane,
   if both edges are bounded, they coincide at 45 degrees from straight ahead in that plane and
   reverse farther out.
   A depth of 0.01 or less leaves that side unbounded. If the eye is inside the sphere, all four are.
   If the entire sphere lies at or below that depth, the bounds are empty (each minimum exceeds its
   maximum). */
// @retail 0x30290
void render_sphere_get_screen_bounds(point3f const *center, s_view const *view, s_camera const *camera, real radius, box2f *bounds)
{
	/* Read through its address to match the original's code. */
	real const *radius_home = &radius;
	real const &radius_value = *radius_home;
	vector3f delta;
	vector3d_from_points3d(&view->position, center, &delta);
	transform_vector(camera, &delta, &delta);
	real center_y = delta.j;
	real center_z = delta.k * -1.f;

	if (center_z + radius_value > k_sphere_least_depth)
	{
		real scale_x = camera->projection_scale_x;
		real offset_x = camera->projection_offset_x;
		real scale_y = camera->projection_scale_y;
		real offset_y = camera->projection_offset_y;
		box2f half_bounds;
		half_bounds.x0 = view->bounds.left * 0.5f;
		half_bounds.y0 = view->bounds.top * 0.5f;
		half_bounds.x1 = view->bounds.right * 0.5f;
		half_bounds.y1 = view->bounds.bottom * 0.5f;

		// The left and right edges, from the tangent points in the xz plane.
		// Both edges are unbounded if the eye is inside the circle or the squared tangent length
		// is at most 0.0001.
		real distance_xz_squared = delta.i * delta.i + center_z * center_z;
		real radius_squared = radius_value * radius_value;
		real tangent_xz_squared = distance_xz_squared - radius_squared;
		if (tangent_xz_squared > k_real_epsilon)
		{
			real tangent_length = (real)sqrt(tangent_xz_squared);
			real ratio = radius_value / distance_xz_squared;
			real right_depth = center_z - (center_z * radius_value + tangent_length * delta.i) * ratio;
			real right_x = delta.i - (delta.i * radius_value - tangent_length * center_z) * ratio;
			real left_depth = center_z - (center_z * radius_value - tangent_length * delta.i) * ratio;
			if (right_depth > k_sphere_least_depth)
			{
				real left_x = delta.i - (delta.i * radius_value + tangent_length * center_z) * ratio;
				// place runs from -1 at the left edge of the view to 1 at the right edge.
				real place = left_x / right_depth * scale_x + offset_x;
				bounds->x0 = (1.f - place) * half_bounds.x0 + (place + 1.f) * half_bounds.x1;
			}
			else
				bounds->x0 = -k_real_max;
			if (left_depth > k_sphere_least_depth)
			{
				real place = right_x / left_depth * scale_x + offset_x;
				bounds->x1 = (1.f - place) * half_bounds.x0 + (place + 1.f) * half_bounds.x1;
			}
			else
				bounds->x1 = k_real_max;
		}
		else
		{
			bounds->x0 = -k_real_max;
			bounds->x1 = k_real_max;
		}

		// The low and high edges, the same way in the yz plane.
		real distance_yz_squared = center_y * center_y + center_z * center_z;
		real tangent_yz_squared = distance_yz_squared - radius_squared;
		if (tangent_yz_squared > k_real_epsilon)
		{
			real tangent_length = (real)sqrt(tangent_yz_squared);
			real ratio = radius_value / distance_yz_squared;
			real high_depth = center_z - (center_z * radius_value + tangent_length * center_y) * ratio;
			real high_y = center_y - (center_y * radius_value - tangent_length * center_z) * ratio;
			real low_depth = center_z - (center_z * radius_value - tangent_length * center_y) * ratio;
			if (high_depth > k_sphere_least_depth)
			{
				real low_y = center_y - (center_y * radius_value + tangent_length * center_z) * ratio;
				real place = low_y / high_depth * scale_y + offset_y;
				bounds->y0 = (1.f - place) * half_bounds.y0 + (place + 1.f) * half_bounds.y1;
			}
			else
				bounds->y0 = -k_real_max;
			if (low_depth > k_sphere_least_depth)
			{
				real place = high_y / low_depth * scale_y + offset_y;
				bounds->y1 = (1.f - place) * half_bounds.y0 + (place + 1.f) * half_bounds.y1;
			}
			else
				bounds->y1 = k_real_max;
		}
		else
		{
			bounds->y0 = -k_real_max;
			bounds->y1 = k_real_max;
		}
	}
	else
	{
		bounds->x0 = k_real_max;
		bounds->x1 = -k_real_max;
		bounds->y0 = k_real_max;
		bounds->y1 = -k_real_max;
	}
}

// Projects a camera-space point to pixels and returns true inside or on the rectangle.
// Null bounds selects the view. A point on or behind the eye plane gives (0, 0) and false.
// @retail 0x30710
bool render_project_point_to_screen(s_camera const *camera, short_rectangle2d const *bounds,
	vector3f const *point, point2f *out, s_view const *view)
{
	bool result = false;
	if (!bounds)
		bounds = &view->bounds;
	if (point->k < 0.f)
	{
		real width = (real)(bounds->right - bounds->left);
		real height = (real)(bounds->bottom - bounds->top);
		real inverse_depth = -1.f / point->k;
		out->x = (camera->projection_scale_x * point->i + camera->projection_offset_x * point->k) * inverse_depth;
		out->y = 0.f - (camera->projection_scale_y * point->j + camera->projection_offset_y * point->k) * inverse_depth;
		if (out->x >= -1.f && 1.f >= out->x && out->y >= -1.f && 1.f >= out->y)
			result = true;
		real fraction_x = (out->x + 1.f) * 0.5f;
		out->x = fraction_x * width + (real)bounds->left;
		real fraction_y = (out->y + 1.f) * 0.5f;
		out->y = fraction_y * height + (real)bounds->top;
	}
	else
	{
		out->x = 0.f;
		out->y = 0.f;
	}
	return result;
}

/* Converts a world point to camera space. It scales and turns the coordinates as transform_vector
   does, then adds the position of the world origin in camera space. */
__inline void transform_point(s_camera const *camera, point3f const *point, point3f *out)
{
	real x = point->x, y = point->y, z = point->z;
	if (camera->scale != 1.f)
	{
		x = camera->scale * x;
		y = camera->scale * y;
		z = camera->scale * z;
	}
	out->x = camera->world_x_axis.i * x + camera->world_y_axis.i * y + camera->world_z_axis.i * z + camera->world_origin.x;
	out->y = camera->world_x_axis.j * x + camera->world_y_axis.j * y + camera->world_z_axis.j * z + camera->world_origin.y;
	out->z = camera->world_x_axis.k * x + camera->world_y_axis.k * y + camera->world_z_axis.k * z + camera->world_origin.z;
}

/* Projects a displacement onto the screen and returns true if the projection succeeds and
   produces nonzero screen motion. Otherwise it writes (0, 0) and returns false.
   Callers turn sprites to lie along the result.
   A missing point means the origin. A missing camera or scale comes from the current view.
   In perspective, it tries the opposite displacement if the moved point comes within 0.0001
   of the eye plane. The opposite displacement lies along the same line.
   Only scale_and_negate applies scale and reverses the result. The camera looks down negative z,
   so in perspective the division by depth reverses the direction of what lies in front of the eye.
   The negation turns it back. */
// @retail 0x30830
bool render_project_displacement(vector3f const *displacement, point3f const *point, s_camera const *camera,
	point2f const *scale, bool perspective, bool scale_and_negate, point2f *out)
{
	real inverse_depth = 0.f;
	real moved_inverse_depth = 0.f;
	if (!point)
		point = g_real_math_origin3d;
	if (!camera)
		camera = &g_render_view_storage.projection.camera;
	if (!scale)
		scale = &g_render_view_storage.projection.scale;

	// Both ends of the displacement move into camera space.
	// The vector addition treats the three coordinates of each point as a displacement from the origin.
	point3f shifted_point;
	vector3f_add_scaled((vector3f const *)point, displacement, 1.f, (vector3f *)&shifted_point);

	point3f camera_ends[2];
	transform_point(camera, point, &camera_ends[0]);
	transform_point(camera, &shifted_point, &camera_ends[1]);

	// Perspective gives each endpoint its own depth scale.
	if (perspective)
	{
		if (fabs(camera_ends[1].z) < k_real_epsilon)
		{
			vector3f_add_scaled((vector3f const *)point, displacement, -1.f, (vector3f *)&shifted_point);
			transform_point(camera, &shifted_point, &camera_ends[1]);
		}
		if (!(fabs(camera_ends[0].z) < k_real_epsilon))
			inverse_depth = 1.f / camera_ends[0].z;
		if (!(fabs(camera_ends[1].z) < k_real_epsilon))
			moved_inverse_depth = 1.f / camera_ends[1].z;
	}
	else
	{
		inverse_depth = 1.f;
		moved_inverse_depth = 1.f;
	}

	// An inverse depth of 0 means that this end lies too close to the eye plane to be projected.
	bool valid = inverse_depth != 0.f && moved_inverse_depth != 0.f;
	point2f delta;
	if (valid)
	{
		delta.x = camera_ends[1].x * moved_inverse_depth - camera_ends[0].x * inverse_depth;
		delta.y = camera_ends[1].y * moved_inverse_depth - camera_ends[0].y * inverse_depth;
		if (scale_and_negate)
		{
			delta.x = 0.f - scale->x * delta.x;
			delta.y = 0.f - scale->y * delta.y;
		}
		out->x = delta.x;
		out->y = delta.y;
	}
	else
	{
		out->x = 0.f;
		out->y = 0.f;
	}
	return valid && (delta.x != 0.f || delta.y != 0.f);
}

__declspec(noinline) real vector3f_normalize_get_length(vector3f *vector);

// Scales the vector to length 1 and returns its old length. A vector shorter than 0.0001 is kept and gives 0.
// Declared first and then defined inline to match the original's code.
// @retail 0x30bf0
inline real vector3f_normalize_get_length(vector3f *vector)
{
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);
	if (!(fabs(length) < k_real_epsilon))
	{
		real inverse_length = 1.f / length;
		vector->i = vector->i * inverse_length;
		vector->j = inverse_length * vector->j;
		vector->k = inverse_length * vector->k;
		return length;
	}
	return 0.f;
}

// Sets or clears one of the flags that describe the light being drawn. bit is a _view_light_*_bit.
// @retail 0x30ca0
void light_pass_flag_set(long bit, bool enabled)
{
	if (enabled)
		g_render_view_storage.flags |= 1 << bit;
	else
		g_render_view_storage.flags &= ~(1 << bit);
}

// Selects the shader variant that draws geometry into the shadow map (_shadow_caster_*).
// First-person geometry casts no shadow and gets NONE, which skips the pass.
// @retail 0x30cd0
long light_shadow_caster_pass_variant(bool for_first_person, bool is_model)
{
	if (for_first_person)
		return NONE;
	if (is_model)
	{
		if (VIEW_LIGHT_FLAG(_view_light_is_object_shadow_bit) && !VIEW_LIGHT_FLAG(_view_light_uses_full_shadow_map_bit))
			return _shadow_caster_model_alone;
		return _shadow_caster_model;
	}
	return _shadow_caster_level;
}

// Selects the shader variant for geometry that receives a shadow (_shadow_receiver_*).
// NONE skips the pass. First-person lighting or a second color can require the pass
// even when it draws no shadow.
// @retail 0x30d10
long light_shadow_receiver_pass_variant(bool uses_secondary_color, bool allows_shadows, bool for_first_person)
{
	if (VIEW_LIGHT_FLAG(_view_light_is_omnidirectional_bit))
		return NONE;
	if (g_shader_input_state.light_projection_tag->flags_low & k_light_in_first_person_flag)
		return _shadow_receiver_no_shadow;
	if (!VIEW_LIGHT_FLAG(_view_light_casts_shadow_bit) || !allows_shadows)
	{
		if (VIEW_LIGHT_FLAG(_view_light_has_second_color_bit) && uses_secondary_color)
			return _shadow_receiver_no_shadow;
		return NONE;
	}
	if (for_first_person)
		return _shadow_receiver_no_shadow;
	if (VIEW_LIGHT_FLAG(_view_light_fits_shadow_map_bit))
		return _shadow_receiver_marked_object;
	if (VIEW_LIGHT_FLAG(_view_light_is_object_shadow_bit))
		return VIEW_LIGHT_FLAG(_view_light_uses_full_shadow_map_bit) ? _shadow_receiver_object_in_full_map : _shadow_receiver_object;
	// Written as a switch to match the original's code.
	dword variant;
	switch ((byte)(g_render_view_storage.flags >> _view_light_filters_shadow_bit) & 1)
	{
	case 0:
		variant = _shadow_receiver_unfiltered;
		break;
	default:
		variant = _shadow_receiver_filtered;
		break;
	}
	return (long)variant;
}

// Selects the shader variant that adds the color of the light (_light_color_*).
// @retail 0x30da0
long light_color_pass_variant(bool uses_secondary_color, bool allows_shadows)
{
	if (VIEW_LIGHT_FLAG(_view_light_is_omnidirectional_bit))
		return _light_color_omnidirectional;
	if (g_shader_input_state.light_projection_tag->flags_low & k_light_in_first_person_flag)
		return _light_color_in_first_person;
	if (VIEW_LIGHT_FLAG(_view_light_has_second_color_bit) && uses_secondary_color)
		return _light_color_two_colors;
	if (VIEW_LIGHT_FLAG(_view_light_casts_shadow_bit) && allows_shadows)
		return _light_color_with_shadow;
	return _light_color_plain;
}

// Returns shader variant 0 for the extra pass that adds an omnidirectional light's second color.
// Returns NONE if the light is not omnidirectional, has no second color or the material skips that color.
// @retail 0x30e00
long light_second_color_pass_variant(bool uses_secondary_color)
{
	if (VIEW_LIGHT_FLAG(_view_light_is_omnidirectional_bit) &&
		VIEW_LIGHT_FLAG(_view_light_has_second_color_bit) && uses_secondary_color)
		return 0;
	return NONE;
}

// Asks for a finer shadow around a marker of an object during cutscenes, or takes the request back.
// An object has at most one such marker, and setting another replaces it. radius is in world units.
// An object index of NONE does nothing. A full list still allows updates and removals.
// @retail 0x30e30
void object_shadow_marker_set(long object_index, long marker_name, bool add, real radius)
{
	if (object_index == NONE)
		return;
	long count = g_object_shadow_marker_count;
	long i;
	for (i = 0; i < count; i++)
	{
		if (g_object_shadow_markers.entries[i].object_index == object_index)
		{
			if (add)
			{
				s_object_shadow_marker *entry = &g_object_shadow_markers.entries[i];
				entry->marker_name = marker_name;
				entry->radius = radius;
			}
			else
			{
				count--;
				g_object_shadow_marker_count = count;
				if (i < count)
					g_object_shadow_markers.entries[i] = g_object_shadow_markers.entries[count];
			}
			return;
		}
	}
	if (add && (dword)count < k_object_shadow_marker_limit)
	{
		s_object_shadow_marker *entry = &g_object_shadow_markers.entries[count];
		g_object_shadow_marker_count = count + 1;
		entry->object_index = object_index;
		entry->marker_name = marker_name;
		entry->radius = radius;
	}
}

// Declared a second time. The function itself stands above light_pass_flag_set.
real vector3f_normalize_get_length(vector3f *vector);

/* Makes vector perpendicular to axis in the plane of the two inputs and returns its length
   before the final scaling to unit length. It first normalizes the cross product of vector
   and axis, then crosses axis with that result. The second product has the length of axis
   when the first product reaches unit length. Either product stays unscaled if its length
   is below 0.0001. A second product that short gives 0. Parallel inputs leave a zero vector
   and give 0. */
// @retail 0x31b40
real vector3f_make_perpendicular_to_axis(vector3f const *axis, vector3f *vector)
{
	vector3f cross;
	cross3f(vector, axis, &cross);
	normalize3d(&cross);
	cross3f_staged(axis, &cross, vector);
	return vector3f_normalize_get_length(vector);
}

/* Only the functions below use the record of a light. */
#include "light_datum.h"

#define SET_FLAG(flags, flag, value) ((value) ? ((flags) |= (flag)) : ((flags) &= ~(flag)))

/* Sets or clears the lighting and shadow casting flags on entries in the light's visibility lists.
   update_geometry selects all clusters and instances. A cluster is a region of the level.
   An instance is a copy of a piece of level geometry.
   refresh_objects selects the objects at parent_index and root_index. If either index is NONE,
   it selects all objects. casts_shadow and is_lit are the new values of the flags. */
// The word pointers let the flag operations work on the bits of signed short entries.
static __forceinline void light_update_visibility_flags(s_visibility_object_lists *lists, long parent_index,
	long root_index, bool refresh_objects, bool update_geometry, bool casts_shadow, bool is_lit)
{
	if (refresh_objects)
	{
		for (long i = 0; i < lists->objects->count; ++i)
			if (parent_index == NONE || parent_index == lists->objects->item_indices[(short)i])
			{
				word *flag_word = (word *)&lists->objects->item_flags[(short)i];
				short flags = *flag_word;
				SET_FLAG(flags, k_visible_item_casts_shadow_flag, casts_shadow);
				SET_FLAG(flags, k_visible_item_is_lit_flag, is_lit);
				*flag_word = flags;
			}
		if (parent_index != root_index)
		{
			for (long i = 0; i < lists->objects->count; ++i)
				if (root_index == NONE || root_index == lists->objects->item_indices[(short)i])
				{
					word *flag_word = (word *)&lists->objects->item_flags[(short)i];
					short flags = *flag_word;
					SET_FLAG(flags, k_visible_item_casts_shadow_flag, casts_shadow);
					SET_FLAG(flags, k_visible_item_is_lit_flag, is_lit);
					*flag_word = flags;
				}
		}
	}
	if (update_geometry)
	{
		for (long i = 0; i < lists->clusters->count; ++i)
		{
			word *flag_word = (word *)&lists->clusters->item_flags[(short)i];
			short flags = *flag_word;
			SET_FLAG(flags, k_visible_item_casts_shadow_flag, casts_shadow);
			SET_FLAG(flags, k_visible_item_is_lit_flag, is_lit);
			*flag_word = flags;
		}
		for (long i = 0; i < lists->instances->count; ++i)
		{
			word *flag_word = (word *)&lists->instances->item_flags[(short)i];
			short flags = *flag_word;
			SET_FLAG(flags, k_visible_item_casts_shadow_flag, casts_shadow);
			SET_FLAG(flags, k_visible_item_is_lit_flag, is_lit);
			*flag_word = flags;
		}
	}
}

// Marks which level geometry and objects receive light and cast shadows. The carrier is the object that the
// light hangs on (parent_index) with that object's topmost parent (root_index), or all listed objects if
// either index is NONE. k_light_spares_carrier_flag, k_light_without_carrier_shadow_flag and
// k_light_treats_carrier_apart_flag each restore both light and shadow, even if the light excludes
// object shadows. With k_light_treats_carrier_apart_flag set, the first two flags can suppress
// light and shadow respectively.
// A light with k_light_has_full_shadow_flag also gets a shadow opacity of 1 if it reaches more than one cluster.
// casts_shadow must not be null. The value it points to stays unchanged.
// @retail 0x31660
void light_mark_shadow_casters(long light_index, long light_tag_index, s_visibility_object_lists *lists,
	long parent_index, long root_index, bool is_spherical, bool *casts_shadow)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	s_light_projection_definition const *definition =
		(s_light_projection_definition const *)g_tag_instances[light_tag_index & k_tag_index_mask].bytes;
	// Lit without a shadow: first the level's geometry, then the objects
	if (definition->flags & k_light_without_level_shadows_flag)
		light_update_visibility_flags(lists, NONE, NONE, false, true, false, true);
	if (definition->flags & k_light_without_object_shadows_flag)
		light_update_visibility_flags(lists, NONE, NONE, true, false, false, true);
	if (definition->flags & (k_light_spares_carrier_flag | k_light_without_carrier_shadow_flag | k_light_treats_carrier_apart_flag))
	{
		// Only the lowest bit of each byte counts. It is the opposite of the light's flag.
		byte allows_carrier_light = (byte)~(definition->flags >> _light_spares_carrier_bit);
		byte ignores_carrier_exclusions = (byte)~(definition->flags >> _light_treats_carrier_apart_bit);
		byte allows_carrier_shadow = (byte)~(definition->flags >> _light_without_carrier_shadow_bit);
		byte carrier_is_lit = (allows_carrier_light | ignores_carrier_exclusions) & 1;
		byte carrier_casts_shadow = (allows_carrier_shadow | ignores_carrier_exclusions) & 1;
		light_update_visibility_flags(lists, parent_index, root_index, true, false, carrier_casts_shadow != 0, carrier_is_lit != 0);
	}
	// The first test adds nothing to the last, but the original's code has both.
	if (lists->clusters->count > 0 && (definition->flags & k_light_has_full_shadow_flag) && lists->clusters->count > 1)
	{
		light->shadow_opacity = 1.0f;
		// This tests the pointer and not the flag. The only caller passes &casts_shadow, so the opacity
		// changes above but this block never runs. That caller sets casts_shadow before this call, and
		// a shadow that has faded out by then stays off.
		if (!casts_shadow && !is_spherical)
		{
			for (long i = 0; i < lists->clusters->count; ++i)
			{
				word *flag_word = (word *)&lists->clusters->item_flags[(short)i];
				*flag_word |= k_visible_item_is_lit_flag | k_visible_item_casts_shadow_flag;
			}
			*casts_shadow = true;
		}
	}
}

/* The finer cutscene shadows that scripts have asked for (object_shadow_marker_set). */
s_object_shadow_marker_storage g_object_shadow_markers;
