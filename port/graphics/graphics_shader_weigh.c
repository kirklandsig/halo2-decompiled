/* port/graphics/graphics_shader_weigh.c: a fragment shader's colours and coordinates at the pixel,
   weighed from the triangle's three corners. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_shader_internal.h"

/* ---- the colours and coordinates at a pixel, weighed as the software
   rasteriser weighs them (graphics_raster.c's port_raster_band), from the
   triangle's three corners read back from the corners' buffer; every
   step kept apart (NoContraction) and in the software path's order, so
   both paths give a pixel the same numbers ---- */

struct port_weighing;
static uint32_t port_shader_corner_number(struct port_fragment *f, struct port_weighing const *g, int corner,
	int field);

/* ---- whole numbers wider than 32 bits, in pairs of 32-bit integers:
   port_edge's products and differences (places in steps within the guard
   lines: below 2 to the 21 each, so the products and the edge below 2 to
   the 45) and their conversion to a float, rounded to the nearest (ties to
   even) as the software path's (float) of a long long is. Core SPIR-V
   only: no 64-bit integers or floats in the shaders, so any host device
   weighs the same way ---- */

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

/* a less b: the low words' difference, and the high words' less the
   borrow out of the low ones */
static struct port_whole64 port_whole64_sub(struct port_spirv *s, struct port_whole64 a, struct port_whole64 b)
{
	struct port_whole64 w;
	uint32_t borrow = port_relation(s, OP_ULESS, a.low, b.low);
	w.low = port_binary_int(s, OP_ISUB, a.low, b.low);
	w.high = port_binary_int(s, OP_ISUB, port_binary_int(s, OP_ISUB, a.high, b.high),
		port_select_int(s, borrow, port_const_index(s, 1), port_const_index(s, 0)));
	return w;
}

/* port_edge: (bx - ax) * (py - ay) - (by - ay) * (px - ax), each place a
   32-bit integer in steps */
static struct port_whole64 port_whole64_edge(struct port_spirv *s, uint32_t ax, uint32_t ay, uint32_t bx, uint32_t by,
	uint32_t px, uint32_t py)
{
	return port_whole64_sub(s,
		port_whole64_product(s, port_binary_int(s, OP_ISUB, bx, ax), port_binary_int(s, OP_ISUB, py, ay)),
		port_whole64_product(s, port_binary_int(s, OP_ISUB, by, ay), port_binary_int(s, OP_ISUB, px, ax)));
}

/* a wide number to the nearest float, ties to even. The numbers given are port_edge's (the corners
   and the pixel within the guard lines, below 2 to the 20 in steps either way: an edge below 2 to
   the 43 either way), and any number below 2 to the 46 either way is A times 2 to the 22 plus B,
   where A is the number shifted down by 22 bits with its sign (the high word's low bits and the low
   word's top 10: below 2 to the 24 either way) and B the low word's low 22 bits (0 or more). A and
   B are floats exactly, A times 2 to the 22 too, so their one addition rounds the exact number
   once, to the nearest, ties to even; 0 as +0 */
static uint32_t port_whole64_to_float(struct port_spirv *s, struct port_whole64 w)
{
	uint32_t a = port_binary_int(s, OP_BITWISE_OR,
		port_binary_int(s, OP_SHIFT_LEFT_LOGICAL, w.high, port_const_index(s, 10)),
		port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, w.low, port_const_index(s, 22)));
	uint32_t b = port_binary_int(s, OP_BITWISE_AND, w.low, port_const_i(s, 0x3fffff));
	return port_add(s, port_mul(s, port_unary(s, OP_CONVERT_S_TO_F, s->t_float, a), port_const_f(s, 4194304.0f)),
		port_unary(s, OP_CONVERT_S_TO_F, s->t_float, b));
}

struct port_weighing
{
	uint32_t base[3];             /* each corner's first vector of four floats */
	uint32_t through_w;           /* the triangle is weighed through 1/w */
	uint32_t dx01, dy01, dx20, dy20, inverse, across, down;   /* the planes' numbers */
	uint32_t share[3];            /* each corner's share through 1/w */
};

/* the corners' buffer read a vector of four floats at a time. A corner is a whole number of vectors
   (the backend puts each triangle on a whole triangle's step: three corners of
   PORT_PIXEL_CORNER_FLOATS, 32, then its record), so its field is part field % 4 of its vector
   field / 4. Each vector is read once in a block and kept (corner_vectors; port_shader_weigh keeps
   those read before its branch for both sides, and forgets those one side read before the other
   side) */
