// @flags /O2 /Gr /arch:SSE
/* Chooses the size of a light's shadow map and sets nine rows of vertex shader constants.
   The shader uses them to project geometry into the map and measure depth along the light. */

#include "base_definitions.h"
#include "shader_input_state.h"
#include "globals.h"
#include "render_view_storage.h"
#include "render_queue_sources.h"
#include "texture_stage_storage.h"
#include "render_pass_states.h"
#include <xtl.h>
#include <math.h>
#include "vector_products.h"
#include "light_shadow_constants.h"
#include "render_device.h"
#include "render_targets.h"
#include "render_modes.h"
#include "vertex_inputs.h"
#include "view_projection_and_weather.h"
#include "depth_of_field_layers.h"

/* Clearing the low six bits rounds a shadow map dimension down to a multiple of 64 pixels. */
#define k_shadow_map_step_mask 63
#define ROUND_DOWN_TO_MAP_STEP(size) ((size) & ~k_shadow_map_step_mask)

/* The least size of a shadow map in pixels, before the aspect ratio is applied */
#define k_shadow_map_least_size 128.0f

/* The direction of a light, reached by its offset to match the original's code */
#define LIGHT_FORWARD(frame) ((vector3f const *)((byte const *)(frame) + offsetof(s_light_frame_view, forward)))

