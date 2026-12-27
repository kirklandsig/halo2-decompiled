/* port/graphics/graphics_shader_light.c builds the lighter Vulkan shaders for small graphics chips
   (docs/shaders.md, "The lighter way").
   Start at port_shader_light_vertex for the shared vertex shader or port_light_fragment for the
   fragment shader built for each draw's shape.

   The card interpolates colors and coordinates, blends pixels and usually handles filtering and early
   depth tests. Both paths use the same code to generate the game's pixel program.
   A color channel can differ from the exact shader's result by a step or two out of 255. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_shader_internal.h"

/* what a corner hands on: its colours, its four places, and its fog factor */
#define PORT_LIGHT_PARTS 7
#define PORT_LIGHT_FOG 6

/* a name for a result that may be worked out in half precision (RelaxedPrecision):
   colours, never places */
static void port_light_relax(struct port_spirv *s, uint32_t id)
{
	PORT_OP(s, &s->notes, OP_DECORATE, id, DECORATION_RELAXED_PRECISION);
}

/* Builds the shared vertex shader that passes each corner's position, colors, coordinates and fog factor to the card.
   The position carries the corner's w for perspective interpolation or 1 for linear interpolation on the screen.
   It is marked Invariant because later lighting passes test for exactly the same depth. */
uint32_t *port_shader_light_vertex(size_t *count)
{
	struct port_spirv s;
	uint32_t outputs[PORT_LIGHT_PARTS + 1], interface[PORT_LIGHT_PARTS + 2], function, n = 0, first;
	uint32_t t_corners, t_block, p_block, p_vector, p_in_int, corners, vertex;
	int i;
	port_spirv_start(&s);
	for (i = 0; i <= PORT_LIGHT_PARTS; i++)
	{
		outputs[i] = interface[n++] = port_declare(&s, s.p_out_vec4, STORAGE_OUTPUT);
		if (i)
			PORT_OP(&s, &s.notes, OP_DECORATE, outputs[i], DECORATION_LOCATION, (uint32_t)i - 1);
	}
	PORT_OP(&s, &s.notes, OP_DECORATE, outputs[0], DECORATION_BUILT_IN, BUILT_IN_POSITION);
	PORT_OP(&s, &s.notes, OP_DECORATE, outputs[0], DECORATION_INVARIANT);
	p_in_int = port_new_id(&s);
	PORT_OP(&s, &s.globals, OP_POINTER, p_in_int, STORAGE_INPUT, s.t_int);
	vertex = interface[n++] = port_declare(&s, p_in_int, STORAGE_INPUT);
	PORT_OP(&s, &s.notes, OP_DECORATE, vertex, DECORATION_BUILT_IN, BUILT_IN_VERTEX_INDEX);
	t_corners = port_new_id(&s);
	t_block = port_new_id(&s);
	p_block = port_new_id(&s);
	p_vector = port_new_id(&s);
	PORT_OP(&s, &s.globals, OP_RUNTIME_ARRAY, t_corners, s.t_vec4);
	PORT_OP(&s, &s.notes, OP_DECORATE, t_corners, DECORATION_ARRAY_STRIDE, 16);
	PORT_OP(&s, &s.globals, OP_STRUCT, t_block, t_corners);
	PORT_OP(&s, &s.notes, OP_DECORATE, t_block, DECORATION_BUFFER_BLOCK);
	PORT_OP(&s, &s.notes, OP_MEMBER_DECORATE, t_block, 0, DECORATION_OFFSET, 0);
	PORT_OP(&s, &s.notes, OP_MEMBER_DECORATE, t_block, 0, DECORATION_NON_WRITABLE);
	PORT_OP(&s, &s.globals, OP_POINTER, p_block, STORAGE_UNIFORM, t_block);
	PORT_OP(&s, &s.globals, OP_POINTER, p_vector, STORAGE_UNIFORM, s.t_vec4);
	corners = port_declare(&s, p_block, STORAGE_UNIFORM);
	PORT_OP(&s, &s.notes, OP_DECORATE, corners, DECORATION_SET, 0);
	PORT_OP(&s, &s.notes, OP_DECORATE, corners, DECORATION_BINDING, 5);
	function = port_new_id(&s);
	port_spirv_head(&s, SHADER_VERTEX, function, interface, (int)n);
	PORT_OP(&s, &s.code, OP_FUNCTION, s.t_void, function, 0, s.t_function);
	PORT_OP(&s, &s.code, OP_LABEL, port_new_id(&s));
	first = port_binary_int(&s, OP_IMUL, port_load(&s, s.t_int, vertex),
		port_const_index(&s, PORT_PIXEL_CORNER_FLOATS / 4));
	for (i = 0; i <= PORT_LIGHT_PARTS; i++)
	{
		uint32_t pointer = port_new_id(&s);
		PORT_OP(&s, &s.code, OP_ACCESS, p_vector, pointer, corners, port_const_index(&s, 0),
			port_binary_int(&s, OP_IADD, first, port_const_index(&s, i)));
		PORT_OP(&s, &s.code, OP_STORE, outputs[i], port_load(&s, s.t_vec4, pointer));
	}
	PORT_OP(&s, &s.code, OP_RETURN);
	PORT_OP(&s, &s.code, OP_FUNCTION_END);
	return port_spirv_finish(&s, count);
}

