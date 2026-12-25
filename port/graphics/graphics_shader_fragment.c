/* port/graphics/graphics_shader_fragment.c: the fragment shader of the backend's pixel stage, put together from
   its parts: the triangle's depth and its early test, the colours and coordinates (graphics_shader_weigh.c), the
   texture reads (graphics_shader_texture.c), the combiners, the tests and the blend (graphics_shader_combine.c).

   A shader is made for a shape (struct port_shader_key): the pixel program's texture modes, combiner words and
   final combiner, the alpha test's compare function, the depth mode, the blend. What is no part of the shape comes
   from the draw's uniform block, so the game's materials share shaders: the constants, the fog colour, each
   texture's size, filters, address modes and border colour, the alpha reference, the clip planes, the blend colour.

   The arithmetic is graphics_pixel.c's, step for step and in single precision, each step kept apart
   (NoContraction), so the backend draws what the software path draws; HALO2_PORT_GRAPHICS_CHECK compares the two.
   A register of the pixel program is four scalars. Texels are fetched whole, and filtered, addressed and given the
   border colour here. A cube map is six flat layers, its face chosen by graphics_lod.h's steps. The triangle's
   edges are weighed in pairs of 32-bit integers, which every card has. Where the card reads its target in the order
   the pixels are drawn, a shape that blends reads the target's pixel and blends itself.

   Words follow the public SPIR-V specification (version 1.0, the Shader capability, the GLSL450 instructions). */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_shader_internal.h"

/* ---- the fragment shader ---- */

/* a number of the uniform buffer that the draw's key settles
   (struct port_shader_key's fixed): 1 and its value, else 0. The same
   numbers as vulkan/draw_sets.h's port_vk_pixel_uniforms writes, but that an
   address mode that is none of wrap, mirror and border reads as 3 (every
   such mode clamps) */
static int port_uniform_fixed(struct port_shader_key const *key, int index, int part, float *value)
{
	DWORD fixed;
	if (index >= PORT_U_TEXEL && index < PORT_U_TEXEL + 3 * PORT_TEXTURE_STAGES)
	{
		int row = (index - PORT_U_TEXEL) % 3;
		static DWORD const flags[4] = { PORT_FIXED_MAG_LINEAR, PORT_FIXED_MIN_LINEAR, PORT_FIXED_TEXELS, PORT_FIXED_BYTES };
		fixed = key->fixed[(index - PORT_U_TEXEL) / 3];
		if (!(fixed & PORT_FIXED_SET) || row == 2 || (row == 0 && part < 2))
			return 0;
		*value = row ? ((fixed & flags[part]) ? 1.0f : 0.0f) :
			(float)((fixed >> (part == 2 ? PORT_FIXED_ADDRESS_U : PORT_FIXED_ADDRESS_V)) & 15);
		return 1;
	}
	if (index >= PORT_U_LOD && index < PORT_U_LOD + 2 * PORT_TEXTURE_STAGES)
	{
		int number = 4 * ((index - PORT_U_LOD) % 2) + part;
		fixed = key->fixed[(index - PORT_U_LOD) / 2];
		if (!(fixed & PORT_FIXED_SET) || (fixed & PORT_FIXED_LEVELS_OPEN))
			return 0;
		*value = 0.0f;
		switch (number)
		{
		case 2: return (fixed & PORT_FIXED_NO_BIAS) != 0;
		case 3: case 4: return (fixed & PORT_FIXED_ONE_LEVEL) != 0;
		case 5: *value = (fixed & PORT_FIXED_MIP_READS) ? 1.0f : 0.0f; return 1;
		case 6: *value = (fixed & PORT_FIXED_HELD) ? 1.0f : 0.0f; return 1;
		case 7: *value = (fixed & PORT_FIXED_MIP_LINEAR) ? 1.0f : 0.0f; return 1;
		default: return 0;
		}
	}
	if (index == PORT_U_ADDRESS_W && (key->fixed[part] & PORT_FIXED_SET))
	{
		*value = (float)((key->fixed[part] >> PORT_FIXED_ADDRESS_W) & 15);
		return 1;
	}
	return 0;
}

