/* port/speed/host/named_corners_test.c: checks that port_assemble_named
   (graphics_triangles_named.c) makes the same triangles as the device's longer
   way. The short way keeps each vertex of a draw once and names a triangle by
   three vertex numbers. The longer way writes every triangle out in full. A
   host C test of port/speed/test.py's. It links without the pixel stage, so it
   has port_pixel_counts of its own.

   Start at test_one. It calls port_assemble_named with the vertices and
   test_device with the list written out. It then checks the counts and
   compares the triangles in order.

   The test generates random draws of every primitive the cull accepts.
   Indexed draws have 3 to 90 corners that refer to up to 40 vertices.
   Other draws use each of 1 to 40 vertices once. Some vertices need
   clipping, some share a position and some have a NaN texture coordinate.
   The test varies the cull mode, depth test and depth clipping. Some
   rectangles leave many triangles outside. In one draw in six the test
   initially puts each vertex before the near plane with probability
   seven in eight, as in a large mesh that reaches behind the player.
   In one draw in forty the test chooses points, lines
   or primitive 3, which port_assemble does not recognize, or supplies
   fewer than three corners. port_assemble_named must refuse these draws.

   One draw in two comes as a level's do, its vertices with x, y, z and w alone
   and junk for the rest. The test then stands in for graphics_streams.c and
   gives a vertex the rest when it is asked to: a triangle left with junk in it
   is wrong.

   The device's way: the list written out, port_assemble, the cut its depth test
   takes, the cull, the guard lines, every corner at its 1/256 step. Where the
   call answers, its triangles must be those:
   - the same bytes in the same order, and as many left by the cull;
   - the same counts of culled and cut ones;
   - as many of them past one side of the rectangle, and port_named_inside must
     leave the others, in order.
   Where it does not answer, the vertices must be as they were (but for what
   they lacked) and nothing counted.

   Argument 1: how many draws; 2: a fault put in on purpose, which must be told:
   1 the places read before the step, 2 a triangle's corners turned round, 3 the
   rectangle a pixel narrower on its left and right, 4 now and then a vertex that
   keeps its junk.

   Prints "named_corners: <draws> draws, <given> given, <cut> of them with a
   cut triangle, <triangles> triangles, <past> past a side, <unfinished> of the
   vertices unfinished to the end, <refused> refused, <wrong> wrong". */

#include <math.h>
#include <stdio.h>

#define TEST_PART 24
#include "test_random.h"
#include "test_target.h"

enum { TEST_DEPTH_MODES = D3DZB_USEW + 1 };
/* port_depth_culled clips window Z for both 0 and 1. Only 0x10 requests clamping here. */
enum { TEST_CLIP_DEFAULT = 0, TEST_CLIP_ENABLED = 1, TEST_CLAMP_DEPTH = 0x10 };

/* the pixel stage's counts: this test links without it */
struct port_pixel_counts port_pixel_counts;
static float test_near;      /* the depth test's near plane; 0 takes the default of 1 */

/* Picks a draw's near plane at random. Sets test_near to 0, which stands for
   the default of 1, or to 0.05. Returns the distance at which the device then
   cuts (graphics_target_draw.c). */
static float test_new_near(void)
{
	test_near = test_next(2) ? 0.0f : 0.05f;
	return test_near > 0.0f ? test_near : 1.0f;
}

/* Fills a corner with random numbers. Its x and y lie from -ASIDE to SPREAD
   less ASIDE, its z within the depth range, and its w is NEAR or more. */
static void test_corner(struct port_vertex_out *v, float spread, float aside, float near)
{
	float *parts = (float *)v;
	unsigned k;
	for (k = 0; k < sizeof(*v) / sizeof(float); k++)
		parts[k] = test_part() * 100.0f;
	v->x = test_part() * spread - aside;
	v->y = test_part() * spread - aside;
	v->z = test_part() * 16777215.0f;
	v->w = near + test_part() * 1000.0f;
}