/* ---- the texture reads ---- */

/* Tests whether the lighter shader uses the card's filter for this stage.
   The water's ripples need bytes 127 and 128 interpreted as 127 and -128 before filtering.
   Some flat textures also need a border color the card cannot supply. */
int port_light_filters(struct port_fragment const *f, DWORD stage)
{
	return f->key->light && !(f->key->fixed[stage] & PORT_FIXED_SET);
}

/* the type of a stage's image: flat (every shader has it), a cube map or a
   volume, made when first needed. *dimensions: how many coordinates it takes */
static uint32_t port_light_image_type(struct port_fragment *f, int kind, int *dimensions)
{
	struct port_spirv *s = &f->s;
	*dimensions = kind == PORT_LIGHT_FLAT ? 2 : 3;
	if (kind == PORT_LIGHT_FLAT)
		return f->sampled_types[0];
	if (!f->light_types[kind])
	{
		uint32_t t_image = port_new_id(s);
		PORT_OP(s, &s->globals, OP_IMAGE, t_image, s->t_float,
			kind == PORT_LIGHT_CUBE ? 3u : 2u /* 3D */, 0, 0, 0, 1, 0);
		f->light_types[kind] = port_new_id(s);
		PORT_OP(s, &s->globals, OP_SAMPLED_IMAGE, f->light_types[kind], t_image);
	}
	return f->light_types[kind];
}

/* a stage's variable of that type */
uint32_t port_light_sampler(struct port_fragment *f, DWORD stage)
{
	struct port_spirv *s = &f->s;
	uint32_t pointer = port_new_id(s);
	int dimensions;
	uint32_t type = port_light_image_type(f, PORT_LIGHT_KIND_OF(f->key->fixed[stage]), &dimensions);
	PORT_OP(s, &s->globals, OP_POINTER, pointer, STORAGE_RESOURCE, type);
	return port_declare(s, pointer, STORAGE_RESOURCE);
}

/* Sample the stage's image with the card's filter and put the four channels in out.
   wanted describes coord (normalised u,v, a cube direction or a volume position).
   kind describes the bound image. For a flat read, use the first cube face or volume slice.
   For a cube read from a flat image, use the coordinates on the selected face.
   port_vk_light_numbers supplies the scale and offset that recover each channel's value. */
void port_light_sample(struct port_fragment *f, DWORD stage, uint32_t const coord[3], int wanted, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	int const kind = PORT_LIGHT_KIND_OF(f->key->fixed[stage]);
	uint32_t place[3] = { coord[0], coord[1], wanted == PORT_LIGHT_FLAT ? 0 : coord[2] };
	uint32_t vector = port_new_id(s), texel, type;
	int dimensions, c;
	type = port_light_image_type(f, kind, &dimensions);
	if (wanted == PORT_LIGHT_FLAT && kind == PORT_LIGHT_VOLUME)
		place[2] = port_const_f(s, 0.0f);
	else if (wanted != PORT_LIGHT_CUBE && kind == PORT_LIGHT_CUBE)
	{
		uint32_t const one = port_const_f(s, 1.0f), two = port_const_f(s, 2.0f);
		place[0] = one;
		place[1] = port_sub(s, one, port_mul(s, coord[1], two));
		place[2] = port_sub(s, one, port_mul(s, coord[0], two));
	}
	else if (wanted == PORT_LIGHT_CUBE && kind != PORT_LIGHT_CUBE)
	{
		uint32_t valid;
		port_shader_cube_place(s, coord, place, &valid);
		place[2] = port_const_f(s, 0.0f);
	}
	if (dimensions == 2)
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec2, vector, place[0], place[1]);
	else
		PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec3, vector, place[0], place[1], place[2]);
	texel = port_new_id(s);
	s->relaxed = f->texels_relaxed;
	if (s->relaxed)
		port_light_relax(s, texel);

	/* For water (mode 6), choose the mip level from the coordinates before the ripples displace them. */
	if (f->level_place[0] && dimensions == 2)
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

