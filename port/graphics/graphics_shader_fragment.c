/* port/graphics/graphics_shader_fragment.c builds a Vulkan fragment shader for a draw's shape (struct port_shader_key).
   Start at port_shader_fragment. To see how the draw's pixel state determines part of the key, see
   port_shader_key_of at the end of this file. The backend fills in the rest. Materials can share a shader
   because the draw supplies their constants in a uniform block.

   The exact shader follows the software path's arithmetic (HALO2_PORT_GRAPHICS_CHECK compares the two).
   This file handles depth and assembles the other parts. graphics_shader_weigh.c interpolates colors and
   coordinates, graphics_shader_lod.c chooses texture levels, graphics_shader_texture.c reads texels and
   graphics_shader_combine.c handles the combiners, alpha test and blend. graphics_shader_light.c builds the
   lighter shader.

   The shaders use SPIR-V 1.0, or 1.3 when reading from the subgroup's first lane. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_shader_internal.h"

/* ---- the numbers of the uniform block ---- */

/* If the key fixes component part of uniform vector index, store it in *value and return 1.
   Otherwise return 0 so the shader reads the uniform block (port_vk_pixel_uniforms).
   The key encodes all clamping address modes as 3 (port_vk_fixed_address). */
static int port_uniform_fixed(struct port_shader_key const *key, int index, int part, float *value)
{
	DWORD fixed;
	if (index >= PORT_U_TEXEL && index < PORT_U_TEXEL + 3 * PORT_TEXTURE_STAGES)
	{
		int row = (index - PORT_U_TEXEL) % 3;
		static DWORD const flags[4] = {
			PORT_FIXED_MAG_LINEAR, PORT_FIXED_MIN_LINEAR, PORT_FIXED_TEXELS, PORT_FIXED_BYTES };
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
		switch (number)      /* port_stage_lod_numbers' eight */
		{
		case 2: return (fixed & PORT_FIXED_NO_BIAS) != 0;
		case 3: case 4: return (fixed & PORT_FIXED_ONE_LEVEL) != 0;
		case 5:
			*value = (fixed & PORT_FIXED_MIP_READS) ? 1.0f : 0.0f;
			return 1;
		case 6:
			*value = (fixed & PORT_FIXED_HELD) ? 1.0f : 0.0f;
			return 1;
		case 7:
			*value = (fixed & PORT_FIXED_MIP_LINEAR) ? 1.0f : 0.0f;
			return 1;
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

/* a part of the block's vector of this number */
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

/* Loads a whole vector from the draw's uniform block. */
uint32_t port_uniform_vector(struct port_fragment *f, int index)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer = port_new_id(s);
	PORT_OP(s, &s->code, OP_ACCESS, s->p_uniform_vec4, pointer, f->uniform, port_const_index(s, 0),
		port_const_index(s, index));
	return port_load(s, s->t_vec4, pointer);
}

/* ---- the depth word and the early depth test ---- */

/* whether the host device's depth buffer is a floating-point one (graphics_shader.h) */
static int port_shader_float_depth;

void port_shader_depth_float(int on)
{
	port_shader_float_depth = on != 0;
}

/* whether a shader tells the card that no depth it writes lies before the corners' (graphics_shader.h) */
static int port_shader_nearest = 1;

void port_shader_nearest_told(int on)
{
	port_shader_nearest = on != 0;
}

/* Return the id of the pixel's 24-bit depth as a float rounded to a whole number in [0, 16777215].
   Subtract half a pixel from FragCoord to get the column and row used by graphics_raster.c.

   For depth on w (2), evaluate the 1/w plane in inputs 7 and 8, recover w and clip it before adding the offset.
   For depth on z (1), input 22 holds the window z plane with the offset included. graphics_target_draw.c
   clips triangles to the depth range when requested. */
static uint32_t port_shader_depth_word(struct port_fragment *f, uint32_t loaded[PORT_FRAGMENT_INPUTS][4],
	uint32_t frag_coord)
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
		/* (kept for the levels of detail) */
		uint32_t w = port_select(s, port_relation(s, OP_FGREATER, over, zero), f->w = port_inverse(s, over), zero);
		uint32_t inside = port_binary(s, OP_AND, s->t_bool,
			port_relation(s, OP_FGREATEREQUAL, w, port_uniform(f, PORT_U_TESTS, 1)),
			port_relation(s, OP_FLESSEQUAL, w, port_uniform(f, PORT_U_TESTS, 2)));
		uint32_t outside = port_new_id(s);
		PORT_OP(s, &s->code, OP_NOT, s->t_bool, outside, inside);
		port_discard_if(s, outside);
		/* the depth offset of what is laid on a surface; 0 without one */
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

/* Discard pixels whose bit in the repeating 32 by 32 stipple pattern is zero.
   port_stipple_rows reverses each row's bits so bit 0 is column 0.
   Discarded pixels write nothing and do not count towards visibility.
   Return the label of the block where the remaining pixels continue. */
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

/* Discard a pixel before interpolation and texture reads only if its depth word (whole) must fail the depth test.
   Converting the stored fraction back to a depth word can introduce a rounding error. Allow PORT_DEPTH_READ_MARGIN
   steps either way and leave uncertain cases to the card's depth test. */
static void port_shader_early_depth_test(struct port_fragment *f, uint32_t whole)
{
	struct port_spirv *s = &f->s;
	uint32_t image = port_load(s, f->t_subpass, f->depth_target), pixel = port_new_id(s), origin = port_new_id(s);
	uint32_t stored, difference, margin = port_const_f(s, (float)PORT_DEPTH_READ_MARGIN), fails;
	PORT_OP(s, &s->globals, OP_CONSTANT_COMPOSITE, f->t_ivec2, origin, port_const_index(s, 0), port_const_index(s, 0));
	PORT_OP(s, &s->code, OP_IMAGE_READ, s->t_vec4, pixel, image, origin);
	/* the fraction times the steps in it */
	stored = port_glsl1(s, GLSL_ROUND_EVEN, port_mul(s, port_extract(s, pixel, 0),
		port_const_f(s, port_shader_float_depth ? 16777216.0f : 16777215.0f)));
	/* The difference is positive when the pixel lies behind the stored depth. */
	difference = port_sub(s, whole, stored);
	switch (f->key->depth_read)
	{
	case 0x201:   /* less: fails at or behind the stored word */
		fails = port_relation(s, OP_FGREATEREQUAL, difference, margin);
		break;
	case 0x202:   /* equal: fails anywhere else */
		fails = port_relation(s, OP_FGREATER, port_glsl1(s, GLSL_FABS, difference), margin);
		break;
	case 0x203:   /* less or equal: fails behind it */
		fails = port_relation(s, OP_FGREATER, difference, margin);
		break;
	case 0x204:   /* greater: fails at or before it */
		fails = port_relation(s, OP_FLESSEQUAL, difference, port_const_f(s, -(float)PORT_DEPTH_READ_MARGIN));
		break;
	case 0x206:   /* greater or equal: fails before it */
		fails = port_relation(s, OP_FLESS, difference, port_const_f(s, -(float)PORT_DEPTH_READ_MARGIN));
		break;
	default:
		return;
	}
	port_discard_if(s, fails);
}

/* ---- a fragment shader, part by part ---- */

/* whether input i is one of the triangle's own numbers, the same at its three corners */
#define PORT_FLAT_INPUT(i) (((i) >= 6 && (i) <= 8) || (i) >= 10)

/* Declare the fragment shader's inputs and outputs, fill interface with their ids and return the count.
   On devices with too few input components, the vertex shader passes the record's first vector index
   in place of the flat inputs (graphics_shader_vertex.c). */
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
		if (port_shader_few && PORT_FLAT_INPUT(i))
			continue;
		f->inputs[i] = port_declare(s, s->p_in_vec4, STORAGE_INPUT);
		PORT_OP(s, &s->notes, OP_DECORATE, f->inputs[i], DECORATION_LOCATION, (uint32_t)i);
		if (PORT_FLAT_INPUT(i))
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
		/* and the pattern's rows after them, as whole numbers */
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

/* the stages' textures, and what their texel reads need. For reads by hand a cube map's six faces or a volume's
   slices are layers of a flat image */
void port_fragment_textures(struct port_fragment *f)
{
	struct port_shader_key const *key = f->key;
	struct port_spirv *s = &f->s;
	uint32_t t_image[2], p_sampled[2], p_four_sampled[2] = { 0, 0 };
	DWORD stage;
	int i;
	/* (an image's numbers: 2D, no depth compare, arrayed or not, one sample, read through a sampler, no format) */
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
	/* the same of images of fours, read as whole numbers */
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
	/* the texel reads' coordinates (two and three whole numbers), a condition for each of four parts, and four halves,
	   ones and zeros */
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
		/* Volume slices and cube faces are layers. A depth texture under mode 2 is flat. */
		int layered = (mode == 2 && !key->shadow_functions[stage]) || mode == 3 || mode == 11 || mode == 12;
		if ((mode == 1 || mode == 2 || mode == 3 || mode == 6 || mode == 9 || mode == 11 || mode == 12) &&
			(key->reads & (1u << stage)))
		{
			f->samplers[stage] = port_light_filters(f, stage) ? port_light_sampler(f, stage) : port_declare(s,
				(key->fixed[stage] & PORT_FIXED_FOURS ? p_four_sampled : p_sampled)[layered], 0);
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

/* the draw's targets, read back as input attachments (dimension SubpassData, without a sampler): with
   key->blend the target's colour, binding 6, the first of them; with key->depth_read the depth buffer's depth part,
   binding 7, the second */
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
			/* the flat row of the triangle's record (port_corner_row) */
			int in_record, at = port_corner_row(i + 1, &in_record);
			uint32_t pointer = port_new_id(s);
			PORT_OP(s, &s->code, OP_ACCESS, f->p_corner_vector, pointer, f->corners, port_const_index(s, 0),
				port_binary(s, OP_IADD, s->t_int, f->number, port_const_index(s, at / 4)));
			vector = port_load(s, s->t_vec4, pointer);
		}
		/* with key->first_lane, the triangle's place in the corners' buffer as the subgroup's first lane has it: every
		   lane holds the same, and the host device then reads the corners once for all of them */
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
	uint32_t interface[PORT_FRAGMENT_INPUTS + 4], out[4], function, block, whole = 0;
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
	/* The card may then leave out a pixel that is hidden even at its corners' depth, before its shader runs. */
	if (key->depth == 2 && port_shader_nearest)
		PORT_OP(s, &s->head, OP_MODE, function, 14);                       /* DepthGreater */
	PORT_OP(s, &s->code, OP_FUNCTION, s->t_void, function, 0, s->t_function);
	PORT_OP(s, &s->code, OP_LABEL, port_new_id(s));
	port_const_f(s, 0.0f);                 /* (the zero already made for the texel reads) */
	port_fragment_loads(f);
	/* the stipple and depth tests go first, so that a pixel they leave out is spared the rest */
	if (key->stipple)
		port_shader_stipple(f, f->frag_coord);
	if (key->depth)
	{
		whole = port_shader_depth_word(f, f->loaded, f->frag_coord);
		if (key->depth_read)
			port_shader_early_depth_test(f, whole);
	}
	/* the colours, the coordinates and their levels of detail, then the pixel program */
	block = port_shader_weigh(f, f->loaded, f->frag_coord);
	port_fragment_lods(f, block);
	if (key->program)
		port_fragment_program(f, out);
	else
		memcpy(out, f->loaded[0], sizeof(out));      /* the vertex colour */
	if (key->alpha_function)
		port_fragment_alpha_test(f, out[3]);
	/* the depth word as the fraction the depth buffer holds for it (graphics_shader.h, PORT_DEPTH_STEP) */
	if (key->depth)
	{
		uint32_t fraction = port_mul(s, whole, port_const_f(s, PORT_DEPTH_STEP));
		if (!port_shader_float_depth)
			fraction = port_add(s, fraction, port_mul(s, fraction, port_const_f(s, PORT_DEPTH_REST)));
		PORT_OP(s, &s->code, OP_STORE, f->depth_output, fraction);
	}
	if (key->blend)
		port_shader_blend(f, out);
	if (key->stencils)
		out[0] = out[2];
	/* Round colours halfway between two bytes towards the lower byte, as the software rasteriser does. */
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

/* ---- a draw's shape ---- */

/* Builds the part of the shader key determined by the draw's pixel state and clears the remaining fields. */
void port_shader_key_of(struct port_pixel_state const *state, struct port_shader_key *key)
{
	DWORD i;
	memset(key, 0, sizeof(*key));
	key->program = state->program;
	key->fog = state->program && state->fog;
	key->depth = state->depth == 2 ? 2 : state->depth == 1 ? 1 : 0;
	/* (a function that lets every pixel pass, 0x207 or none set, is no test) */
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
		/* a depth texture through the shadow compare, as modes 1 and 2 read it (graphics_pixel.c's port_pixel_shade) */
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
