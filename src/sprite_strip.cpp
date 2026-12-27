// @flags /O2 /arch:SSE /Gr
// Computes the position and size of each sprite that sprite_strip_draw uses in segment mode.
// Each sprite corresponds to the segment between two neighboring points of the strip.

#include "projection_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>
#include "sprite_strip.h"
#include "vector_magnitudes.h"

#define k_depth_cone_slope_squared 4.f

// Turns a vector from world space to view space. What lies in front of the camera has a negative k.
static __forceinline void world_vector_to_view(vector3f const *world_vector, vector3f *view_vector)
{
	real x = world_vector->i;
	real y = world_vector->j;
	real z = world_vector->k;
	if (g_render_view_storage.projection.camera.scale != 1.f)
	{
		x = g_render_view_storage.projection.camera.scale * x;
		y = g_render_view_storage.projection.camera.scale * y;
		z = g_render_view_storage.projection.camera.scale * z;
	}
	view_vector->i = g_render_view_storage.projection.camera.world_z_axis.i * z +
		g_render_view_storage.projection.camera.world_y_axis.i * y + g_render_view_storage.projection.camera.world_x_axis.i * x;
	view_vector->j = g_render_view_storage.projection.camera.world_z_axis.j * z +
		g_render_view_storage.projection.camera.world_y_axis.j * y + g_render_view_storage.projection.camera.world_x_axis.j * x;
	view_vector->k = g_render_view_storage.projection.camera.world_z_axis.k * z +
		g_render_view_storage.projection.camera.world_y_axis.k * y + g_render_view_storage.projection.camera.world_x_axis.k * x;
}

// Returns true if the horizontal and vertical offsets are each less than twice the depth in magnitude.
static __forceinline bool vector_within_depth_cone(vector3f const *view_vector)
{
	real limit = view_vector->k * view_vector->k * k_depth_cone_slope_squared;
	return limit > view_vector->i * view_vector->i && limit > view_vector->j * view_vector->j;
}

// Computes the position, size and color of the sprite at the segment's midpoint.
// Perspective weights each endpoint by the other end's depth to put the midpoint halfway across
// the projected segment. Otherwise it uses the ordinary midpoint. The first point supplies the color.
// Clears the sprite unless both ends are in front of the camera and pass the depth cone test.
// @retail 0x501e0
void sprite_strip_get_segment_midpoint(s_sprite_strip_point const *points, bool perspective, s_sprite_strip_point *out)
{
	vector3f start_in_view;
	vector3f end_in_view;
	vector3d_from_points3d(&g_render_view_storage.camera.position, &points[0].position, &start_in_view);
	vector3d_from_points3d(&g_render_view_storage.camera.position, &points[1].position, &end_in_view);
	world_vector_to_view(&start_in_view, &start_in_view);
	world_vector_to_view(&end_in_view, &end_in_view);
	if (start_in_view.k < 0.f && end_in_view.k < 0.f &&
		vector_within_depth_cone(&start_in_view) &&
		vector_within_depth_cone(&end_in_view))
	{
		real start_depth = 0.f - start_in_view.k;
		real end_depth = 0.f - end_in_view.k;
		real scale;
		if (perspective)
			scale = 1.f / (end_depth + start_depth);
		else
		{
			start_depth = 1.f;
			end_depth = 1.f;
			scale = 0.5f;
		}
		out->position.x = (points[1].position.x * start_depth + points[0].position.x * end_depth) * scale;
		out->position.y = (points[1].position.y * start_depth + points[0].position.y * end_depth) * scale;
		out->position.z = (points[1].position.z * start_depth + points[0].position.z * end_depth) * scale;
		out->half_width = (points[1].half_width + points[0].half_width) * 0.5f;
		out->half_height = (points[1].half_height + points[0].half_height) * 0.5f;
		out->color = points[0].color;

		// Scale the width by the segment's apparent length: at the midpoint's depth in perspective,
		// or perpendicular to camera forward otherwise.
		if (perspective)
		{
			real apparent_x = (end_in_view.i * start_depth - start_in_view.i * end_depth) * 2.f;
			real apparent_y = (end_in_view.j * start_depth - start_in_view.j * end_depth) * 2.f;
			real length_squared = apparent_y * apparent_y + apparent_x * apparent_x;
			if (length_squared >= 0.f)
				out->half_width = (real)(sqrt(length_squared) * out->half_width * scale);
		}
		else
		{
			vector3f direction;
			vector3d_from_points3d(&points[0].position, &points[1].position, &direction);
			scale = vector3f_normalize_get_length(&direction);
			real facing_cosine = dot3f(&g_render_view_storage.camera.forward, &direction);
			real sine_squared = 1.f - facing_cosine * facing_cosine;
			out->half_width = (real)(sqrt(sine_squared < 0.f ? 0.f : sine_squared > 1.f ? 1.f : sine_squared) * out->half_width * scale);
		}
	}
	else
	{
		memset(out, 0, sizeof(*out));
	}
}
