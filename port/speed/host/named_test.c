/* port/speed/host/named_test.c: a draw made from its different vertices
   (graphics_triangles.c's port_assemble_named) against the whole way the
   device takes a list of triangles, a host C test of port/speed/test.py's.
   It links with the raster stage alone (the parts it reaches; the five
   things of other files they read are here).

   Random draws of 3 to 90 corners of every primitive the cull takes, each
   corner one of up to 40 vertices named again and again, or each vertex
   named once; some vertices where a cut touches them (before the near
   plane, at or behind the eye, past the guard lines, outside the depth
   range, no number), some at the place of another, some with a texture
   coordinate that is no number; under every cull mode, each depth test,
   the depth clip on and off, and rectangles that leave many of the
   triangles outside. In one draw of six most corners lie before the near
   plane, as a large mesh's do that reaches behind the player.

   The device's way: the list written out, port_assemble, the cut its depth
   test takes, the cull, the guard lines, every corner at its 1/256 step.
   Where the call answers, its places' triangles must be those, the same
   bytes in the same order, with the same number left by the cull, the same
   counts of culled and cut ones, as many of them past one side of the
   rectangle, and port_named_inside must leave the others, in order. Where
   it does not answer, the vertices must be as they were and nothing
   counted.

   port_assemble leaves out the triangles wholly before the near plane where
   the device cuts on w, which needs a depth target: the device's way goes
   without one first, every such triangle put together, and then with one,
   and both must leave the same list, bytes, order and counts.

   A fault can be put in on purpose (the second argument): 1 the places read
   before the step, 2 a triangle's corners turned round, 3 the rectangle a
   pixel in, 4 the depth target there where the device cuts at the eye
   alone: each must be told.

   Prints "named: <draws> draws, <given> given, <cut> of them with a cut
   triangle, <triangles> triangles, <past> past a side, <refused> refused,
   <before> left out before the near plane, <wrong> wrong". */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../graphics/graphics.h"

/* graphics_triangles.c's */
int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	unsigned (**places)[3], unsigned made[5]);
unsigned port_named_inside(unsigned made);

/* the other files' parts */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
struct port_graphics_state port_graphics;
struct port_pixel_counts port_pixel_counts;

void port_graphics_note(char const *text)
{
	(void)text;
}
static float test_near;

int port_pixel_clip_planes(float *near_plane, float *far_plane)
{
	*near_plane = test_near;
	*far_plane = 16777215.0f;
	return test_near != 0.0f;
}

/* (any depth target is one the device can read) */
int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	memset(out, 0, sizeof(*out));
	return surface != NULL;
}

static unsigned long long test_state = 88172645463325252ull;

static unsigned test_next(unsigned n)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (unsigned)(test_state >> 20) % n;
}

static float test_part(void)
{
	return (float)test_next(1u << 24) / (float)(1u << 24);
}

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

/* the device's step of a place (graphics_target.c) */
static float test_step(float at)
{
	float const steps = (at - 0.5f) * 256.0f;
	return fabsf(at) < 1048576.0f ? (float)lrintf(steps) * (1.0f / 256.0f) + 0.5f : at;
}

static int test_past(struct port_triangle const *t, DWORD const r[4])
{
	float const left = (float)r[0] - 1.0f, top = (float)r[1] - 1.0f, right = (float)r[2] + 1.0f, bottom = (float)r[3] + 1.0f;
	return (t->x[0] < left && t->x[1] < left && t->x[2] < left) || (t->x[0] > right && t->x[1] > right && t->x[2] > right) ||
		(t->y[0] < top && t->y[1] < top && t->y[2] < top) || (t->y[0] > bottom && t->y[1] > bottom && t->y[2] > bottom);
}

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

