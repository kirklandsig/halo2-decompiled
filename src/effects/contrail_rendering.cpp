// @flags /O2 /arch:SSE /Gr
// Draws the contrails, the trails that moving objects leave behind. Start at contrails_queue_all_ribbons at the end,
// which queues each ribbon with the transparent geometry. contrail_fill_vertices later turns the points of
// the contrail into a ribbon with two vertices per point.

#include "projection_storage.h"
#include "object_datum.h"

#include "bitmap_pixels.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include <math.h>
#include "vector_magnitudes.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include "contrail_rendering.h"
#include "curve_tables.h"
#include "contrail_points.h"
#include "object_queries.h"
#include "bitmap_tag_lookups.h"
#include "render_device.h"
#include "bitmap_sequences.h"
#include "vertex_inputs.h"
#include "value_limits.h"

#include "vector_products.h"
#include "normalize3d.h"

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

// Each point contributes one vertex on each edge of the triangle strip.
enum { k_contrail_vertices_per_point = 2 };

/* Its layout is _vertex_layout_textured_shape. */
struct s_ribbon_vertex
{
	point3f position;
	real u, v;
	dword color;
};

/* Packs the color like pack_color4f, with alpha in the high byte and no clamping.
   The four loads read alpha, red, green and blue in color4f order. The floating-point
   stack gives them back in reverse order after scaling. */
PRIVATE __forceinline dword ribbon_pixel(color4f const *color)
{
	long b, g, r, a;
	real scale = 255.0f; // A full channel becomes 255 in the packed pixel.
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

// Builds a ribbon's vertices and returns true when it finishes the ribbon.
// Writes two vertices per point, newest first. Ignores vertex_buffer_bytes.
// Returns false for an unknown ribbon mode, but the draw ignores the return value.
// The order of operations and the vector for the two texture values match the original's code.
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
	texture_scale.j += v; // From here on the v coordinate of the far edge.
	long index = source->point_indices[input->slot];
	s_contrail_point_datum *previous = NULL;
	while (index != NONE)
	{
		s_contrail_point_datum *point = (s_contrail_point_datum *)(g_contrail_points->data +
			(index & k_record_pool_index_mask) * sizeof(s_contrail_point_datum));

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
			s_object_definition *object_tag = (s_object_definition *)g_tag_instances[(object->definition_index) & k_tag_index_mask].bytes;
			s_contrail_attachment *attachments = (s_contrail_attachment *)object_tag->attachments.address;
			object_get_tint_color(object_index, attachments[source->attachment_index].tint_index, &tint);
			// The three tint coordinates multiply red, green and blue in order.
			// Writing out the three products changes the generated code.
			for (long channel = 0; channel < (long)NUMBEROF(tint.n); ++channel)
				(&color.red)[channel] *= tint.n[channel];
		}
		real half_width = width;
		half_width *= 0.5f;
		s_ribbon_vertex *far_vertex = &vertex[1];
		vertex[0].u = u;
		vertex[0].v = v;
		far_vertex->u = u;
		far_vertex->v = texture_scale.j;

		// The two vertices lie on either side of the trail point. near_edge and far_edge are their positions. Near and
		// far count across the ribbon, along v, not from the camera.
		// The direction of the ribbon comes from the segment to the newer point, except at the newest point, where
		// only the older neighbor exists.
		point3f near_edge, far_edge;
		vector3f normal;
		switch (definition->mode)
		{
		case _contrail_upright:
			far_edge.x = point->position.x;
			far_edge.y = point->position.y;
			far_edge.z = point->position.z - half_width;
			near_edge.x = point->position.x;
			near_edge.y = point->position.y;
			near_edge.z = point->position.z + half_width;
			if (input->needs_normals)
			{
				if (previous)
				{
					normal.i = previous->position.y - point->position.y;
					normal.j = point->position.x - previous->position.x;
				}
				else
				{
					s_contrail_point_datum *neighbor = (s_contrail_point_datum *)(g_contrail_points->data +
						(point->next_index & k_record_pool_index_mask) * sizeof(s_contrail_point_datum));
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
					s_contrail_point_datum *neighbor = (s_contrail_point_datum *)(g_contrail_points->data +
						(point->next_index & k_record_pool_index_mask) * sizeof(s_contrail_point_datum));
					side.i = point->position.y - neighbor->position.y;
					side.j = neighbor->position.x - point->position.x;
				}
				normalize2d_fast(&side);
				real offset_x = side.i * half_width;
				real offset_y = side.j * half_width;
				far_edge.x = point->position.x - offset_x;
				far_edge.y = point->position.y - offset_y;
				far_edge.z = point->position.z;
				near_edge.x = point->position.x + offset_x;
				near_edge.y = point->position.y + offset_y;
				near_edge.z = point->position.z;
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
					s_contrail_point_datum *neighbor = (s_contrail_point_datum *)(g_contrail_points->data +
						(point->next_index & k_record_pool_index_mask) * sizeof(s_contrail_point_datum));
					view.i = g_render_view_storage.camera.position.x - point->position.x;
					view.j = g_render_view_storage.camera.position.y - point->position.y;
					view.k = g_render_view_storage.camera.position.z - point->position.z;
					direction.i = neighbor->position.x - point->position.x;
					direction.j = neighbor->position.y - point->position.y;
					direction.k = neighbor->position.z - point->position.z;
				}
				cross3f(&view, &direction, &side);
				normalize3d(&side);
				far_edge.x = point->position.x - side.i * half_width;
				far_edge.y = point->position.y - side.j * half_width;
				far_edge.z = point->position.z - side.k * half_width;
				near_edge.x = point->position.x + side.i * half_width;
				near_edge.y = point->position.y + side.j * half_width;
				near_edge.z = point->position.z + side.k * half_width;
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
		vertex[0].position.x = near_edge.x;
		vertex[0].position.y = near_edge.y;
		vertex[0].position.z = near_edge.z;
		far_vertex->position.x = far_edge.x;
		far_vertex->position.y = far_edge.y;
		far_vertex->position.z = far_edge.z;
		// Both edges fade together as the viewing angle changes. The flags passed are the low byte of render_flags,
		// the first field of the definition.
		color.alpha *= contrail_point_get_angle_fade(&point->position, &normal, (byte const *)&definition->render_flags,
			input->shader->angle_fade_mode);
		color.alpha = PIN(color.alpha, 0.0f, 1.0f);
		far_vertex->color = vertex[0].color = ribbon_pixel(&color);
		vertex += k_contrail_vertices_per_point;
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
		vertex[input->vertex_count - k_contrail_vertices_per_point].color = faded;
	}
	return true;
}

