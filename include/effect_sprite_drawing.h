/* Drawing the sprites of particles and beams. */

#ifndef EFFECT_SPRITE_DRAWING_H
#define EFFECT_SPRITE_DRAWING_H

#include "base_definitions.h"
#include "real_math_types.h"

struct transform4x3f;

extern byte g_effect_sprite_constants_stale;
extern byte g_particle_sprite_pass_active;

/* Refreshes the sprite vertex shader constants when marked stale. */
void __fastcall effect_sprite_upload_shader_constants(void);

/* Sets the vertex inputs that the attributes of sprites and beams go to. */
void __fastcall effect_sprite_set_attribute_slots(void);

/* Sets up a sprite pass for a particle, particle model or shader tag and returns true if it loads
   the requested vertex shader variant. The matrix places the sprites. A missing or incomplete
   vertex shader returns false and leaves the sprite pass marked active. */
bool __fastcall particle_sprite_bind_shader_pass(
	long tag, transform4x3f const *matrix, long variant, long stage, long pass);

/* Draws four corners with shared attributes and a blend between two texture frames.
   Each bounds array holds four reals in order, the corner's x and y, then width and height.
   A negative texture width or height flips that axis.
   Skips the quad if drawing is disabled or the push buffer has no room. */
void __fastcall effect_sprite_draw_quad(
	point3f const *position, vector3f const *direction, real size, real angle, dword color, real frame_blend,
	real *primary_texture_bounds, real *secondary_texture_bounds, real *quad_bounds);

#endif
