/* port/speed/host/named_corners_test.c: a draw made from its different vertices
   (port_assemble_named in graphics_triangles.c) against the device's way with
   the whole list of triangles. A host C test of port/speed/test.py's. It links
   without the pixel stage, whose near and far planes are its own
   (test_corners.h).

   Random draws of every primitive the cull takes: 3 to 90 corners that name up
   to 40 vertices again and again, or each vertex once. A cut touches some
   vertices, some lie at the place of another, some have a texture coordinate
   that is no number. Every cull mode, each depth test, the depth clip on and
   off, and rectangles that leave many triangles outside. In one draw of six
   most corners lie before the near plane, as those of a large mesh do that
   reaches behind the player.

   The device's way: the list written out, port_assemble, the cut its depth test
   takes, the cull, the guard lines, every corner at its 1/256 step. Where the
   call answers, its triangles must be those:
   - the same bytes in the same order, and as many left by the cull;
   - the same counts of culled and cut ones;
   - as many of them past one side of the rectangle, and port_named_inside must
     leave the others, in order.
   Where it does not answer, the vertices must be as they were and nothing
   counted.

   port_assemble itself leaves out the triangles wholly before the near plane
   where the device cuts on w, which needs a depth target. So the device's way
   goes without one first, with every such triangle put together, and then with
   one. Both must leave the same list and counts.

   Argument 1: how many draws; 2: a fault put in on purpose, which must be told:
   1 the places read before the step, 2 a triangle's corners turned round, 3 the
   rectangle a pixel in, 4 the depth target there where the device cuts at the
   eye alone.

   Prints "named_corners: <draws> draws, <given> given, <cut> of them with a
   cut triangle, <triangles> triangles, <past> past a side, <refused> refused,
   <before> left out before the near plane, <wrong> wrong". */

#include "test_corners.h"

/* graphics_triangles.c's */
int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	unsigned (**places)[3], unsigned made[5]);
unsigned port_named_inside(unsigned made);

/* (any depth target is one the device can read) */
int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	memset(out, 0, sizeof(*out));
	return surface != NULL;
}

/* a corner that a cut touches, or one with no place */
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

/* the device's step of a place (graphics_target_draw.c) */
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

/* the device's way with a draw's list, to the cull: the triangles left, in
   *AT; *TOGETHER is how many port_assemble put together */
static unsigned test_device(D3DPRIMITIVETYPE kind, struct port_vertex_out const *list, unsigned count,
	struct port_pixel_state const *pixel, float near, struct port_triangle a[512], struct port_triangle b[4096],
	struct port_triangle **at, unsigned *together)
{
	static struct port_triangle between[2048];
	unsigned made = *together = port_assemble(kind, list, count, a, 512, 1.0f, 0);
	*at = a;
	if (pixel->depth == 2)
	{
		made = port_clip_near(a, made, b, near);
		*at = b;
	}
	else if (pixel->depth == 1 && port_depth_culled())
	{
		made = port_clip_depth_range(a, made, b, between, (float)PORT_DEPTH_MAX);
		*at = b;
	}
	else if (pixel->depth == 0 && port_eye_cut_needed(a, made))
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
	int by_name, depth;          /* depth: the device's setting, which the pixel state may lack */
	float near;
	struct port_vertex_out corners[4096], kept[128], list[128];
	struct port_pixel_state pixel;
	DWORD rectangle[4];
};

struct test_totals
{
	unsigned long given, refused, cuts, triangles, pasts, shorts, wrong;
};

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
	odd = test_next(3) == 0;
	behind = test_next(6) == 0;
	d->count = d->by_name ? 3 + test_next(88) : d->different;
	d->kind = (D3DPRIMITIVETYPE)kinds[test_next(sizeof(kinds) / sizeof(kinds[0]))];
	d->depth = (int)test_next(3);
	spread = test_next(2) ? 600.0f : 2600.0f;
	d->near = test_new_near();
	test_random_corners(d, odd, behind, spread);
	for (i = 0; i < d->count; i++)
	{
		d->order[i] = !d->by_name ? i : i > 2 && test_next(3) ? d->order[i - 1 - test_next(3)] : test_next(d->different);
		d->list[i] = d->corners[d->order[i]];
	}
	D3D__RenderState[D3DRS_CULLMODE] = test_next(3) == 0 ? 0 : test_next(2) ? D3DCULL_CW : D3DCULL_CCW;
	D3D__RenderState[D3DRS_ZENABLE] = (DWORD)d->depth;
	D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] = test_next(2) ? 0x10 : test_next(2);
	memset(&d->pixel, 0, sizeof(d->pixel));
	d->pixel.depth = d->depth && test_next(16) == 0 ? 0 : d->depth;
	d->pixel.depth_near = test_near;
	for (i = 0; i < 4; i++)
		d->pixel.samplers[i].on = test_next(2);
	d->rectangle[0] = test_next(300);
	d->rectangle[1] = test_next(300);
	d->rectangle[2] = d->rectangle[0] + 1 + test_next(600);
	d->rectangle[3] = d->rectangle[1] + 1 + test_next(600);
}