uint32_t port_uniform(struct port_fragment *f, int index, int part)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer, vector;
	float value;
	if (port_uniform_fixed(f->key, index, part, &value))
		return port_const_f(s, value);
	pointer = port_new_id(s);
	PORT_OP(s, &s->code, OP_ACCESS, s->p_uniform_vec4, pointer, f->uniform, port_const_index(s, 0),
		port_const_index(s, index));
	vector = port_load(s, s->t_vec4, pointer);
	return port_extract(s, vector, part);
}

/* a uniform vector whole */
uint32_t port_uniform_vector(struct port_fragment *f, int index)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer = port_new_id(s);
	PORT_OP(s, &s->code, OP_ACCESS, s->p_uniform_vec4, pointer, f->uniform, port_const_index(s, 0),
		port_const_index(s, index));
	return port_load(s, s->t_vec4, pointer);
}

/* ---- the depth word and the early depth test ---- */

/* the kind of the host device's depth buffer (graphics_shader.h): 1 a
   floating-point one, which holds a word as a fraction of 2 to the 24 */
static int port_shader_float_depth;

void port_shader_depth_float(int on)
{
	port_shader_float_depth = on != 0;
}

/* the pixel's depth word's 24 bits as graphics_raster.c takes them, as a
   float (a whole number from 0 to the largest, 16777215). On w (key->depth
   2): one over w from the triangle's depth plane at the pixel's column and
   row (the place less a half), summed as the software rasteriser sums it
   (port_triangle_depth_plane; each step kept as it is written, never joined
   into one: the NoContraction decoration), then w itself, the pixel left out
   beyond the depth clip planes, and the depth offset added where one is on;
   0 at or below 0, the largest at or past it, else w plus a half, then its
   whole part. On z (key->depth 1) from the triangle's plane
   (port_triangle_z_plane: the window z, with the depth offset where it is
   on; input 22, the place less a half from the planes' 7 and 8), at the
   pixel's column and row, summed as the software rasteriser sums it, then
   held at 0 and the largest and made the 24 bits as on w; no clip planes
   (the light passes' cut at the depth range was made on the triangles,
   graphics_target_draw.c). These are the shader's first steps (the depth needs no
   colour), so that the early depth test can come before the colours. *block:
   the label of the block the code goes on in (after the clip planes' test on
   w) */
static uint32_t port_shader_depth_word(struct port_fragment *f, uint32_t loaded[PORT_FRAGMENT_INPUTS][4],
	uint32_t frag_coord, uint32_t *block)
{
	struct port_spirv *s = &f->s;
	uint32_t zero = port_const_f(s, 0.0f), whole;
	uint32_t place = port_load(s, s->t_vec4, frag_coord);
	uint32_t column = port_sub(s, port_extract(s, place, 0), port_const_f(s, 0.5f));
	uint32_t row = port_sub(s, port_extract(s, place, 1), port_const_f(s, 0.5f));
	if (f->key->depth == 2)
	{
		uint32_t across = port_mul(s, loaded[7][1], port_sub(s, column, loaded[7][3]));
		uint32_t down = port_mul(s, loaded[7][2], port_sub(s, row, loaded[8][0]));
		uint32_t over = port_add(s, port_add(s, loaded[7][0], across), down);
		/* (exact: the depth word hangs on it, and the levels of detail go on
		   from it) */
		uint32_t w = port_select(s, port_relation(s, OP_FGREATER, over, zero), f->w = port_inverse(s, over), zero);
		uint32_t inside = port_binary(s, OP_AND, s->t_bool,
			port_relation(s, OP_FGREATEREQUAL, w, port_uniform(f, PORT_U_TESTS, 1)),
			port_relation(s, OP_FLESSEQUAL, w, port_uniform(f, PORT_U_TESTS, 2)));
		uint32_t outside = port_new_id(s);
		PORT_OP(s, &s->code, OP_NOT, s->t_bool, outside, inside);
		*block = port_discard_if(s, outside);
		/* the depth offset on w (graphics_pixel.c: what is laid on a
		   surface), added to the pixel's w as the software rasteriser adds
		   it; 0 without one, and w plus 0 is w */
		w = port_add(s, w, port_uniform(f, PORT_U_TESTS, 3));
		whole = port_glsl1(s, GLSL_FLOOR, port_add(s, w, port_const_f(s, 0.5f)));
		whole = port_select(s, port_relation(s, OP_FGREATEREQUAL, w, port_const_f(s, 16777215.0f)),
			port_const_f(s, 16777215.0f),
			whole);
		whole = port_select(s, port_relation(s, OP_FLESSEQUAL, w, zero), zero, whole);
	}
	else
	{
		uint32_t across = port_mul(s, loaded[22][1], port_sub(s, column, loaded[7][3]));
		uint32_t down = port_mul(s, loaded[22][2], port_sub(s, row, loaded[8][0]));
		uint32_t d = port_add(s, port_add(s, loaded[22][0], across), down);
		whole = port_glsl1(s, GLSL_FLOOR, port_add(s, d, port_const_f(s, 0.5f)));
		whole = port_select(s, port_relation(s, OP_FGREATEREQUAL, d, port_const_f(s, 16777215.0f)),
			port_const_f(s, 16777215.0f), whole);
		whole = port_select(s, port_relation(s, OP_FLESSEQUAL, d, zero), zero, whole);
	}
	return whole;
}