/* the triangle of the corners PLACE names */
static void test_triangle(struct port_vertex_out const *v, unsigned const place[3], struct port_triangle *own)
{
	unsigned k;
	for (k = 0; k < 3; k++)
	{
		struct port_vertex_out const *c = &v[place[k]];
		own->x[k] = c->x;
		own->y[k] = c->y;
		own->z[k] = c->z;
		own->w[k] = c->w;
		own->fog[k] = c->fog;
		memcpy(own->color[k], c->color, sizeof(own->color[k]));
		memcpy(own->specular[k], c->specular, sizeof(own->specular[k]));
		memcpy(own->texture[k], c->texture, sizeof(own->texture[k]));
	}
}

/* Changes one number of a corner so that a cut may touch it or it has no place.
   An x, z or w may be infinite or NaN, w may lie at or behind the eye or before
   the NEAR plane, x or y past the guard lines, or z outside the depth range. */
static void test_spoil(struct port_vertex_out *v, float near)
{
	switch (test_next(16))
	{
	case 0: v->x = NAN; break;
	case 1: v->z = -INFINITY; break;
	case 2: v->w = 0.0f; break;
	case 3: v->w = -5.0f - test_part() * 300.0f; break;
	case 4: v->w = NAN; break;
	case 5: case 6: v->x = -3000.0f - test_part() * 9000.0f; break;
	case 7: case 8: v->y = 2500.0f + test_part() * 90000.0f; break;
	case 9: case 10: v->z = 17000000.0f + test_part() * 1.0e9f; break;
	case 11: v->z = -test_part() * 1.0e8f; break;
	default: v->w = near * test_part(); break;
	}
}

/* Rounds a place to the device's grid of 1/256 of a pixel
   (graphics_target_draw.c). A place 1048576 or more from 0, or NaN, stays as
   it is. */
static float test_step(float at)
{
	float const steps = (at - 0.5f) * 256.0f;
	return fabsf(at) < 1048576.0f ? (float)lrintf(steps) * (1.0f / 256.0f) + 0.5f : at;
}

/* whether a triangle lies wholly past one side of the rectangle R, which has a
   pixel of room round it */
static int test_past(struct port_triangle const *t, DWORD const r[4])
{
	float const left = (float)r[0] - 1.0f, top = (float)r[1] - 1.0f, right = (float)r[2] + 1.0f, bottom = (float)r[3] + 1.0f;
	return (t->x[0] < left && t->x[1] < left && t->x[2] < left) || (t->x[0] > right && t->x[1] > right && t->x[2] > right) ||
		(t->y[0] < top && t->y[1] < top && t->y[2] < top) || (t->y[0] > bottom && t->y[1] > bottom && t->y[2] > bottom);
}

/* what is counted of cuts and culls: the cull's, then the cuts' */
static void test_counts(unsigned long to[6])
{
	to[0] = port_pixel_counts.culled;
	to[1] = port_pixel_counts.near_cut;
	to[2] = port_pixel_counts.depth_range_cut;
	to[3] = port_pixel_counts.eye_cut;
	to[4] = port_pixel_counts.eye_placeless;
	to[5] = port_pixel_counts.guard_cut;
}

/* Assembles the expanded vertex list, clips it for the depth mode and
   culls the triangles. Returns the number left and sets *AT to the
   buffer that holds them, A or B. The caller clips them to the guard
   lines. */
static unsigned test_device(D3DPRIMITIVETYPE kind, struct port_vertex_out const *list, unsigned count,
	struct port_pixel_state const *pixel, float near, struct port_triangle a[512], struct port_triangle b[4096],
	struct port_triangle **at)
{
	static struct port_triangle between[2048];
	unsigned made = port_assemble(kind, list, count, a, 512, 1.0f, 0);
	*at = a;
	if (pixel->depth == D3DZB_USEW)
	{
		made = port_clip_near(a, made, b, near);
		*at = b;
	}
	else if (pixel->depth == TEST_DEPTH_Z && port_depth_culled())
	{
		made = port_clip_depth_range(a, made, b, between, (float)PORT_DEPTH_MAX);
		*at = b;
	}
	else if (pixel->depth == TEST_DEPTH_OFF && port_eye_cut_needed(a, made))
	{
		made = port_clip_eye(a, made, b);
		*at = b;
	}
	return port_cull(*at, made, D3D__RenderState[D3DRS_CULLMODE]);
}

