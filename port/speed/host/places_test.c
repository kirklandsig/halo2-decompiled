/* port/speed/host/places_test.c: the corners' places
   (graphics_triangles.c's port_assemble_places) against the
   assembly, the device's cuts and its cull, a host C test of
   port/speed/test.py's. It links with the raster stage alone (the parts
   it reaches; the five things of other files they read are here).

   Random draws of 0 to 39 vertices of every primitive, some with a corner
   a cut touches (no number, infinity, before the near plane, at or behind
   the eye, past the guard lines, outside the depth range), under every
   cull mode and each depth test. Where the call answers, the draw must be
   one that no cut touches, and its triangles, put together from the places,
   the same bytes in the same order as the assembly's after the cull, with
   as many counted as dropped; where it does not, nothing may be counted.

   Prints "places: <draws> draws, <given> given, <triangles> triangles,
   <refused> refused, <touched> of them touched by a cut, <wrong> wrong". */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../graphics/graphics.h"

int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made);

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
	*far_plane = 10000.0f;
	return test_near != 0.0f;
}

int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	(void)surface;
	(void)out;
	return 0;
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

/* a corner a cut touches, or one with no place */
static void test_spoil(struct port_vertex_out *v, float near)
{
	switch (test_next(9))
	{
	case 0: v->x = NAN; break;
	case 1: v->y = INFINITY; break;
	case 2: v->z = -INFINITY; break;
	case 3: v->w = 0.0f; break;
	case 4: v->w = -5.0f; break;
	case 5: v->x = -3000.0f; break;
	case 6: v->z = 17000000.0f; break;
	case 7: v->w = near * 0.5f; break;
	default: v->w = NAN; break;
	}
}

int main(int argc, char **argv)
{
	unsigned long draws = argc > 1 ? strtoul(argv[1], NULL, 10) : 100000, d;
	unsigned long given = 0, refused = 0, touched = 0, triangles = 0, wrong = 0;
	static struct port_vertex_out v[64];
	static struct port_triangle a[256], cut[1024], between[512], own;
	static unsigned places[128][3];
	static int const kinds[] = { 5, 6, 7, 8, 1, 2, 3 };   /* lists, strips, fans and quads, then points and lines */
	for (d = 0; d < draws; d++)
	{
		unsigned count = test_next(40), made, now = 0, i, k;
		D3DPRIMITIVETYPE kind = (D3DPRIMITIVETYPE)kinds[test_next(8) ? test_next(4) : test_next(7)];
		int odd = test_next(3) == 0, depth = (int)test_next(3), answer, needs = 0, good = 1;
		float near, spread = test_next(2) ? 600.0f : 2200.0f;
		unsigned long culled, before = port_pixel_counts.culled;
		test_near = test_next(2) ? 0.0f : 0.05f;
		/* the device's near plane (graphics_target.c) */
		near = test_near > 0.0f ? test_near : 1.0f;
		for (i = 0; i < count; i++)
		{
			float *parts = (float *)&v[i];
			for (k = 0; k < sizeof(v[i]) / sizeof(float); k++)
				parts[k] = test_part() * 100.0f;
			v[i].x = test_part() * spread;
			v[i].y = test_part() * spread;
			v[i].z = test_part() * 16777215.0f;
			v[i].w = near + test_part() * 1000.0f;
			if (odd && test_next(12) == 0)
				test_spoil(&v[i], near);
			if (i && test_next(6) == 0)
			{
				v[i].x = v[i - 1].x;
				v[i].y = v[i - 1].y;
			}
		}
		D3D__RenderState[D3DRS_CULLMODE] = test_next(3) == 0 ? 0 : test_next(2) ? D3DCULL_CW : D3DCULL_CCW;
		D3D__RenderState[D3DRS_ZENABLE] = (DWORD)depth;
		D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] = test_next(2);
		answer = port_assemble_places(kind, v, count, places, 128, &now);
		culled = port_pixel_counts.culled - before;
		port_pixel_counts.culled = before;
		/* the device's way: the assembly, the cut its depth test takes, the
		   cull, the guard lines */
		made = port_assemble(kind, v, count, a, 256, 1.0f, 0);
		for (i = 0; i < made && depth == 2; i++)
			for (k = 0; k < 3; k++)
				needs |= !(a[i].w[k] >= near);
		if (made && depth == 1 && (D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] & 1))
		{
			unsigned long cuts = port_pixel_counts.depth_range_cut;
			needs |= port_clip_depth_range(a, made, cut, between, (float)PORT_DEPTH_MAX) != made;
			needs |= cuts != port_pixel_counts.depth_range_cut;
		}
		if (made && depth == 0)
			needs |= port_eye_cut_needed(a, made);
		if (port_primitive_culled(kind))
			made = port_cull(a, made, D3D__RenderState[D3DRS_CULLMODE]);
		if (made)
			needs |= port_guard_count(a, made, PORT_GUARD) != 0;
		if (!answer)
		{
			refused++;
			touched += (unsigned long)needs;
			wrong += culled != 0;
			continue;
		}
		given++;
		triangles += now;
		good = !needs && now == made && culled == port_pixel_counts.culled - before;
		for (i = 0; good && i < now; i++)
		{
			for (k = 0; k < 3; k++)
			{
				struct port_vertex_out const *c = &v[places[i][k]];
				own.x[k] = c->x;
				own.y[k] = c->y;
				own.z[k] = c->z;
				own.w[k] = c->w;
				own.fog[k] = c->fog;
				memcpy(own.color[k], c->color, sizeof(own.color[k]));
				memcpy(own.specular[k], c->specular, sizeof(own.specular[k]));
				memcpy(own.texture[k], c->texture, sizeof(own.texture[k]));
			}
			good = memcmp(&own, &a[i], sizeof(own)) == 0;
		}
		wrong += !good;
	}
	printf("places: %lu draws, %lu given, %lu triangles, %lu refused, %lu of them touched by a cut, %lu wrong\n", draws,
		given, triangles, refused, touched, wrong);
	return wrong != 0;
}
