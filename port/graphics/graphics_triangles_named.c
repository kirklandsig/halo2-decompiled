/* port/graphics/graphics_triangles_named.c: Builds a list of triangles for
   both drawing paths. Each triangle holds three vertex numbers.

   Start at port_assemble_named. It returns 1 with the list after clipping,
   culling and rounding to the raster step. On 0, the original vertex
   positions and triangle counts are intact. Some unfinished vertices
   may now have their other results. The caller calls port_vertices_finish_all
   before using port_assemble if the vertices came unfinished.

   A triangle written out has 348 bytes, its three corners' numbers 12. The long
   way (graphics_target_draw.c) writes every triangle of a draw out, copies the
   list at each cut and looks through it for each later step. Here we work with
   the original vertices and write out only the triangles a cut may touch,
   one at a time. We append the corners left after clipping to the draw's
   original vertex list. In a level most draws that need a cut need it
   in a few triangles alone (the ground at the player's feet, a wall beside the
   view).

   The answer is the long way's list, triangle for triangle:

   - every vertex, once: whether a cut may touch it, its place at the 1/256 step
     the pixels are covered by, the sides of the draw's rectangle it lies past, and
     whether a texture coordinate the draw reads is a number. No cut touches a
     vertex whose x, y, z and w are finite, whose w is past the eye's plane and the
     near plane that cuts the draw, whose x and y lie within PORT_GUARD of 0 and,
     where the draw is cut at the depth range, whose z lies in it;
   - every triangle, up to four at a time for lists and strips: the cull, on the places
     before the step, and the triangles with two corners at one place
     (port_cull_drops, port_cull_coincident_corners: the same steps, a lane each);
   - a triangle with a corner a cut may touch: marked, and once all are known written
     out, cut at the near plane, the depth range or the eye's plane as its depth test
     asks, culled, cut at the guard lines by the calls the device makes for a whole
     list, which treat each triangle by itself. One whose three corners all lie before
     the near plane, which that cut drops whole, is counted as cut and no more.

   Only a cut needs more of a vertex than where it lies before the list is ready.
   A draw's vertices may come without the rest (port_vertices_unfinished): those of
   the triangles to cut get it here, and those of the triangles left get it in port_named_finish. */

#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_triangles_internal.h"

/* a vertex's marks: bits 0 to 3, the sides of the rectangle it lies past (left, top, right, bottom); and */
#define PORT_CORNER_SIDES 15u
#define PORT_CORNER_CUT 16u      /* a cut may touch it */
#define PORT_CORNER_BEFORE 32u   /* it lies before the near plane that cuts the draw */
#define PORT_CORNER_FOUR(mark) ((mark) * 0x01010101u)   /* a mark on four corners in a row */

/* by the vertices' numbers */
static float (*port_corner_from)[2];     /* x and y before the step */
static unsigned char *port_corner_marks;
/* the same, corner after corner as the draw names them */
static float *port_corner_x, *port_corner_y;
static unsigned char *port_corner_named;
/* The triangles left, each as its three corners' numbers. This bit is set in a triangle's first number if a cut may
   touch the triangle */
#define PORT_CORNER_TO_CUT 0x80000000u
static unsigned (*port_corner_left)[3];
/* the list that a draw's cuts read while they write that one */
static unsigned (*port_corner_uncut)[3];
static unsigned port_corner_vertices_room, port_corner_named_room, port_corner_left_room, port_corner_uncut_room;

/* what a draw's triangles share */
struct port_corner_draw
{
	struct port_vertex_out *vertices;
	unsigned const *order;         /* the vertices' numbers as the draw names them; NULL: each once, in a row */
	unsigned used, room, count;    /* the vertices, and room for how many; the corners named */
	DWORD mode;                    /* D3DRS_CULLMODE */
	int culls, depth, z_range;     /* the mode drops a side; the depth test; the draw is cut at the depth range */
	float near;
	__m128 low, high;              /* the rectangle's sides, a pixel out */
	unsigned stages[PORT_TEXTURE_STAGES], stage_count;   /* the texture stages the draw reads */
	__m128 sum;                    /* the coordinates read, each less itself: NaN where one is not finite */
	unsigned kept;                 /* the triangles in port_corner_left so far */
	unsigned to_cut;               /* of them, those that a cut may touch */
	unsigned left;                 /* those the cull left, before the guard lines cut them */
	unsigned past;                 /* of the kept, those wholly past one side of the rectangle */
	unsigned culled;               /* those the cull mode dropped */
};

#define PORT_CORNER_GROWN(list, room) \
	((more = realloc((list), (size_t)(room) * sizeof(*(list)))) != NULL && ((list) = more, 1))

/* Makes room for a draw of VERTICES different vertices, COUNT corners and TRIANGLES triangles kept. What the lists hold
   stays. Returns 0 where there is no memory */