/* a draw: its different corners, as they are and as they were; the order that
   names them, or none; and the list of them written out */
struct test_draw
{
	D3DPRIMITIVETYPE kind;
	unsigned different, count, order[128];
	int by_name, no_triangle;
	int unfinished;              /* the vertices begin with x, y, z and w alone */
	unsigned char whole[128];    /* those that have the rest by now */
	int depth;                   /* the device's setting, which the pixel state may lack */
	float near;
	struct port_vertex_out corners[4096], kept[128], list[128];
	struct port_pixel_state pixel;
	DWORD rectangle[4];
};

struct test_totals
{
	unsigned long given, refused, cuts, triangles, pasts, unfinished, wrong;
};

/* ---- in graphics_streams.c's place ---- */

static struct test_draw *test_now;    /* the draw at hand */
static int test_leaves_junk;          /* fault 4 */

int port_vertices_unfinished(void)
{
	return test_now->unfinished;
}

/* Copy the fields after x, y, z and w into vertex AT of the draw. */
static void test_give_rest(unsigned at)
{
	memcpy(test_now->corners[at].color, test_now->kept[at].color,
		sizeof(test_now->kept[at]) - offsetof(struct port_vertex_out, color));
}

unsigned port_vertices_finish(unsigned const (*corners)[3], unsigned count, unsigned const **made)
{
	static unsigned asked[128];
	unsigned t, k, n = 0;
	for (t = 0; t < count && test_now->unfinished; t++)
		for (k = 0; k < 3; k++)
		{
			unsigned const at = corners[t][k];
			if (at >= test_now->different || test_now->whole[at])
				continue;
			test_now->whole[at] = 1;
			asked[n++] = at;
			if (!test_leaves_junk || test_next(2000))
				test_give_rest(at);
		}
	*made = asked;
	return n;
}

void port_vertices_finish_all(void)
{
	unsigned i;
	for (i = 0; i < test_now->different; i++)
		if (test_now->unfinished && !test_now->whole[i])
			test_give_rest(i);
}

/* Fills all but x, y, z and w of the draw's vertices with junk that nothing may read: every float there is a NaN */
static void test_unfinish(struct test_draw *d)
{
	unsigned i;
	memset(d->whole, 0, sizeof(d->whole));
	for (i = 0; i < d->different; i++)
		memset(d->corners[i].color, 0xff, sizeof(d->corners[i]) - offsetof(struct port_vertex_out, color));
}

/* ---- random draws ---- */

static void test_random_corners(struct test_draw *d, int odd, int behind, float spread)
{
	unsigned i;
	for (i = 0; i < d->different; i++)
	{
		struct port_vertex_out *v = &d->corners[i];
		test_corner(v, spread, spread * 0.2f, d->near);
		if (behind && test_next(8))
			v->w = d->near * (test_part() * 1.5f - 0.5f);
		if (odd && test_next(12) == 0)
			test_spoil(v, d->near);
		if (i && test_next(8) == 0)
		{
			v->x = v[-1].x;
			v->y = v[-1].y;
		}
		if (test_next(400) == 0)
		{
			unsigned const stage = test_next(4);
			v->texture[stage][test_next(4)] = NAN;
		}
	}
	memcpy(d->kept, d->corners, d->different * sizeof(d->kept[0]));
}