/* the stipple pattern (key->stipple; the rule is in README.md: a pixel of the
   target at a column and a row has the word row modulo 32 of the pattern and in
   it the bit of column modulo 32, the highest bit the first column's; a pixel
   whose bit is 0 is not drawn). It is out before the depth and the stencil
   tests, so it writes nothing and counts for nothing: the shader leaves it out
   before its first other step, and as it can leave pixels out, the host device
   writes no depth and counts no sample before it. The rows come with each
   word's bits turned round, so a column's bit is its number. Returns the label
   of the block the code goes on in */
uint32_t port_shader_stipple(struct port_fragment *f, uint32_t frag_coord)
{
	struct port_spirv *s = &f->s;
	uint32_t place = port_load(s, s->t_vec4, frag_coord), half = port_const_f(s, 0.5f), low = port_const_index(s, 31);
	uint32_t column = port_binary_int(s, OP_BITWISE_AND,
		port_to_whole_small(s, port_sub(s, port_extract(s, place, 0), half)), low);
	uint32_t row = port_binary_int(s, OP_BITWISE_AND,
		port_to_whole_small(s, port_sub(s, port_extract(s, place, 1), half)), low);
	uint32_t pointer = port_new_id(s), word;
	PORT_OP(s, &s->code, OP_ACCESS, f->p_uniform_int, pointer, f->uniform, port_const_index(s, 1),
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, row, port_const_index(s, 2)),
		port_binary_int(s, OP_BITWISE_AND, row, port_const_index(s, 3)));
	word = port_load(s, s->t_int, pointer);
	return port_discard_if(s, port_binary(s, OP_IEQUAL, s->t_bool, port_binary_int(s, OP_BITWISE_AND,
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, word, column), port_const_index(s, 1)), port_const_index(s, 0)));
}

/* the early depth test (key->depth_read). The depth buffer's stored word at the pixel, read in the
   order the pixels are drawn (the input attachment of the depth part, binding 7: what the draw's earlier
   pixels there left), comes back as the fraction the buffer holds (graphics_shader.h, PORT_DEPTH_STEP); times
   the number of steps in it and rounded to even it is the word within PORT_DEPTH_READ_MARGIN steps. The
   pixel is left out where its own word fails the draw's compare function against every word within the
   margin of that: the host device's test after the shader, on the exact words, then fails it too, so the
   same pixels are drawn as without the early test, and those it leaves out are spared the weighing, the
   texture reads and the combiners. A pixel within the margin goes on to the host device's test as
   before. Not equal has no early test (graphics_vulkan.c leaves depth_read 0 for it). Returns the label
   of the block the code goes on in */