/* a flat texture at u, v: for one whose coordinates are in texels, over its
   size (the draw's number; 1 for the others) */
void port_light_flat(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t const over[2] = { port_uniform(f, PORT_U_LIGHT_PLACE, (int)stage),
		port_uniform(f, PORT_U_LIGHT_PLACE + 1, (int)stage) };
	uint32_t const coord[3] = { port_mul(s, u, over[0]), port_mul(s, v, over[1]), 0 };
	int c;
	for (c = 0; c < 2 && f->level_place[0]; c++)
		f->level_place[c] = port_mul(s, f->level_place[c], over[c]);
	port_light_sample(f, stage, coord, PORT_LIGHT_FLAT, out);
}

/* a shadow map at u, v: the four depths round the place in one read (a gather),
   each compared with the reference, and the four answers weighed as the filter
   weighs texels. The gather is made at the corner the four share, so that they
   are the ones the weights belong to however the card rounds a place */
void port_light_shadow(struct port_fragment *f, DWORD stage, uint32_t u, uint32_t v, uint32_t out[4])
{
	struct port_spirv *s = &f->s;
	uint32_t const half = port_const_f(s, 0.5f), one = port_const_f(s, 1.0f);
	uint32_t const coord[2] = { u, v };
	uint32_t place[2], weight[2], corner = port_new_id(s), four = port_new_id(s), tap[4], top, bottom, lit;
	int const at = PORT_U_TEXEL + 3 * (int)stage;
	int dimensions, k, c;
	uint32_t const type = port_light_image_type(f, PORT_LIGHT_FLAT, &dimensions);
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
		port_const_index(s, 0));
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

/* its inputs and outputs. How many variables */
static int port_light_interface(struct port_fragment *f, uint32_t interface[PORT_LIGHT_PARTS + 3])
{
	struct port_spirv *s = &f->s;
	int n = 0, i;
	for (i = 0; i < PORT_LIGHT_PARTS; i++)
	{
		f->inputs[i] = 0;
		if (i >= 2 && i < PORT_LIGHT_FOG && !f->key->modes[i - 2])
			continue;
		f->inputs[i] = interface[n++] = port_declare(s, s->p_in_vec4, STORAGE_INPUT);
		PORT_OP(s, &s->notes, OP_DECORATE, f->inputs[i], DECORATION_LOCATION, (uint32_t)i);
		if (i < 2 && f->colours_relaxed)
			port_light_relax(s, f->inputs[i]);
	}
	f->output = interface[n++] = port_declare(s, s->p_out_vec4, STORAGE_OUTPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, f->output, DECORATION_LOCATION, 0);
	f->frag_coord = interface[n++] = port_declare(s, s->p_in_vec4, STORAGE_INPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, f->frag_coord, DECORATION_BUILT_IN, BUILT_IN_FRAG_COORD);
	if (f->key->depth)
	{
		f->depth_output = interface[n++] = port_declare(s, s->p_out_float, STORAGE_OUTPUT);
		PORT_OP(s, &s->notes, OP_DECORATE, f->depth_output, DECORATION_BUILT_IN, BUILT_IN_FRAG_DEPTH);
	}
	return n;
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
		uint32_t *to = f->loaded[i == PORT_LIGHT_FOG ? 9 : i];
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
	DWORD const stages = (key->combiners & 0xff) < 8 ? key->combiners & 0xff : 8;
	DWORD k;
	for (k = 0; k < stages; k++)
		if ((key->stage_rgb_out[k] | key->stage_alpha_out[k]) & 0x4000)
			return 1;
	return 0;
}

/* Whether half of a combiner stage, its colors or its alpha, takes the mean of two numbers: both times one and the sum
   halved, or both times one half and added. */
static int port_light_mean(DWORD inputs, DWORD outputs)
{
	DWORD const weights = inputs & 0x00ff00ffu, one = 0x00200020u, one_half = 0x00a000a0u;
	int const added = (outputs & 0xf00) != 0, halved = (outputs >> 15 & 7) == 6;
	return added && weights == (halved ? one : one_half);
}