static void test_random_draw(struct test_draw *d)
{
	static int const kinds[] = { D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLEFAN, D3DPT_QUADLIST,
		PORT_PRIMITIVE_QUADSTRIP };
	int odd, behind;
	float spread;
	unsigned i;
	d->different = 1 + test_next(40);
	d->by_name = test_next(4) != 0;
	d->unfinished = test_next(2) != 0;
	odd = test_next(3) == 0;
	behind = test_next(6) == 0;
	d->count = d->by_name ? 3 + test_next(88) : d->different;
	d->kind = (D3DPRIMITIVETYPE)kinds[test_next(sizeof(kinds) / sizeof(kinds[0]))];
	d->no_triangle = test_next(40) == 0;
	if (d->no_triangle && test_next(2))
		d->kind = (D3DPRIMITIVETYPE)(1 + test_next(3));   /* points, lines, or 3, a kind that port_assemble does not know */
	else if (d->no_triangle)
		d->count = test_next(3);
	d->depth = (int)test_next(TEST_DEPTH_MODES);
	spread = test_next(2) ? 600.0f : 2600.0f;
	d->near = test_new_near();
	test_random_corners(d, odd, behind, spread);
	for (i = 0; i < d->count; i++)
	{
		unsigned index;
		if (!d->by_name)
			index = i;
		else if (i > 2 && test_next(3))
			index = d->order[i - 1 - test_next(3)];
		else
			index = test_next(d->different);
		d->order[i] = index;
		d->list[i] = d->corners[index];
	}
	D3D__RenderState[D3DRS_CULLMODE] = test_next(3) == 0 ? 0 : test_next(2) ? D3DCULL_CW : D3DCULL_CCW;
	D3D__RenderState[D3DRS_ZENABLE] = (DWORD)d->depth;
	D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] = test_next(2) ? TEST_CLAMP_DEPTH :
		test_next(2) ? TEST_CLIP_ENABLED : TEST_CLIP_DEFAULT;
	memset(&d->pixel, 0, sizeof(d->pixel));
	d->pixel.depth = d->depth != TEST_DEPTH_OFF && test_next(16) == 0 ? TEST_DEPTH_OFF : d->depth;
	d->pixel.depth_near = test_near;
	for (i = 0; i < 4; i++)
		d->pixel.samplers[i].on = test_next(2);
	d->rectangle[0] = test_next(300);
	d->rectangle[1] = test_next(300);
	d->rectangle[2] = d->rectangle[0] + 1 + test_next(600);
	d->rectangle[3] = d->rectangle[1] + 1 + test_next(600);
}

/* Returns true if one of these triangles has a nonfinite texture coordinate for an enabled stage. */
static int test_nowhere_in(struct test_draw const *d, struct port_triangle const *triangles, unsigned count)
{
	unsigned i, corner, stage, k;
	for (i = 0; i < count; i++)
		for (corner = 0; corner < 3; corner++)
			for (stage = 0; stage < 4; stage++)
				for (k = 0; k < 4 && d->pixel.samplers[stage].on; k++)
					if (!isfinite(triangles[i].texture[corner][stage][k]))
						return 1;
	return 0;
}

/* Returns true if any supplied vertex has a nonfinite texture coordinate
   for an enabled stage. This includes vertices the draw never names. */
static int test_nowhere(struct test_draw const *d)
{
	unsigned i, stage, k;
	for (i = 0; i < d->different; i++)
		for (stage = 0; stage < 4; stage++)
			for (k = 0; k < 4 && d->pixel.samplers[stage].on; k++)
				if (!isfinite(d->kept[i].texture[stage][k]))
					return 1;
	return 0;
}

/* Returns true if the named triangles match the device's triangles in
   NOW byte for byte and in order. Rounds the x and y coordinates in NOW
   to the device's 1/256-pixel grid unless FAULT is 1. FAULT 2 swaps two
   corners of the eighth named triangle for the comparison.
   Adds to *PAST the number of device triangles that lie wholly more
   than a pixel beyond one side of the rectangle. */
static int test_same_triangles(struct test_draw const *d, struct port_triangle *now, struct port_named_triangles const *named,
	int fault, unsigned *past)
{
	unsigned (*corners)[3] = named->corners;
	struct port_triangle own;
	unsigned i, k;
	int same = 1;
	for (i = 0; i < named->count; i++)
	{
		for (k = 0; k < 3 && fault != 1; k++)
		{
			now[i].x[k] = test_step(now[i].x[k]);
			now[i].y[k] = test_step(now[i].y[k]);
		}
		if (same)
		{
			unsigned turned[3] = { corners[i][0], corners[i][1], corners[i][2] };
			if (fault == 2 && i == 7)
				turned[0] = corners[i][1], turned[1] = corners[i][0];
			test_triangle(d->corners, turned, &own);
			same = memcmp(&own, &now[i], sizeof(own)) == 0;
		}
		*past += (unsigned)test_past(&now[i], d->rectangle);
	}
	return same;
}