static uint32_t port_shader_early_depth_test(struct port_fragment *f, uint32_t whole, uint32_t block)
{
	struct port_spirv *s = &f->s;
	uint32_t image = port_load(s, f->t_subpass, f->depth_target), pixel = port_new_id(s), origin = port_new_id(s);
	uint32_t stored, ahead, margin = port_const_f(s, (float)PORT_DEPTH_READ_MARGIN), fails;
	PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, f->t_ivec2, origin, port_const_index(s, 0), port_const_index(s, 0));
	PORT_OP(s, &s->code, OP_IMAGE_READ, s->t_vec4, pixel, image, origin);
	/* (a floating-point depth buffer holds the word times 2 to the -24) */
	stored = port_glsl1(s, GLSL_ROUND_EVEN, port_mul(s, port_extract(s, pixel, 0),
		port_const_f(s, port_shader_float_depth ? 16777216.0f : 16777215.0f)));
	/* how far the pixel's word lies behind the stored one (exact: two
	   whole numbers from 0 to the largest) */
	ahead = port_sub(s, whole, stored);
	switch (f->key->depth_read)
	{
	case 0x201:   /* less: fails at or behind the stored word */
		fails = port_relation(s, OP_FGREATEREQUAL, ahead, margin);
		break;
	case 0x202:   /* equal: fails anywhere else */
		fails = port_relation(s, OP_FGREATER, port_glsl1(s, GLSL_FABS, ahead), margin);
		break;
	case 0x203:   /* less or equal: fails behind it */
		fails = port_relation(s, OP_FGREATER, ahead, margin);
		break;
	case 0x204:   /* greater: fails at or before it */
		fails = port_relation(s, OP_FLESSEQUAL, ahead, port_const_f(s, -(float)PORT_DEPTH_READ_MARGIN));
		break;
	case 0x206:   /* greater or equal: fails before it */
		fails = port_relation(s, OP_FLESS, ahead, port_const_f(s, -(float)PORT_DEPTH_READ_MARGIN));
		break;
	default:
		return block;
	}
	return port_discard_if(s, fails);
}

/* ---- a fragment shader, part by part ---- */

/* The interface: the colour, the specular colour and four texture coordinates,
   the triangle's four levels of detail and its depth plane in two vectors
   (flat: one corner's, all three being the same), the fog factor, the planes of
   each coordinate over w (flat), the colour output, the fragment's place (its
   pixel), and with the depth on w (or on z from the plane) its depth. How many
   variables */
static int port_fragment_interface(struct port_fragment *f, uint32_t interface[PORT_FRAGMENT_INPUTS + 4])
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	int n = 0, i;
	if (port_shader_few)
	{
		uint32_t p_in_int = port_new_id(s);
		PORT_OP(s, &s->globals, OP_POINTER, p_in_int, STORAGE_INPUT, s->t_int);
		f->number = port_declare(s, p_in_int, STORAGE_INPUT);
		PORT_OP(s, &s->notes, OP_DECORATE, f->number, DECORATION_LOCATION, PORT_FEW_LOCATION);
		PORT_OP(s, &s->notes, OP_DECORATE, f->number, DECORATION_FLAT);
		interface[n++] = f->number;
	}
	for (i = 0; i < PORT_FRAGMENT_INPUTS; i++)
	{
		f->inputs[i] = 0;
		if (port_shader_few && ((i >= 6 && i <= 8) || i >= 10))
			continue;
		f->inputs[i] = port_declare(s, s->p_in_vec4, STORAGE_INPUT);
		PORT_OP(s, &s->notes, OP_DECORATE, f->inputs[i], DECORATION_LOCATION, (uint32_t)i);
		if ((i >= 6 && i <= 8) || i >= 10)
			PORT_OP(s, &s->notes, OP_DECORATE, f->inputs[i], DECORATION_FLAT);
		interface[n++] = f->inputs[i];
	}
	f->output = port_declare(s, s->p_out_vec4, STORAGE_OUTPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, f->output, DECORATION_LOCATION, 0);
	interface[n++] = f->output;
	f->frag_coord = port_declare(s, s->p_in_vec4, STORAGE_INPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, f->frag_coord, DECORATION_BUILT_IN, BUILT_IN_FRAG_COORD);
	interface[n++] = f->frag_coord;
	if (key->depth)
	{
		f->depth_output = port_declare(s, s->p_out_float, STORAGE_OUTPUT);
		PORT_OP(s, &s->notes, OP_DECORATE, f->depth_output, DECORATION_BUILT_IN, BUILT_IN_FRAG_DEPTH);
		interface[n++] = f->depth_output;
	}
	return n;
}

