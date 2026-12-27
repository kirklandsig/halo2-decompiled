// @flags /O2 /arch:SSE /Gr
/* Computes the shader constants of the light that is about to be drawn: its place, the projection of its texture, how
   it fades, and its colors. */

#include "base_definitions.h"
#include <math.h>
#include "render_pass_states.h"
#include "globals.h"
#include "light_projection_constants.h"
#include "light_datum.h"
#include "value_limits.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "render_view_storage.h"

#define k_light_vertical_sway_distance 0.03f
#define k_light_sideways_sway_distance 0.025f
#define k_light_near_fade_rate 0.025f
#define k_light_near_fade_offset 0.0078125f

// Builds the light's projection, falloff and colors from its shape and placement. unshifted_u_axis and unshifted_v_axis
// receive the texture rows before the offset. The colors are limited to 0 to 1: they are halved once if the greatest
// component is above 1, and twice if it is above 2. Parallel lights reuse the texture rows in result.
// @retail 0x497a0
void light_build_projection_constants(
	s_light_shape_view *light_shape,
	s_light_projection_constants *result,
	s_light_frame_view *light_frame,
	s_light_projection_definition *light_definition,
	vector3f const *primary_color,
	vector3f const *secondary_color,
	real light_intensity,
	long *halving_count,
	vector4f *unshifted_u_axis,
	vector4f *unshifted_v_axis)
{
	s_light_sphere_shape *sphere = NULL;
	s_light_cone_shape *cone = NULL;
	real depth_scale = -1.0f;
	if (light_shape->kind_low == _light_kind_sphere)
		sphere = &light_shape->sphere_render;
	else
		cone = &light_shape->cone_render;

	// Its place and axes, which are those of the camera for a light that follows it
	bool follows_camera = ((k_light_in_first_person_flag & light_definition->flags)) &&
		(k_light_follows_camera_flag & light_definition->flags);
	point3f light_origin = follows_camera ? g_render_view_storage.camera.position : light_shape->origin;
	vector3f frame_forward = follows_camera ? g_render_view_storage.camera.forward : light_frame->forward;
	vector3f light_direction = follows_camera ? g_render_view_storage.camera.forward : (cone ? cone->direction : light_frame->forward);
	vector3f frame_up = follows_camera ? g_render_view_storage.camera.up : light_frame->up;
	vector3f right;

	if (follows_camera)
	{
		vector3f sway_axis;
		cross3f_staged(&frame_up, &frame_forward, &sway_axis);
		/* Camera position controls the sideways and vertical sway. As in the original, the sum x * 5.6 + y goes to
		   the sine without being rounded to a float. */
		real sideways_sway = sinf(g_render_view_storage.camera.position.x * 5.6f + g_render_view_storage.camera.position.y);
		real vertical_sway = (real)((sin(g_render_view_storage.camera.position.x * 8.2f) *
			sin(g_render_view_storage.camera.position.x) * cos(g_render_view_storage.camera.position.y * 7.8f) +
			cos(g_render_view_storage.camera.position.y * 7.75f)) * 0.5f);
		vector3f_add_scaled((vector3f const *)&light_origin, &frame_up, vertical_sway * k_light_vertical_sway_distance,
			(vector3f *)&light_origin);
		vector3f_add_scaled((vector3f const *)&light_origin, &sway_axis, sideways_sway * k_light_sideways_sway_distance,
			(vector3f *)&light_origin);
		cross3f_staged(&frame_forward, &frame_up, &right);
	}
	else
	{
		right = light_shape->right;
	}

	// Use the negative reciprocal of the distance from the light or near plane to the far plane.
	// In near-plane mode, a shape without a cone keeps the initial depth scale of -1.
#if GAME_BUILD
	/* The original tests for mode 1 alone, so any other mode runs the second case, and lights have mode 0 while one
	   level gives way to the next. The PC version spells this out, because its compiler may drop a mode
	   without a case. */
	switch (light_definition->projection_mode == _light_depth_from_near_plane ?
		_light_depth_from_near_plane : _light_depth_from_light)
#else
	switch (light_definition->projection_mode)
#endif
	{
	case _light_depth_from_near_plane:
		if (cone)
		{
			depth_scale = -1.0f / (cone->far_distance - cone->near_distance);
		}
		break;

	case _light_depth_from_light:
	{
		depth_scale = -1.0f / (sphere ? sphere->radius : cone->far_distance);
		break;
	}
	default:
		__assume(0);
	}

	if (light_shape->kind != _light_kind_parallel)
	{
		result->origin = light_origin;
		result->origin_w = 1.0f;
		result->origin_copy = light_origin;
	}

	// Build the two axes that give a point its texture coordinates.
	// A sphere scales its right and up axes by depth. For a cone, the cross products
	// give the sideways directions. Divide each by the corresponding slope and
	// subtract it from the forward axis. Parallel lights start with the existing rows.
	// The texture offsets below apply to all three kinds of light.
	if (light_shape->kind == _light_kind_sphere)
	{
		result->texture_u_axis.i = light_shape->right.i * depth_scale;
		result->texture_u_axis.j = light_shape->right.j * depth_scale;
		result->texture_u_axis.k = light_shape->right.k * depth_scale;
		result->texture_v_axis.i = light_frame->up.i * depth_scale;
		result->texture_v_axis.j = light_frame->up.j * depth_scale;
		result->texture_v_axis.k = light_frame->up.k * depth_scale;
		result->texture_u_bias = 0.0f;
		result->texture_v_bias = 0.0f;
	}
	else if (light_shape->kind != _light_kind_parallel)
	{
		vector3f u_axis;
		vector3f v_axis;
		cross3f_staged(&light_direction, &frame_up, &u_axis);
		cross3f_staged(&light_direction, &right, &v_axis);
		real negative_inverse_u_slope = -1.0f / cone->slope_x;
		vector3f_add_scaled(&frame_forward, &u_axis, negative_inverse_u_slope, &u_axis);
		real negative_inverse_v_slope = -1.0f / cone->slope_y;
		vector3f_add_scaled(&frame_forward, &v_axis, negative_inverse_v_slope, &v_axis);
		vector3f_scale(&u_axis, depth_scale * 0.5f, &result->texture_u_axis);
		vector3f_scale(&v_axis, depth_scale * 0.5f, &result->texture_v_axis);
		result->texture_u_bias = 0.0f;
		result->texture_v_bias = 0.0f;
	}

	// The depth row, and the falloff near the light
#if GAME_BUILD
	switch (light_definition->projection_mode == _light_depth_from_near_plane ?
		_light_depth_from_near_plane : _light_depth_from_light) /* as above */
#else
	switch (light_definition->projection_mode)
#endif
	{
	case _light_depth_from_near_plane:
	{
		vector3f const *depth_direction = follows_camera ? &g_render_view_storage.camera.forward : &light_frame->forward;
		if (light_shape->kind != _light_kind_parallel)
		{
			result->depth_axis.i = depth_direction->i * depth_scale;
			result->depth_axis.j = depth_direction->j * depth_scale;
			result->depth_axis.k = depth_direction->k * depth_scale;
			real depth_offset = cone->near_distance + light_shape->origin_offset;
			result->depth_bias = depth_scale * depth_offset;
			// First-person lights skip the fade near the light source.
			if (k_light_in_first_person_flag & light_definition->flags)
			{
				result->falloff_axis = *g_real_math_zero_vector3d;
				result->falloff_bias = 1.0f;
			}
			else
			{
				real falloff_scale = 0.5f * ((cone->far_distance - cone->near_distance) * k_light_near_fade_rate);
				result->falloff_axis.i = result->depth_axis.i * falloff_scale;
				result->falloff_axis.j = result->depth_axis.j * falloff_scale;
				result->falloff_axis.k = result->depth_axis.k * falloff_scale;
				real bias = light_shape->origin_offset + k_light_near_fade_offset;
				result->falloff_bias = bias * falloff_scale * depth_scale + 0.5f;
			}
		}
		break;
	}

	case _light_depth_from_light:
	{
		result->depth_axis.i = frame_forward.i * depth_scale;
		result->depth_axis.j = frame_forward.j * depth_scale;
		result->depth_axis.k = frame_forward.k * depth_scale;
		result->depth_bias = depth_scale * 0.5f;
		result->falloff_axis = *g_real_math_zero_vector3d;
		result->falloff_bias = 0.0f;
		break;
	}
	default:
		__assume(0);
	}

	// Save the original projection before shifting the light's texture.
	// Each four-component row includes the bias immediately after its axis.
	*unshifted_u_axis = *(vector4f *)&result->texture_u_axis;
	*unshifted_v_axis = *(vector4f *)&result->texture_v_axis;
	vector3f_add_scaled(&result->texture_u_axis, &result->depth_axis, light_frame->texture_offset_u, &result->texture_u_axis);
	vector3f_add_scaled(&result->texture_v_axis, &result->depth_axis, light_frame->texture_offset_v, &result->texture_v_axis);

	// Both colors share the same intensity and halving count.
	vector3f primary = *primary_color;
	vector3f secondary = *secondary_color;
	vector3f_scale(&primary, light_intensity, &primary);
	vector3f_scale(&secondary, light_intensity, &secondary);
	real primary_maximum = MAX(primary.i, MAX(primary.j, primary.k));
	real secondary_maximum = MAX(secondary.i, MAX(secondary.j, secondary.k));
	real maximum = MAX(primary_maximum, secondary_maximum);

	if (maximum > 2.0f)
	{
		result->primary_red = PIN(primary.i * 0.25f, 0.0f, 1.0f);
		result->primary_green = PIN(primary.j * 0.25f, 0.0f, 1.0f);
		result->primary_blue = PIN(primary.k * 0.25f, 0.0f, 1.0f);
		result->secondary_red = PIN(secondary.i * 0.25f, 0.0f, 1.0f);
		result->secondary_green = PIN(secondary.j * 0.25f, 0.0f, 1.0f);
		result->secondary_blue = PIN(secondary.k * 0.25f, 0.0f, 1.0f);
		*halving_count = 2;
	}
	else if (maximum > 1.0f)
	{
		result->primary_red = PIN(primary.i * 0.5f, 0.0f, 1.0f);
		result->primary_green = PIN(primary.j * 0.5f, 0.0f, 1.0f);
		result->primary_blue = PIN(primary.k * 0.5f, 0.0f, 1.0f);
		result->secondary_red = PIN(secondary.i * 0.5f, 0.0f, 1.0f);
		result->secondary_green = PIN(secondary.j * 0.5f, 0.0f, 1.0f);
		result->secondary_blue = PIN(secondary.k * 0.5f, 0.0f, 1.0f);
		*halving_count = 1;
	}
	else
	{
		result->primary_red = PIN(primary.i, 0.0f, 1.0f);
		result->primary_green = PIN(primary.j, 0.0f, 1.0f);
		result->primary_blue = PIN(primary.k, 0.0f, 1.0f);
		result->secondary_red = PIN(secondary.i, 0.0f, 1.0f);
		result->secondary_green = PIN(secondary.j, 0.0f, 1.0f);
		result->secondary_blue = PIN(secondary.k, 0.0f, 1.0f);
		*halving_count = 0;
	}
}