/* Whether the pixel program averages. The game's blurs do, over and over on the same picture: the glow, the depth of
   field, the rays of a light, a shadow's soft edge. A mean often lies halfway between two steps of a color and has to
   go down (PORT_RASTER_NUDGE). Half precision moves it by up to 64 times the nudge, up as often as down, and a picture
   grows brighter with each pass. So such a program is worked out in full precision too. */
static int port_light_averages(struct port_shader_key const *key)
{
	DWORD const stages = (key->combiners & 0xff) < 8 ? key->combiners & 0xff : 8;
	DWORD k;
	for (k = 0; k < stages; k++)
		if (port_light_mean(key->stage_rgb_in[k], key->stage_rgb_out[k]) ||
			port_light_mean(key->stage_alpha_in[k], key->stage_alpha_out[k]))
			return 1;
	return 0;
}

/* Tests whether every stage uses a mode that allows half-precision texels.
   These modes never use a texel to locate another texture read. */
static int port_light_colours_alone(struct port_shader_key const *key)
{
	int stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (key->modes[stage] > 4)
			return 0;
	return 1;
}

/* Builds the lighter fragment shader for the draw's pixel program or vertex color.
   It delays alpha and stipple tests until after texture reads because the card needs neighboring pixels to choose
   the mip level. It leaves depth to the card for early testing unless the draw and buffer need a depth conversion. */
uint32_t *port_light_fragment(struct port_shader_key const *key, size_t *count)
{
	struct port_fragment fragment;
	struct port_fragment *f = &fragment;
	struct port_spirv *s = &f->s;
	uint32_t interface[PORT_LIGHT_PARTS + 3], out[4], function, vector, nudge;
	int n;
	memset(f, 0, sizeof(*f));
	f->key = key;
	f->colours_relaxed = !port_light_chooses(key) && !port_light_averages(key);
	f->texels_relaxed = f->colours_relaxed && port_light_colours_alone(key);
	port_spirv_start(s);
	s->light = 1;
	n = port_light_interface(f, interface);
	port_fragment_uniforms(f);
	port_fragment_textures(f);
	function = port_new_id(s);
	port_spirv_head(s, SHADER_FRAGMENT, function, interface, n);
	PORT_OP(s, &s->head, OP_MODE, function, 7);                               /* OriginUpperLeft */
	if (key->depth)
		PORT_OP(s, &s->head, OP_MODE, function, 12);                          /* DepthReplacing */
	PORT_OP(s, &s->code, OP_FUNCTION, s->t_void, function, 0, s->t_function);
	PORT_OP(s, &s->code, OP_LABEL, port_new_id(s));
	port_light_loads(f);
	if (key->program)
		port_fragment_program(f, out);
	else
		memcpy(out, f->loaded[0], sizeof(out));
	s->relaxed = f->colours_relaxed;
	if (key->alpha_function)
		port_fragment_alpha_test(f, out[3]);
	s->relaxed = 0;
	if (key->stencils)
		out[0] = out[2];
	/* Subtract PORT_RASTER_NUDGE as the exact shader does, so that a value halfway between two steps goes down. Half
	   precision would lose so small a step, so neither the difference nor the shader's output is marked for it. A
	   program that has to give such values exactly is worked out in full before it comes here (port_light_averages). */
	nudge = port_const_f(s, PORT_RASTER_NUDGE);
	for (n = 0; n < 4; n++)
		out[n] = port_sub(s, out[n], nudge);
	vector = port_new_id(s);
	PORT_OP(s, &s->code, OP_CONSTRUCT, s->t_vec4, vector, out[0], out[1], out[2], out[3]);
	if (key->stipple)
		port_shader_stipple(f, f->frag_coord);
	if (key->depth)
	{
		/* Stop at the largest depth word, one step short of 1. A cleared buffer holds that word, and the sky, which can
		   lie past it, passes the test for that depth or less. */
		uint32_t z = port_extract(s, port_load(s, s->t_vec4, f->frag_coord), 2);
		PORT_OP(s, &s->code, OP_STORE, f->depth_output, port_clamp_between(s,
			port_mul(s, port_const_f(s, PORT_DEPTH_STEP), port_inverse(s, z)), 0.0f, 1.0f - PORT_DEPTH_STEP));
	}
	PORT_OP(s, &s->code, OP_STORE, f->output, vector);
	PORT_OP(s, &s->code, OP_RETURN);
	PORT_OP(s, &s->code, OP_FUNCTION_END);
	return port_spirv_finish(s, count);
}