/* the uniform buffer: a block of PORT_U_VECTORS vectors, set 0, binding 4 */
void port_fragment_uniforms(struct port_fragment *f)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t t_struct, t_array, p_struct;
	t_array = port_new_id(s);
	PORT_OP(s, &s->globals, OP_ARRAY, t_array, s->t_vec4, port_const_i(s, PORT_U_VECTORS));
	t_struct = port_new_id(s);
	if (key->stipple)
	{
		/* and 8 vectors of whole numbers after them */
		uint32_t t_vector = port_new_id(s), t_rows = port_new_id(s);
		f->t_ivec4 = t_vector;
		PORT_OP(s, &s->globals, OP_VECTOR, t_vector, s->t_int, 4);
		PORT_OP(s, &s->globals, OP_ARRAY, t_rows, t_vector, port_const_index(s, 8));
		PORT_OP(s, &s->notes, OP_DECORATE, t_rows, DECORATION_ARRAY_STRIDE, 16);
		PORT_OP(s, &s->globals, OP_STRUCT, t_struct, t_array, t_rows);
		PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_struct, 1, DECORATION_OFFSET, 16 * PORT_U_STIPPLE);
		f->p_uniform_int = port_new_id(s);
		PORT_OP(s, &s->globals, OP_POINTER, f->p_uniform_int, STORAGE_UNIFORM, s->t_int);
	}
	else
		PORT_OP(s, &s->globals, OP_STRUCT, t_struct, t_array);
	p_struct = port_new_id(s);
	PORT_OP(s, &s->globals, OP_POINTER, p_struct, STORAGE_UNIFORM, t_struct);
	f->uniform = port_declare(s, p_struct, STORAGE_UNIFORM);
	PORT_OP(s, &s->notes, OP_DECORATE, t_array, DECORATION_ARRAY_STRIDE, 16);
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_struct, 0, DECORATION_OFFSET, 0);
	PORT_OP(s, &s->notes, OP_DECORATE, t_struct, DECORATION_BLOCK);
	PORT_OP(s, &s->notes, OP_DECORATE, f->uniform, DECORATION_SET, 0);
	PORT_OP(s, &s->notes, OP_DECORATE, f->uniform, DECORATION_BINDING, 4);
}

/* the textures: a flat one (dimension 2D), or a cube map as its six
   faces in layers (dimension 2D, arrayed), sampled */
void port_fragment_textures(struct port_fragment *f)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t t_image[2], p_sampled[2], p_four_sampled[2] = { 0, 0 };
	DWORD stage;
	int i;
	for (i = 0; i < 2; i++)
	{
		t_image[i] = port_new_id(s);
		PORT_OP(s, &s->globals, OP_IMAGE, t_image[i], s->t_float, 1u, 0, i ? 1u : 0u, 0, 1, 0);
		f->image_types[i] = t_image[i];
		f->sampled_types[i] = port_new_id(s);
		PORT_OP(s, &s->globals, OP_SAMPLED_IMAGE, f->sampled_types[i], t_image[i]);
		p_sampled[i] = port_new_id(s);
		PORT_OP(s, &s->globals, OP_POINTER, p_sampled[i], STORAGE_RESOURCE, f->sampled_types[i]);
	}
	/* and of images of fours, read as whole numbers */
	if ((key->fixed[0] | key->fixed[1] | key->fixed[2] | key->fixed[3]) & PORT_FIXED_FOURS)
	{
		if (!f->t_ivec4)
		{
			f->t_ivec4 = port_new_id(s);
			PORT_OP(s, &s->globals, OP_VECTOR, f->t_ivec4, s->t_int, 4);
		}
		for (i = 0; i < 2; i++)
		{
			f->four_image_types[i] = port_new_id(s);
			PORT_OP(s, &s->globals, OP_IMAGE, f->four_image_types[i], s->t_int, 1u, 0, i ? 1u : 0u, 0, 1, 0);
			f->four_sampled_types[i] = port_new_id(s);
			PORT_OP(s, &s->globals, OP_SAMPLED_IMAGE, f->four_sampled_types[i], f->four_image_types[i]);
			p_four_sampled[i] = port_new_id(s);
			PORT_OP(s, &s->globals, OP_POINTER, p_four_sampled[i], STORAGE_RESOURCE, f->four_sampled_types[i]);
		}
	}
	/* the texel reads' coordinates (two and three whole numbers), a
	   condition for each of four parts, and four halves and four 255s */
	f->t_ivec2 = port_new_id(s);
	PORT_OP(s, &s->globals, OP_VECTOR, f->t_ivec2, s->t_int, 2);
	f->t_ivec3 = port_new_id(s);
	PORT_OP(s, &s->globals, OP_VECTOR, f->t_ivec3, s->t_int, 3);
	f->t_bvec4 = port_new_id(s);
	PORT_OP(s, &s->globals, OP_VECTOR, f->t_bvec4, s->t_bool, 4);
	{
		uint32_t half = port_const_f(s, 0.5f);
		f->half4 = port_new_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, s->t_vec4, f->half4, half, half, half, half);
	}
	{
		uint32_t one = port_const_f(s, 1.0f), nought = port_const_f(s, 0.0f);
		f->one4 = port_new_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, s->t_vec4, f->one4, one, one, one, one);
		f->zero4 = port_new_id(s);
		PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, s->t_vec4, f->zero4, nought, nought, nought, nought);
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD mode = key->modes[stage];
		/* a depth texture under mode 2 is a flat image */
		int cube = (mode == 2 && !key->shadow_functions[stage]) || mode == 3 || mode == 11 || mode == 12;
		if ((mode == 1 || mode == 2 || mode == 3 || mode == 6 || mode == 9 || mode == 11 || mode == 12) &&
			(key->reads & (1u << stage)))
		{
			f->samplers[stage] = port_light_filters(f, stage) ? port_light_sampler(f, stage) : port_declare(s,
				(key->fixed[stage] & PORT_FIXED_FOURS ? p_four_sampled : p_sampled)[cube], 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->samplers[stage], DECORATION_SET, 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->samplers[stage], DECORATION_BINDING, stage);
		}
	}
}