static int port_corner_room_for(unsigned vertices, unsigned count, unsigned triangles)
{
	void *more;
	unsigned room;
	if (port_corner_vertices_room < vertices)
	{
		room = vertices + vertices / 2 + 64;
		if (!PORT_CORNER_GROWN(port_corner_from, room) || !PORT_CORNER_GROWN(port_corner_marks, room))
			return 0;
		port_corner_vertices_room = room;
	}
	if (port_corner_named_room < count)
	{
		room = count + count / 2 + 64;
		if (!PORT_CORNER_GROWN(port_corner_x, room) || !PORT_CORNER_GROWN(port_corner_y, room) ||
			!PORT_CORNER_GROWN(port_corner_named, room))
			return 0;
		port_corner_named_room = room;
	}
	if (port_corner_left_room < triangles)
	{
		room = triangles + triangles / 2 + 64;
		if (!PORT_CORNER_GROWN(port_corner_left, room))
			return 0;
		port_corner_left_room = room;
	}
	return 1;
}

/* ---- the vertices, each once ---- */

/* the texture stages that the draw reads */
static void port_corner_stages(struct port_corner_draw *draw, struct port_pixel_state const *pixel, int pixel_on)
{
	unsigned i;
	draw->stage_count = 0;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (pixel_on && pixel->samplers[i].on)
			draw->stages[draw->stage_count++] = i;
}

/* Accumulate zero for finite coordinates and NaN for a nonfinite coordinate on any active stage. */
static inline __attribute__((always_inline)) void port_corner_sum(__m128 *sum, struct port_vertex_out const *v,
	struct port_corner_draw const *draw)
{
	unsigned s;
	for (s = 0; s < draw->stage_count; s++)
	{
		__m128 const part = _mm_loadu_ps(v->texture[draw->stages[s]]);
		*sum = _mm_add_ps(*sum, _mm_sub_ps(part, part));
	}
}

/* the sides of the rectangle a place lies past */
static inline __attribute__((always_inline)) unsigned port_corner_sides(struct port_corner_draw const *draw, __m128 at)
{
	at = _mm_movelh_ps(at, at);
	return (unsigned)_mm_movemask_ps(_mm_or_ps(_mm_cmplt_ps(at, draw->low), _mm_cmpgt_ps(at, draw->high)));
}

/* Keep the original bits on lanes that need clipping. Only positions
   inside the guard lines go through the integer conversion. */
static inline port_vec port_corner_round(port_vec value, port_ivec inside)
{
	__m128 mask = (__m128)inside;
	return _mm_or_ps(_mm_andnot_ps(mask, value), _mm_and_ps(mask, port_corner_stepped(_mm_and_ps(mask, value))));
}

/* One vertex per lane. Save the original pairs for culling and clipping
   before replacing x and y. The depth bounds use the same products and
   subtraction as port_depth_bound_distance, even when a product overflows. */
static inline unsigned port_corner_places(struct port_corner_draw const *draw, unsigned i,
	struct port_vertex_out *a, struct port_vertex_out *b, struct port_vertex_out *c, struct port_vertex_out *d)
{
	port_vec x = port_vload(&a->x), y = port_vload(&b->x), z = port_vload(&c->x), w = port_vload(&d->x);
	float const least = draw->depth == D3DZB_USEW && draw->near > PORT_EYE_NEAR ? draw->near : PORT_EYE_NEAR;
	port_ivec inside, sides, cut, marks;
	typedef unsigned char four_bytes __attribute__((vector_size(4)));
	four_bytes bytes;
	unsigned word;

	_mm_storeu_ps(port_corner_from[i], _mm_movelh_ps(x, y));
	_mm_storeu_ps(port_corner_from[i + 2], _mm_movelh_ps(z, w));
	_MM_TRANSPOSE4_PS(x, y, z, w);
	inside = (x >= -PORT_GUARD) & (x <= PORT_GUARD) & (y >= -PORT_GUARD) & (y <= PORT_GUARD) &
		(z >= -FLT_MAX) & (z <= FLT_MAX) & (w >= least) & (w <= FLT_MAX);
	if (draw->z_range)
	{
		port_vec const zw = z * w;
		inside &= (zw >= 0.0f) & ((float)PORT_DEPTH_MAX * w - zw >= 0.0f);
	}
	x = port_corner_round(x, inside);
	y = port_corner_round(y, inside);
	__m128 const ab = _mm_unpacklo_ps(x, y), cd = _mm_unpackhi_ps(x, y);
	_mm_storel_pi((__m64 *)(void *)&a->x, ab);
	_mm_storel_pi((__m64 *)(void *)&b->x, _mm_movehl_ps(ab, ab));
	_mm_storel_pi((__m64 *)(void *)&c->x, cd);
	_mm_storel_pi((__m64 *)(void *)&d->x, _mm_movehl_ps(cd, cd));

