// @flags /O2 /arch:SSE /Gr
// Draws the contrails: turns the points of each contrail into a ribbon of two vertices per point and queues
// it with the transparent geometry. Also computes the shader constants of the light that is about to be
// drawn.

#include "projection_storage.h"
#include "object_datum.h"

#include "bitmap_pixels.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include <math.h>
#include "vector_magnitudes.h"
#include "render_pass_states.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include "contrail_rendering.h"
#include "curve_tables.h"
#include "contrail_points.h"
#include "object_queries.h"
#include "bitmap_tag_lookups.h"
#include "render_device.h"
#include "light_datum.h"
#include "bitmap_sequences.h"
#include "vertex_inputs.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

#include "vector_products.h"
#include "normalize3d.h"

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
	real scale,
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
		vector3f_add_scaled((vector3f const *)&light_origin, &frame_up, vertical_sway * 0.03f, (vector3f *)&light_origin);
		vector3f_add_scaled((vector3f const *)&light_origin, &sway_axis, sideways_sway * 0.025f, (vector3f *)&light_origin);
		cross3f_staged(&frame_forward, &frame_up, &right);
	}
	else
	{
		right = light_shape->right;
	}

	// Scale depth by the negative reciprocal of the distance from the light or near plane to the far plane.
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

	// The texture rows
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
		vector3f r;
		vector3f s;
		cross3f_staged(&light_direction, &frame_up, &r);
		cross3f_staged(&light_direction, &right, &s);
		real r_scale = -1.0f / cone->slope_x;
		vector3f_add_scaled(&frame_forward, &r, r_scale, &r);
		real s_scale = -1.0f / cone->slope_y;
		vector3f_add_scaled(&frame_forward, &s, s_scale, &s);
		vector3f_scale(&r, depth_scale * 0.5f, &result->texture_u_axis);
		vector3f_scale(&s, depth_scale * 0.5f, &result->texture_v_axis);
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
				real h = 0.5f * ((cone->far_distance - cone->near_distance) * 0.025f);
				result->falloff_axis.i = result->depth_axis.i * h;
				result->falloff_axis.j = result->depth_axis.j * h;
				result->falloff_axis.k = result->depth_axis.k * h;
				real bias = light_shape->origin_offset + 0.0078125f;
				result->falloff_bias = bias * h * depth_scale + 0.5f;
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
	*unshifted_u_axis = *(vector4f *)&result->texture_u_axis;
	*unshifted_v_axis = *(vector4f *)&result->texture_v_axis;
	vector3f_add_scaled(&result->texture_u_axis, &result->depth_axis, light_frame->texture_offset_u, &result->texture_u_axis);
	vector3f_add_scaled(&result->texture_v_axis, &result->depth_axis, light_frame->texture_offset_v, &result->texture_v_axis);

	// The colors
	vector3f primary = *primary_color;
	vector3f secondary = *secondary_color;
	vector3f_scale(&primary, scale, &primary);
	vector3f_scale(&secondary, scale, &secondary);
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

// Returns the opacity multiplier for a ribbon point viewed from the camera. Edge-on fade uses the absolute
// cosine of the viewing angle, optionally bent along the fourth-root curve. Face-on fade reverses the result.
// The order of the parameters and the unused address match the original's code.
// @retail 0x42c50
real contrail_point_get_angle_fade(point3f const *position, vector3f const *normal, byte const *flags, short mode)
{
	(void)&flags;
	real result = 1.0f;
	if (mode)
	{
		real x = g_render_view_storage.camera.position.x - position->x;
		real y = g_render_view_storage.camera.position.y - position->y;
		real z = g_render_view_storage.camera.position.z - position->z;
		result = (real)fabs((z * normal->k + y * normal->j + x * normal->i) / sqrt(z * z + y * y + x * x));
		if (*flags & k_contrail_bends_angle_fade_flag)
			result = curve_evaluate_transition(result, (int)_transition_curve_fourth_root);
		if (mode == _contrail_fades_face_on)
			result = 1.0f - result;
	}
	return result;
}

/* The ribbon that contrail_fill_vertices is to make */
struct s_ribbon_input
{
	s_contrail_datum *source;
	s_contrail_definition *definition;
	short slot;  /* which of the ribbons of the contrail */
	short unknown0a;
	s_contrail_shader *shader;
	bool needs_normals;  /* for the fade by angle */
	byte unknown11[3];
	long vertex_count;
};

struct s_ribbon_vertex
{
	point3f position;
	real u, v;
	dword color;
};

