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

#endif