	sides = ((x < draw->low[0]) & 1) | ((y < draw->low[1]) & 2) |
		((x > draw->high[2]) & 4) | ((y > draw->high[3]) & 8);
	cut = (port_ivec){ PORT_CORNER_CUT, PORT_CORNER_CUT, PORT_CORNER_CUT, PORT_CORNER_CUT };
	if (draw->depth == D3DZB_USEW)
		cut |= (w < draw->near) & (int)PORT_CORNER_BEFORE;
	marks = (inside & sides) | (~inside & cut);
	bytes = __builtin_convertvector(marks, four_bytes);
	memcpy(port_corner_marks + i, &bytes, sizeof(bytes));
	memcpy(&word, &bytes, sizeof(word));
	return word;
}

/* The spare lanes repeat the first vertex of the final group. Only the
   scratch arrays receive extra entries. Check texture coordinates here
   only for whole vertices, in stage order for each group. */
static unsigned port_corner_look(struct port_corner_draw *restrict draw)
{
	unsigned const stages = port_vertices_unfinished() ? 0 : draw->stage_count;
	__m128 sum = _mm_setzero_ps();
	unsigned any = 0;
	for (unsigned i = 0; i < draw->used; i += 4)
	{
		struct port_vertex_out *a = draw->vertices + i;
		struct port_vertex_out *b = i + 1 < draw->used ? a + 1 : a;
		struct port_vertex_out *c = i + 2 < draw->used ? a + 2 : a;
		struct port_vertex_out *d = i + 3 < draw->used ? a + 3 : a;
		any |= port_corner_places(draw, i, a, b, c, d);
		for (unsigned s = 0; s < stages; s++)
		{
			unsigned const stage = draw->stages[s];
			__m128 const u = port_vload(a->texture[stage]), v = port_vload(b->texture[stage]);
			__m128 const p = port_vload(c->texture[stage]), q = port_vload(d->texture[stage]);
			sum += u - u;
			sum += v - v;
			sum += p - p;
			sum += q - q;
		}
	}
	draw->sum = sum;
	return any;
}

/* Restores the x and y coordinates that port_corner_look saved for the
   first own vertices in the array. Any results that port_corner_finish
   fills in stay in place. */
static void port_corner_put_back(struct port_corner_draw const *draw, unsigned own)
{
	unsigned i;
	for (i = 0; i < own; i++)
		memcpy(&draw->vertices[i].x, port_corner_from[i], 2 * sizeof(float));
}

/* Works out the results that the vertices of these triangles still lack (port_vertices_finish). Adds each texture
   coordinate minus itself to draw->sum, which turns NaN if one on an active stage is NaN or infinite */
static void port_corner_finish(struct port_corner_draw *draw, unsigned const (*corners)[3], unsigned count)
{
	unsigned const *made;
	unsigned const n = port_vertices_finish(corners, count, &made);
	unsigned i;
	for (i = 0; i < n; i++)
		port_corner_sum(&draw->sum, &draw->vertices[made[i]], draw);
}

/* Returns 1 if a texture coordinate that has been looked at is NaN or infinite */
static int port_corner_nowhere(struct port_corner_draw const *draw)
{
	return _mm_movemask_ps(_mm_cmpunord_ps(draw->sum, draw->sum)) != 0;
}

void port_named_finish(struct port_named_triangles *named, unsigned count, struct port_vertex_out *vertices,
	struct port_pixel_state const *pixel, int pixel_on)
{
	struct port_corner_draw draw;
	if (!port_vertices_unfinished())
		return;
	draw.vertices = vertices;
	draw.sum = _mm_setzero_ps();
	port_corner_stages(&draw, pixel, pixel_on);
	port_corner_finish(&draw, (unsigned const (*)[3])named->corners, count);
	named->nowhere |= port_corner_nowhere(&draw);
}

/* ---- a triangle a cut may touch ---- */

/* the triangle of three vertices, their places as they were before the step */
static void port_corner_triangle(struct port_corner_draw const *draw, unsigned const vertex[3], struct port_triangle *out)
{
	unsigned k;
	port_triangle_of_places(out, draw->vertices, vertex);
	for (k = 0; k < 3; k++)
	{
		out->x[k] = port_corner_from[vertex[k]][0];
		out->y[k] = port_corner_from[vertex[k]][1];
	}
}

/* Applies the clipping required by the depth test to one triangle.
   Writes the surviving triangles to pieces and returns their count.
   Returns -1 if the caller must use ordinary assembly for the whole draw.
   With depth tested on w, this happens if any coordinate is nonfinite.
   With depth tested on z and no depth range cut, it happens if any
   coordinate is nonfinite or any corner lies at or behind the eye. */