/* Checks that port_named_inside leaves the same triangles in the same order
   as the device after removing those more than a pixel past a side of the rectangle.
   It removes them from NAMED's corner list in place. */
static int test_same_inside(struct test_draw const *d, struct port_triangle const *now,
	struct port_named_triangles const *named, unsigned past)
{
	struct port_triangle own;
	unsigned i, k = 0;
	if (port_named_inside(named) != named->count - past)
		return 0;
	for (i = 0; i < named->count; i++)
		if (!test_past(&now[i], d->rectangle))
		{
			test_triangle(d->corners, named->corners[k++], &own);
			if (memcmp(&own, &now[i], sizeof(own)) != 0)
				return 0;
		}
	return 1;
}

/* one random draw both ways */
static void test_one(struct test_draw *d, int fault, struct test_totals *all)
{
	static struct port_triangle a[512], b[4096], now[2048], *whole;
	unsigned long before[6], ours[6], theirs[6];
	struct port_named_triangles named;
	unsigned left, made, past = 0, i;
	int good, answered;
	test_random_draw(d);
	if (d->unfinished)
		test_unfinish(d);
	test_counts(before);
	answered = port_assemble_named(d->kind, d->corners, d->different, 4096, d->by_name ? d->order : NULL, d->count, &d->pixel, 1,
		d->rectangle, &named);
	test_counts(ours);
	if (!answered)
	{
		all->refused++;
		port_vertices_finish_all();
		all->wrong += memcmp(d->kept, d->corners, d->different * sizeof(d->kept[0])) != 0 || memcmp(before, ours, sizeof(ours)) != 0;
		return;
	}
	all->given++;
	all->wrong += d->no_triangle;
	all->cuts += memcmp(before + 1, ours + 1, 5 * sizeof(ours[0])) != 0;
	left = test_device(d->kind, d->list, d->count, &d->pixel, d->near, a, b, &whole);
	made = port_clip_guard(whole, left, now, PORT_GUARD);
	test_counts(theirs);
	port_named_finish(&named, named.count, d->corners, &d->pixel, 1);
	good = made == named.count && left == named.before_guard;
	/* named.nowhere covers only the vertices that were finished. For a draw that began unfinished these are at least
	   those of the triangles left, and at most all */
	good &= named.nowhere <= test_nowhere(d) &&
		named.nowhere >= (d->unfinished ? test_nowhere_in(d, now, made) : test_nowhere(d));
	for (i = 0; i < d->different && d->unfinished; i++)
		all->unfinished += !d->whole[i];
	for (i = 0; i < 6; i++)
		good &= theirs[i] - ours[i] == ours[i] - before[i];
	if (fault == 3)
		d->rectangle[0]++, d->rectangle[2]--;
	good = good && test_same_triangles(d, now, &named, fault, &past);
	good = good && past == named.past && test_same_inside(d, now, &named, past);
	all->triangles += made;
	all->pasts += past;
	all->wrong += !good;
}

int main(int argc, char **argv)
{
	static struct test_draw draw;
	struct test_totals all = { 0 };
	unsigned long draws = test_count_of(argc, argv, 100000), d;
	int const fault = argc > 2 ? atoi(argv[2]) : 0;
	unsigned i;
	test_now = &draw;
	test_leaves_junk = fault == 4;
	/* (the window's half size and middle, which the device's cuts read) */
	for (i = 0; i < 4; i++)
	{
		port_graphics.vertex_constants[10][i] = 320.0f;
		port_graphics.vertex_constants[11][i] = 320.5f;
	}
	for (d = 0; d < draws; d++)
		test_one(&draw, fault, &all);
	printf("named_corners: %lu draws, %lu given, %lu of them with a cut triangle, %lu triangles, %lu past a side, "
		"%lu of the vertices unfinished to the end, %lu refused, %lu wrong\n", draws, all.given, all.cuts, all.triangles,
		all.pasts, all.unfinished, all.refused, all.wrong);
	return all.wrong != 0;
}
