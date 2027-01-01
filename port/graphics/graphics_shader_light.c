/* port/graphics/graphics_shader_light.c builds the lighter Vulkan shaders for small graphics chips
   (docs/shaders.md, "The lighter way").
   Start at port_shader_light_vertex for the vertex shader or port_light_fragment for the
   fragment shader built for each draw's shape.

   The card interpolates colors and coordinates, blends pixels and usually handles filtering and early
   depth tests. Both paths use the same code to generate the game's pixel program.
   A color channel can differ from the exact shader's result by a step or two out of 255. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_plan.h"   /* PORT_REG_* */
#include "graphics_shader_internal.h"
#include "vulkan/light_numbers.h"

/* The combiners name registers in the low four bits of each input byte.
   Bit 4 selects alpha. Of the fog channels, only alpha can come from a
   corner. The final RGB inputs can also name the sum of specular and R0. */
static unsigned port_light_colors(DWORD word, int final_rgb)
{
	unsigned inputs = 0;
	for (; word; word >>= 8)
	{
		unsigned const reg = word & 15;
		if (reg == PORT_REG_V0)
			inputs |= 1u << PORT_LIGHT_COLOR;
		if (reg == PORT_REG_V1 || (final_rgb && reg == PORT_REG_V1R0 && !(word & 16)))
			inputs |= 1u << PORT_LIGHT_SPECULAR;
		if (reg == PORT_REG_FOG && (word & 16))
			inputs |= 1u << PORT_LIGHT_FOG;
	}
	return inputs;
}

/* Follow port_fragment_stage. Coordinates and dot products can be inputs
   even with no sampler. A dot cube reads stage 3 early and a reflection
   reads q from stages 1 through 3. A stage that is absent (mode zero) has
   no input: port_light_loads gives zero for it, also to another stage. */
static unsigned port_light_inputs(struct port_shader_key const *key)
{
	unsigned inputs, i;
	if (!key->program)
		return 1u << PORT_LIGHT_COLOR;
	inputs = port_light_colors(key->final_abcd, 1) | port_light_colors(key->final_efg & 0xffffff00u, 0);
	for (i = 0; i < port_shader_stage_count(key); i++)
		inputs |= port_light_colors(key->stage_rgb_in[i], 0) | port_light_colors(key->stage_alpha_in[i], 0);
	if (!key->fog)
		inputs &= ~(1u << PORT_LIGHT_FOG);
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		DWORD const mode = key->modes[i];
		if ((key->reads & (1u << i)) && (mode == PORT_MODE_DOT_CUBE || mode == PORT_MODE_REFLECTION))
			for (unsigned j = mode == PORT_MODE_DOT_CUBE ? 3 : 1; j <= 3; j++)
				if (key->modes[j])
					inputs |= 1u << (PORT_LIGHT_TEXTURE + j);
		if (mode == PORT_MODE_COORDINATES || mode == PORT_MODE_DOT || mode == PORT_MODE_DOT_FLAT ||
			mode == PORT_MODE_DOT_CUBE || mode == PORT_MODE_REFLECTION ||
			((key->reads & (1u << i)) && (mode == PORT_MODE_FLAT || mode == PORT_MODE_VOLUME ||
				mode == PORT_MODE_CUBE || (mode == PORT_MODE_BUMP && i))))
			inputs |= 1u << (PORT_LIGHT_TEXTURE + i);
	}
	return inputs;
}

struct port_light_layout port_light_layout(struct port_shader_key const *key)
{
	struct port_light_layout layout = { .vectors = 1 };
	unsigned const inputs = port_light_inputs(key);
	for (unsigned i = 0; i < PORT_LIGHT_PARTS; i++)
		if (inputs & (1u << i))
			layout.input[layout.vectors++ - 1] = i;
	return layout;
}

/* Marks a result so that the card may work it out in half precision (RelaxedPrecision).
   Only colors may be marked, never coordinates. */
static void port_light_relax(struct port_spirv *s, uint32_t id)
{
	PORT_OP(s, &s->notes, OP_DECORATE, id, DECORATION_RELAXED_PRECISION);
}