static int port_corner_pieces(struct port_corner_draw const *draw, struct port_triangle const *one,
	struct port_triangle pieces[8])
{
	struct port_triangle between[4];
	if (draw->depth == D3DZB_USEW)
		return port_triangle_placed(one) ? (int)port_clip_near(one, 1, pieces, draw->near) : -1;
	if (draw->z_range)
		return (int)port_clip_depth_range(one, 1, pieces, between, (float)PORT_DEPTH_MAX);
	if (draw->depth == PORT_DEPTH_DISABLED)
		return (int)port_clip_eye(one, 1, pieces);
	if (!port_triangle_placed(one) || !port_triangle_in_front(one))
		return -1;
	pieces[0] = *one;
	return 1;
}

/* Append corner K of the clipped triangle to the vertex list and return its index. */
static unsigned port_corner_add(struct port_corner_draw *draw, struct port_triangle const *t, unsigned k)
{
	struct port_vertex_out *v = &draw->vertices[draw->used];
	__m128 const at = _mm_setr_ps(t->x[k], t->y[k], 0.0f, 0.0f);
	__m128 const on = port_step_in_range(at);
	_mm_storel_pi((__m64 *)(void *)&v->x, on);
	v->z = t->z[k];
	v->w = t->w[k];
	memcpy(v->color, t->color[k], sizeof(v->color));
	memcpy(v->specular, t->specular[k], sizeof(v->specular));
	memcpy(v->texture, t->texture[k], sizeof(v->texture));
	v->fog = t->fog[k];
	v->point_size = 1.0f;
	port_corner_sum(&draw->sum, v, draw);
	port_corner_marks[draw->used] = (unsigned char)port_corner_sides(draw, on);
	return draw->used++;
}

/* Clips and culls one triangle and adds the surviving pieces to the list.
   Returns 1 even if no piece survives. Returns 0 if the caller must
   use ordinary assembly for the whole draw. */
static __attribute__((noinline)) int port_corner_cut(struct port_corner_draw *draw, unsigned a, unsigned b, unsigned c)
{
	unsigned const vertex[3] = { a, b, c };
	struct port_triangle one, pieces[8], ends[8];
	unsigned left, i, k, t;
	int made;
	port_corner_triangle(draw, vertex, &one);
	made = port_corner_pieces(draw, &one, pieces);
	if (made < 0)
		return 0;
	left = port_cull(pieces, (unsigned)made, draw->mode);
	draw->left += left;
	for (i = 0; i < left; i++)
	{
		unsigned const last = port_clip_guard(&pieces[i], 1, ends, PORT_GUARD);
		if (draw->used + 3 * last > draw->room || !port_corner_room_for(draw->used + 3 * last, 0,
			draw->kept + last + draw->count + 4))
			return 0;
		for (t = 0; t < last; t++)
		{
			unsigned *corner = port_corner_left[draw->kept++];
			for (k = 0; k < 3; k++)
				corner[k] = port_corner_add(draw, &ends[t], k);
			draw->past += (port_corner_marks[corner[0]] & port_corner_marks[corner[1]] & port_corner_marks[corner[2]] &
				PORT_CORNER_SIDES) != 0;
		}
	}
	return 1;
}

/* Cuts the triangles that were marked for it, each in its place in the list. Returns 0 if the caller must use ordinary
   assembly for the whole draw.
   First port_corner_left and port_corner_uncut trade places. Then port_corner_left takes the marked triangles alone, so
   that port_corner_finish can finish their vertices before the first cut reads them. Last, port_corner_left is written
   again from its start, out of port_corner_uncut. */
static int port_corner_cut_marked(struct port_corner_draw *draw)
{
	unsigned (*const uncut)[3] = port_corner_left;
	unsigned const count = draw->kept, room = port_corner_left_room;
	unsigned t, marked = 0;
	port_corner_left = port_corner_uncut;
	port_corner_left_room = port_corner_uncut_room;
	port_corner_uncut = uncut;
	port_corner_uncut_room = room;
	if (!port_corner_room_for(0, 0, count + 4))
		return 0;
	for (t = 0; t < count; t++)
		if (uncut[t][0] & PORT_CORNER_TO_CUT)
		{
			port_corner_left[marked][0] = uncut[t][0] & ~PORT_CORNER_TO_CUT;
			port_corner_left[marked][1] = uncut[t][1];
			port_corner_left[marked++][2] = uncut[t][2];
		}
	port_corner_finish(draw, (unsigned const (*)[3])port_corner_left, marked);
	draw->kept = 0;
	for (t = 0; t < count; t++)
	{
		if (!(uncut[t][0] & PORT_CORNER_TO_CUT))
			memcpy(port_corner_left[draw->kept++], uncut[t], sizeof(*uncut));
		else if (!port_corner_cut(draw, uncut[t][0] & ~PORT_CORNER_TO_CUT, uncut[t][1], uncut[t][2]))
			return 0;
	}
	return 1;
}

