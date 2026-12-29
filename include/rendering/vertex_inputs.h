/* The inputs, constants and vertex layouts of the vertex programs, by number. Code that supplies vertex data
   uses the type of an input to find the register to fill. */

#ifndef VERTEX_INPUTS_H
#define VERTEX_INPUTS_H

#include "base_definitions.h"
#include "shader_pass_records.h"

/* Register numbers for vertices sent one at a time. */
enum
{
	k_vertex_attribute_position = 0,
	k_vertex_attribute_texture_coordinates = 3,
	k_vertex_attribute_opacity = 8,
	k_vertex_attribute_color = 9,
	k_vertex_attribute_decal_color = 10,
	k_vertex_attribute_decal_second_color = 11,  /* black */
};

/* Register numbers for individual vertex constants and the starts of blocks of constants.
   The device numbers its 192 constant registers from -96 to 95. Different programs reuse registers.
   For example, the weather offsets occupy three of the shader pass's eight texture transform rows. */
enum e_vertex_constant
{
	_vertex_constant_view = -96,  /* 12 rows from render_view_set_constants, projection first */
	_vertex_constant_fog = -81,  /* fourth of the six fog rows from -84, updated by fog_set_vertex_constants */
	_vertex_constant_of_shader_pass = -78,  /* starts with the four stages' texture transforms */
	_vertex_constant_weather_offsets = -75,  /* one row for each of the three layers */
	_vertex_constant_light = -65,  /* s_light_projection_constants */
	_vertex_constant_shadow_map = -56,  /* nine rows, see k_shadow_row_depth in render_pass_states.h */
	_vertex_constant_nodes = -46,  /* three rows for each node of a model */
	_vertex_constant_placement_fade = -43,  /* one row, the scale and the bias of the fade with distance */
	/* three rows: the scale of packed positions, their center, then both for texture coordinates */
	_vertex_constant_compression = 74,
	_vertex_constant_shape_transform = 78,  /* three rows, from the space of the vertices to the world */
	_vertex_constant_screen_transform = 81,  /* five rows, from pixels to the view */
	_vertex_constant_interface_quad = 86,  /* six rows, among them weights and coordinates for each bitmap */
};

/* Each row of g_vertex_stream_descriptor_table starts with its layout number.
   Pairs of input type (e_vertex_input_type, not a k_vertex_attribute register) and format follow
   in vertex order. An input type of -1 ends the list. */
enum
{
	k_vertex_layout_element_limit = 10,
	k_vertex_layout_skips_bytes = -2,  /* the format byte gives the number of bytes to skip */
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

/* The layouts of g_vertex_stream_descriptor_table (src/rendering/render_device.cpp) that the code uses by number */
enum e_vertex_layout
{
	_vertex_layout_position = 1,
	_vertex_layout_packed_position = 2,
	_vertex_layout_position_and_node = 3,
	_vertex_layout_packed_position_and_node = 4,
	_vertex_layout_texture_coordinates = 24,  /* two reals for _vertex_input_type_texture_coordinates */
	_vertex_layout_lightmap_coordinates = 30,  /* two reals for _vertex_input_type_lightmap_coordinates */
	_vertex_layout_packed_lightmap_coordinates = 31,  /* the same as two 16-bit values for -1 to 1 */
	_vertex_layout_screen_quad = 36,  /* position, texture coordinates, both as two numbers, and color */
	_vertex_layout_sprite = 39,  /* screen sprite with a 3D position, packed texture coordinates and color */
	_vertex_layout_textured_shape = 40,  /* position, texture coordinates as two numbers, and color */
	_vertex_layout_effect_sprite = 43,  /* the quad of a particle or a beam (effect_sprite_draw_quad) */
	_vertex_layout_decal = 45,  /* position and the packed texture coordinates and luminance */
	_vertex_layout_color = 46,  /* a color in four bytes, as the lightmap has one for each vertex */
	_vertex_layout_packed_color = 47,  /* three bytes */
	_vertex_layout_packed_normal = 48,  /* 11, 11 and 10 bits */
	_vertex_layout_packed_light_transfer = 57,  /* a 16-bit block number and four 16-bit weights */
};

/* What an input of a vertex program is for. The type identifies an attribute in a vertex layout. A program lists
   its types in register order, so the place in that list gives the register. The layout table has more types than
   the code names. */
enum e_vertex_input_type
{
	_vertex_input_type_position = 0,
	_vertex_input_type_texture_coordinates = 3,
	_vertex_input_type_normal = 4,
	_vertex_input_type_tangent = 5,
	_vertex_input_type_binormal = 6,
	_vertex_input_type_lightmap_coordinates = 9,
	_vertex_input_type_color = 14,  /* of a particle model */
	k_vertex_input_type_count = 21,
};

/* Returns the first register for this input type in the shader entry, or NONE if absent. declaration is the
   s_vertex_shader_entry of a vertex program. The count and the types are read as signed numbers to match the original's
   code. */
static __inline long vertex_input_index(byte const *declaration, short type)
{
	long result = NONE;
	for (long i = 0; i < (long)((s_vertex_shader_entry const *)declaration)->input_count; ++i)
	{
		if (((short const *)((s_vertex_shader_entry const *)declaration)->inputs)[i] == type)
		{
			result = i;
			break;
		}
	}
	return result;
}

#endif
