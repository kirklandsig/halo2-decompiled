/* SHADER_EXTERNAL_VECTOR.H: the view whose vectors 0x33980 copies out and 0x336f0 reads as two colours */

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