static uint32_t port_shader_corner_vector(struct port_fragment *f, struct port_weighing const *g, int corner,
	int vector)
{
	struct port_spirv *s = &f->s;
	uint32_t *kept = &f->corner_vectors[corner][vector];
	if (!*kept)
	{
		uint32_t pointer = port_new_id(s);
		PORT_OP(s, &s->code, OP_ACCESS, f->p_corner_vector, pointer, f->corners, port_const_index(s, 0),
			port_binary_int(s, OP_IADD, g->base[corner], port_const_index(s, vector)));
		*kept = port_load(s, s->t_vec4, pointer);
	}
	return *kept;
}

/* a corner's float: its field (port_shader_corner_vector) */
static uint32_t port_shader_corner_number(struct port_fragment *f, struct port_weighing const *g, int corner, int field)
{
	return port_extract(&f->s, port_shader_corner_vector(f, g, corner, field / 4), field % 4);
}

/* one part at the pixel: on a triangle with one w, the part's plane
   (the first corner's value plus its changes across and down times the
   pixel's distance from that corner); through 1/w, the corners' values
   times their shares. Each is worked out on its own side of a branch on
   the triangle's flag, so a pixel works out only the one its triangle
   takes */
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

/* the parts the weighing gives: the colour, the specular colour, the
   four stages' four coordinates, the fog factor (loaded[0] to [5], and
   [9]'s first) */
#define PORT_WEIGHED_PARTS 25

static int port_weighed_field(int k, int *row, int *part)
{
	if (k < 24)
	{
		*row = k / 4;
		*part = k % 4;
		return k < 4 ? PORT_PIXEL_CORNER_COLOR + k : k < 8 ? PORT_PIXEL_CORNER_SPECULAR + (k - 4) :
			PORT_PIXEL_CORNER_TEXTURE + (k - 8);
	}
	*row = 9;
	*part = 0;
	return PORT_PIXEL_CORNER_FOG;
}

/* the pixel's shares of the three corners (through 1/w): corner k's is the edge opposite it (the edge from the corner
   after it to the one after that), its sign turned for a triangle turned the other way, as port_raster_band's order
   turns it. x, y: the corners' places; column, row: the pixel's; over_area: one over the area's size, with the area's
   sign */
static void port_shader_shares(struct port_fragment *f, struct port_weighing *g, uint32_t const x[3], uint32_t const y[3],
	uint32_t column, uint32_t row, uint32_t over_area)
{
	struct port_spirv *s = &f->s;
	uint32_t const zero = port_const_f(s, 0.0f);
	uint32_t X[3], Y[3], P, Q, sum;
	struct port_whole64 E[3];
	int i;
	/* the places in steps as integers: the corners' (whole steps, from port_raster_snap, on a triangle weighed through
	   1/w) and the pixel's centre (the whole pixel times the step) */
	for (i = 0; i < 3; i++)
	{
		X[i] = port_to_whole_far(s, x[i]);
		Y[i] = port_to_whole_far(s, y[i]);
	}
	P = port_binary_int(s, OP_IMUL, port_to_whole_small(s, column), port_const_i(s, PORT_RASTER_STEP));
	Q = port_binary_int(s, OP_IMUL, port_to_whole_small(s, row), port_const_i(s, PORT_RASTER_STEP));
	E[2] = port_whole64_edge(s, X[0], Y[0], X[1], Y[1], P, Q);
	E[0] = port_whole64_edge(s, X[1], Y[1], X[2], Y[2], P, Q);
	E[1] = port_whole64_edge(s, X[2], Y[2], X[0], Y[0], P, Q);
	/* one over the area's size, as the software path works it out once a triangle, and each corner's one over w: the
	   backend worked them out for the triangle (the record's, flat, and the corner's). The edge turned with a triangle
	   turned the other way times one over the size is the edge times one over the size turned, as a float turned is
	   exact */
	for (i = 0; i < 3; i++)
	{
		uint32_t edge = port_whole64_to_float(s, E[i]);
		uint32_t over_w = port_shader_corner_number(f, g, i, PORT_PIXEL_CORNER_OVER_W);
		g->share[i] = port_mul(s, port_mul(s, edge, over_area), over_w);
	}
	sum = port_add(s, port_add(s, g->share[0], g->share[1]), g->share[2]);
	sum = port_select(s, port_relation(s, OP_FGREATER, sum, zero), port_inverse(s, sum), zero);
	for (i = 0; i < 3; i++)
		g->share[i] = port_mul(s, g->share[i], sum);
}

