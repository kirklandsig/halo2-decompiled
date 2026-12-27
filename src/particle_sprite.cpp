// Draws one particle as a sprite: a quad with an animated bitmap.

#include "angles.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "particle_sprite.h"
#include "color_conversion.h"
#include "color_packing.h"
#include "shader_pass_parameters.h"
#include "effect_sprite_drawing.h"
#include "bitmap_sequences.h"
#include "particle_property_inputs.h"
#include "particle_records.h"
#include "particle_tag_views.h"

// @flags /O2 /arch:SSE /Gr

/* Whether a sprite is turned over */
enum
{
	k_sprite_flips_horizontally_flag = 1,
	k_sprite_flips_vertically_flag = 2,
};

// Returns the flips enabled by the tag and selected by the low bits of the two seeds.
PRIVATE inline long sprite_flip(s_particle_tag_view const *definition, s_particle_datum const *particle)
{
	long flip = (definition->flags & k_particle_flips_horizontally_flag) && (particle->horizontal_flip_seed & 1) ?
		k_sprite_flips_horizontally_flag : 0;
	if ((definition->flags & k_particle_flips_vertically_flag) && (particle->sequence_seed & 1))
		flip |= k_sprite_flips_vertically_flag;
	else
		flip &= ~k_sprite_flips_vertically_flag;
	return flip;
}

// These two spans give the size of a frame in the bitmap.
PRIVATE inline real box2f_width(box2f const *bounds)
{
	return bounds->x1 - bounds->x0;
}

PRIVATE inline real box2f_height(box2f const *bounds)
{
	return bounds->y1 - bounds->y0;
}

// Blends the values of two consecutive frames by the fraction t.
PRIVATE inline real interpolate_linear(real a, real b, real t)
{
	return (1.0f - t) * a + b * t;
}

// Writes the texture coordinates (UV) as a corner and two side lengths.
// A flipped side starts at its far end and has a negative size.
PRIVATE inline void particle_sprite_encode_uv(box2f const *bounds, long flip, real *out)
{
	real height = (flip & k_sprite_flips_vertically_flag) ? bounds->y0 - bounds->y1 : bounds->y1 - bounds->y0;
	real width = (flip & k_sprite_flips_horizontally_flag) ? bounds->x0 - bounds->x1 : bounds->x1 - bounds->x0;
	real y = (flip & k_sprite_flips_vertically_flag) ? bounds->y1 : bounds->y0;
	real x = (flip & k_sprite_flips_horizontally_flag) ? bounds->x1 : bounds->x0;
	out[0] = x;
	out[1] = y;
	out[2] = width;
	out[3] = height;
}

// The draw callback takes an untyped context shared by the sprites at one location.
#define SPRITE_CONTEXT ((s_draw_sprite_context *)context)