/* Packs the color like pack_color4f, with alpha in the high byte and no clamping. */
PRIVATE __forceinline dword ribbon_pixel(color4f const *color)
{
	long b, g, r, a;
	real scale = 255.0f;
	dword pixel = 0;
	__asm
	{
		mov edx, color
		fld dword ptr [edx]
		fld dword ptr [edx + 4]
		fld dword ptr [edx + 8]
		fld dword ptr [edx + 12]
		fld scale
		fmul st(4), st(0)
		fmul st(3), st(0)
		fmul st(2), st(0)
		fmulp st(1), st(0)
		fistp b
		fistp g
		fistp r
		fistp a
		mov edx, b
		mov ebx, g
		mov ecx, r
		mov eax, a
		shl ebx, 8
		shl ecx, 0x10
		shl eax, 0x18
		or edx, ebx
		or edx, ecx
		or edx, eax
		mov pixel, edx
	}
	return pixel;
}

// Makes two vertices per point, newest first. Ignores vertex_buffer_bytes. Returns false for an unknown ribbon mode,
// but the draw ignores the return value. The order of operations and
// the vector for the two texture values match the original's code.
// @retail 0x42cf0
bool __stdcall contrail_fill_vertices(s_ribbon_vertex *vertices, long vertex_buffer_bytes, s_ribbon_input *input)
{
	s_ribbon_vertex *vertex = vertices;
	s_contrail_datum *source = input->source;
	s_contrail_definition *definition = input->definition;
	// The texture coordinates of the first point, and how far they go from point to point and across
	real u = source->u;
	vector2f texture_scale;
	texture_scale.i = definition->u_step;
	if (definition->flags & k_contrail_scales_u_step_flag)
		texture_scale.i *= source->scale;
	real u_step = -texture_scale.i;
	real v = source->v;
	texture_scale.j = definition->v_width;
	if (definition->flags & k_contrail_scales_v_width_flag)
		texture_scale.j *= source->scale;
	texture_scale.j += v;
	long index = source->point_indices[input->slot];
	s_contrail_point_datum *previous = NULL;
	while (index != NONE)
	{
		s_contrail_point_datum *point = (s_contrail_point_datum *)(g_contrail_points->data +
			(index & 0xffff) * sizeof(s_contrail_point_datum));

		// A point outside the state list has zero width and color. New points start at state NONE.
		long state_index;
		if (point->state_index < 0)
			state_index = 0;
		else
		{
			state_index = point->state_index;
			if (state_index > definition->state_count - 1)
				state_index = definition->state_count - 1;
		}
		color4f color;
		real width;
		if (state_index != point->state_index)
		{
			width = 0.0f;
			memset(&color, 0, sizeof(color));
		}
		else
		{
			s_contrail_point_state *state = &definition->states[point->state_index];
			real scale = 1.0f;
			if (state->flags & k_contrail_state_scales_color_flag)
				scale = point->scale;
			real state_width = state->width;
			if (state->flags & k_contrail_state_scales_width_flag)
				state_width *= point->scale;
			width = state_width;
			color.alpha = (state->upper.alpha - state->lower.alpha) * scale + state->lower.alpha;
			color.red = (state->upper.red - state->lower.red) * scale + state->lower.red;
			color.green = (state->upper.green - state->lower.green) * scale + state->lower.green;
			color.blue = (state->upper.blue - state->lower.blue) * scale + state->lower.blue;
			// Both colors use the current state's scale during a transition.
			if (point->flags & k_contrail_point_changes_state_flag)
			{
				s_contrail_point_state *next = &definition->states[point->state_index + 1];
				real transition = point->state_time;
				real next_width = next->width;
				if (next->flags & k_contrail_state_scales_width_flag)
					next_width *= point->scale;
				color4f next_color;
				next_color.alpha = (next->upper.alpha - next->lower.alpha) * scale + next->lower.alpha;
				next_color.red = (next->upper.red - next->lower.red) * scale + next->lower.red;
				next_color.green = (next->upper.green - next->lower.green) * scale + next->lower.green;
				next_color.blue = (next->upper.blue - next->lower.blue) * scale + next->lower.blue;
				width = (next_width - state_width) * transition + state_width;
				color.alpha += (next_color.alpha - color.alpha) * transition;
				color.red += (next_color.red - color.red) * transition;
				color.green += (next_color.green - color.green) * transition;
				color.blue += (next_color.blue - color.blue) * transition;
			}
		}
		long object_index = source->object_index;
		// The tint of the object
		if (object_index != NONE && !(definition->render_flags & k_contrail_without_object_tint_flag))
		{
			point3f tint = *g_color_rgb_white;
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			s_object_definition *object_tag = (s_object_definition *)g_tag_instances[(object->definition_index) & 0xffff].bytes;
			s_contrail_attachment *attachments = (s_contrail_attachment *)object_tag->attachments.address;
			object_get_tint_color(object_index, attachments[source->attachment_index].tint_index, &tint);
			for (long channel = 0; channel < 3; ++channel)
				(&color.red)[channel] *= (&tint.x)[channel];
		}
		real half_width = width;
		half_width *= 0.5f;
		s_ribbon_vertex *outer = &vertex[1];
		vertex[0].u = u;
		vertex[0].v = v;
		outer->u = u;
		outer->v = texture_scale.j;

		// Use the segment to the newer point, except at the newest point, where only the older neighbor exists.
		point3f first, second;
		vector3f normal;
		switch (definition->mode)
		{
		case _contrail_upright:
			second.x = point->position.x;
			second.y = point->position.y;
			second.z = point->position.z - half_width;
			first.x = point->position.x;
			first.y = point->position.y;
			first.z = point->position.z + half_width;
			if (input->needs_normals)
			{
				if (previous)
				{
					normal.i = previous->position.y - point->position.y;
					normal.j = point->position.x - previous->position.x;
				}
				else
				{
					s_contrail_point_datum *neighbor = (s_contrail_point_datum *)(g_contrail_points->data + (point->next_index & 0xffff) * sizeof(s_contrail_point_datum));
					normal.i = point->position.y - neighbor->position.y;
					normal.j = neighbor->position.x - point->position.x;
				}
				normal.k = 0.0f;
				normalize3d(&normal);
			}
			break;
		case _contrail_flat:
		case _contrail_flat_second:
			{
				// Both edges stay at the height of the trail point.
				vector2f side;
				if (previous)
				{
					side.i = previous->position.y - point->position.y;
					side.j = point->position.x - previous->position.x;
				}
				else
				{
					s_contrail_point_datum *neighbor = (s_contrail_point_datum *)(g_contrail_points->data + (point->next_index & 0xffff) * sizeof(s_contrail_point_datum));
					side.i = point->position.y - neighbor->position.y;
					side.j = neighbor->position.x - point->position.x;
				}
				normalize2d_fast(&side);
				real offset_x = side.i * half_width;
				real offset_y = side.j * half_width;
				second.x = point->position.x - offset_x;
				second.y = point->position.y - offset_y;
				second.z = point->position.z;
				first.x = point->position.x + offset_x;
				first.y = point->position.y + offset_y;
				first.z = point->position.z;
				if (input->needs_normals)
					normal = *g_real_math_up3d;
			}
			break;
		case _contrail_faces_camera:
			{
				// Turn the ribbon around the segment to face the camera.
				vector3f view, direction, side;
				if (previous)
				{
					view.i = g_render_view_storage.camera.position.x - previous->position.x;
					view.j = g_render_view_storage.camera.position.y - previous->position.y;
					view.k = g_render_view_storage.camera.position.z - previous->position.z;
					direction.i = point->position.x - previous->position.x;
					direction.j = point->position.y - previous->position.y;
					direction.k = point->position.z - previous->position.z;
				}
				else
				{
					s_contrail_point_datum *neighbor = (s_contrail_point_datum *)(g_contrail_points->data + (point->next_index & 0xffff) * sizeof(s_contrail_point_datum));
					view.i = g_render_view_storage.camera.position.x - point->position.x;
					view.j = g_render_view_storage.camera.position.y - point->position.y;
					view.k = g_render_view_storage.camera.position.z - point->position.z;
					direction.i = neighbor->position.x - point->position.x;
					direction.j = neighbor->position.y - point->position.y;
					direction.k = neighbor->position.z - point->position.z;
				}
				cross3f(&view, &direction, &side);
				normalize3d(&side);
				second.x = point->position.x - side.i * half_width;
				second.y = point->position.y - side.j * half_width;
				second.z = point->position.z - side.k * half_width;
				first.x = point->position.x + side.i * half_width;
				first.y = point->position.y + side.j * half_width;
				first.z = point->position.z + side.k * half_width;
				if (input->needs_normals)
				{
					cross3f(&direction, &side, &normal);
					normalize3d(&normal);
				}
			}
			break;
		default:
			return false;
		}
		vertex[0].position.x = first.x;
		vertex[0].position.y = first.y;
		vertex[0].position.z = first.z;
		outer->position.x = second.x;
		outer->position.y = second.y;
		outer->position.z = second.z;
		// Both edges fade together as the viewing angle changes.
		color.alpha *= contrail_point_get_angle_fade(&point->position, &normal, (byte *)definition,
			input->shader->angle_fade_mode);
		color.alpha = PIN(color.alpha, 0.0f, 1.0f);
		outer->color = vertex[0].color = ribbon_pixel(&color);
		vertex += 2;
		u += u_step;
		previous = point;
		index = point->next_index;
	}

	// Clear alpha at each end unless its visibility flag is set. A two-point ribbon keeps its newest end.
	vertex -= input->vertex_count;
	if (!(definition->render_flags & k_contrail_newest_point_is_visible_flag) && source->point_count[input->slot] > 2)
	{
		dword faded = vertex[0].color & k_pixel32_rgb_mask;
		vertex[0].color = faded;
		vertex[1].color = faded;
	}
	if (!(definition->render_flags & k_contrail_oldest_point_is_visible_flag))
	{
		dword faded = vertex[input->vertex_count - 1].color & k_pixel32_rgb_mask;
		vertex[input->vertex_count - 1].color = faded;
		vertex[input->vertex_count - 2].color = faded;
	}
	return true;
}

