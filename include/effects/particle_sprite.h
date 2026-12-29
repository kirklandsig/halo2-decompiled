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

/* Draws a particle as a quad at the world position, using the world velocity as direction. context must point
   to an s_draw_sprite_context. scale multiplies the size from the tag. color multiplies the tag's color and alpha.
   A fixed quad takes its shape and texture coordinates from the tag. Otherwise a sprite bitmap supplies the
   animation if the sequence
   in s_draw_sprite_context has at least one frame. Without such a sequence or a sprite bitmap, the quad shows
   the whole image. For an animated quad with the random sequence flag and a sprite bitmap, the particle's seed
   selects the sequence and stores it in the context. The bitmap then needs at least one sequence. */
void __stdcall particle_on_sprite_draw(
	s_particle_datum *particle, s_particle_input_cache *inputs, point3f const *position, vector3f const *velocity,
	real scale, color4f const *color, void *context);

#endif
