/* Draws one particle as a sprite: a quad with an animated bitmap. */

#ifndef PARTICLE_SPRITE_H
#define PARTICLE_SPRITE_H

#include "base_definitions.h"

struct s_particle_datum;
struct s_particle_tag_view;
struct s_bitmap_tag;
struct s_bitmap_sequence;
struct s_particle_input_cache;
union point3f;
struct color4f;

/* What particle_on_sprite_draw gets for each particle of a location */
struct s_draw_sprite_context
{
	s_particle_tag_view const *definition;
	s_bitmap_tag const *bitmap;  /* or null */
	s_bitmap_sequence const *sequence;  /* or null */
	real aspect_ratio;  /* of the bitmap */
};

/* Works out the color, size, angle and animation frame of a particle and submits its quad. */
void __stdcall particle_on_sprite_draw(
	s_particle_datum const *particle, s_particle_input_cache *inputs, point3f *position, point3f *direction,
	real scale, color4f const *color, s_draw_sprite_context *context);

#endif
