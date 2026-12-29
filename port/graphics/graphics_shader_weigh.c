/* port/graphics/graphics_shader_weigh.c generates the fragment shader's interpolation of colors,
   texture coordinates and fog from the three corners in the buffer.

   Start with port_shader_weigh. It emits two branches and joins their results in loaded.
   The arithmetic follows port_raster_plain_weigh in graphics_raster_plain.c in the same order.
   When all three w values are positive and are not all equal, use perspective weights
   from the three edges. Otherwise interpolate linearly across the screen using planes. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_shader_internal.h"

/* ---- whole numbers wider than 32 bits ----

   An edge at a pixel (port_edge) has more than 32 bits, and not every card has 64-bit integers, so it is worked out in
   pairs of 32-bit ones. The corners and the pixel lie within the guard lines (PORT_GUARD), below 2 to the 19 steps
   either way. So a difference is below 2 to the 20, a product below 2 to the 40 and an edge below 2 to the 41. */

struct port_whole64
{
	uint32_t low, high;           /* the low and the high 32 bits (the high ones carry the sign) */
};

/* a times b, signed, to its whole 64 bits */
static struct port_whole64 port_whole64_product(struct port_spirv *s, uint32_t a, uint32_t b)
{
	struct port_whole64 w;
	uint32_t pair = port_new_id(s);
	if (!s->t_int_pair)
	{
		s->t_int_pair = port_new_id(s);
		PORT_OP(s, &s->globals, OP_STRUCT, s->t_int_pair, s->t_int, s->t_int);
	}
	PORT_OP(s, &s->code, OP_SMUL_EXTENDED, s->t_int_pair, pair, a, b);
	w.low = port_new_id(s);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, w.low, pair, 0);
	w.high = port_new_id(s);
	PORT_OP(s, &s->code, OP_EXTRACT, s->t_int, w.high, pair, 1);
	return w;
}

/* Emits shader instructions that subtract b from a, borrowing from the high word when the low words require it. */
static struct port_whole64 port_whole64_sub(struct port_spirv *s, struct port_whole64 a, struct port_whole64 b)
{
	struct port_whole64 w;
	uint32_t borrow = port_relation(s, OP_ULESS, a.low, b.low);
	w.low = port_binary_int(s, OP_ISUB, a.low, b.low);
	w.high = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_ISUB, a.high, b.high),
		port_select_int(s, borrow, port_const_int(s, 1), port_const_int(s, 0)));
	return w;
}

/* port_edge: (bx - ax) * (py - ay) - (by - ay) * (px - ax), each place a 32-bit integer in steps */
static struct port_whole64 port_whole64_edge(struct port_spirv *s, uint32_t ax, uint32_t ay, uint32_t bx, uint32_t by,
	uint32_t px, uint32_t py)
{
	return port_whole64_sub(s,
		port_whole64_product(s, port_binary_int(s, OP_ISUB, bx, ax), port_binary_int(s, OP_ISUB, py, ay)),
		port_whole64_product(s, port_binary_int(s, OP_ISUB, by, ay), port_binary_int(s, OP_ISUB, px, ax)));
}

/* Emits shader instructions that convert an integer of magnitude below 2^46 to the nearest float, ties to even.
   The shader splits the integer into a * 2^22 + b, where a is signed and b holds the low 22 bits.
   Both parts and the product are exact as floats. Only the addition rounds. */
static uint32_t port_whole64_to_float(struct port_spirv *s, struct port_whole64 w)
{
	uint32_t a = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, w.high, port_const_int(s, 10)),
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, w.low, port_const_int(s, 22)));
	uint32_t b = port_binary_int(s, OP_BITWISE_AND, w.low, port_const_bits(s, 0x3fffff));
	return port_add(s, port_mul(s, port_unary(s, OP_CONVERT_S_TO_F, s->t_float, a), port_const_f(s, 4194304.0f)),
		port_unary(s, OP_CONVERT_S_TO_F, s->t_float, b));
}

/* ---- the corners' numbers at the pixel ---- */

struct port_weighing
{
	uint32_t base[3];             /* each corner's first vector of four floats */
	uint32_t through_w;           /* the triangle is weighed through 1/w */
	/* by the planes: the corners' differences, one over the planes' denominator, and the pixel's distance from the
	   first corner */
	uint32_t dx01, dy01, dx20, dy20, inverse, across, down;
	uint32_t share[3];            /* through 1/w: each corner's share */
};

/* Returns the id of a corner's four-float vector. It reuses a previous load while its result is available
   to the current block (port_shader_weigh manages the cache across branches). */
static uint32_t port_shader_corner_vector(struct port_fragment *f, struct port_weighing const *g, int corner,
	int vector)
{
	struct port_spirv *s = &f->s;
	uint32_t *kept = &f->corner_vectors[corner][vector];
	if (!*kept)
	{
		uint32_t pointer = port_new_id(s);
		PORT_OP(s, &s->code, OP_ACCESS, f->p_corner_vector, pointer, f->corners, port_const_int(s, 0),
			port_binary_int(s, OP_IADD, g->base[corner], port_const_int(s, vector)));
		*kept = port_load(s, s->t_vec4, pointer);
	}
	return *kept;
}