/* The chip path gets one corner number per invocation, including four
   decisions made from the triangle as a whole. */
static uint32_t port_light_number(struct port_spirv *s)
{
	uint32_t const pointer = port_new_id(s);
	uint32_t number;
	PORT_OP(s, &s->globals, OP_POINTER, pointer, STORAGE_INPUT, s->t_int);
	number = port_declare(s, pointer, STORAGE_INPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, number, DECORATION_LOCATION, 0);
	return number;
}

static uint32_t port_light_flag(struct port_spirv *s, uint32_t number, int flag)
{
	uint32_t const bit = port_binary_int(s, OP_BITWISE_AND, number, port_const_int(s, flag));
	return port_binary_bool(s, OP_INOTEQUAL, bit, port_const_int(s, 0));
}

/* Match port_vk_record_light, including the order of the two products.
   For unfinished corners the processor supplies reciprocal depth in z
   or 0.5 without depth. Finished corners, including intersections at
   the far plane, pass through as is. */
static uint32_t port_light_position(struct port_spirv *s, uint32_t number, uint32_t place)
{
	uint32_t const scale = port_const_f(s, 1.0f / PORT_HOST_VIEWPORT_HALF);
	uint32_t const done = port_light_flag(s, number, PORT_VK_CORNER_FINISHED);
	uint32_t const w = port_select(s, port_light_flag(s, number, PORT_VK_CORNER_USE_W),
		port_extract(s, place, 3), port_const_f(s, 1.0f));
	uint32_t const x = port_select(s, port_light_flag(s, number, PORT_VK_CORNER_OUTSIDE),
		port_const_f(s, -4.0f), port_mul(s, port_extract(s, place, 0), scale));
	uint32_t const y = port_mul(s, port_extract(s, place, 1), scale);
	uint32_t const z = port_select(s, port_light_flag(s, number, PORT_VK_CORNER_FARTHEST),
		port_const_f(s, 0.0f), port_extract(s, place, 2));
	uint32_t const result = port_new_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, result,
		port_select(s, done, port_extract(s, place, 0), port_mul(s, x, w)),
		port_select(s, done, port_extract(s, place, 1), port_mul(s, y, w)),
		port_select(s, done, port_extract(s, place, 2), port_mul(s, z, w)),
		port_select(s, done, port_extract(s, place, 3), w));
	return result;
}

/* Invariant position and separate products keep later lighting passes at
   the same depth. Pass the selected inputs through unchanged. */
uint32_t *port_shader_light_vertex(struct port_shader_key const *key, size_t *count, int chip)
{
	struct port_spirv s;
	struct port_light_layout const layout = port_light_layout(key);
	uint32_t outputs[PORT_LIGHT_PARTS + 1], interface[PORT_LIGHT_PARTS + 2];
	uint32_t p_vector, corners, vertex, function, n = 0, number, index, first;
	unsigned i;
	port_spirv_start(&s);
	for (i = 0; i < layout.vectors; i++)
	{
		outputs[i] = interface[n++] = port_declare(&s, s.p_out_vec4, STORAGE_OUTPUT);
		if (i)
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], DECORATION_LOCATION, layout.input[i - 1]);
	}
	port_shader_position(&s, outputs[0]);
	vertex = interface[n++] = chip ? port_light_number(&s) : port_vertex_index(&s);
	corners = port_declare_corners(&s, s.t_vec4, 16, &p_vector);
	function = port_new_id(&s);
	port_spirv_head(&s, SHADER_VERTEX, function, interface, (int)n);
	port_shader_begin(&s, function);
	number = port_load(&s, s.t_int, vertex);
	index = chip ? port_binary_int(&s, OP_BITWISE_AND, number, port_const_int(&s, PORT_VK_CORNER_NUMBER)) : number;
	first = port_binary_int(&s, OP_IMUL, index, port_const_int(&s, layout.vectors));
	for (i = 0; i < layout.vectors; i++)
	{
		uint32_t pointer = port_new_id(&s);
		PORT_OP(&s, &s.code, OP_ACCESS, p_vector, pointer, corners, port_const_int(&s, 0),
			port_binary_int(&s, OP_IADD, first, port_const_int(&s, i)));
		uint32_t value = port_load(&s, s.t_vec4, pointer);
		if (!i && chip)
			value = port_light_position(&s, number, value);
		PORT_OP(&s, &s.code, OP_STORE, outputs[i], value);
	}
	return port_shader_end(&s, count);
}