/* ---- the triangles, one or four at a time ---- */

/* Writes a triangle into the next free place of the list. a, b and c are positions in the draw's order.
   The caller adds 1 to draw->kept to keep it. Otherwise the next triangle is written over it. */
static inline __attribute__((always_inline)) void port_corner_put(struct port_corner_draw *draw, unsigned a, unsigned b,
	unsigned c)
{
	unsigned const *order = draw->order;
	unsigned *corner = port_corner_left[draw->kept];
	corner[0] = order ? order[a] : a;
	corner[1] = order ? order[b] : b;
	corner[2] = order ? order[c] : c;
}

/* Keeps one triangle unless the cull mode drops it, two of its corners lie at one place
   or all three lie before the near plane. One that a cut may touch is kept as it is, with
   the mark PORT_CORNER_TO_CUT: port_corner_cut_marked cuts and culls it later.
   The three arguments give positions in the draw's order. */
static inline __attribute__((always_inline)) void port_corner_one(struct port_corner_draw *draw, unsigned a, unsigned b,
	unsigned c)
{
	unsigned const marks = port_corner_named[a] | port_corner_named[b] | port_corner_named[c];
	unsigned const all = port_corner_named[a] & port_corner_named[b] & port_corner_named[c];
	float const *x = port_corner_x, *y = port_corner_y;
	if (__builtin_expect(marks & PORT_CORNER_CUT, 0))
	{
		if (all & PORT_CORNER_BEFORE)
		{
			port_pixel_counts.near_cut++;
			return;
		}
		port_corner_put(draw, a, b, c);
		port_corner_left[draw->kept++][0] |= PORT_CORNER_TO_CUT;
		draw->to_cut++;
		return;
	}
	port_corner_put(draw, a, b, c);
	if (draw->culls && port_cull_drops(x[a], y[a], x[b], y[b], x[c], y[c], draw->mode))
		draw->culled++;
	else if (!port_cull_coincident_corners(x[a], y[a], x[b], y[b], x[c], y[c]))
	{
		draw->past += all != 0;
		draw->kept++;
		draw->left++;
	}
}

/* the number of bits set in each mask of four bits */
static unsigned char const port_corner_bits[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };

/* four corners' marks as one word */
static inline unsigned port_corner_word(unsigned char const *at)
{
	unsigned word;
	memcpy(&word, at, 4);
	return word;
}

/* Returns 1 if any corner in the group has PORT_CORNER_CUT set.
   Each word holds four marks. Rectangle marks alone do not require clipping. */
static inline __attribute__((always_inline)) int port_four_need_cut(unsigned a, unsigned b, unsigned c)
{
	return ((a | b | c) & PORT_CORNER_FOUR(PORT_CORNER_CUT)) != 0;
}

/* Skip all four triangles only when every corner lies before the near plane. */
static inline __attribute__((always_inline)) int port_four_before_near(unsigned a, unsigned b, unsigned c)
{
	unsigned const before = PORT_CORNER_FOUR(PORT_CORNER_BEFORE);
	return (a & b & c & before) == before;
}

/* Tests four triangles that need no clipping, one per vector lane.
   Returns a four-bit mask. Bit i is set if triangle i survives both
   the cull mode and the test for coincident corners with zero area.
   Adds only the triangles dropped by the cull mode to draw->culled. */
static inline __attribute__((always_inline)) unsigned port_corner_four(struct port_corner_draw *draw, __m128 xa, __m128 ya,
	__m128 xb, __m128 yb, __m128 xc, __m128 yc, DWORD mode)
{
	__m128 const area = _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(xb, xa), _mm_sub_ps(yc, ya)),
		_mm_mul_ps(_mm_sub_ps(xc, xa), _mm_sub_ps(yb, ya)));
	unsigned const clockwise = (unsigned)_mm_movemask_ps(_mm_cmpgt_ps(area, _mm_setzero_ps()));
	unsigned drops = 0, none;
	if (mode == D3DCULL_CCW)
	{
		/* (a triangle with no area does not turn clockwise) */
		draw->culled += 4 - port_corner_bits[clockwise];
		return clockwise;
	}
	if (mode == D3DCULL_CW)
		drops = clockwise;
	none = (unsigned)_mm_movemask_ps(_mm_and_ps(_mm_cmpeq_ps(area, _mm_setzero_ps()), _mm_or_ps(_mm_or_ps(
		_mm_and_ps(_mm_cmpeq_ps(xa, xb), _mm_cmpeq_ps(ya, yb)), _mm_and_ps(_mm_cmpeq_ps(xb, xc), _mm_cmpeq_ps(yb, yc))),
		_mm_and_ps(_mm_cmpeq_ps(xc, xa), _mm_cmpeq_ps(yc, ya)))));
	draw->culled += port_corner_bits[drops];
	return 15u & ~(drops | none);
}

