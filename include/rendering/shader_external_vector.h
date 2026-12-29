/* A shader pass can read colors and directions from the camera, fog, lights, the current object
   or a HUD widget. */

#ifndef SHADER_EXTERNAL_VECTOR_H
#define SHADER_EXTERNAL_VECTOR_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "object_drawing_state.h"

/* A color with its alpha first, read as a vector. */
struct s_default_color_view
{
	dword alpha_bits;
	vector3f vector;
};

/* shader_inputs_set_context selects the current shader inputs or clears the context with NULL.
   Objects, HUD widgets, particles and beams can supply inputs.
   The three color components of opaque black supply a zero vector for missing lighting. */
extern s_shader_input_context *g_shader_input_context;
extern s_default_color_view *g_color_argb_black;

/* Write three components for a key from e_shader_external_vector in src/rendering/shader_external_vector.cpp.
   Only keys 0, 3 through 6, 14 through 19 and 21 through 41 are handled. Missing tints default to white.
   Without a context, the object's lighting vectors default to zero. Key 40 requires a context.
   It finds the first biped from the object up through its parents and repeats its camouflage strength,
   clamped to 0 through 1. It repeats zero if there is no biped. */
void __fastcall shader_external_vector_get(long selector, vector3f *out);

#endif
