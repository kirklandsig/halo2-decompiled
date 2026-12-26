/* The colors and directions that a shader pass takes from the camera, the fog, the lights and the object being
   drawn. */

#ifndef SHADER_EXTERNAL_VECTOR_H
#define SHADER_EXTERNAL_VECTOR_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "object_drawing_state.h"

extern s_shader_input_context *g_shader_input_context;

struct s_default_color_view;

/* The selector is the vector's key in the shader input table. Missing object tints default to white.
   Without a context, the object's lighting vectors default to zero. Biped transparency needs a context. */
void __fastcall shader_external_vector_get(long selector, vector3f *out);

extern s_default_color_view *g_color_argb_black;

#endif