/* Adds the surviving triangles to draw->left and counts those wholly
   past one side of the rectangle in draw->past.
   Bit i of keep says whether triangle i survives. Byte i of sides
   holds the side marks common to all three of its corners. */
static inline __attribute__((always_inline)) void port_corner_kept(struct port_corner_draw *draw, unsigned keep,
	unsigned sides)
{
	draw->left += port_corner_bits[keep];
	if (sides)
		draw->past += port_corner_bits[keep & (unsigned)_mm_movemask_epi8(_mm_cmpgt_epi8(_mm_cvtsi32_si128((int)sides),
			_mm_setzero_si128()))];
}

/* Swap the first two corners on odd triangles to preserve the strip's winding. */
static inline __attribute__((always_inline)) void port_corner_strip_pair(unsigned i, unsigned *a, unsigned *b)
{
	*a = i + (i & 1);
	*b = i + 1 - (i & 1);
}

/* Process a single strip triangle. */
static inline __attribute__((always_inline)) void port_corner_strip_one(struct port_corner_draw *draw, unsigned i)
{
	unsigned a, b;
	port_corner_strip_pair(i, &a, &b);
	port_corner_one(draw, a, b, i + 2);
}

/* Processes a triangle strip. Swapping the first two corners of every
   other triangle keeps the winding consistent. */
static inline __attribute__((always_inline)) void port_corner_strip(struct port_corner_draw *draw, DWORD mode)
{
	unsigned const count = draw->count;
	unsigned i, k;
	for (i = 0; i + 5 < count; i += 4)
	{
		unsigned const m0 = port_corner_word(port_corner_named + i), m1 = port_corner_word(port_corner_named + i + 1);
		unsigned const m2 = port_corner_word(port_corner_named + i + 2);
		__m128 x0, x2, y0, y2;
		unsigned keep;
		if (__builtin_expect(port_four_need_cut(m0, m1, m2), 0))
		{
			if (port_four_before_near(m0, m1, m2))
			{
				port_pixel_counts.near_cut += 4;
				continue;
			}
			for (k = i; k < i + 4; k++)
				port_corner_strip_one(draw, k);
			continue;
		}
		x0 = _mm_loadu_ps(port_corner_x + i);
		x2 = _mm_loadu_ps(port_corner_x + i + 2);
		y0 = _mm_loadu_ps(port_corner_y + i);
		y2 = _mm_loadu_ps(port_corner_y + i + 2);
		keep = port_corner_four(draw, _mm_shuffle_ps(x0, x2, _MM_SHUFFLE(2, 0, 2, 0)),
			_mm_shuffle_ps(y0, y2, _MM_SHUFFLE(2, 0, 2, 0)), _mm_shuffle_ps(x0, x0, _MM_SHUFFLE(3, 3, 1, 1)),
			_mm_shuffle_ps(y0, y0, _MM_SHUFFLE(3, 3, 1, 1)), x2, y2, mode);
		if (!keep)
			continue;
		port_corner_kept(draw, keep, m0 & m1 & m2);
		for (k = 0; k < 4; k++, keep >>= 1)
		{
			unsigned a, b;
			port_corner_strip_pair(i + k, &a, &b);
			port_corner_put(draw, a, b, i + k + 2);
			draw->kept += keep & 1;
		}
	}
	for (; i + 2 < count; i++)
		port_corner_strip_one(draw, i);
}

/* every third of twelve numbers, from the first, the second and the third */
#define PORT_CORNER_THIRDS(p, a, b, c) do { \
	__m128 const l = _mm_loadu_ps(p), m = _mm_loadu_ps((p) + 4), h = _mm_loadu_ps((p) + 8); \
	__m128 const mh = _mm_shuffle_ps(m, h, _MM_SHUFFLE(2, 1, 3, 2)), lm = _mm_shuffle_ps(l, m, _MM_SHUFFLE(1, 0, 2, 1)); \
	a = _mm_shuffle_ps(l, mh, _MM_SHUFFLE(2, 0, 3, 0)); \
	b = _mm_shuffle_ps(lm, mh, _MM_SHUFFLE(3, 1, 2, 0)); \
	c = _mm_shuffle_ps(lm, h, _MM_SHUFFLE(3, 0, 3, 1)); } while (0)