/* ---- the texture reads ---- */

/* Tests whether the lighter shader uses the card's sampler for this stage.
   For shadows the card gathers four depths and the shader filters the comparisons.
   The water's ripples need bytes 127 and 128 interpreted as 127 and -128 before filtering.
   Some flat textures also need a border color the card cannot supply. */
int port_light_filters(struct port_fragment const *f, DWORD stage)
{
	return f->key->light && !(f->key->fixed[stage] & PORT_FIXED_SET);
}

/* Return the sampled image type, declaring a cube or volume type on first use. */
static uint32_t port_light_image_type(struct port_fragment *f, int kind)
{
	struct port_spirv *s = &f->s;
	if (kind == PORT_IMAGE_FLAT)
		return f->sampled_types[0];
	if (!f->light_types[kind])
	{
		uint32_t t_image = port_new_id(s);
		/* a cube or 3D, then no depth compare, not arrayed, one sample, read through a sampler, no format */
		PORT_OP(s, &s->globals, OP_IMAGE, t_image, s->t_float,
			kind == PORT_IMAGE_CUBE ? 3u : 2u /* 3D */, 0, 0, 0, 1, 0);
		f->light_types[kind] = port_new_id(s);
		PORT_OP(s, &s->globals, OP_SAMPLED_IMAGE, f->light_types[kind], t_image);
	}
	return f->light_types[kind];
}

/* Declares the variable through which the shader samples a stage's image and returns its ID.
   port_light_image_type gives the type for the kind of image in the key.
   The caller adds the set and the binding. */
uint32_t port_light_sampler(struct port_fragment *f, DWORD stage)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer = port_new_id(s);
	uint32_t type = port_light_image_type(f, PORT_LIGHT_KIND_OF(f->key->fixed[stage]));
	PORT_OP(s, &s->globals, OP_POINTER, pointer, STORAGE_RESOURCE, type);
	return port_declare(s, pointer, STORAGE_RESOURCE);
}

/* Sample the stage's image with the card's filter and put the four channels in out.
   wanted describes coord (normalized u,v, a cube direction or a volume position).
   kind describes the bound image. For a flat read, map u,v to the +X cube
   face or set the volume coordinate w to zero.
   For a cube read from a flat image, use the coordinates on the selected face.
   port_vk_light_numbers supplies the scale and offset that recover each channel's value. */
void port_light_sample(struct port_fragment *f, DWORD stage, uint32_t const coord[3], int wanted, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	int const kind = PORT_LIGHT_KIND_OF(f->key->fixed[stage]);
	uint32_t place[3] = { coord[0], coord[1], wanted == PORT_IMAGE_FLAT ? 0 : coord[2] };
	uint32_t vector = port_new_id(s), texel;
	uint32_t const type = port_light_image_type(f, kind);
	int c;
	if (wanted == PORT_IMAGE_FLAT && kind == PORT_IMAGE_VOLUME)
		place[2] = port_const_f(s, 0.0f);
	else if (wanted != PORT_IMAGE_CUBE && kind == PORT_IMAGE_CUBE)
	{
		uint32_t const one = port_const_f(s, 1.0f), two = port_const_f(s, 2.0f);
		place[0] = one;
		place[1] = port_sub(s, one, port_mul(s, coord[1], two));
		place[2] = port_sub(s, one, port_mul(s, coord[0], two));
	}
	else if (wanted == PORT_IMAGE_CUBE && kind != PORT_IMAGE_CUBE)
	{
		uint32_t valid;
		port_shader_cube_place(s, coord, place, &valid);
		place[2] = port_const_f(s, 0.0f);
	}
	if (kind == PORT_IMAGE_FLAT)
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec2, vector, place[0], place[1]);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec3, vector, place[0], place[1], place[2]);
	texel = port_new_id(s);
	s->relaxed = f->texels_relaxed;
	if (s->relaxed)
		port_light_relax(s, texel);

	/* For water (mode 6), choose the mip level from the coordinates before the ripples displace them. */
	if (f->level_place[0] && kind == PORT_IMAGE_FLAT)
	{
		uint32_t from = port_new_id(s);
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec2, from, f->level_place[0], f->level_place[1]);
		PORT_OP(s, &s->code, OP_IMAGE_SAMPLE_BY, s->t_vec4, texel, port_load(s, type, f->samplers[stage]), vector,
			4,   /* Grad */
			port_unary(s, OP_CHANGE_X, s->t_vec2, from), port_unary(s, OP_CHANGE_Y, s->t_vec2, from));
	}
	else
		PORT_OP(s, &s->code, OP_IMAGE_SAMPLE, s->t_vec4, texel, port_load(s, type, f->samplers[stage]), vector);
	texel = port_texel_binary(s, OP_FADD,
		port_texel_binary(s, OP_FMUL, texel, port_uniform_vector(f, PORT_U_LIGHT_SCALE + 2 * (int)stage)),
		port_uniform_vector(f, PORT_U_LIGHT_SCALE + 2 * (int)stage + 1));
	for (c = 0; c < 4; c++)
		out[c] = port_extract(s, texel, c);
	s->relaxed = 0;
}

