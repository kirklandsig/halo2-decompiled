/* port/speed/host/dropped_triangles_test.c: a draw's triangles by the places of
   their corners (port_assemble_places in graphics_triangles.c) against the
   device's way: the assembly, the cuts and the cull. A host C test of
   port/speed/test.py's. It links without the pixel stage, whose near and far
   planes are its own (test_corners.h).

   Random draws of 0 to 39 vertices of every primitive, under every cull mode
   and each depth test. In some a cut touches a corner: it has no number, is
   infinite, before the near plane, at or behind the eye, past the guard lines
   or outside the depth range.

   Where the call answers, no cut may touch the draw, and the triangles put
   together from the places must be the device's: the same bytes in the same
   order, with as many counted as dropped. Where it does not answer, nothing
   may be counted.

   Argument 1: how many draws.

   Prints "dropped_triangles: <draws> draws, <given> given, <triangles>
   triangles, <refused> refused, <touched> of them touched by a cut, <wrong>
   wrong". */

#include "test_corners.h"

/* graphics_triangles.c's */
int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made);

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

/* Whether the triangle that the assembly gives back of an empty strip of quads
   is missing. Of a list left empty the assembly gives the first triangle back
   when that has no area. port_assemble_places does so too, except for a strip
   of quads. The triangle has no pixel, so the picture is the same. */
static int test_none_given_back(D3DPRIMITIVETYPE kind, unsigned now, struct port_triangle const *a, unsigned made)
{
	unsigned k, together = 0;
	for (k = 0; k < 3; k++)
		together += a->x[k] == a->x[(k + 1) % 3] && a->y[k] == a->y[(k + 1) % 3];
	return (int)kind == PORT_PRIMITIVE_QUADSTRIP && !now && made == 1 && together;
}

int main(int argc, char **argv)
{
	unsigned long draws = test_count_of(argc, argv, 100000), d;
	unsigned long given = 0, refused = 0, touched = 0, triangles = 0, wrong = 0;
	static struct port_vertex_out v[64];
	static struct port_triangle a[256], cut[1024], between[512], own;
	static unsigned places[128][3];
	/* those of triangles and quads, then points and lines (3 is a loop of lines, which the game never draws) */
	static int const kinds[] = { D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLEFAN, D3DPT_QUADLIST,
		PORT_PRIMITIVE_QUADSTRIP, D3DPT_POINTLIST, D3DPT_LINELIST, 3, D3DPT_LINESTRIP };
	for (d = 0; d < draws; d++)
	{
		unsigned count = test_next(40), made, now = 0, i, k;
		D3DPRIMITIVETYPE kind = (D3DPRIMITIVETYPE)kinds[test_next(8) ? test_next(5) : test_next(9)];
		int odd = test_next(3) == 0, depth = (int)test_next(3), answer, needs = 0, good = 1;
		float near, spread = test_next(2) ? 600.0f : 2200.0f;
		unsigned long culled, before = port_pixel_counts.culled;
		near = test_new_near();
		for (i = 0; i < count; i++)
		{
			test_corner(&v[i], spread, 0.0f, near);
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
		good = !needs && (now == made || test_none_given_back(kind, now, a, made)) && culled == port_pixel_counts.culled - before;
		for (i = 0; good && i < now; i++)
		{
			test_triangle(v, places[i], &own);
			good = memcmp(&own, &a[i], sizeof(own)) == 0;
		}
		wrong += !good;
	}
	printf("dropped_triangles: %lu draws, %lu given, %lu triangles, %lu refused, %lu of them touched by a cut, %lu wrong\n", draws,
		given, triangles, refused, touched, wrong);
	return wrong != 0;
}