static inline __attribute__((always_inline)) void port_corner_list(struct port_corner_draw *draw, DWORD mode)
{
	unsigned const count = draw->count;
	unsigned i, k;
	for (i = 0; i + 11 < count; i += 12)
	{
		unsigned char const *m = port_corner_named + i;
		unsigned const m0 = port_corner_word(m), m1 = port_corner_word(m + 4), m2 = port_corner_word(m + 8);
		__m128 xa, xb, xc, ya, yb, yc;
		unsigned keep, sides;
		if (__builtin_expect(port_four_need_cut(m0, m1, m2), 0))
		{
			if (port_four_before_near(m0, m1, m2))
			{
				port_pixel_counts.near_cut += 4;
				continue;
			}
			for (k = i; k < i + 12; k += 3)
				port_corner_one(draw, k, k + 1, k + 2);
			continue;
		}
		PORT_CORNER_THIRDS(port_corner_x + i, xa, xb, xc);
		PORT_CORNER_THIRDS(port_corner_y + i, ya, yb, yc);
		keep = port_corner_four(draw, xa, ya, xb, yb, xc, yc, mode);
		if (!keep)
			continue;
		sides = (unsigned)(m[0] & m[1] & m[2]) | (unsigned)(m[3] & m[4] & m[5]) << 8 |
			(unsigned)(m[6] & m[7] & m[8]) << 16 | (unsigned)(m[9] & m[10] & m[11]) << 24;
		port_corner_kept(draw, keep, sides);
		for (k = i; k < i + 12; k += 3, keep >>= 1)
		{
			port_corner_put(draw, k, k + 1, k + 2);
			draw->kept += keep & 1;
		}
	}
	for (; i + 2 < count; i += 3)
		port_corner_one(draw, i, i + 1, i + 2);
}

/* Gather the same corner of four successive triangles. Fetch x and y
   together before separating them into the rows port_corner_four uses. */
static inline void port_corner_gather(unsigned const *order, __m128 *x, __m128 *y)
{
	__m128 ab = _mm_loadl_pi(_mm_setzero_ps(), (__m64 const *)(void *)port_corner_from[order[0]]);
	__m128 cd = _mm_loadl_pi(_mm_setzero_ps(), (__m64 const *)(void *)port_corner_from[order[6]]);
	ab = _mm_loadh_pi(ab, (__m64 const *)(void *)port_corner_from[order[3]]);
	cd = _mm_loadh_pi(cd, (__m64 const *)(void *)port_corner_from[order[9]]);
	*x = _mm_shuffle_ps(ab, cd, _MM_SHUFFLE(2, 0, 2, 0));
	*y = _mm_shuffle_ps(ab, cd, _MM_SHUFFLE(3, 1, 3, 1));
}

/* Culls a triangle list and keeps what survives. Call it only for a draw that has an order and
   no marked vertex: nothing to cut and nothing past a side. It reads each place by the vertex's
   number, so port_corner_in_order need not run first. */
static void port_corner_inside_list(struct port_corner_draw *draw)
{
	unsigned const *order = draw->order;
	unsigned i, kept = 0;
	for (i = 0; i + 11 < draw->count; i += 12)
	{
		__m128 xa, ya, xb, yb, xc, yc;
		unsigned keep;
		port_corner_gather(order + i, &xa, &ya);
		port_corner_gather(order + i + 1, &xb, &yb);
		port_corner_gather(order + i + 2, &xc, &yc);
		keep = port_corner_four(draw, xa, ya, xb, yb, xc, yc, draw->mode);
		if (keep == 15)
		{
			memcpy(port_corner_left + kept, order + i, 4 * sizeof(*port_corner_left));
			kept += 4;
		}
		else
			for (unsigned k = 0; keep; k += 3, keep >>= 1)
				if (keep & 1)
					memcpy(port_corner_left[kept++], order + i + k, sizeof(*port_corner_left));
	}
	for (; i + 2 < draw->count; i += 3)
	{
		float const *a = port_corner_from[order[i]], *b = port_corner_from[order[i + 1]];
		float const *c = port_corner_from[order[i + 2]];
		if (draw->culls && port_cull_drops(a[0], a[1], b[0], b[1], c[0], c[1], draw->mode))
			draw->culled++;
		else if (!port_cull_coincident_corners(a[0], a[1], b[0], b[1], c[0], c[1]))
			memcpy(port_corner_left[kept++], order + i, sizeof(*port_corner_left));
	}
	draw->kept = draw->left = kept;
}

/* ---- a draw ---- */

/* Builds the triangle list in the same order as port_assemble for each
   kind of primitive, with the triangles that need a cut marked. */