/* Samples a flat texture at u, v with the card's filter and puts the four channels in out.
   The card takes fractions of the size. The draw's uniforms give a factor for each axis:
   one over the size where u and v are in texels, else 1.
   A place in f->level_place is scaled by the same factors. */
void port_light_flat(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t const over[2] = { port_uniform(f, PORT_U_LIGHT_PLACE, (int)stage),
		port_uniform(f, PORT_U_LIGHT_PLACE + 1, (int)stage) };
	uint32_t const coord[3] = { port_mul(s, u, over[0]), port_mul(s, v, over[1]), 0 };
	int c;
	for (c = 0; c < 2 && f->level_place[0]; c++)
		f->level_place[c] = port_mul(s, f->level_place[c], over[c]);
	port_light_sample(f, stage, coord, PORT_IMAGE_FLAT, out);
}

/* Put the filtered shadow comparison at u, v in all four channels of out.
   Read the four surrounding depths in one operation called a gather.
   Compare each depth with the reference and weight the four results as the
   filter weights texels. Gather at the corner the four texels share so the
   card's rounding cannot change which texels the weights apply to. */
void port_light_shadow(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t const half = port_const_f(s, 0.5f), one = port_const_f(s, 1.0f);
	uint32_t const coord[2] = { u, v };
	uint32_t place[2], weight[2], corner = port_new_id(s), four = port_new_id(s), tap[4], top, bottom, lit;
	int const at = PORT_U_TEXEL + 3 * (int)stage;
	int k, c;
	uint32_t const type = port_light_image_type(f, PORT_IMAGE_FLAT);
	for (k = 0; k < 2; k++)
	{
		uint32_t size = port_uniform(f, at, k);
		uint32_t part = port_mul(s, coord[k], port_uniform(f, PORT_U_LIGHT_PLACE + k, (int)stage));
		uint32_t texels = port_sub(s, port_mul(s, part, size), half);
		uint32_t low = port_glsl1(s, GLSL_FLOOR, texels);
		weight[k] = port_sub(s, texels, low);
		place[k] = port_mul(s, port_add(s, low, one), port_inverse(s, size));
	}
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec2, corner, place[0], place[1]);
	PORT_OP(s, &s->code, OP_IMAGE_GATHER, s->t_vec4, four, port_load(s, type, f->samplers[stage]), corner,
		port_const_int(s, 0));
	for (c = 0; c < 4; c++)
	{
		int always;
		uint32_t passes = port_shader_shadow_passes(f, port_extract(s, four, c), &always);
		tap[c] = passes ? port_select(s, passes, one, port_const_f(s, 0.0f)) : port_const_f(s, (float)always);
	}
	/* (a gather's order: below left, below right, above right, above left) */
	top = port_add(s, tap[3], port_mul(s, port_sub(s, tap[2], tap[3]), weight[0]));
	bottom = port_add(s, tap[0], port_mul(s, port_sub(s, tap[1], tap[0]), weight[0]));
	lit = port_add(s, top, port_mul(s, port_sub(s, bottom, top), weight[1]));
	for (c = 0; c < 4; c++)
		out[c] = lit;
}