int main(int argc, char **argv)
{
	unsigned long draws = argc > 1 ? strtoul(argv[1], NULL, 10) : 100000, d;
	int fault = argc > 2 ? atoi(argv[2]) : 0;
	unsigned long given = 0, refused = 0, cuts = 0, triangles = 0, pasts = 0, shorts = 0, wrong = 0;
	static struct port_vertex_out v[4096], kept[128], list[128];
	static struct port_triangle a[512], b[4096], c[512], e[4096], between[2048], *now, *whole, *also, own;
	static unsigned order[128];
	static int const kinds[] = { 5, 6, 7, 8, PORT_PRIMITIVE_QUADSTRIP };
	static struct port_pixel_state pixel;
	unsigned i, k;
	for (i = 0; i < 4; i++)
	{
		port_graphics.vertex_constants[10][i] = 320.0f;
		port_graphics.vertex_constants[11][i] = 320.5f;
	}
	for (d = 0; d < draws; d++)
	{
		unsigned const different = 1 + test_next(40);
		int const by_name = test_next(4) != 0, odd = test_next(3) == 0, behind = test_next(6) == 0;
		unsigned count = by_name ? 3 + test_next(88) : different, used = different, made, left, past = 0, answer[5] = { 0 };
		unsigned (*places)[3] = NULL;
		D3DPRIMITIVETYPE const kind = (D3DPRIMITIVETYPE)kinds[test_next(sizeof(kinds) / sizeof(kinds[0]))];
		int const depth = (int)test_next(3);
		float near, spread = test_next(2) ? 600.0f : 2600.0f;
		unsigned long before[6], ours[6], theirs[6], again[6];
		unsigned together, fewer, same;
		DWORD rectangle[4];
		int good, answered, nowhere = 0;
		test_near = test_next(2) ? 0.0f : 0.05f;
		near = test_near > 0.0f ? test_near : 1.0f;
		for (i = 0; i < different; i++)
		{
			float *parts = (float *)&v[i];
			for (k = 0; k < sizeof(v[i]) / sizeof(float); k++)
				parts[k] = test_part() * 100.0f;
			v[i].x = test_part() * spread - spread * 0.2f;
			v[i].y = test_part() * spread - spread * 0.2f;
			v[i].z = test_part() * 16777215.0f;
			v[i].w = near + test_part() * 1000.0f;
			if (behind && test_next(8))
				v[i].w = near * (test_part() * 1.5f - 0.5f);
			if (odd && test_next(12) == 0)
				test_spoil(&v[i], near);
			if (i && test_next(8) == 0)
			{
				v[i].x = v[i - 1].x;
				v[i].y = v[i - 1].y;
			}
			if (test_next(400) == 0)
				v[i].texture[test_next(4)][test_next(4)] = NAN;
		}
		memcpy(kept, v, different * sizeof(*v));
		for (i = 0; i < count; i++)
		{
			order[i] = !by_name ? i : i > 2 && test_next(3) ? order[i - 1 - test_next(3)] : test_next(different);
			list[i] = v[order[i]];
		}
		D3D__RenderState[D3DRS_CULLMODE] = test_next(3) == 0 ? 0 : test_next(2) ? D3DCULL_CW : D3DCULL_CCW;
		D3D__RenderState[D3DRS_ZENABLE] = (DWORD)depth;
		D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] = test_next(2) ? 0x10 : test_next(2);
		memset(&pixel, 0, sizeof(pixel));
		pixel.depth = depth && test_next(16) == 0 ? 0 : depth;
		pixel.depth_near = test_near;
		for (i = 0; i < 4; i++)
			pixel.samplers[i].on = test_next(2);
		rectangle[0] = test_next(300);
		rectangle[1] = test_next(300);
		rectangle[2] = rectangle[0] + 1 + test_next(600);
		rectangle[3] = rectangle[1] + 1 + test_next(600);
		test_counts(before);
		answered = port_assemble_named(kind, v, used, 4096, by_name ? order : NULL, count, &pixel, 1, rectangle, &places, answer);
		test_counts(ours);
		if (!answered)
		{
			refused++;
			wrong += memcmp(kept, v, different * sizeof(*v)) != 0 || memcmp(before, ours, sizeof(ours)) != 0;
			continue;
		}
		given++;
		/* the device's way, every triangle before the near plane put
		   together, then those left out: a draw on w with no depth target
		   has no depth test */
		port_graphics.depth_target = NULL;
		left = test_device(kind, list, count, &pixel, near, a, b, &whole, &together);
		made = port_clip_guard(whole, left, between, PORT_GUARD);
		now = between;
		test_counts(theirs);
		if (depth != 2 || pixel.depth == 2 || fault == 4)
			port_graphics.depth_target = (struct D3DSurface *)(void *)&pixel;
		same = test_device(kind, list, count, &pixel, near, c, e, &also, &fewer);
		port_graphics.depth_target = NULL;
		test_counts(again);
		same = same == left && !fewer == !together && fewer <= together &&
			memcmp(whole, also, left * sizeof(*whole)) == 0;
		/* (the guard lines' count is the last: they are not asked again) */
		for (i = 0; i < 5; i++)
			same &= again[i] - theirs[i] == theirs[i] - ours[i];
		shorts += together - fewer;
		for (i = 0; i < different; i++)
			for (k = 0; k < 4; k++)
				nowhere |= pixel.samplers[k].on && !(isfinite(kept[i].texture[k][0]) && isfinite(kept[i].texture[k][1]) &&
					isfinite(kept[i].texture[k][2]) && isfinite(kept[i].texture[k][3]));
		good = same && made == answer[0] && left == answer[1] && nowhere == (int)answer[4];
		for (i = 0; i < 6; i++)
			good &= theirs[i] - ours[i] == ours[i] - before[i];
		for (i = 1; i < 6; i++)
			if (ours[i] != before[i])
				break;
		cuts += i < 6;
		if (fault == 3)
			rectangle[0]++, rectangle[2]--;
		for (i = 0; i < made; i++)
		{
			for (k = 0; k < 3 && fault != 1; k++)
			{
				now[i].x[k] = test_step(now[i].x[k]);
				now[i].y[k] = test_step(now[i].y[k]);
			}
			if (good)
			{
				unsigned turned[3] = { places[i][0], places[i][1], places[i][2] };
				if (fault == 2 && i == 7)
					turned[0] = places[i][1], turned[1] = places[i][0];
				test_triangle(v, turned, &own);
				good = memcmp(&own, &now[i], sizeof(own)) == 0;
			}
			past += (unsigned)test_past(&now[i], rectangle);
		}
		good = good && past == answer[2];
		triangles += made;
		pasts += past;
		if (good)
		{
			unsigned const inside = port_named_inside(made);
			good = inside == made - past;
			for (i = k = 0; good && i < made; i++)
				if (!test_past(&now[i], rectangle))
				{
					test_triangle(v, places[k++], &own);
					good = memcmp(&own, &now[i], sizeof(own)) == 0;
				}
		}
		wrong += !good;
	}
	printf("named: %lu draws, %lu given, %lu of them with a cut triangle, %lu triangles, %lu past a side, %lu refused, "
		"%lu left out before the near plane, %lu wrong\n", draws, given, cuts, triangles, pasts, refused, shorts, wrong);
	return wrong != 0;
}
