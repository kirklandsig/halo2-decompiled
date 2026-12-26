/* The inputs, constants and vertex layouts of the vertex programs, by number. Code that supplies vertex data
   uses the type of an input to find the register to fill. */

#ifndef VERTEX_INPUTS_H
#define VERTEX_INPUTS_H

#include "base_definitions.h"

/* The attributes of vertices that the code sends one by one */
enum
{
	k_vertex_attribute_position = 0,
	k_vertex_attribute_texture_coordinates = 3,
	k_vertex_attribute_opacity = 8,
	k_vertex_attribute_color = 9,
	k_vertex_attribute_decal_color = 10,
	k_vertex_attribute_decal_second_color = 11,  /* black */
};

/* The registers of the vertex programs where the constants of each subject start. The registers from
   _vertex_constant_screen_transform on have other uses in other vertex programs. */
enum e_vertex_constant
{
	_vertex_constant_view = -96,  /* render_view_set_constants: 12 rows, the projection first */
	_vertex_constant_fog = -81,
	_vertex_constant_of_shader_pass = -78,  /* what a shader pass sets, first the texture transforms of the four stages */
	_vertex_constant_weather_offsets = -75,  /* one row for each of the three layers */
	_vertex_constant_light = -65,  /* s_light_projection_constants */
	_vertex_constant_shadow_map = -56,
	_vertex_constant_nodes = -46,  /* three rows for each node of a model */
	_vertex_constant_placement_fade = -43,
	_vertex_constant_compression = 74,
	_vertex_constant_shape_transform = 78,  /* three rows, from the space of the vertices to the world */
	_vertex_constant_screen_transform = 81,  /* five rows, from pixels to the view */
	_vertex_constant_interface_quad = 86,
};

/* A layout is a row of g_vertex_stream_descriptor_table: its number and pairs of an attribute and a format
   (e_vertex_element_format) */
enum
{
	k_vertex_layout_element_limit = 10,
	k_vertex_layout_skips_bytes = -2,  /* in place of an attribute; the second value is their number */
};

/* The formats in a layout. The number at the end tells how many values there are. */
enum e_vertex_element_format
{
	_vertex_element_real_1 = 0,
	_vertex_element_real_2 = 1,
	_vertex_element_real_3 = 2,
	_vertex_element_real_4 = 3,
	_vertex_element_byte_1 = 4,  /* unsigned bytes */
	_vertex_element_byte_2 = 5,
	_vertex_element_byte_3 = 6,
	_vertex_element_byte_4 = 7,
	_vertex_element_short_1 = 8,  /* 16-bit integers */
	_vertex_element_short_2 = 9,
	_vertex_element_short_3 = 10,
	_vertex_element_short_4 = 11,
	_vertex_element_fraction_1 = 12,  /* 16-bit values for -1 to 1 */
	_vertex_element_fraction_2 = 13,
	_vertex_element_fraction_3 = 14,
	_vertex_element_fraction_4 = 15,
	_vertex_element_packed_vector = 16,  /* 11, 11 and 10 bits */
	_vertex_element_color = 17,  /* four bytes */
};

/* The layouts of g_vertex_stream_descriptor_table (src/render_device.cpp) that the code uses by number */
enum e_vertex_layout
{
	_vertex_layout_position = 1,
	_vertex_layout_packed_position = 2,
	_vertex_layout_position_and_node = 3,
	_vertex_layout_packed_position_and_node = 4,
	_vertex_layout_texture_coordinates = 24,  /* two numbers, as for the next one */
	_vertex_layout_lightmap_coordinates = 30,
	_vertex_layout_packed_lightmap_coordinates = 31,  /* two 16-bit values for -1 to 1 */
	_vertex_layout_screen_quad = 36,  /* position, texture coordinates, both as two numbers, and color */
	_vertex_layout_sprite = 39,
	_vertex_layout_textured_shape = 40,  /* position, texture coordinates as two numbers, and color */
	_vertex_layout_effect_sprite = 43,  /* the quad of a particle or a beam (effect_sprite_draw_quad) */
	_vertex_layout_decal = 45,  /* position and the packed texture coordinates and luminance */
	_vertex_layout_color = 46,  /* a color in four bytes, as the lightmap has one for each vertex */
	_vertex_layout_packed_color = 47,  /* three bytes */
	_vertex_layout_packed_normal = 48,  /* 11, 11 and 10 bits */
	_vertex_layout_packed_light_transfer = 57,  /* five 16-bit values: a block number and four weights */
};

enum e_vertex_input_type
{
	_vertex_input_type_texture_coordinates = 3,
	_vertex_input_type_normal = 4,
	_vertex_input_type_tangent = 5,
	_vertex_input_type_binormal = 6,
	_vertex_input_type_color = 14,  /* of a particle model */
};

/* Returns the register of the first input of the given type, or NONE. The declaration holds the number of
   inputs at +4 and a pointer to their types, a word each, at +8. */
static __inline long vertex_input_index(byte const *declaration, short type)
{
	long result = NONE;
	for (long i = 0; i < *(long const *)(declaration + 4); ++i)
	{
		if ((*(short const *const *)(declaration + 8))[i] == type)
		{
			result = i;
			break;
		}
	}
	return result;
}

#endif