/* ---- the fragment shader ---- */

/* Declare the fragment shader's inputs and outputs and return the number of IDs in interface.
   Keep the original locations even where an input is absent. Append the color output,
   pixel position and optional depth output after the inputs. */
static int port_light_interface(struct port_fragment *f, uint32_t interface[PORT_LIGHT_PARTS + 3])
{
	struct port_spirv *s = &f->s;
	struct port_light_layout const layout = port_light_layout(f->key);
	int n = 0;
	for (unsigned slot = 1; slot < layout.vectors; slot++)
	{
		unsigned const i = layout.input[slot - 1];
		f->inputs[i] = interface[n++] = port_declare(s, s->p_in_vec4, STORAGE_INPUT);
		PORT_OP(s, &s->notes, OP_DECORATE, f->inputs[i], DECORATION_LOCATION, (uint32_t)i);
		if (i < 2 && f->colors_relaxed)
			port_light_relax(s, f->inputs[i]);
	}
	return n + port_fragment_outputs(f, interface + n);
}

/* Put the inputs in the layout the shared pixel program expects. Fog moves from input 6 to slot 9.
   Manual reads use level 0. The card chooses the level for filtered reads. */
static void port_light_loads(struct port_fragment *f)
{
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_const_f(s, 0.0f);
	int i, c;
	for (i = 0; i < PORT_LIGHT_PARTS; i++)
	{
		uint32_t vector = f->inputs[i] ? port_load(s, s->t_vec4, f->inputs[i]) : 0;
		uint32_t *to = f->loaded[i == PORT_LIGHT_FOG ? PORT_SHADER_FOG_INPUT : i];
		for (c = 0; c < 4; c++)
			to[c] = vector ? port_extract(s, vector, c) : zero;
	}
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		f->lods[i] = zero;
}

/* Whether the pixel program chooses between two results by R0's alpha (the flag 0x4000 of a combiner's outputs).
   The game's fog ramps do. They take a pixel's depth apart into its bytes and compare one with the byte where the fog
   starts: equal bytes come to exactly one half, which counts as "not before it". A phone's chip that has the texel in
   half precision and the constant in full gets a little less there, and draws the ramp's far end at its start: a thin
   bright line across the floor, always at the same distance. So such a program is worked out in full precision. */
static int port_light_chooses(struct port_shader_key const *key)
{
	DWORD const stages = port_shader_stage_count(key);
	DWORD k;
	for (k = 0; k < stages; k++)
		if ((key->stage_rgb_out[k] | key->stage_alpha_out[k]) & 0x4000)
			return 1;
	return 0;
}

/* Return 1 if the color or alpha half has the weights and destination used for an average.
   The third result must have a destination. Both weights must be one if the output
   scale halves the result, or one half otherwise. The weights are the inputs B and D,
   the second and fourth bytes from the top. Byte 0x20 is one less register zero, so one.
   Byte 0xa0 is one half less register zero, so one half (port_shader_map_input).
   This test does not check whether
   the stage adds the products or selects one, or whether it uses dot products. */
static int port_light_mean(DWORD inputs, DWORD outputs)
{
	DWORD const weights = inputs & 0x00ff00ffu, one = 0x00200020u, one_half = 0x00a000a0u;
	int const has_destination = port_plan_outputs_of(outputs).sum != 0;
	int const halved = (outputs >> 15 & 7) == 6;
	return has_destination && weights == (halved ? one : one_half);
}

/* Return 1 if any stage has the weights and destination of an average.
   This also catches some stages that select a product or use dot products.
   The shader uses full precision for all programs that pass this test.

   The game repeatedly blurs the same picture for glow, depth of field,
   light rays and soft shadow edges. An average often falls halfway between
   two color steps and must round down (PORT_RASTER_NUDGE). Half precision
   can move it by up to 64 times the nudge in either direction. The picture
   can then grow brighter with each pass. */