// Works out the color, size, angle and animation frame of a particle and submits its quad. The proportions
// and pivot follow the animation. Only the shorter axis of the next frame changes the aspect ratio
// during blending. For a square next frame the code adjusts the horizontal axis.
// @retail 0x224550
void __stdcall particle_on_sprite_draw(s_particle_datum *particle, s_particle_input_cache *inputs,
	point3f const *position, vector3f const *velocity, real scale, color4f const *color, void *context)
{
	real blend = 0.0f;
	s_particle_tag_view const *definition = SPRITE_CONTEXT->definition;
	inputs->particle_inputs_ensure(definition->input_mask & k_particle_inputs_of_particle);
	real angle = particle_evaluate_scalar_property(&definition->angle, inputs->values) * k_radians_per_turn;
	// The color: that of the tag, of the particle and of the emitter
	color4f tint;
	particle_evaluate_color_property(&definition->color, inputs->values, &tint.rgb);
	tint.alpha = particle_evaluate_scalar_property(&definition->alpha, inputs->values) * color->alpha;
	if (definition->flags & k_particle_color_mask)
	{
		// The color is doubled, so that a middle gray changes almost nothing.
		color3f particle_color;
		unpack_color3f(particle->color, &particle_color);
		tint.red = particle_color.red * tint.red * 2.0f;
		tint.green = particle_color.green * tint.green * 2.0f;
		tint.blue = particle_color.blue * tint.blue * 2.0f;
	}
	tint.red = color->red * tint.red;
	tint.green = color->green * tint.green;
	tint.blue = color->blue * tint.blue;

	// Clamp all four components before packing. Alpha comes first in color4f. A while loop, to match the original's code.
	real *components = &tint.alpha;
	long channel = 0;
	while (channel < (long)(sizeof(tint) / sizeof(real)))
	{
		if (components[channel] < 0.0f)
			components[channel] = 0.0f;
		else if (components[channel] > 1.0f)
			components[channel] = 1.0f;
		++channel;
	}
	dword packed_color = pack_color4f(&tint);

	// A fixed quad uses the same texture coordinates for both frames. Otherwise the bitmap supplies them.
	u_sprite_rectangle quad;
	u_sprite_rectangle uv_a, uv_b;
	if (definition->flags & k_particle_fixed_quad_flag)
	{
		uv_a.bounds = definition->texture_bounds;
		quad = definition->quad;
		particle_sprite_encode_uv(&uv_a.bounds, sprite_flip(definition, particle), uv_a.corner_and_size);
		uv_b = uv_a;
	}
	else
	{
		s_bitmap_tag const *bitmap = SPRITE_CONTEXT->bitmap;
		uv_a.bounds.x0 = 0.0f;
		uv_a.bounds.x1 = 1.0f;
		uv_a.bounds.y0 = 0.0f;
		uv_a.bounds.y1 = 1.0f;
		box2f bounds_b;
		bounds_b.x0 = 0.0f;
		bounds_b.x1 = 1.0f;
		bounds_b.y0 = 0.0f;
		bounds_b.y1 = 1.0f;
		point2f pivot = { 0.5f, 0.5f };
		if (bitmap && bitmap->kind == _bitmap_kind_sprites)
		{
			// The render pass selects the initial sequence. A random sequence uses the same seed as the vertical flip.
			if (definition->flags & k_particle_random_sequence_flag)
			{
				long count = definition->sequence_count < 1 ? 1 : definition->sequence_count;
				long index = particle->sequence_seed % count + definition->first_sequence;
				if (index < 0)
					index = 0;
				else if (index > bitmap->sequence_count - 1)
					index = bitmap->sequence_count - 1;
				SPRITE_CONTEXT->sequence = &bitmap->sequences[index];
			}
			if (SPRITE_CONTEXT->sequence)
			{
				// A looping sequence includes the interval from its last frame back to its first.
				long intervals = SPRITE_CONTEXT->sequence->sprite_count;
				if (definition->flags & k_particle_stops_at_last_frame_flag)
					intervals--;
				if (SPRITE_CONTEXT->sequence->sprite_count > 0)
				{
					real frame = particle_evaluate_scalar_property(&definition->frame, inputs->values) * (real)intervals;
					long index = real_floored_to_long(frame);
					s_bitmap_sprite const *first = &SPRITE_CONTEXT->sequence->sprites[index % SPRITE_CONTEXT->sequence->sprite_count];
					s_bitmap_sprite const *next = &SPRITE_CONTEXT->sequence->sprites[(index + 1) % SPRITE_CONTEXT->sequence->sprite_count];
					if (!(definition->flags & k_particle_without_frame_blend_flag))
						blend = frame - (real)index;
					uv_a.bounds = first->bounds;
					bounds_b = next->bounds;
					pivot.x = interpolate_linear(first->pivot.x, next->pivot.x, blend);
					pivot.y = interpolate_linear(first->pivot.y, next->pivot.y, blend);
				}
			}
		}

		// Start with the current frame's longer side at 1. Blend only the next frame's shorter axis.
		real inv_ax = 1.0f / box2f_width(&uv_a.bounds), inv_ay = 1.0f / box2f_height(&uv_a.bounds);
		real inv_bx = 1.0f / box2f_width(&bounds_b), inv_by = 1.0f / box2f_height(&bounds_b);
		real aspect_x = 1.0f, aspect_y = 1.0f;
		long flip = sprite_flip(definition, particle);
		if (box2f_width(&uv_a.bounds) > box2f_height(&uv_a.bounds))
			aspect_y = box2f_height(&uv_a.bounds) * inv_ax;
		else
			aspect_x = box2f_width(&uv_a.bounds) * inv_ay;
		if (box2f_width(&bounds_b) > box2f_height(&bounds_b))
			aspect_y = interpolate_linear(aspect_y, box2f_height(&bounds_b) * inv_bx, blend);
		else
			aspect_x = interpolate_linear(aspect_x, box2f_width(&bounds_b) * inv_by, blend);

		// Convert the pivot to quad coordinates before placing it at the particle.
		// Encoding the texture coordinates overwrites uv_a.bounds with its corner and size.
		real inv_x = interpolate_linear(inv_ax, inv_bx, blend);
		real inv_y = interpolate_linear(inv_ay, inv_by, blend);
		real width = SPRITE_CONTEXT->aspect_ratio * aspect_x;
		particle_sprite_encode_uv(&uv_a.bounds, flip, uv_a.corner_and_size);
		particle_sprite_encode_uv(&bounds_b, flip, uv_b.corner_and_size);
		real x = inv_x * pivot.x * 2.0f - 1.0f, y = inv_y * pivot.y * 2.0f - 1.0f;
		real x0 = (-1.0f - x) * width, y0 = (-1.0f - y) * aspect_y;
		real x1 = (1.0f - x) * width, y1 = (1.0f - y) * aspect_y;
		quad.corner_and_size[0] = x0;
		quad.corner_and_size[1] = y0;
		quad.corner_and_size[2] = x1 - x0;
		quad.corner_and_size[3] = y1 - y0;
	}
	if (definition->flags & k_particle_quarter_turn_flag)
		angle += k_half_pi;
	effect_sprite_draw_quad(position, velocity, particle_evaluate_scalar_property(&definition->size, inputs->values) * scale,
		angle, packed_color, blend, uv_a.corner_and_size, uv_b.corner_and_size, quad.corner_and_size);
}

#undef SPRITE_CONTEXT