/* whether a coordinate that the draw reads is no number at some corner */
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

/* the device's way once more, now with the triangles before the near plane left
   out as the list is put together. The first time put TOGETHER triangles
   together, left LEFT of them in WHOLE and took the counts from BEFORE to
   AFTER: this one must leave the same and add the same. *SHORTS grows by those
   left out */
static int test_shorter_list(struct test_draw const *d, int fault, struct port_triangle const *whole, unsigned left,
	unsigned together, unsigned long const before[6], unsigned long const after[6], unsigned long *shorts)
{
	static struct port_triangle a[512], b[4096], *also;
	unsigned long again[6];
	unsigned fewer, i;
	int same;
	/* (a draw on w with no depth target has no depth test) */
	if (d->depth != 2 || d->pixel.depth == 2 || fault == 4)
		port_graphics.depth_target = (struct D3DSurface *)(void *)&d->pixel;
	same = test_device(d->kind, d->list, d->count, &d->pixel, d->near, a, b, &also, &fewer) == left;
	port_graphics.depth_target = NULL;
	test_counts(again);
	same = same && !fewer == !together && fewer <= together && memcmp(whole, also, left * sizeof(*whole)) == 0;
	/* (the guard lines' count is the last: they are not asked again) */
	for (i = 0; i < 5; i++)
		same &= again[i] - after[i] == after[i] - before[i];
	*shorts += together - fewer;
	return same;
}

/* the triangles port_assemble_named made at PLACES against the device's, NOW,
   whose places are stepped as the device steps them; *PAST: how many lie past
   a side */
static int test_same_triangles(struct test_draw const *d, struct port_triangle *now, unsigned (*places)[3], unsigned made, int fault,
	unsigned *past)
{
	struct port_triangle own;
	unsigned i, k;
	int same = 1;
	for (i = 0; i < made; i++)
	{
		for (k = 0; k < 3 && fault != 1; k++)
		{
			now[i].x[k] = test_step(now[i].x[k]);
			now[i].y[k] = test_step(now[i].y[k]);
		}
		if (same)
		{
			unsigned turned[3] = { places[i][0], places[i][1], places[i][2] };
			if (fault == 2 && i == 7)
				turned[0] = places[i][1], turned[1] = places[i][0];
			test_triangle(d->corners, turned, &own);
			same = memcmp(&own, &now[i], sizeof(own)) == 0;
		}
		*past += (unsigned)test_past(&now[i], d->rectangle);
	}
	return same;
}

/* the same once those past a side are taken out */
static int test_same_inside(struct test_draw const *d, struct port_triangle const *now, unsigned (*places)[3], unsigned made,
	unsigned past)
{
	struct port_triangle own;
	unsigned i, k = 0;
	if (port_named_inside(made) != made - past)
		return 0;
	for (i = 0; i < made; i++)
		if (!test_past(&now[i], d->rectangle))
		{
			test_triangle(d->corners, places[k++], &own);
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
	unsigned (*places)[3] = NULL, answer[5] = { 0 }, left, made, together, past = 0, i;
	int good, answered;
	test_random_draw(d);
	test_counts(before);
	answered = port_assemble_named(d->kind, d->corners, d->different, 4096, d->by_name ? d->order : NULL, d->count, &d->pixel, 1,
		d->rectangle, &places, answer);
	test_counts(ours);
	if (!answered)
	{
		all->refused++;
		all->wrong += memcmp(d->kept, d->corners, d->different * sizeof(d->kept[0])) != 0 || memcmp(before, ours, sizeof(ours)) != 0;
		return;
	}
	all->given++;
	all->cuts += memcmp(before + 1, ours + 1, 5 * sizeof(ours[0])) != 0;
	port_graphics.depth_target = NULL;
	left = test_device(d->kind, d->list, d->count, &d->pixel, d->near, a, b, &whole, &together);
	made = port_clip_guard(whole, left, now, PORT_GUARD);
	test_counts(theirs);
	good = test_shorter_list(d, fault, whole, left, together, ours, theirs, &all->shorts) && made == answer[0] &&
		left == answer[1] && test_nowhere(d) == (int)answer[4];
	for (i = 0; i < 6; i++)
		good &= theirs[i] - ours[i] == ours[i] - before[i];
	if (fault == 3)
		d->rectangle[0]++, d->rectangle[2]--;
	good &= test_same_triangles(d, now, places, made, fault, &past);
	good = good && past == answer[2] && test_same_inside(d, now, places, made, past);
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
	/* (the window's half size and middle, which the device's cuts read) */
	for (i = 0; i < 4; i++)
	{
		port_graphics.vertex_constants[10][i] = 320.0f;
		port_graphics.vertex_constants[11][i] = 320.5f;
	}
	for (d = 0; d < draws; d++)
		test_one(&draw, fault, &all);
	printf("named_corners: %lu draws, %lu given, %lu of them with a cut triangle, %lu triangles, %lu past a side, %lu refused, "
		"%lu left out before the near plane, %lu wrong\n", draws, all.given, all.cuts, all.triangles, all.pasts, all.refused,
		all.shorts, all.wrong);
	return all.wrong != 0;
}