/* the corners' buffer: a block of vectors of four floats, read only, set 0, binding 5 */
static void port_fragment_corners(struct port_fragment *f)
{
	struct port_spirv *s = &f->s;
	uint32_t t_vectors = port_new_id(s), t_block = port_new_id(s), p_block = port_new_id(s);
	PORT_OP(s, &s->globals, OP_RUNTIME_ARRAY, t_vectors, s->t_vec4);
	PORT_OP(s, &s->notes, OP_DECORATE, t_vectors, DECORATION_ARRAY_STRIDE, 16);
	PORT_OP(s, &s->globals, OP_STRUCT, t_block, t_vectors);
	PORT_OP(s, &s->notes, OP_DECORATE, t_block, DECORATION_BUFFER_BLOCK);
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_block, 0, DECORATION_OFFSET, 0);
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_block, 0, DECORATION_NON_WRITABLE);
	PORT_OP(s, &s->globals, OP_POINTER, p_block, STORAGE_UNIFORM, t_block);
	f->p_corner_vector = port_new_id(s);
	PORT_OP(s, &s->globals, OP_POINTER, f->p_corner_vector, STORAGE_UNIFORM, s->t_vec4);
	f->corners = port_declare(s, p_block, STORAGE_UNIFORM);
	PORT_OP(s, &s->notes, OP_DECORATE, f->corners, DECORATION_SET, 0);
	PORT_OP(s, &s->notes, OP_DECORATE, f->corners, DECORATION_BINDING, 5);
}

/* with key->blend, the target's colour image: an input attachment (dimension
   SubpassData, read without a sampler), set 0, binding 6, the first input
   attachment; with key->depth_read, the depth buffer's depth part: an input
   attachment of the same type, set 0, binding 7, the second input attachment */
static void port_fragment_targets(struct port_fragment *f)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	s->first_lane = key->first_lane;   /* input 8 read from the first lane */
	if (key->blend || key->depth_read)
	{
		uint32_t p_subpass = port_new_id(s);
		s->input_attachment = 1;
		f->t_subpass = port_new_id(s);
		PORT_OP(s, &s->globals, OP_IMAGE, f->t_subpass, s->t_float, 6u, 0, 0, 0, 2, 0);
		PORT_OP(s, &s->globals, OP_POINTER, p_subpass, STORAGE_RESOURCE, f->t_subpass);
		if (key->blend)
		{
			f->target = port_declare(s, p_subpass, STORAGE_RESOURCE);
			PORT_OP(s, &s->notes, OP_DECORATE, f->target, DECORATION_SET, 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->target, DECORATION_BINDING, 6);
			PORT_OP(s, &s->notes, OP_DECORATE, f->target, DECORATION_INPUT_ATTACHMENT, 0);
		}
		if (key->depth_read)
		{
			f->depth_target = port_declare(s, p_subpass, STORAGE_RESOURCE);
			PORT_OP(s, &s->notes, OP_DECORATE, f->depth_target, DECORATION_SET, 0);
			PORT_OP(s, &s->notes, OP_DECORATE, f->depth_target, DECORATION_BINDING, 7);
			PORT_OP(s, &s->notes, OP_DECORATE, f->depth_target, DECORATION_INPUT_ATTACHMENT, 1);
		}
	}
}