/* a corner's float, by its PORT_PIXEL_CORNER_ number */
static uint32_t port_shader_corner_number(struct port_fragment *f, struct port_weighing const *g, int corner, int field)
{
	return port_extract(&f->s, port_shader_corner_vector(f, g, corner, field / 4), field % 4);
}

/* one part by its plane: the first corner's value, plus its changes across and down times the pixel's distance from
   that corner */
static uint32_t port_shader_weigh_by_plane(struct port_fragment *f, struct port_weighing const *g, int field)
{
	struct port_spirv *s = &f->s;
	uint32_t a[3], da01, da20, dadx, dady;
	int i;
	for (i = 0; i < 3; i++)
		a[i] = port_shader_corner_number(f, g, i, field);
	da01 = port_sub(s, a[0], a[1]);
	da20 = port_sub(s, a[2], a[0]);
	dadx = port_mul(s, port_sub(s, port_mul(s, da01, g->dy20), port_mul(s, g->dy01, da20)), g->inverse);
	dady = port_mul(s, port_sub(s, port_mul(s, da20, g->dx01), port_mul(s, g->dx20, da01)), g->inverse);
	return port_add(s, port_add(s, a[0], port_mul(s, dadx, g->across)), port_mul(s, dady, g->down));
}

/* one part through 1/w: the corners' values times their shares */
static uint32_t port_shader_weigh_by_shares(struct port_fragment *f, struct port_weighing const *g, int field)
{
	struct port_spirv *s = &f->s;
	uint32_t a[3];
	int i;
	for (i = 0; i < 3; i++)
		a[i] = port_shader_corner_number(f, g, i, field);
	return port_add(s, port_add(s, port_mul(s, a[0], g->share[0]), port_mul(s, a[1], g->share[1])),
		port_mul(s, a[2], g->share[2]));
}

/* the parts the weighing gives: the colour, the specular colour, the four stages' four coordinates, the fog factor */
#define PORT_WEIGHED_PARTS 25

/* The two interpolation paths read consecutive fields, including the single fog factor. */
typedef char port_check_weighed_fields[PORT_PIXEL_CORNER_SPECULAR == PORT_PIXEL_CORNER_COLOR + 4 &&
	PORT_PIXEL_CORNER_TEXTURE == PORT_PIXEL_CORNER_SPECULAR + 4 &&
	PORT_PIXEL_CORNER_FOG == PORT_PIXEL_CORNER_TEXTURE + 4 * PORT_TEXTURE_STAGES &&
	PORT_PIXEL_CORNER_FOG == PORT_PIXEL_CORNER_COLOR + PORT_WEIGHED_PARTS - 1 ? 1 : -1];

/* Emits shader instructions for each corner's perspective weight at the pixel and stores the result IDs in g->share.
   Each weight starts as the opposite edge value times the signed reciprocal area and the corner's 1/w.
   A positive sum scales the weights to sum to one. x and y are in raster steps. column and row are in pixels. */
static void port_shader_shares(struct port_fragment *f, struct port_weighing *g,
	uint32_t const x[3], uint32_t const y[3], uint32_t column, uint32_t row, uint32_t over_area)
{
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_const_f(s, 0.0f);
	uint32_t corner_x[3], corner_y[3], pixel_x, pixel_y, sum;
	struct port_whole64 edges[3];
	int i;
	/* the places as whole steps: the corners', and the pixel's middle */
	for (i = 0; i < 3; i++)
	{
		corner_x[i] = port_to_whole_in_range(s, x[i]);
		corner_y[i] = port_to_whole_in_range(s, y[i]);
	}
	pixel_x = port_binary_int(s, OP_IMUL, port_to_whole_small(s, column), port_const_bits(s, PORT_RASTER_STEP));
	pixel_y = port_binary_int(s, OP_IMUL, port_to_whole_small(s, row), port_const_bits(s, PORT_RASTER_STEP));
	edges[2] = port_whole64_edge(s, corner_x[0], corner_y[0], corner_x[1], corner_y[1], pixel_x, pixel_y);
	edges[0] = port_whole64_edge(s, corner_x[1], corner_y[1], corner_x[2], corner_y[2], pixel_x, pixel_y);
	edges[1] = port_whole64_edge(s, corner_x[2], corner_y[2], corner_x[0], corner_y[0], pixel_x, pixel_y);
	for (i = 0; i < 3; i++)
	{
		uint32_t edge = port_whole64_to_float(s, edges[i]);
		uint32_t over_w = port_shader_corner_number(f, g, i, PORT_PIXEL_CORNER_OVER_W);
		g->share[i] = port_mul(s, port_mul(s, edge, over_area), over_w);
	}
	sum = port_add(s, port_add(s, g->share[0], g->share[1]), g->share[2]);
	sum = port_select(s, port_relation(s, OP_FGREATER, sum, zero), port_inverse(s, sum), zero);
	for (i = 0; i < 3; i++)
		g->share[i] = port_mul(s, g->share[i], sum);
}