static int port_light_averages(struct port_shader_key const *key)
{
	DWORD const stages = port_shader_stage_count(key);
	DWORD k;
	for (k = 0; k < stages; k++)
		if (port_light_mean(key->stage_rgb_in[k], key->stage_rgb_out[k]) ||
			port_light_mean(key->stage_alpha_in[k], key->stage_alpha_out[k]))
			return 1;
	return 0;
}

/* Tests whether every stage uses a mode that allows half-precision texels.
   These modes never use a texel to locate another texture read. */
static int port_light_colors_alone(struct port_shader_key const *key)
{
	int stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (key->modes[stage] > PORT_MODE_COORDINATES)
			return 0;
	return 1;
}

/* Convert the interpolated depth only when the buffer holds the other kind.
   Use the exact division so two programs cannot round the same depth to
   different sides of an equality test. */
static uint32_t port_light_depth(struct port_fragment *f)
{
	struct port_spirv *s = &f->s;
	uint32_t z = port_extract(s, port_load(s, s->t_vec4, f->frag_coord), 2);
	uint32_t step = port_const_f(s, PORT_DEPTH_STEP);
	float const farthest = 1.0f - PORT_DEPTH_STEP;
	s->may_contract = 0;
	port_shader_set_division(f->key, s);
	if (f->key->depth == D3DZB_USEW)
	{
		/* Match port_vulkan_depth_over. Test the fraction before inversion:
		   the last two words round to the same reciprocal. Words 0 and 1 give 1. */
		uint32_t nearer = port_relation(s, OP_FLESS, z, port_const_f(s, farthest));
		uint32_t fraction = port_clamp_between(s, z, PORT_DEPTH_STEP, 1.0f);
		return port_select(s, nearer, port_mul(s, step, port_inverse(s, fraction)), port_const_f(s, 0.0f));
	}
	/* A sky beyond the last word has reciprocal 0. It must still pass less
	   or equal against a clear to that word, in either depth format. */
	return port_shader_depth_fraction(s, port_clamp_between(s,
		port_mul(s, step, port_inverse(s, z)), 0.0f, farthest));
}

/* Builds the lighter fragment shader for the draw's pixel program or vertex color.
   It delays alpha and stipple tests until after texture reads because the card needs neighboring pixels to choose
   the mip level. It leaves depth to the card for early testing unless the draw and buffer need a depth conversion. */
uint32_t *port_light_fragment(struct port_shader_key const *key, size_t *count)
{
	struct port_fragment fragment;
	struct port_fragment *f = &fragment;
	struct port_spirv *s = &f->s;
	uint32_t interface[PORT_LIGHT_PARTS + 3], out[4], vector;
	int n;
	memset(f, 0, sizeof(*f));
	f->key = key;
	f->colors_relaxed = !port_light_chooses(key) && !port_light_averages(key);
	f->texels_relaxed = f->colors_relaxed && port_light_colors_alone(key);
	port_spirv_start(s);
	s->may_contract = 1;
	n = port_light_interface(f, interface);
	port_fragment_uniforms(f);
	port_fragment_textures(f);
	port_fragment_entry(f, interface, n, 0);
	port_light_loads(f);
	if (key->program)
		port_fragment_program(f, out);
	else
		memcpy(out, f->loaded[0], sizeof(out));
	s->relaxed = f->colors_relaxed;
	if (key->alpha_function)
		port_fragment_alpha_test(f, out[3]);
	s->relaxed = 0;
	if (key->stencils)
		out[0] = out[2];
	/* Subtract PORT_RASTER_NUDGE as the exact shader does, so that a value halfway between two steps goes down. Half
	   precision would lose so small a step, so neither the difference nor the shader's output is marked for it.
	   Programs recognized by port_light_averages also use full precision in the combiners. */
	vector = port_shader_color(s, out);
	if (key->stipple)
		port_shader_stipple(f, f->frag_coord);
	if (key->depth)
		PORT_OP(s, &s->code, OP_STORE, f->depth_output, port_light_depth(f));
	PORT_OP(s, &s->code, OP_STORE, f->output, vector);
	return port_shader_end(s, count);
}