// Chooses the shadow map size, clears all four texture stages and sets the constants to draw into it.
// @retail 0x48ee0
void light_shadow_set_constants(s_light_frame_view const *light_frame, s_light_shape_view const *light_shape,
	s_light_projection_definition const *light_projection_tag)
{
	real border = 0.0f;
	real sqrt_aspect = (real)sqrt(light_shape->aspect);
	// Scale depth along forward by the far distance. _light_depth_from_near_plane also offsets by origin_offset.
	real distance;
	real offset;
	switch (LIGHT_DEPTH_MODE(light_projection_tag->projection_mode))
	{
	case _light_depth_from_near_plane:
		offset = light_shape->origin_offset;
		distance = light_shape->cone_render.far_distance;
		break;
	case _light_depth_from_light:
		offset = 0.0f;
		distance = light_shape->cone_render.far_distance;
		break;
	default:
		__assume(0);
	}
	real inverse = distance != 0.0f ? (1.0f / distance) : -k_real_max;
	g_shadow_map_vertex_constants[k_shadow_row_depth] = LIGHT_FORWARD(light_frame)->i * inverse;
	g_shadow_map_vertex_constants[k_shadow_row_depth + 1] = LIGHT_FORWARD(light_frame)->j * inverse;
	g_shadow_map_vertex_constants[k_shadow_row_depth + 2] = LIGHT_FORWARD(light_frame)->k * inverse;
	g_shadow_map_vertex_constants[k_shadow_row_depth + 3] = 0.0f - inverse * offset;
	g_shadow_map_vertex_constants[k_shadow_row_light_direction] = 0.0f - LIGHT_FORWARD(light_frame)->i;
	g_shadow_map_vertex_constants[k_shadow_row_light_direction + 1] = 0.0f - LIGHT_FORWARD(light_frame)->j;
	g_shadow_map_vertex_constants[k_shadow_row_light_direction + 2] = 0.0f - LIGHT_FORWARD(light_frame)->k;
	g_shadow_map_vertex_constants[k_shadow_row_light_direction + 3] = 0.0f;
	// A border moves the two numbers of k_shadow_row_border apart, as set below. Two things give the map a border.
	// The first is that nothing in the queue casts a shadow. The second is the filter: its fade is above zero and
	// shadow_filter_mode, a setting of the light tag with values of its own, is 0.
	long border_mode;
	if ((bool)((~(g_render_queues.groups[_render_queue_shadow_casters].flags >> _render_mode_shadow_casters)) & 1))
		border_mode = _shadow_border_no_caster;
	else if (g_shader_input_state.shadow_filter_fade > 0.0f && light_projection_tag->shadow_filter_mode == 0)
		border_mode = _shadow_border_filtered;
	else
		border_mode = _shadow_border_none;
	// A wider light gets a larger map, from the least size up to the budget. To find the fraction between the two,
	// multiply the far width in world units by the square root of the aspect before bitmap adjustment.
	// Add a third of that product to an eighth of shadow_size_bias.
	// Multiply the sum by shadow_resolution_scale, which falls from 1 to 0 with camera distance
	// for dynamic lights. An object shadow gets 128 by 128 pixels unless it requests the full 512 by 512 budget.
	real extent = light_shape->cone_width;
	if (light_shape->cone_angle > 0.0f)
		extent += (real)tan(light_shape->cone_angle * 0.5f) * distance * 2.0f;
	long budget_width = (bool)((g_render_view_storage.flags >> _view_light_is_object_shadow_bit) & 1) &&
		!(bool)((g_render_view_storage.flags >> _view_light_uses_full_shadow_map_bit) & 1) ?
		k_object_shadow_map_size : k_shadow_map_size;
	long budget_height = (bool)((g_render_view_storage.flags >> _view_light_is_object_shadow_bit) & 1) &&
		!(bool)((g_render_view_storage.flags >> _view_light_uses_full_shadow_map_bit) & 1) ?
		k_object_shadow_map_size : k_shadow_map_size;
	real maximum = (real)budget_width;
	real size = ((real)sqrt(extent * extent * light_shape->aspect) * 0.33333334f +
		light_projection_tag->shadow_size_bias * 0.125f) *
		(maximum - k_shadow_map_least_size) * g_shader_input_state.shadow_resolution_scale + k_shadow_map_least_size;
	real clamped = size < k_shadow_map_least_size ? k_shadow_map_least_size : size > maximum ? maximum : size;
	// Each side is rounded up to a multiple of 64 pixels after the aspect ratio is applied. If the map would have too
	// many pixels, the longer side shrinks.
	long width = ROUND_DOWN_TO_MAP_STEP(real_ceiled_to_long(clamped / sqrt_aspect) + k_shadow_map_step_mask);
	long height = ROUND_DOWN_TO_MAP_STEP(real_ceiled_to_long(clamped * sqrt_aspect) + k_shadow_map_step_mask);
	if (width * height > budget_width * budget_height)
	{
		if (width > height)
			width = ROUND_DOWN_TO_MAP_STEP(budget_width * budget_height / height);
		else
			height = ROUND_DOWN_TO_MAP_STEP(budget_width * budget_height / width);
	}
	g_shader_input_state.shadow_border_mode = (byte)border_mode;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][0] = 0;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][1] = 0;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][2] = 0;
	g_texture_stage_storage.textures[_texture_stage_row_next_draw][3] = 0;
	texture_stages_apply();
	// Only the small object shadow target stays at its fixed size.
	if ((bool)((g_render_view_storage.flags >> _view_light_is_object_shadow_bit) & 1) &&
		!(bool)((g_render_view_storage.flags >> _view_light_uses_full_shadow_map_bit) & 1))
	{
		g_shadow_map_vertex_constants[k_shadow_row_map_size] = maximum;
		g_shadow_map_vertex_constants[k_shadow_row_map_size + 1] = (real)budget_height;
		g_shadow_map_vertex_constants[k_shadow_row_map_size + 2] = k_maximum_depth;
		g_shadow_map_vertex_constants[k_shadow_row_map_size + 3] = 1.0f;
	}
	else
	{
		render_target_set_size(_render_target_shadow_map, width, height);
		g_shadow_map_vertex_constants[k_shadow_row_map_size] = (real)width;
		g_shadow_map_vertex_constants[k_shadow_row_map_size + 1] = (real)height;
		g_shadow_map_vertex_constants[k_shadow_row_map_size + 2] = k_maximum_depth;
		g_shadow_map_vertex_constants[k_shadow_row_map_size + 3] = 1.0f;
	}
	// The whole map is used. shadow_map_fit_window can change this later.
	g_shadow_map_vertex_constants[k_shadow_row_window] = 1.0f;
	g_shadow_map_vertex_constants[k_shadow_row_window + 1] = 1.0f;
	g_shadow_map_vertex_constants[k_shadow_row_window + 2] = 0.0f;
	g_shadow_map_vertex_constants[k_shadow_row_window + 3] = 0.0f;
	// Without a border both constants are one half. A border moves them apart in proportion to the map's width.
	// Nothing sets the third number of this row, so it stays zero.
	if (border_mode > _shadow_border_none)
		border = (0.75f * (real)width) / maximum;
	g_shadow_map_vertex_constants[k_shadow_row_border] = border + 0.5f;
	g_shadow_map_vertex_constants[k_shadow_row_border + 1] = 0.5f - border;
	g_shadow_map_vertex_constants[k_shadow_row_border + 3] = 0.0f;
	// A plane 0.01 units in front of the light, which faces back toward it. The factor of 100 makes the row
	// give 1 at the light and 0 on the plane.
	vector3f const &direction = light_frame->forward;
	point3f const &origin = light_frame->position;
	plane3f *plane = (plane3f *)&g_shadow_map_vertex_constants[k_shadow_row_light_plane];
	vector3f normal;
	point3f point;
	point.x = direction.i * 0.01f + origin.x;
	point.y = direction.j * 0.01f + origin.y;
	point.z = direction.k * 0.01f + origin.z;
	vector3f_negate_inline(&direction, &normal);
	plane3f_from_normal_and_point(plane, &normal, &point);
	plane->i *= 100.0f;
	plane->j *= 100.0f;
	plane->k *= 100.0f;
	plane->d *= -100.0f;
	// The depth between the near and the far distance of the definition, from 0 to 1. If far does not exceed near,
	// the depth goes from 0 to 1 within a thousandth of a unit.
	real scale = light_projection_tag->far_distance > light_projection_tag->near_distance
		? 1.0f / (light_projection_tag->far_distance - light_projection_tag->near_distance)
		: 1000.0f;
	plane = (plane3f *)&g_shadow_map_vertex_constants[k_shadow_row_near_and_far];
	real near_distance = light_projection_tag->near_distance;
	point.x = direction.i * near_distance + origin.x;
	point.y = direction.j * near_distance + origin.y;
	point.z = direction.k * near_distance + origin.z;
	plane3f_from_normal_and_point(plane, &direction, &point);
	plane->i *= scale;
	plane->j *= scale;
	plane->k *= scale;
	plane->d = 0.0f - plane->d * scale;
	// The projection of the light's texture
	((vector4f *)&g_shadow_map_vertex_constants[k_shadow_row_projection])[0] = ((vector4f const *)g_shader_input_state.unshifted_projection_rows)[0];
	((vector4f *)&g_shadow_map_vertex_constants[k_shadow_row_projection])[1] = ((vector4f const *)g_shader_input_state.unshifted_projection_rows)[1];
	D3DDevice_SetVertexShaderConstantFast(_vertex_constant_shadow_map, g_shadow_map_vertex_constants, k_shadow_row_count);
}