static void port_corner_triangles(struct port_corner_draw *draw, D3DPRIMITIVETYPE primitive)
{
	unsigned i;
	/* Pass constant modes so port_corner_four needs no mode tests inside either loop. */
	switch ((int)primitive)
	{
	case D3DPT_TRIANGLESTRIP:
		if (draw->mode == D3DCULL_CCW)
			port_corner_strip(draw, D3DCULL_CCW);
		else if (draw->mode == D3DCULL_CW)
			port_corner_strip(draw, D3DCULL_CW);
		else
			port_corner_strip(draw, 0);
		break;
	case D3DPT_TRIANGLELIST:
		if (draw->mode == D3DCULL_CCW)
			port_corner_list(draw, D3DCULL_CCW);
		else if (draw->mode == D3DCULL_CW)
			port_corner_list(draw, D3DCULL_CW);
		else
			port_corner_list(draw, 0);
		break;
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < draw->count; i++)
			port_corner_one(draw, 0, i, i + 1);
		break;
	case D3DPT_QUADLIST:
		for (i = 0; i + 3 < draw->count; i += 4)
		{
			port_corner_one(draw, i, i + 1, i + 2);
			port_corner_one(draw, i, i + 2, i + 3);
		}
		break;
	default:
		/* (a strip of quads, the one kind left that port_primitive_culled takes) */
		for (i = 0; i + 3 < draw->count; i += 2)
		{
			port_corner_one(draw, i, i + 1, i + 3);
			port_corner_one(draw, i, i + 3, i + 2);
		}
		break;
	}
}

/* the vertices' places and marks in the order the draw names them */
static void port_corner_in_order(struct port_corner_draw const *draw)
{
	unsigned const *order = draw->order;
	unsigned i;
	for (i = 0; i < draw->count; i++)
	{
		unsigned const at = order ? order[i] : i;
		port_corner_x[i] = port_corner_from[at][0];
		port_corner_y[i] = port_corner_from[at][1];
		port_corner_named[i] = port_corner_marks[at];
	}
}

/* Sets up the culling, depth, rectangle and texture tests for the draw.
   Clears the triangle counts before the first vertex is examined. */
static void port_corner_begin(struct port_corner_draw *draw, struct port_pixel_state const *pixel, int pixel_on,
	DWORD const rectangle[4])
{
	draw->mode = D3D__RenderState[D3DRS_CULLMODE];
	draw->culls = draw->mode == D3DCULL_CW || draw->mode == D3DCULL_CCW;
	draw->depth = pixel->depth;
	draw->near = pixel->depth_near > 0.0f ? pixel->depth_near : 1.0f;
	draw->z_range = draw->depth == PORT_DEPTH_WINDOW_Z && port_depth_culled();
	draw->low = _mm_setr_ps((float)rectangle[0] - 1.0f, (float)rectangle[1] - 1.0f, -INFINITY, -INFINITY);
	draw->high = _mm_setr_ps(INFINITY, INFINITY, (float)rectangle[2] + 1.0f, (float)rectangle[3] + 1.0f);
	port_corner_stages(draw, pixel, pixel_on);
	draw->kept = draw->to_cut = draw->culled = draw->left = draw->past = 0;
}

int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	struct port_named_triangles *out)
{
	struct port_corner_draw draw;
	int const quads = (int)primitive == D3DPT_QUADLIST || (int)primitive == PORT_PRIMITIVE_QUADSTRIP;
	unsigned any;
	if (!port_primitive_culled(primitive) || count < (quads ? 4u : 3u) || !used ||
		!port_corner_room_for(used + 3, count + 8, count + 8))
		return 0;
	draw.vertices = vertices;
	draw.order = order;
	draw.used = used;
	draw.room = room;
	draw.count = count;
	port_corner_begin(&draw, pixel, pixel_on, rectangle);
	any = port_corner_look(&draw);
	if (!any && order && primitive == D3DPT_TRIANGLELIST)
		port_corner_inside_list(&draw);
	else
	{
		struct port_triangle_counts before;
		port_triangle_counts_read(&before);
		port_corner_in_order(&draw);
		port_corner_triangles(&draw, primitive);
		if (draw.to_cut && !port_corner_cut_marked(&draw))
		{
			port_triangle_counts_set(&before);
			port_corner_put_back(&draw, used);
			return 0;
		}
	}
	port_pixel_counts.culled += draw.culled;
	out->corners = port_corner_left;
	out->count = draw.kept;
	out->used = draw.used;
	out->before_guard = draw.left;
	out->past = draw.past;
	out->nowhere = port_corner_nowhere(&draw);
	return 1;
}

/* Drops triangles whose corners all lie more than a pixel past the same side of the draw's rectangle.
   Shortens the corners' list in place and returns the number of triangles left. */
unsigned port_named_inside(struct port_named_triangles const *named)
{
	unsigned (*corners)[3] = named->corners;
	unsigned char const *marks = port_corner_marks;
	unsigned t, kept = 0;
	for (t = 0; t < named->count; t++)
	{
		unsigned const a = corners[t][0], b = corners[t][1], c = corners[t][2];
		corners[kept][0] = a;
		corners[kept][1] = b;
		corners[kept][2] = c;
		kept += (marks[a] & marks[b] & marks[c] & PORT_CORNER_SIDES) == 0;
	}
	return kept;
}