/* the inputs' numbers, each from its variable or from the triangle's record */
static void port_fragment_loads(struct port_fragment *f)
{
	struct port_spirv *s = &f->s;
	int i, c;
	if (f->number)
		f->number = port_load(s, s->t_int, f->number);
	for (i = 0; i < PORT_FRAGMENT_INPUTS; i++)
	{
		uint32_t vector;
		if (f->inputs[i])
			vector = port_load(s, s->t_vec4, f->inputs[i]);
		else
		{
			/* the flat row of the triangle's record (above port_shader_vertex) */
			int in_record, at = port_corner_row(i + 1, &in_record);
			uint32_t pointer = port_new_id(s);
			PORT_OP(s, &s->code, OP_ACCESS, f->p_corner_vector, pointer, f->corners, port_const_index(s, 0),
				port_binary(s, OP_IADD, s->t_int, f->number, port_const_index(s, at / 4)));
			vector = port_load(s, s->t_vec4, pointer);
		}
		/* with key->first_lane, the triangle's place in the
		   corners' buffer and its other flat numbers (input 8) as the
		   subgroup's first lane has them: the host device shades one
		   triangle's pixels at a time in a subgroup (llvmpipe), so every
		   lane holds the same, and the host device then reads the corners
		   once for all the lanes where it gathered them lane by lane */
		if (i == 8 && s->first_lane)
		{
			uint32_t first = port_new_id(s);
			PORT_OP(s, &s->code, OP_BROADCAST_FIRST, s->t_vec4, first, port_const_index(s, 3), vector);   /* Subgroup */
			vector = first;
		}
		for (c = 0; c < 4; c++)
			f->loaded[i][c] = port_extract(s, vector, c);
	}
}

