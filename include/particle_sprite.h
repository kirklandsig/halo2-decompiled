/* Draw a particle as a quad with an animated bitmap. */

#ifndef PARTICLE_SPRITE_H
#define PARTICLE_SPRITE_H

#include "base_definitions.h"

struct s_particle_datum;
struct s_particle_tag_view;
struct s_bitmap_tag;
struct s_bitmap_sequence;
struct s_particle_input_cache;
union point3f;
union vector3f;
struct color4f;

/* The sprite pass supplies the bitmap and starting sequence for a location. */
struct s_draw_sprite_context
{
	s_particle_tag_view const *definition;
	s_bitmap_tag const *bitmap;  /* or null */
	s_bitmap_sequence const *sequence;  /* or null */
	real aspect_ratio;  /* First image width divided by height, or 1 without a bitmap. */
};

/* Draw a quad at the world position, using the world velocity as direction. A fixed quad takes
   its shape and texture coordinates from the tag. Otherwise a random sequence replaces
   the sequence in s_draw_sprite_context before sampling the animation and requires a sprite bitmap with a sequence. */
void __stdcall particle_on_sprite_draw(
	s_particle_datum *particle, s_particle_input_cache *inputs, point3f const *position, vector3f const *velocity,
	real scale, color4f const *color, void *context);

#endif