/* the colour, the specular colour, the four texture coordinates and the fog factor at the pixel, in place
   of the host device's weighing of the inputs (loaded 0 to 5 and 9's first part). Where the triangle's first
   corner starts in the buffer (in floats) and whether it is weighed through 1/w come flat (input 8, its
   second and third parts). Through 1/w: the edges at the pixel in steps (exactly, in pairs of 32-bit
   integers), each to a float, times one over the area and the corner's 1/w, over their sum; with one w: the
   planes the software path works out per triangle, from the corners' places less a half. Each on its own side
   of a branch on the triangle's flag. Returns the label of the block the code goes on in. */
uint32_t port_shader_weigh(struct port_fragment *f, uint32_t loaded[PORT_FRAGMENT_INPUTS][4], uint32_t frag_coord)
{
	struct port_spirv *s = &f->s;
	struct port_weighing g;
	uint32_t place = port_load(s, s->t_vec4, frag_coord), half = port_const_f(s, 0.5f);
	uint32_t column = port_sub(s, port_extract(s, place, 0), half), row = port_sub(s, port_extract(s, place, 1), half);
	uint32_t x[3], y[3], fx[3], fy[3], corner_vectors = port_const_index(s, PORT_PIXEL_CORNER_FLOATS / 4);
	uint32_t before[3][PORT_PIXEL_CORNER_FLOATS / 4];
	uint32_t by_w = port_new_id(s), by_plane = port_new_id(s), merged = port_new_id(s);
	uint32_t shared[PORT_WEIGHED_PARTS], planed[PORT_WEIGHED_PARTS];
	int i, k, r, c;
	g.through_w = port_relation(s, OP_FGREATER, loaded[8][2], half);
	/* the first corner's first vector: its first float's number (a
	   multiple of 4) over 4 */
	g.base[0] = port_binary_int(s, OP_SHIFT_RIGHT_LOGICAL, port_to_whole_far(s, loaded[8][1]), port_const_index(s, 2));
	g.base[1] = port_binary_int(s, OP_IADD, g.base[0], corner_vectors);
	g.base[2] = port_binary_int(s, OP_IADD, g.base[1], corner_vectors);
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
	PORT_OP(s, &s->code, OP_LABEL, by_w);
	port_shader_shares(f, &g, x, y, column, row, loaded[8][3]);
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
		shared[k] = port_shader_weigh_by_shares(f, &g, port_weighed_field(k, &r, &c));
	PORT_OP(s, &s->code, OP_BRANCH, merged);
	/* the planes (one w): the vectors read before the branch alone */
	memcpy(f->corner_vectors, before, sizeof(before));
	PORT_OP(s, &s->code, OP_LABEL, by_plane);
	g.dx01 = port_sub(s, fx[0], fx[1]);
	g.dy01 = port_sub(s, fy[0], fy[1]);
	g.dx20 = port_sub(s, fx[2], fx[0]);
	g.dy20 = port_sub(s, fy[2], fy[0]);
	/* (one over the planes' denominator, worked out by graphics_vulkan.c
	   once a triangle, as the software path has it) */
	g.inverse = loaded[8][3];
	g.across = port_sub(s, column, fx[0]);
	g.down = port_sub(s, row, fy[0]);
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
		planed[k] = port_shader_weigh_by_plane(f, &g, port_weighed_field(k, &r, &c));
	PORT_OP(s, &s->code, OP_BRANCH, merged);
	PORT_OP(s, &s->code, OP_LABEL, merged);
	memset(f->corner_vectors, 0, sizeof(f->corner_vectors));
	for (k = 0; k < PORT_WEIGHED_PARTS; k++)
	{
		uint32_t value = port_new_id(s);
		port_weighed_field(k, &r, &c);
		PORT_OP(s, &s->code, OP_PHI, s->t_float, value, shared[k], by_w, planed[k], by_plane);
		loaded[r][c] = value;
	}
	return merged;
}
