/* Draws one particle as a sprite: a quad with an animated bitmap. */

#ifndef PARTICLE_SPRITE_H
#define PARTICLE_SPRITE_H

#include "base_definitions.h"

struct s_draw_sprite_seed;
struct s_particle_input_cache;
union point3f;
struct color4f;
struct s_draw_sprite_context;

/* Works out the color, size, angle and animation frame of a particle and submits its quad. */
void __stdcall particle_on_sprite_draw(
	s_draw_sprite_seed const *seed, s_particle_input_cache *values, point3f *position, point3f *direction,
	real scale, color4f const *color, s_draw_sprite_context *context);

#endif