/* The data of a contrail's item in the transparent queue */
struct s_contrail_draw_input
{
	s_ribbon_input vertices;
	long tag;  /* of the bitmap */
	long bitmap;  /* its index in the tag */
};

// Sets the texture and render states for a queued ribbon right before it is drawn. contrail_set_shader does nothing
// unless the shader's mode is 1.
// @retail 0x43720
void __stdcall contrail_set_draw_state(s_contrail_draw_input *input)
{
	// The shader interface takes the tag fields as bytes. The last argument holds flags, and none is set.
	contrail_set_shader(input->bitmap, (byte *)input->vertices.shader, input->tag, 0);
}

// Queues one ribbon of a contrail for sorted drawing. Each of the object's markers that the contrail follows has a
// ribbon of its own, up to four. The ribbon is left out while its texture is not loaded yet. A fade by angle needs
// a normal for each point.
// @retail 0x43740
void contrail_queue_ribbon(s_contrail_datum *source, s_contrail_definition *definition, short slot)
{
	if (definition->bitmap_index != NONE)
	{
		long tag = definition->bitmap_index;
		long bitmap = bitmap_tag_get_sequence_bitmap_index(definition->bitmap_index, source->frame_index, source->sequence_index);
		s_bitmap_tag *group = g_tag_instances[tag & k_tag_index_mask].bitmap;
		// The texture request uses the renderer's view of this bitmap element.
		s_bitmap_view *image = (s_bitmap_view *)&group->bitmaps[bitmap];
		if (bitmap_request_texture(image, 0.0f))
		{
			s_contrail_draw_input input;
			short count = source->point_count[slot] * k_contrail_vertices_per_point;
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
				&((s_contrail_point_datum *)(g_contrail_points->data +
					(source->point_indices[slot] & k_record_pool_index_mask) * sizeof(s_contrail_point_datum)))->position);
		}
	}
}

// Queues each ribbon that has at least two points and a loaded texture.
// Bit n of mask selects ribbons whose e_contrail_mode is n.
// @retail 0x42b20
void __stdcall contrails_queue_all_ribbons(dword mask)
{
	long index = data_datum_index(g_contrails, record_pool_get_next_used_index(g_contrails, 0));
	while (index != NONE)
	{
		s_contrail_datum *source = (s_contrail_datum *)(g_contrails->data +
			(index & k_record_pool_index_mask) * sizeof(s_contrail_datum));
		long tag = source->tag_index;
		s_contrail_definition *definition = (s_contrail_definition *)g_tag_instances[tag & k_tag_index_mask].bytes;
		for (short slot = 0; slot < k_contrail_ribbon_limit; slot++)
		{
			if ((mask & (1 << (byte)definition->mode)) && source->point_count[slot] >= 2)
				contrail_queue_ribbon(source, definition, slot);
		}
		index = data_datum_index(g_contrails,
			data_find_index(g_contrails, index == NONE ? 0 : (index & k_record_pool_index_mask) + 1));
	}
}