/* The data of a contrail's item in the transparent queue */
struct s_contrail_draw_input
{
	s_ribbon_input vertices;
	long tag;  /* of the bitmap */
	long bitmap;
};

// Sets the texture and render states for a queued ribbon in shader mode 1, right before it is drawn.
// @retail 0x43720
void __stdcall contrail_set_draw_state(s_contrail_draw_input *input)
{
	contrail_set_shader(input->bitmap, (byte *)input->vertices.shader, input->tag, false);
}

/* Queues the ribbon of one of the four markers of a contrail for sorted drawing. It is left out while its
   texture is not loaded yet. A fade by angle needs a normal for each point. */
// @retail 0x43740
void contrail_queue_ribbon(s_contrail_datum *source, s_contrail_definition *definition, short slot)
{
	if (definition->bitmap_index != NONE)
	{
		long tag = definition->bitmap_index;
		long bitmap = bitmap_tag_get_sequence_bitmap_index(definition->bitmap_index, source->frame_index, source->sequence_index);
		s_bitmap_tag *group = (s_bitmap_tag *)g_tag_instances[tag & 0xffff].bytes;
		s_bitmap_view *image = (s_bitmap_view *)TABLE_ENTRY(s_bitmap_element, group->bitmaps, bitmap);
		if (bitmap_request_texture(image, 0.0f))
		{
			s_contrail_draw_input input;
			short count = source->point_count[slot] * 2;
			input.vertices.source = source;
			input.vertices.definition = definition;
			input.vertices.shader = &definition->shader;
			input.vertices.needs_normals = input.vertices.shader->angle_fade_mode != 0;
			input.vertices.slot = slot;
			input.tag = definition->bitmap_index;
			input.vertices.vertex_count = count;
			input.bitmap = bitmap;
			transparent_queue_add_geometry(sizeof(input), (long)contrail_set_draw_state, (long)contrail_fill_vertices, 0,
				_push_buffer_triangle_strip, _vertex_layout_textured_shape, sizeof(s_ribbon_vertex), count, &input,
				(point3f *)(g_contrail_points->data + (source->point_indices[slot] & 0xffff) * sizeof(s_contrail_point_datum) +
					offsetof(s_contrail_point_datum, position)));
		}
	}
}

// Queues ribbons of two or more points with a loaded texture. The mask has a bit for each mode (e_contrail_mode)
// that is to be drawn.
// @retail 0x42b20
void __stdcall contrails_queue_all_ribbons(dword mask)
{
	long index = data_datum_index(g_contrails, record_pool_get_next_used_index(g_contrails, 0));
	while (index != NONE)
	{
		s_contrail_datum *source = (s_contrail_datum *)(g_contrails->data + (index & 0xffff) * sizeof(s_contrail_datum));
		long tag = source->tag_index;
		s_contrail_definition *definition = (s_contrail_definition *)g_tag_instances[tag & 0xffff].bytes;
		for (short slot = 0; slot < k_contrail_ribbon_limit; slot++)
		{
			if ((mask & (1 << (byte)definition->mode)) && source->point_count[slot] >= 2)
				contrail_queue_ribbon(source, definition, slot);
		}
		index = data_datum_index(g_contrails,
			data_find_index(g_contrails, index == NONE ? 0 : (index & 0xffff) + 1));
	}
}
