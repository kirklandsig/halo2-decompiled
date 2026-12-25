/* The shader input context supplies the current object's light colors and directions.
   The brightness input in shader_input_get_scalar combines the ambient and primary colors. */

#ifndef SHADER_EXTERNAL_VECTOR_H
#define SHADER_EXTERNAL_VECTOR_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_shader_external_vectors
{
	byte unknown00[0x10];
	vector3f ambient_color;
	byte unknown1c[0x14];
	vector3f primary_color;
	vector3f primary_direction;
	vector3f secondary_color;
	vector3f secondary_direction;
};

extern s_shader_external_vectors *g_shader_input_context;

struct s_default_color_view;

/* The selector is the vector's key in the shader input table. Missing object tints default to white.
   Without a context, the object's lighting vectors default to zero. Biped transparency needs a context. */
void __fastcall shader_external_vector_get(long selector, vector3f *out);

extern s_default_color_view *g_color_argb_black;

#endif