/* Emits shader instructions to interpolate colors, texture coordinates and fog as the software rasterizer does.
   Stores the result IDs in loaded. Three of the IDs already there identify values that are flat across the triangle.
   The triangle input holds the first corner's offset in floats at [1], the interpolation
   method at [2] (1 for perspective weights, 0 for planes) and the reciprocal of the
   signed area or plane denominator at [3].
   Returns the label where the branches rejoin. */
uint32_t port_shader_weigh(struct port_fragment *f, uint32_t loaded[PORT_FRAGMENT_INPUTS][4], uint32_t frag_coord)
{
	struct port_spirv *s = &f->s;
	uint32_t const *triangle = loaded[PORT_SHADER_TRIANGLE_INPUT];
	struct port_weighing g;
	uint32_t place = port_load(s, s->t_vec4, frag_coord), half = port_const_f(s, 0.5f);
	uint32_t column = port_sub(s, port_extract(s, place, 0), half), row = port_sub(s, port_extract(s, place, 1), half);
	uint32_t x[3], y[3], fx[3], fy[3], vectors_per_corner = port_const_int(s, PORT_PIXEL_CORNER_FLOATS / 4);
	uint32_t before[3][PORT_PIXEL_CORNER_FLOATS / 4];
	uint32_t by_w = port_new_id(s), by_plane = port_new_id(s), merged = port_new_id(s);
	uint32_t shared[PORT_WEIGHED_PARTS], planed[PORT_WEIGHED_PARTS];
	int i, k;
	g.through_w = port_relation(s, OP_FGREATER, triangle[2], half);
	/* each corner's first vector: its first float's number, a multiple of 4, over 4 */
	g.base[0] = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, port_to_whole_in_range(s, triangle[1]), port_const_int(s, 2));
	g.base[1] = port_binary_int(s, OP_IADD, g.base[0], vectors_per_corner);
	g.base[2] = port_binary_int(s, OP_IADD, g.base[1], vectors_per_corner);

	/* x and y hold raster steps for the perspective branch or window coordinates for the plane branch.
	   The plane branch uses fx and fy relative to the centre of pixel (0, 0). */
	memset(f->corner_vectors, 0, sizeof(f->corner_vectors));
	for (i = 0; i < 3; i++)
	{
		x[i] = port_shader_corner_number(f, &g, i, PORT_PIXEL_CORNER_X);
		y[i] = port_shader_corner_number(f, &g, i, PORT_PIXEL_CORNER_Y);
		fx[i] = port_sub(s, x[i], half);
		fy[i] = port_sub(s, y[i], half);
	}
	memcpy(before, f->corner_vectors, sizeof(before));
	PORT_OP(s, &s->code, OP_MERGE, merged, 0);
	PORT_OP(s, &s->code, OP_BRANCH_IF, g.through_w, by_w, by_plane);
	/* through 1/w */
	PORT_OP(s, &s->code, OP_LABEL, by_w);
	port_shader_shares(f, &g, x, y, column, row, triangle[3]);
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
		shared[k] = port_shader_weigh_by_shares(f, &g, PORT_PIXEL_CORNER_COLOR + k);
	PORT_OP(s, &s->code, OP_BRANCH, merged);

	/* The plane branch can reuse only the vectors loaded before the branch. */
	memcpy(f->corner_vectors, before, sizeof(before));
	PORT_OP(s, &s->code, OP_LABEL, by_plane);
	g.dx01 = port_sub(s, fx[0], fx[1]);
	g.dy01 = port_sub(s, fy[0], fy[1]);
	g.dx20 = port_sub(s, fx[2], fx[0]);
	g.dy20 = port_sub(s, fy[2], fy[0]);
	g.inverse = triangle[3];
	g.across = port_sub(s, column, fx[0]);
	g.down = port_sub(s, row, fy[0]);
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
		planed[k] = port_shader_weigh_by_plane(f, &g, PORT_PIXEL_CORNER_COLOR + k);
	PORT_OP(s, &s->code, OP_BRANCH, merged);

	/* At the join, discard cached loads and select each component from the branch that ran. */
	PORT_OP(s, &s->code, OP_LABEL, merged);
	memset(f->corner_vectors, 0, sizeof(f->corner_vectors));
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
	{
		uint32_t value = port_new_id(s);
		int input = k == PORT_WEIGHED_PARTS - 1 ? PORT_SHADER_FOG_INPUT : k / 4;
		PORT_OP(s, &s->code, OP_PHI, s->t_float, value, shared[k], by_w, planed[k], by_plane);
		loaded[input][k % 4] = value;
	}
	return merged;
}