uint32_t *port_shader_fragment(struct port_shader_key const *key, size_t *count)
{
	struct port_fragment fragment;
	struct port_fragment *f = &fragment;
	struct port_spirv *s = &f->s;
	uint32_t interface[PORT_FRAGMENT_INPUTS + 4], out[4], function, entry, whole = 0;
	int n, c;
	if (key->light)
		return port_light_fragment(key, count);
	memset(f, 0, sizeof(*f));
	f->key = key;
	port_spirv_start(s);
	port_shader_division_of(key, s);
	n = port_fragment_interface(f, interface);
	port_fragment_uniforms(f);
	port_fragment_textures(f);
	port_fragment_corners(f);
	port_fragment_targets(f);
	function = port_new_id(s);
	port_spirv_head(s, SHADER_FRAGMENT, function, interface, n);
	PORT_OP(s, &s->head, OP_MODE, function, 7);                            /* OriginUpperLeft */
	if (key->depth)
		PORT_OP(s, &s->head, OP_MODE, function, 12);                       /* DepthReplacing */
	PORT_OP(s, &s->code, OP_FUNCTION, s->t_void, function, 0, s->t_function);
	entry = port_new_id(s);
	PORT_OP(s, &s->code, OP_LABEL, entry);
	port_const_f(s, 0.0f);                 /* (every shader has it, before the numbers of its parts) */
	port_fragment_loads(f);
	/* the stipple pattern's holes before anything else */
	if (key->stipple)
		entry = port_shader_stipple(f, f->frag_coord);
	/* the depth word before anything else (with the depth on w, the pixels
	   beyond the depth clip planes left out there), and with key->depth_read
	   the early depth test, so a pixel the test leaves out is spared the
	   weighing and the texture reads */
	if (key->depth)
	{
		whole = port_shader_depth_word(f, f->loaded, f->frag_coord, &entry);
		if (key->depth_read)
			entry = port_shader_early_depth_test(f, whole, entry);
	}
	entry = port_shader_weigh(f, f->loaded, f->frag_coord);   /* the block the code goes on in */
	port_fragment_lods(f, entry);
	if (key->program)
		port_fragment_program(f, out);
	else
		memcpy(out, f->loaded[0], sizeof(out));      /* the vertex colour */
	if (key->alpha_function)
		port_fragment_alpha_test(f, out[3]);
	/* the depth word (port_shader_depth_word) as the fraction the depth buffer holds for it
	   (graphics_shader.h, PORT_DEPTH_STEP), with no division, so that every card and every program writes
	   the float the clear and the copy from the memory write for that word: a floating-point buffer
	   the word times 2 to the -24; a 24-bit one the nearest float to the word over the largest,
	   which the card's own rounding to its 24 bits gives back as the word, for every one of them */
	if (key->depth)
	{
		uint32_t fraction = port_mul(s, whole, port_const_f(s, PORT_DEPTH_STEP));
		if (!port_shader_float_depth)
			fraction = port_add(s, fraction, port_mul(s, fraction, port_const_f(s, PORT_DEPTH_REST)));
		PORT_OP(s, &s->code, OP_STORE, f->depth_output, fraction);
	}
	/* the blend, with key->blend (after the alpha test, as
	   port_pixel_finish) */
	if (key->blend)
		port_shader_blend(f, out);
	/* less PORT_RASTER_NUDGE, as the software rasteriser's bytes */
	{
		uint32_t vector = port_new_id(s), nudge = port_const_f(s, PORT_RASTER_NUDGE);
		for (c = 0; c < 4; c++)
			out[c] = port_sub(s, out[c], nudge);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, vector, out[0], out[1], out[2], out[3]);
		PORT_OP(s, &s->code, OP_STORE, f->output, vector);
	}
	PORT_OP(s, &s->code, OP_RETURN);
	PORT_OP(s, &s->code, OP_FUNCTION_END);
	return port_spirv_finish(s, count);
}

/* the shape of a draw's pixel stage (graphics_vulkan.c keys its shaders
   on it) */
void port_shader_key_of(struct port_pixel_state const *state, struct port_shader_key *key)
{
	DWORD i;
	memset(key, 0, sizeof(*key));
	key->program = state->program;
	key->fog = state->program && state->fog;
	/* the depth on w or on z, worked out in the shader (on z from port_triangle_z_plane's plane,
	   with the depth offset where it is on): held at 0 and the largest as the software path holds
	   it, and the same 24 bits */
	key->depth = state->depth == 2 ? 2 : state->depth == 1 ? 1 : 0;
	key->alpha_function = state->alpha_test ? (state->alpha_function ? state->alpha_function : 0x207) : 0;
	if (state->alpha_test && key->alpha_function == 0x207)
		key->alpha_function = 0;
	if (!state->program)
		return;
	key->kill = state->kill;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		key->modes[i] = state->texture_modes[i];
		if (state->samplers[i].on)
			key->reads |= 1u << i;
		key->dot_mappings[i] = state->dot_mappings[i];
		key->input_textures[i] = state->input_textures[i];
		/* a depth texture through the shadow compare: modes 1
		   and 2 read it so (graphics_pixel.c's port_pixel_shade) */
		if (state->samplers[i].on && state->samplers[i].format == PORT_SHADOW_FORMAT &&
			(state->texture_modes[i] == 1 || state->texture_modes[i] == 2))
		{
			DWORD function = state->samplers[i].shadow_function;
			key->shadow_functions[i] = function >= 0x201 && function <= 0x207 ? function : 0x200;
		}
	}
	key->combiners = state->definition.PSCombinerCount;
	for (i = 0; i < 8 && i < (key->combiners & 0xff); i++)
	{
		key->stage_rgb_in[i] = state->definition.PSRGBInputs[i];
		key->stage_rgb_out[i] = state->definition.PSRGBOutputs[i];
		key->stage_alpha_in[i] = state->definition.PSAlphaInputs[i];
		key->stage_alpha_out[i] = state->definition.PSAlphaOutputs[i];
	}
	key->final_abcd = state->definition.PSFinalCombinerInputsABCD;
	key->final_efg = state->definition.PSFinalCombinerInputsEFG;
}
