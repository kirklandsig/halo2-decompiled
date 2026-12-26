/* port/graphics/graphics_triangles.c: a draw's vertices become triangles in
   the window, for both ways of drawing.

   The vertex stage (graphics_program.c) leaves each vertex its place in the
   window and what its corner carries. Here they become the triangles of the
   draw's kind of primitive, a line or a point two of them (port_assemble);
   what reaches behind the eye, out of the depth range or far past the window
   is cut (the port_clip functions); and what faces away is dropped
   (port_cull). The device's file graphics_target_draw.c calls these one after the
   other, and gives the list to the software drawing (graphics_queue.c) or
   to the graphics card (graphics_vulkan.c).

   A triangle written out has 348 bytes, and most are dropped again. So there
   are two shorter ways to the same list: port_assemble does not write what
   would be dropped, and port_assemble_places and port_assemble_named name a
   triangle's corners by their places among the vertices. */

#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_stages.h"

/* ---- assembling ---- */

/* the cull mode: the game draws its text and its screen rectangles with
   0x901 (interface_quad_set_material, render_visibility_lists.cpp) as quads and fans whose corners
   go round clockwise on the screen (text_draw_glyph_quad: top left, top right,
   bottom right, bottom left; solid_rectangle_draw the same), and those are
   drawn: so 0x901 drops the triangles that turn the other way, and 0x900
   (cloth_draw_pass writes it as 0x901 - 1) those that turn clockwise. The
   turn is taken from the corners in the window, y downwards. */
/* (the turn's test as a call of its own, the cull's and the assembly's: 1
   when the mode drops a triangle with these corners) */
static inline __attribute__((always_inline)) int port_cull_drops(float x0, float y0, float x1, float y1, float x2,
	float y2, DWORD mode)
{
	float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
	int clockwise = area > 0.0f;
	return (mode == D3DCULL_CCW && !clockwise) || (mode == D3DCULL_CW && clockwise);
}

/* 1 for a triangle with two corners at one place, whose AREA
   (port_cull_drops's, 0 for each of them) covers nothing. The game's
   strips are stitched together with them: more than two in five of the
   triangles the cull leaves in a level's frame, each of which would be
   copied into the queue and looked at for its box. port_early_drops leaves
   them out of a draw's list as it does the culled ones, under the same
   conditions (no cut can touch one). */
static inline __attribute__((always_inline)) int port_cull_no_area(float x0, float y0, float x1, float y1, float x2,
	float y2)
{
	float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
	return area == 0.0f && ((x0 == x1 && y0 == y1) || (x1 == x2 && y1 == y2) || (x2 == x0 && y2 == y0));
}

/* ---- the cull at the assembly ----

   port_assemble puts a draw's triangles together from its vertices (348
   bytes each), and the cull drops about half of them in a level's frame.
   So port_assemble leaves out, as it goes, a triangle the cull would drop:
   it is never written, and the kept ones are never moved down over it. The
   test is the cull's own (port_cull_drops, on the vertices' places, which
   are the triangle's corners bit for bit). Between the assembly and the
   cull the device may cut the list (graphics_target_draw.c: at the near plane
   with the depth test on w, at the depth range on z where
   D3DRS_DEPTHCLIPCONTROL asks for it (port_depth_culled), at the eye's plane
   with no depth test)
   and counts the triangles on z with a corner at or behind the eye. Each
   cut takes a triangle wholly inside its bound as it is, in its place in
   the order, so a triangle left out here is one that:
   - has every corner's x, y, z and w finite (the eye's cut leaves out the
     others first and counts them apart);
   - has every w at or past the eye's plane (PORT_EYE_NEAR, so above 0:
     not one of those counted on z) and, with D3DRS_ZENABLE 2, at or past
     the near plane the device will cut at (the device's plane as
     port_pixel_clip_planes reads it, 1 where it has none);
   - with D3DRS_ZENABLE 1 and that cut asked for, has every corner
     inside both bounds of the depth range (port_depth_bound_distance, the
     cut's own test).
   Such a triangle reaches the cull unchanged whichever cut comes, and the
   cull drops it; left out here, the list the cull leaves is the same,
   triangle for triangle. The states are read here as the device reads
   them a few lines later, on the same thread with no call of the game's
   between. Where a list would come out empty its first triangle is put
   back for the cull to drop, so the device takes the same path for it (a
   draw with no triangle put together is counted apart). The triangles left
   out here are added to the count of culled ones.

   With the depth test on w it leaves out a second kind too: a triangle
   whose three corners all lie before the near plane, which port_clip_w
   counts and drops whole. A level's large meshes reach behind the player,
   and a draw of 3,000 such triangles that ends in no pixel was a megabyte
   written and read again. That a cut on w comes at all is port_pixel_begin's
   to say (it needs a depth target it can read, else the draw has no depth
   test), so the same is asked here. They are added to the count of those
   the near plane cut, and where nothing else is left the first of them is
   put back for the cut to drop.

   HALO2_PORT_RASTER_CULL: unset or 1, this; 0, every triangle put
   together and the cull alone drops; check, every triangle put together,
   the ones this would leave out kept beside the list, and at the cull
   each of them looked for, in order, among the triangles the cull drops:
   one not found there bit for bit is counted and told on the error output
   ("graphics: raster cull check: ..."; the counts are also in the
   queue's notes). */
struct port_early_cull
{
	int on;             /* 0 off, 1 leaves out, 2 the check */
	DWORD mode;         /* D3DRS_CULLMODE */
	float w_least;      /* every corner's w at least this */
	int z_range;        /* the cut at the depth range may come */
	unsigned left;      /* triangles left out so far in this list */
	unsigned none;      /* and those of them with two corners at one place */
	struct port_vertex_out const *first[3];   /* the first one left out */
	int cuts_w;         /* the cut on w comes, at the plane NEAR */
	float near;
	unsigned before;    /* triangles wholly before it left out so far */
	struct port_vertex_out const *first_before[3];
};

static int port_early_mode_value = -1;
/* the triangles left out at the assembly; the check's: those compared at
   the cull, and those of them the cull did not drop as they were */
static unsigned long port_early_left, port_early_checked, port_early_different;
/* the triangles left out with two corners at one place (the check counts
   them among those compared, and those with an area after all among the
   different) */
static unsigned long port_early_none;
/* the check's copies of the triangles the assembly would leave out */
static struct port_triangle *port_early_kept;
static unsigned port_early_kept_count, port_early_kept_room;

static void port_early_last_report(void);

static __attribute__((noinline)) int port_early_mode_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_CULL");
	int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
	port_early_mode_value = mode;
	if (mode == 2)
		port_at_end(port_early_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_early_mode(void)
{
	int mode = port_early_mode_value;
	return mode >= 0 ? mode : port_early_mode_read();
}

static void port_early_report(char const *when)
{
	fprintf(stderr, "graphics: raster cull check: %s%lu triangles the assembly would leave out, %lu of them not "
		"dropped by the cull as they were\n", when, port_early_checked, port_early_different);
}

static void port_early_last_report(void)
{
	if (port_early_mode_value == 2)
		port_early_report("at the end, ");
}

void port_triangles_note(void)
{
	fprintf(stderr, "raster notes, triangles: left out before they were put together %lu, compared at the cull %lu, not dropped "
		"there as they were %lu\n", port_early_left, port_early_checked, port_early_different);
}

/* the check, at the cull: every triangle the assembly kept a copy of is
   one the cull drops now, the same bits, in the same order */
static __attribute__((noinline)) void port_early_check(struct port_triangle const *triangles, unsigned count, DWORD mode)
{
	unsigned next = 0, i;
	unsigned long different;
	for (i = 0; i < count && next < port_early_kept_count; i++)
	{
		struct port_triangle const *t = &triangles[i];
		if ((mode == D3DCULL_CW || mode == D3DCULL_CCW) &&
			port_cull_drops(t->x[0], t->y[0], t->x[1], t->y[1], t->x[2], t->y[2], mode) &&
			!memcmp(t, &port_early_kept[next], sizeof(*t)))
			next++;
	}
	different = port_early_kept_count - next;
	port_early_checked += port_early_kept_count;
	port_early_different += different;
	port_early_kept_count = 0;
	if (different && port_early_different - different < 20)
		port_early_report("");
}

/* the check's copy of a triangle the assembly would leave out */
static __attribute__((noinline)) void port_early_keep(struct port_triangle const *triangle)
{
	if (port_early_kept_count == port_early_kept_room)
	{
		unsigned room = port_early_kept_room ? 2 * port_early_kept_room : 256;
		struct port_triangle *more = realloc(port_early_kept, (size_t)room * sizeof(*more));
		if (!more)
		{
			/* no room for the copy: told as a triangle not found */
			port_early_checked++;
			port_early_different++;
			return;
		}
		port_early_kept = more;
		port_early_kept_room = room;
	}
	port_early_kept[port_early_kept_count++] = *triangle;
}

unsigned port_cull(struct port_triangle *triangles, unsigned count, DWORD mode)
{
	unsigned kept = 0, i;
	if (port_early_mode_value == 2)
		port_early_check(triangles, count, mode);
	if (mode != D3DCULL_CW && mode != D3DCULL_CCW)
		return count;
	for (i = 0; i < count; i++)
	{
		struct port_triangle const *t = &triangles[i];
		if (port_cull_drops(t->x[0], t->y[0], t->x[1], t->y[1], t->x[2], t->y[2], mode))
		{
			port_pixel_counts.culled++;
			continue;
		}
		if (kept != i)
			triangles[kept] = triangles[i];
		kept++;
	}
	return kept;
}

/* the near plane. The game's vertex programs end in the window: x times
   the scale over w plus the centre, for x, y and z, the scale and centre
   being render_view_set_constants's registers -86 and -85 (the game's programs read
   them as constants 10 and 11 in their last instructions, the window
   transform the built-in g_vertex_shader_builtin_code ends with too). So a corner's place
   before the division is the window place less the centre, times w over
   the scale; a triangle is cut where w reaches the near plane along its
   edges (every output weighed there as well), and the pieces go back to
   the window the same way. */
#define PORT_CLIP_PARTS 29   /* x, y, z, w, colour 4, specular 4, textures 16, fog */

/* the order of an edge's two ends, by their places before the division
   (x, then y, z, w): a cut works a new corner from the end that comes
   first, so the two triangles that share an edge, which go along it in
   opposite directions, get the same corner on it and still meet there */
static int port_clip_before(float const a[PORT_CLIP_PARTS], float const b[PORT_CLIP_PARTS])
{
	int k;
	for (k = 0; k < 4; k++)
		if (a[k] != b[k])
			return a[k] < b[k];
	return 0;
}

static void port_unproject(struct port_triangle const *t, int i, float const scale[3], float const centre[3],
	float out[PORT_CLIP_PARTS])
{
	out[0] = (t->x[i] - centre[0]) * t->w[i] / scale[0];
	out[1] = (t->y[i] - centre[1]) * t->w[i] / scale[1];
	out[2] = (t->z[i] - centre[2]) * t->w[i] / scale[2];
	out[3] = t->w[i];
	memcpy(&out[4], t->color[i], 4 * sizeof(float));
	memcpy(&out[8], t->specular[i], 4 * sizeof(float));
	memcpy(&out[12], t->texture[i], 16 * sizeof(float));
	out[28] = t->fog[i];
}

static void port_project(struct port_triangle *t, int i, float const in[PORT_CLIP_PARTS], float const scale[3],
	float const centre[3])
{
	float over = 1.0f / in[3];
	t->x[i] = in[0] * scale[0] * over + centre[0];
	t->y[i] = in[1] * scale[1] * over + centre[1];
	t->z[i] = in[2] * scale[2] * over + centre[2];
	t->w[i] = in[3];
	memcpy(t->color[i], &in[4], 4 * sizeof(float));
	memcpy(t->specular[i], &in[8], 4 * sizeof(float));
	memcpy(t->texture[i], &in[12], 16 * sizeof(float));
	t->fog[i] = in[28];
}

/* the cut at the plane where w is near, each triangle cut counted in
   cuts: port_clip_near's, and port_clip_eye's for the draws with no depth
   test */
static unsigned port_clip_w(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near,
	unsigned long *cuts)
{
	float const *scale = port_graphics.vertex_constants[10], *centre = port_graphics.vertex_constants[11];
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		float corner[3][PORT_CLIP_PARTS], polygon[4][PORT_CLIP_PARTS];
		int inside[3], i, n = 0;
		for (i = 0; i < 3; i++)
			inside[i] = triangle->w[i] >= near;
		if (inside[0] && inside[1] && inside[2])
		{
			out[made++] = *triangle;
			continue;
		}
		(*cuts)++;
		if ((!inside[0] && !inside[1] && !inside[2]) || scale[0] == 0.0f || scale[1] == 0.0f || scale[2] == 0.0f)
			continue;
		for (i = 0; i < 3; i++)
			port_unproject(triangle, i, scale, centre, corner[i]);
		/* the corners past the plane, in order, and where each edge
		   crosses it */
		for (i = 0; i < 3; i++)
		{
			int j = (i + 1) % 3, k;
			if (inside[i])
				memcpy(polygon[n++], corner[i], sizeof(corner[i]));
			if (inside[i] != inside[j])
			{
				int i_first = port_clip_before(corner[i], corner[j]);
				float const *first = i_first ? corner[i] : corner[j], *second = i_first ? corner[j] : corner[i];
				float along = (near - first[3]) / (second[3] - first[3]);
				for (k = 0; k < PORT_CLIP_PARTS; k++)
					polygon[n][k] = first[k] + (second[k] - first[k]) * along;
				polygon[n][3] = near;
				n++;
			}
		}
		for (i = 1; i + 1 < n; i++)
		{
			struct port_triangle *piece = &out[made++];
			port_project(piece, 0, polygon[0], scale, centre);
			port_project(piece, 1, polygon[i], scale, centre);
			port_project(piece, 2, polygon[i + 1], scale, centre);
		}
	}
	return made;
}

unsigned port_clip_near(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near)
{
	return port_clip_w(triangles, count, out, near, &port_pixel_counts.near_cut);
}

/* the eye's plane for the draws with no depth test. A corner at or behind
   the eye (w at or below 0) has a window place mirrored through the
   centre: drawn from the corners' window places, a triangle across the
   eye's plane would go through infinity (its corners' places joined the
   wrong way round, over the part of the screen it does not reach), and one
   wholly behind the eye would be drawn mirrored. No device draws either:
   what lies at or behind the eye has no place on the screen. The game does
   give such triangles, millions of them in the second level's draws with
   no depth test, most with corners of no number (NaN) at all.
   So, before the cull and for both paths alike: a triangle with a corner
   whose x, y, z or w is no finite number has no place and is left out;
   the rest are cut where w reaches PORT_EYE_NEAR, a little before the eye
   (no depth test gives a near plane of its own), as the near plane cuts
   them (port_clip_w): those wholly before it are left out, those across it
   cut into one or two whose new corners lie far out (the guard lines cut
   them next). A draw whose corners all lie past it is left as it is. */
int port_eye_cut_needed(struct port_triangle const *triangles, unsigned count)
{
	unsigned t;
	int i;
	for (t = 0; t < count; t++)
		for (i = 0; i < 3; i++)
			if (!(triangles[t].w[i] >= PORT_EYE_NEAR) || !isfinite(triangles[t].w[i]) ||
				!isfinite(triangles[t].x[i]) || !isfinite(triangles[t].y[i]) || !isfinite(triangles[t].z[i]))
				return 1;
	return 0;
}

unsigned port_clip_eye(struct port_triangle const *triangles, unsigned count, struct port_triangle *out)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		int i, placed = 1;
		for (i = 0; i < 3; i++)
			if (!isfinite(triangle->w[i]) || !isfinite(triangle->x[i]) || !isfinite(triangle->y[i]) ||
				!isfinite(triangle->z[i]))
				placed = 0;
		if (!placed)
		{
			port_pixel_counts.eye_placeless++;
			continue;
		}
		made += port_clip_w(triangle, 1, out + made, PORT_EYE_NEAR, &port_pixel_counts.eye_cut);
	}
	return made;
}

/* the counts of the eye's cut, for the tests: triangles cut, and left
   out with a corner of no finite place */
void port_eye_counts(unsigned long counts[2])
{
	counts[0] = port_pixel_counts.eye_cut;
	counts[1] = port_pixel_counts.eye_placeless;
}

/* the depth range on z. With the depth test on the window z (D3DRS_ZENABLE
   1) and D3DRS_DEPTHCLIPCONTROL 0 or 1 (port_depth_culled; the light passes
   that draw the casters into the shadow map set 1, or 0x10 when
   g_render_view_storage.flags's bit 4 is set: shadow_map_states_begin), a pixel
   whose depth lies before 0 or past the largest is left out, not held at the end. The cut is made on the
   triangle, before the division, as the near plane's: a corner's window z
   times its w, z w, is a sum of its place before the division (x, y, z, w)
   and so changes evenly along an edge there; the depth range is
   0 <= z w <= largest w. That also leaves out every part of a triangle at
   or behind the eye (w at or below 0: both bounds hold only where w is not
   negative), which the window place of such a corner cannot show: a
   light's casters in the second level reach behind the light, and their
   corners have window z near -2e9 and 3e9. One bound at a time: lo 1 keeps
   z w >= 0, lo 0 keeps z w <= largest w; a corner on neither side of a
   bound (w and z w both 0) has no window place, and the rasteriser drops
   its triangle (port_snap_with). */
/* (a corner's distance from a bound, the cut's and the assembly's: inside
   where it is not below 0) */
static inline __attribute__((always_inline)) float port_depth_bound_distance(float z, float w, int lo, float largest)
{
	float zw = z * w;
	return lo ? zw : largest * w - zw;
}

static unsigned port_clip_depth_bound(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	int lo, float largest)
{
	float const *scale = port_graphics.vertex_constants[10], *centre = port_graphics.vertex_constants[11];
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		float corner[3][PORT_CLIP_PARTS], polygon[4][PORT_CLIP_PARTS], distance[3];
		int inside[3], i, n = 0;
		/* the bound's distance, 0 where the cut puts a corner: z w is the
		   place before the division's z times the scale plus w times the
		   centre, so it changes evenly along an edge as that place does */
		for (i = 0; i < 3; i++)
		{
			distance[i] = port_depth_bound_distance(triangle->z[i], triangle->w[i], lo, largest);
			inside[i] = distance[i] >= 0.0f;
		}
		if (inside[0] && inside[1] && inside[2])
		{
			out[made++] = *triangle;
			continue;
		}
		port_pixel_counts.depth_range_cut++;
		if ((!inside[0] && !inside[1] && !inside[2]) || scale[0] == 0.0f || scale[1] == 0.0f || scale[2] == 0.0f)
			continue;
		for (i = 0; i < 3; i++)
			port_unproject(triangle, i, scale, centre, corner[i]);
		for (i = 0; i < 3; i++)
		{
			int j = (i + 1) % 3, k;
			if (inside[i])
				memcpy(polygon[n++], corner[i], sizeof(corner[i]));
			if (inside[i] != inside[j])
			{
				int i_first = port_clip_before(corner[i], corner[j]);
				float const *first = i_first ? corner[i] : corner[j], *second = i_first ? corner[j] : corner[i];
				float d_first = i_first ? distance[i] : distance[j], d_second = i_first ? distance[j] : distance[i];
				float along = d_first / (d_first - d_second);
				for (k = 0; k < PORT_CLIP_PARTS; k++)
					polygon[n][k] = first[k] + (second[k] - first[k]) * along;
				/* (every corner given lies past the eye's plane; one made next to
				   it may round to a w of 0, which has no window place) */
				if (!(polygon[n][3] >= PORT_EYE_NEAR))
					polygon[n][3] = PORT_EYE_NEAR;
				n++;
			}
		}
		for (i = 1; i + 1 < n; i++)
		{
			struct port_triangle *piece = &out[made++];
			port_project(piece, 0, polygon[0], scale, centre);
			port_project(piece, 1, polygon[i], scale, centre);
			port_project(piece, 2, polygon[i + 1], scale, centre);
		}
	}
	return made;
}

unsigned port_clip_depth_range(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	struct port_triangle *between, float largest)
{
	/* the eye's plane first: the two bounds meet where w is 0, so the edge
	   the first leaves along z w = 0 was cut by the second at a corner with
	   no window place, and the piece with it was lost. Up to two pieces a
	   triangle from each cut, eight in all */
	unsigned made = port_clip_eye(triangles, count, out);
	made = port_clip_depth_bound(out, made, between, 1, 0.0f);
	return port_clip_depth_bound(between, made, out, 0, largest);
}

/* the guard lines. A triangle with a corner far outside the window (the
   ground under the eye, cut at the near plane, has corners thousands of
   pixels out) is cut at four lines, PORT_GUARD pixels either side of the
   window's first pixel in x and in y. The drawing backend's viewport
   reaches a pixel further (graphics_vulkan.c), so its host device is never
   given a triangle it would cut itself, with corners of its own making;
   both paths draw the pieces made here, from the same corners. The
   headless device draws them too: the picture does not depend on which
   path draws, and a corner too far out for the rasteriser's steps
   (port_snap_with) does not drop its triangle.

   The cut is made before the division, as the near plane's is: a corner's
   x, y and z times its w, and w, and its outputs change evenly along an
   edge there. A new corner on an edge is worked from the edge's two ends
   alone and always from the same end first (port_clip_before), so two
   triangles that share the edge get the same corner and their pieces
   still meet along it. A
   triangle with a corner at or behind the eye, or with a place that is no
   number, is left as it is. */
struct port_guard_corner
{
	float part[PORT_CLIP_PARTS];   /* x w, y w, z w, w, then the outputs as port_unproject lays them */
	int source;                    /* the triangle's own corner (0 to 2); -1: one the cut made */
};

/* one line: the side where sign times x (axis 0) or y (axis 1) is at most
   the guard is kept, which before the division is guard * w - sign * part
   at least 0. in has n corners, out room for n + 1; how many are left */
static int port_guard_line(struct port_guard_corner const *in, int n, struct port_guard_corner *out, int axis,
	float sign, float guard)
{
	int made = 0, i, k;
	for (i = 0; i < n; i++)
	{
		struct port_guard_corner const *a = &in[i], *b = &in[(i + 1) % n];
		float da = guard * a->part[3] - sign * a->part[axis], db = guard * b->part[3] - sign * b->part[axis];
		if (da >= 0.0f)
			out[made++] = *a;
		if ((da >= 0.0f) != (db >= 0.0f))
		{
			int a_first = port_clip_before(a->part, b->part);
			struct port_guard_corner const *first = a_first ? a : b, *second = a_first ? b : a;
			float df = a_first ? da : db, ds = a_first ? db : da;
			float along = df / (df - ds);
			for (k = 0; k < PORT_CLIP_PARTS; k++)
				out[made].part[k] = first->part[k] + (second->part[k] - first->part[k]) * along;
			out[made].source = -1;
			made++;
		}
	}
	return made;
}

/* 1 when every corner is on the kept side of a line (port_guard_line's own
   test on each, the same steps on the same numbers) */
static int port_guard_keeps_all(struct port_guard_corner const *in, int n, int axis, float sign, float guard)
{
	int i;
	for (i = 0; i < n; i++)
		if (!(guard * in[i].part[3] - sign * in[i].part[axis] >= 0.0f))
			return 0;
	return 1;
}

static void port_guard_corner_of(struct port_triangle *piece, int i, struct port_guard_corner const *corner,
	struct port_triangle const *from)
{
	if (corner->source >= 0)
	{
		int c = corner->source;
		piece->x[i] = from->x[c];
		piece->y[i] = from->y[c];
		piece->z[i] = from->z[c];
		piece->w[i] = from->w[c];
	}
	else
	{
		piece->x[i] = corner->part[0] / corner->part[3];
		piece->y[i] = corner->part[1] / corner->part[3];
		piece->z[i] = corner->part[2] / corner->part[3];
		piece->w[i] = corner->part[3];
	}
	memcpy(piece->color[i], &corner->part[4], 4 * sizeof(float));
	memcpy(piece->specular[i], &corner->part[8], 4 * sizeof(float));
	memcpy(piece->texture[i], &corner->part[12], 16 * sizeof(float));
	piece->fog[i] = corner->part[28];
}

/* whether a triangle is cut at the guard lines: a corner beyond one, every
   corner before the eye, every place a number. The twelve numbers (x, y, z
   and w of the three corners, one after another in the triangle) are
   tested side by side: finite as its exponent bits not all set (isfinite's
   answer), a finite w above 0 as its bits above 0 as a signed whole number
   (so a tiny w counts as above 0 even with denormals taken as zero), and
   the size of x and y above the guard. The answer is 0 when any corner
   fails a test, else whether any is beyond, which does not depend on the
   order the tests are made in. */
typedef char port_guard_numbers_in_a_row[offsetof(struct port_triangle, w) ==
	offsetof(struct port_triangle, x) + 9 * sizeof(float) ? 1 : -1];

static int port_guard_cuts(struct port_triangle const *t, float guard)
{
	port_ivec const exponent = { 0x7f800000, 0x7f800000, 0x7f800000, 0x7f800000 };
	port_ivec const size = { 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff };
	port_vec a, b, c, g = { guard, guard, guard, guard };
	port_ivec ai, bi, ci, bad, beyond, nothing = { 0, 0, 0, 0 };
	memcpy(&a, &t->x[0], sizeof(a));   /* x0 x1 x2 y0 */
	memcpy(&b, &t->y[1], sizeof(b));   /* y1 y2 z0 z1 */
	memcpy(&c, &t->z[2], sizeof(c));   /* z2 w0 w1 w2 */
	ai = (port_ivec)a;
	bi = (port_ivec)b;
	ci = (port_ivec)c;
	bad = ((ai & exponent) == exponent) | ((bi & exponent) == exponent) | ((ci & exponent) == exponent) |
		(~(ci > nothing) & (port_ivec){ 0, -1, -1, -1 });
	if (_mm_movemask_ps((__m128)bad))
		return 0;
	beyond = ((port_vec)(ai & size) > g) | (((port_vec)(bi & size) > g) & (port_ivec){ -1, -1, 0, 0 });
	return _mm_movemask_ps((__m128)beyond) != 0;
}

unsigned port_guard_count(struct port_triangle const *triangles, unsigned count, float guard)
{
	unsigned cuts = 0, t;
	for (t = 0; t < count; t++)
		cuts += (unsigned)port_guard_cuts(&triangles[t], guard);
	return cuts;
}

unsigned port_clip_guard(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float guard)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		struct port_guard_corner a[8], b[8], *in = a, *other = b, *swap;
		int n = 3, i, line;
		if (!port_guard_cuts(triangle, guard))
		{
			out[made++] = *triangle;
			continue;
		}
		port_pixel_counts.guard_cut++;
		for (i = 0; i < 3; i++)
		{
			a[i].part[0] = triangle->x[i] * triangle->w[i];
			a[i].part[1] = triangle->y[i] * triangle->w[i];
			a[i].part[2] = triangle->z[i] * triangle->w[i];
			a[i].part[3] = triangle->w[i];
			memcpy(&a[i].part[4], triangle->color[i], 4 * sizeof(float));
			memcpy(&a[i].part[8], triangle->specular[i], 4 * sizeof(float));
			memcpy(&a[i].part[12], triangle->texture[i], 16 * sizeof(float));
			a[i].part[28] = triangle->fog[i];
			a[i].source = i;
		}
		/* a line no corner is beyond is passed over: port_guard_line would
		   keep every corner of it in order and make none, so the corners are
		   already its answer */
		for (line = 0; line < 4; line++)
		{
			int axis = line >> 1;
			float sign = (line & 1) ? -1.0f : 1.0f;
			if (port_guard_keeps_all(in, n, axis, sign, guard))
				continue;
			n = port_guard_line(in, n, other, axis, sign, guard);
			swap = in;
			in = other;
			other = swap;
		}
		for (i = 1; i + 1 < n; i++)
		{
			struct port_triangle *piece = &out[made++];
			port_guard_corner_of(piece, 0, &in[0], triangle);
			port_guard_corner_of(piece, 1, &in[i], triangle);
			port_guard_corner_of(piece, 2, &in[i + 1], triangle);
		}
	}
	return made;
}

/* A line from a to b, as two triangles: a rectangle about the line, its two
   ends square to it and on the line's ends. The rule is read out of public
   pictures of lines of widths from an eighth of a pixel to 8, made on the
   console's hardware: an end's place is cut down to a sixteenth of a pixel;
   the rectangle is not the width across but the width times (long + short /
   2) / length, for the line's extents along its longer and its shorter axis
   and its own length (a quick stand-in for the length: right for a line
   along an axis, up to an eighth more for a slanting one); and a pixel's
   centre right on the right-hand side is drawn, on the left-hand side not,
   the other way round from a triangle's (above and below as a triangle's:
   the top is drawn, the bottom not). Hence the step of the rasteriser to
   the right, which turns its rule for a left and a right side round. With
   these a picture's sixteen lines have their pixels but for one or two in a
   thousand. Each end's two corners carry that end's vertex (its place in
   the depth, colours, coordinates and fog), so a value changes along the
   line alone. Both paths draw the same triangles, so the drawing backend
   and the software path give a line the same pixels. The width is the line
   width state's float (D3DRS_LINEWIDTH: immediate_primitive_begin sets 1.0 for its
   lines and immediate_primitive_end puts the size it kept back; the weather's
   streaks, weather_particles_render, set their tag's width); a width not above 0 or
   not a number (a state never set) draws one pixel wide, a working device's
   start. A line with its ends at one place makes none. */
static unsigned port_line_triangles(struct port_triangle *out, struct port_vertex_out const *a,
	struct port_vertex_out const *b, float width)
{
	struct port_vertex_out corner[4];
	float half = (width > 0.0f && width < 4096.0f ? width : 1.0f) * 0.5f;
	float dx, dy, across, down, reach;
	int i;
	corner[0] = *a;
	corner[1] = *b;
	for (i = 0; i < 2; i++)
	{
		corner[i].x = floorf(corner[i].x * 16.0f) * 0.0625f;
		corner[i].y = floorf(corner[i].y * 16.0f) * 0.0625f;
	}
	dx = corner[1].x - corner[0].x;
	dy = corner[1].y - corner[0].y;
	if (dx == 0.0f && dy == 0.0f)
		return 0;
	across = fabsf(dx);
	down = fabsf(dy);
	reach = half * (across > down ? across + down * 0.5f : down + across * 0.5f) / (dx * dx + dy * dy);
	corner[0].x += 1.0f / (float)PORT_RASTER_STEP;
	corner[1].x += 1.0f / (float)PORT_RASTER_STEP;
	corner[2] = corner[1];
	corner[3] = corner[0];
	for (i = 0; i < 4; i++)
	{
		float side = i < 2 ? reach : -reach;
		corner[i].x += dy * side;
		corner[i].y -= dx * side;
	}
	port_triangle_of(&out[0], &corner[0], &corner[1], &corner[2]);
	port_triangle_of(&out[1], &corner[0], &corner[2], &corner[3]);
	return 2;
}

/* A point as a square of two triangles, its sides the point's size
   (port_vertex_out's point_size: the vertex program's point size output,
   else one pixel) and its centre the point's place, every corner the
   point's vertex; the rasteriser's rules decide its pixels (a point one
   pixel square gets the one pixel whose centre it holds). With point
   sprites on (D3DRS_POINTSPRITEENABLE: the weather's points,
   view_projection_and_weather.cpp, turn them on), stage 3's texture coordinates run
   across the square from 0, 0 at its top left corner to 1, 1 at its
   bottom right (and 0, 1 in the last two parts): the weather's pixel
   program reads its texture on stage 3 alone for points
   (weather_particles_set_shader: stage 3's mode the flat texture's, its texel times the
   colour), so that stage is the sprite's. A size not above 0 or not a
   number draws nothing. A size above the console's largest is drawn at the
   largest, PORT_POINT_LARGEST: the weather's program gives a flake its size
   over its distance, hundreds of pixels for one before the eye, and the
   console draws no point wider than its point size word holds (511 eighths
   of a pixel; public tests on the console's hardware read, for a point at
   a pixel's centre, 63 by 63 pixels for every size a program writes from
   62.5 up, and find the size the program's alone while the point scale
   switch is on, as the game has it for every point it draws, whatever the
   scale's factors: A, B and C, view_projection_and_weather.cpp, are not read here).
   The same tests' pictures have, for a point at a whole pixel's corner,
   one pixel for the size 1, the one before it, but 4 by 4 for 3 and 6 by
   6 for 5: a pixel's centre right on the square's right or bottom edge is
   the point's too when the point is larger than a pixel. Hence the step of
   the rasteriser those two edges lie further out. */
#define PORT_POINT_LARGEST 63.875f
static unsigned port_point_triangles(struct port_triangle *out, struct port_vertex_out const *point, int sprites)
{
	static float const across[4] = { 0.0f, 1.0f, 1.0f, 0.0f }, down[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	struct port_vertex_out corner[4];
	float half = (point->point_size < PORT_POINT_LARGEST ? point->point_size : PORT_POINT_LARGEST) * 0.5f;
	float far_half = half > 0.5f ? half + 1.0f / (float)PORT_RASTER_STEP : half;
	int i;
	if (!(point->point_size > 0.0f))
		return 0;
	for (i = 0; i < 4; i++)
	{
		corner[i] = *point;
		corner[i].x += across[i] ? far_half : -half;
		corner[i].y += down[i] ? far_half : -half;
		if (sprites)
		{
			corner[i].texture[3][0] = across[i];
			corner[i].texture[3][1] = down[i];
			corner[i].texture[3][2] = 0.0f;
			corner[i].texture[3][3] = 1.0f;
		}
	}
	port_triangle_of(&out[0], &corner[0], &corner[1], &corner[2]);
	port_triangle_of(&out[1], &corner[0], &corner[2], &corner[3]);
	return 2;
}

int port_primitive_culled(D3DPRIMITIVETYPE primitive)
{
	return primitive == D3DPT_TRIANGLELIST || primitive == D3DPT_TRIANGLESTRIP || primitive == D3DPT_TRIANGLEFAN ||
		primitive == D3DPT_QUADLIST || (int)primitive == PORT_PRIMITIVE_QUADSTRIP;
}

/* (the near plane and the depth clip as the pixel stage and the device
   read them: graphics_pixel.c's port_pixel_clip_planes) */

/* the near plane the device cuts at with the depth test on w
   (graphics_target_draw.c): the pixel state's when it is above 0, else 1 */
static float port_early_near(void)
{
	float near_plane, far_plane;
	return port_pixel_clip_planes(&near_plane, &far_plane) && near_plane > 0.0f ? near_plane : 1.0f;
}

/* the least w no cut on w touches: PORT_EYE_NEAR, or with the depth test
   on w that near plane */
static float port_early_w_least(void)
{
	float near;
	if (D3D__RenderState[D3DRS_ZENABLE] != 2)
		return PORT_EYE_NEAR;
	near = port_early_near();
	return near > PORT_EYE_NEAR ? near : PORT_EYE_NEAR;
}

/* whether the device cuts this draw on w: port_pixel_begin's depth 2 */
static int port_early_cuts_w(void)
{
	struct port_target depth;
	return D3D__RenderState[D3DRS_ZENABLE] == 2 && port_graphics.depth_target &&
		port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &depth);
}

/* what the cull at the assembly needs of a draw (the note above
   port_early_cull): the states the device's cuts and its cull will read */
static void port_early_begin(struct port_early_cull *early, D3DPRIMITIVETYPE primitive)
{
	DWORD mode = D3D__RenderState[D3DRS_CULLMODE];
	early->on = early->cuts_w = 0;
	early->left = early->none = early->before = 0;
	if (port_early_mode_value == 2)
		port_early_kept_count = 0;
	if (!port_early_mode() || !port_primitive_culled(primitive))
		return;
	early->on = port_early_mode();
	early->mode = mode;
	early->w_least = port_early_w_least();
	early->z_range = D3D__RenderState[D3DRS_ZENABLE] == 1 && port_depth_culled();
	/* (the check puts every triangle together) */
	if (early->on == 1 && port_early_cuts_w())
	{
		early->cuts_w = 1;
		early->near = port_early_near();
	}
}

/* a vertex's x, y, z and w lie in a row (read four at once below) */
typedef char port_vertex_place_in_a_row[offsetof(struct port_vertex_out, w) ==
	offsetof(struct port_vertex_out, x) + 3 * sizeof(float) ? 1 : -1];

/* 1 when the cull drops the triangle of these vertices, 2 when two of its
   corners are at one place, and no cut before the cull can touch it (nor,
   for the second, the cut at the guard lines after it) */
static inline __attribute__((always_inline)) int port_early_drops(struct port_early_cull const *early,
	struct port_vertex_out const *a, struct port_vertex_out const *b, struct port_vertex_out const *c)
{
	__m128 pa, pb, pc, sum;
	int kind = 1;
	if (!port_cull_drops(a->x, a->y, b->x, b->y, c->x, c->y, early->mode))
	{
		if (__builtin_expect(!port_cull_no_area(a->x, a->y, b->x, b->y, c->x, c->y), 1) ||
			!(fabsf(a->x) <= PORT_GUARD && fabsf(a->y) <= PORT_GUARD && fabsf(b->x) <= PORT_GUARD &&
				fabsf(b->y) <= PORT_GUARD && fabsf(c->x) <= PORT_GUARD && fabsf(c->y) <= PORT_GUARD))
			return 0;
		kind = 2;
	}
	if (!(a->w >= early->w_least && b->w >= early->w_least && c->w >= early->w_least))
		return 0;
	/* every x, y, z and w finite: a number less itself is 0 then, and no
	   number otherwise, which the sums keep */
	pa = _mm_loadu_ps(&a->x);
	pb = _mm_loadu_ps(&b->x);
	pc = _mm_loadu_ps(&c->x);
	sum = _mm_add_ps(_mm_add_ps(_mm_sub_ps(pa, pa), _mm_sub_ps(pb, pb)), _mm_sub_ps(pc, pc));
	if (_mm_movemask_ps(_mm_cmpeq_ps(sum, _mm_setzero_ps())) != 15)
		return 0;
	if (early->z_range)
	{
		float const largest = (float)PORT_DEPTH_MAX;
		if (!(port_depth_bound_distance(a->z, a->w, 1, 0.0f) >= 0.0f &&
			port_depth_bound_distance(b->z, b->w, 1, 0.0f) >= 0.0f &&
			port_depth_bound_distance(c->z, c->w, 1, 0.0f) >= 0.0f &&
			port_depth_bound_distance(a->z, a->w, 0, largest) >= 0.0f &&
			port_depth_bound_distance(b->z, b->w, 0, largest) >= 0.0f &&
			port_depth_bound_distance(c->z, c->w, 0, largest) >= 0.0f))
			return 0;
	}
	return kind;
}

/* the check of a triangle left out for its two corners at one place: the
   corners' steps, as the draw's list takes them, have no area */
static __attribute__((noinline)) void port_early_none_check(struct port_triangle const *triangle)
{
	long x[3], y[3];
	port_early_checked++;
	if (port_raster_snap_corners(triangle->x, triangle->y, x, y) == 63 &&
		(long long)(x[1] - x[0]) * (y[2] - y[0]) - (long long)(x[2] - x[0]) * (y[1] - y[0]) == 0)
		return;
	if (port_early_different++ < 20)
		port_early_report("");
}

/* with D3DRS_TWOSIDEDLIGHTING on, a triangle seen from its back takes the
   back's colours (outputs 7 and 8). The front is the side that turns the
   way D3DRS_FRONTFACE names: 0x900 (the game's) clockwise, 0x901 the other
   way. The turn is the cull's own, before any cut: a corner behind the eye
   (w below 0) turns the window's area round once, so the cut's pieces have
   the side the whole triangle has */
static inline __attribute__((always_inline)) void port_triangle_side(struct port_triangle *out,
	struct port_vertex_out const *a, struct port_vertex_out const *b, struct port_vertex_out const *c)
{
	float const area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
	int const turned = (a->w < 0.0f) ^ (b->w < 0.0f) ^ (c->w < 0.0f);
	int const clockwise = turned ? area < 0.0f : area > 0.0f;
	if (clockwise == (D3D__RenderState[D3DRS_FRONTFACE] != 0x901))
		return;
	_mm_storeu_ps(out->color[0], _mm_loadu_ps(a->back[0]));
	_mm_storeu_ps(out->specular[0], _mm_loadu_ps(a->back[1]));
	_mm_storeu_ps(out->color[1], _mm_loadu_ps(b->back[0]));
	_mm_storeu_ps(out->specular[1], _mm_loadu_ps(b->back[1]));
	_mm_storeu_ps(out->color[2], _mm_loadu_ps(c->back[0]));
	_mm_storeu_ps(out->specular[2], _mm_loadu_ps(c->back[1]));
}

/* a triangle of the list: put together into out (1), or left out (0) */
static inline __attribute__((always_inline)) unsigned port_assemble_one(struct port_early_cull *early,
	struct port_triangle *out, struct port_vertex_out const *a, struct port_vertex_out const *b,
	struct port_vertex_out const *c)
{
	int kind = early->on ? port_early_drops(early, a, b, c) : 0;
	if (kind)
	{
		if (early->on == 1)
		{
			early->none += kind == 2;
			if (!early->left++)
			{
				early->first[0] = a;
				early->first[1] = b;
				early->first[2] = c;
			}
			return 0;
		}
		port_triangle_of(out, a, b, c);
		if (port_two_sided())
			port_triangle_side(out, a, b, c);
		if (kind == 2)
			port_early_none_check(out);
		else
			port_early_keep(out);
		return 1;
	}
	/* (port_clip_w's own test of a corner) */
	if (early->cuts_w && !(a->w >= early->near) && !(b->w >= early->near) && !(c->w >= early->near))
	{
		if (!early->before++)
		{
			early->first_before[0] = a;
			early->first_before[1] = b;
			early->first_before[2] = c;
		}
		return 0;
	}
	port_triangle_of(out, a, b, c);
	if (port_two_sided())
		port_triangle_side(out, a, b, c);
	return 1;
}

unsigned port_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_triangle *out, unsigned room, float stroke_width, int sprites)
{
	unsigned made = 0, i;
	struct port_early_cull early;
	port_early_begin(&early, primitive);
	switch ((int)primitive)
	{
	case D3DPT_POINTLIST:
		for (i = 0; i < count && made + 1 < room; i++)
			made += port_point_triangles(&out[made], &vertices[i], sprites);
		break;
	case D3DPT_LINELIST:
		for (i = 0; i + 1 < count && made + 1 < room; i += 2)
			made += port_line_triangles(&out[made], &vertices[i], &vertices[i + 1], stroke_width);
		break;
	case D3DPT_LINESTRIP:
		for (i = 0; i + 1 < count && made + 1 < room; i++)
			made += port_line_triangles(&out[made], &vertices[i], &vertices[i + 1], stroke_width);
		break;
	case D3DPT_TRIANGLELIST:
		for (i = 0; i + 2 < count && made < room; i += 3)
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLESTRIP:
		/* every other triangle turned round, so all keep one winding */
		for (i = 0; i + 2 < count && made < room; i++)
			if (i & 1)
				made += port_assemble_one(&early, &out[made], &vertices[i + 1], &vertices[i], &vertices[i + 2]);
			else
				made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < count && made < room; i++)
			made += port_assemble_one(&early, &out[made], &vertices[0], &vertices[i], &vertices[i + 1]);
		break;
	case D3DPT_QUADLIST:
		/* a quad's four corners in order: two triangles over its first
		   corner's diagonal (the game's quads, light_transfer_set_section_offsets's, are
		   rectangles given corner after corner) */
		for (i = 0; i + 3 < count && made + 1 < room; i += 4)
		{
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 2], &vertices[i + 3]);
		}
		break;
	case PORT_PRIMITIVE_QUADSTRIP:
		/* two corners a step, each two after the first making a quad with
		   the two before them (weather_layer_draw's fog layers: the window's
		   left and right corners, the top's, then the bottom's), which is
		   split over its first corner's diagonal as a list's quad is */
		for (i = 0; i + 3 < count && made + 1 < room; i += 2)
		{
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 3]);
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 3], &vertices[i + 2]);
		}
		break;
	default:
		port_graphics_note("graphics: a kind of primitive the device does not know: not drawn");
		break;
	}
	/* the triangles before the near plane are its cut's; where no other is
	   left the first goes back, for the cut to drop */
	if (early.before)
	{
		if (!made)
		{
			port_triangle_of(&out[made++], early.first_before[0], early.first_before[1], early.first_before[2]);
			early.before--;
		}
		port_pixel_counts.near_cut += early.before;
	}
	/* the triangles left out are the cull's (counted as it counts them); a
	   list left empty gets its first one back, for the cull to drop */
	if (early.left)
	{
		if (!made)
		{
			port_triangle_of(&out[made++], early.first[0], early.first[1], early.first[2]);
			early.left--;
			early.none -= !port_cull_drops(out[0].x[0], out[0].y[0], out[0].x[1], out[0].y[1], out[0].x[2], out[0].y[2],
				early.mode);
		}
		port_pixel_counts.culled += early.left - early.none;
		port_early_left += early.left;
		port_early_none += early.none;
	}
	return made;
}

/* the triangles port_assemble would make, as their three vertices' numbers
   in the draw's list (12 bytes) in place of their 348 bytes, after the
   cull, for a draw no cut can touch. The draw's list after the device's
   cuts and its cull is then those triangles in that order: triangle T's
   corner C holds vertex PLACES[T][C]'s numbers (port_triangle_of), and
   none of it needs writing out before the drawing backend's record reads
   it.

   The answer: 1 with the triangles left in MADE (0 when the cull drops
   every one), those dropped counted as the cull counts them; 0, with
   nothing counted, when the draw has to go through port_assemble: a list
   that makes no triangle, a primitive the cull does not take (lines,
   points), or a vertex a cut may touch. A vertex is past every cut when
   its x, y, z and w are finite, its w is not below port_early_w_least, its
   x and y lie within PORT_GUARD of 0 and, where the cut at the depth range
   may come, its z lies in the range. PLACES has room for ROOM triangles (a
   list of n vertices makes at most n) */
int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made);
static inline __attribute__((always_inline)) unsigned port_place_one(struct port_vertex_out const *vertices,
	unsigned place[3], unsigned a, unsigned b, unsigned c, int culls, DWORD mode, unsigned none[4])
{
	place[0] = a;
	place[1] = b;
	place[2] = c;
	if (culls && port_cull_drops(vertices[a].x, vertices[a].y, vertices[b].x, vertices[b].y, vertices[c].x,
		vertices[c].y, mode))
		return 0;
	/* nor one with two corners at one place */
	if (__builtin_expect(port_cull_no_area(vertices[a].x, vertices[a].y, vertices[b].x, vertices[b].y, vertices[c].x,
		vertices[c].y), 0))
	{
		if (!none[3]++)
			memcpy(none, place, 3 * sizeof(unsigned));
		return 0;
	}
	return 1;
}

int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made)
{
	DWORD mode = D3D__RenderState[D3DRS_CULLMODE];
	int culls = mode == D3DCULL_CW || mode == D3DCULL_CCW;
	int z_range = D3D__RenderState[D3DRS_ZENABLE] == 1 && port_depth_culled();
	unsigned kept = 0, all = 0, i, none[4] = { 0, 0, 0, 0 };   /* the first with no area, and how many */
	/* every bound of a vertex's x, y, z and w in two compares of four: a
	   number that is not one fails both */
	__m128 from = _mm_setr_ps(-PORT_GUARD, -PORT_GUARD, -FLT_MAX, port_early_w_least());
	__m128 to = _mm_setr_ps(PORT_GUARD, PORT_GUARD, FLT_MAX, FLT_MAX), inside = _mm_cmpeq_ps(from, from);
	*made = 0;
	if (!port_primitive_culled(primitive))
		return 0;
	for (i = 0; i < count; i++)
	{
		__m128 v = _mm_loadu_ps(&vertices[i].x);
		inside = _mm_and_ps(inside, _mm_and_ps(_mm_cmpge_ps(v, from), _mm_cmple_ps(v, to)));
	}
	if (_mm_movemask_ps(inside) != 15)
		return 0;
	if (z_range)
		for (i = 0; i < count; i++)
			if (!(port_depth_bound_distance(vertices[i].z, vertices[i].w, 1, 0.0f) >= 0.0f &&
				port_depth_bound_distance(vertices[i].z, vertices[i].w, 0, (float)PORT_DEPTH_MAX) >= 0.0f))
				return 0;
	/* (port_assemble's loops) */
	switch ((int)primitive)
	{
	case D3DPT_TRIANGLELIST:
		for (i = 0; i + 2 < count && kept < room; i += 3, all++)
			kept += port_place_one(vertices, places[kept], i, i + 1, i + 2, culls, mode, none);
		break;
	case D3DPT_TRIANGLESTRIP:
		for (i = 0; i + 2 < count && kept < room; i++, all++)
			kept += port_place_one(vertices, places[kept], i + (i & 1), i + 1 - (i & 1), i + 2, culls, mode, none);
		break;
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < count && kept < room; i++, all++)
			kept += port_place_one(vertices, places[kept], 0, i, i + 1, culls, mode, none);
		break;
	case D3DPT_QUADLIST:
		for (i = 0; i + 3 < count && kept + 1 < room; i += 4, all += 2)
		{
			kept += port_place_one(vertices, places[kept], i, i + 1, i + 2, culls, mode, none);
			kept += port_place_one(vertices, places[kept], i, i + 2, i + 3, culls, mode, none);
		}
		break;
	case PORT_PRIMITIVE_QUADSTRIP:
		for (i = 0; i + 3 < count && kept + 1 < room; i += 2, all += 2)
		{
			kept += port_place_one(vertices, places[kept], i, i + 1, i + 3, culls, mode, none);
			kept += port_place_one(vertices, places[kept], i, i + 3, i + 2, culls, mode, none);
		}
		break;
	default:
		return 0;
	}
	if (!all)
		return 0;
	port_pixel_counts.culled += all - kept - none[3];
	/* (a list left empty gets such a triangle back when it is the list's
	   first, as port_assemble's) */
	if (!kept && none[3] && none[0] == 0 && none[1] == 1 && none[2] == 2)
		memcpy(places[kept++], none, 3 * sizeof(unsigned));
	*made = kept;
	return 1;
}

/* ---- a draw's triangles by their corners' places, the cut ones too ----

   port_assemble_places gives a draw back as soon as one of its vertices
   lies where a cut may touch it, and the device then writes every triangle
   of the draw out, 348 bytes each, copies the list at each cut and looks
   through it for each later step. In a level most of those draws have a
   cut in a few triangles alone (the ground at the player's feet, a wall
   beside the view). port_assemble_named makes such a draw from places
   too: a triangle with a corner a cut may touch goes through the device's
   own cuts by itself, in its place in the order, and the corners of what is
   left of it become new vertices behind the draw's own.

   It takes the draw as its different vertices and the order they are named
   in (ORDER, NULL where each is named once, in its own order), so a vertex
   several triangles share is looked at once. Everything the device does to
   a triangle list before the drawing backend takes it is done here, and the
   answer is that list, triangle for triangle:
   - every vertex, once: whether a cut may touch it (port_assemble_places's
     bounds), its place at the 1/256 step the pixels are covered by, the
     sides of the draw's rectangle it lies past, and whether a texture
     coordinate the draw reads is a number;
   - every triangle, four at a time for lists and strips: the cull, on the
     places before the step, and the triangles with two corners at one
     place (port_cull_drops, port_cull_no_area: the same steps in single
     precision, a lane each);
   - a triangle with a corner a cut may touch: written out alone, cut at the
     near plane, the depth range or the eye's plane as its depth test asks,
     culled, cut at the guard lines (the device's calls for a whole list,
     which treat each triangle by itself), and each piece's corners stepped
     and put behind the vertices. One whose three corners all lie before the
     near plane, which that cut drops whole, is counted as cut and no more.

   VERTICES are the draw's own: their places are moved to the step where the
   answer is 1 and left as they were where it is 0. ROOM is how many the
   array holds; a draw whose pieces need more is not taken. The answer 0,
   with nothing counted, for port_assemble to make the draw: a primitive the
   cull does not take, a list that makes no triangle, a corner of no number
   where the depth is tested (but in a triangle wholly before the near
   plane), one at or behind the eye with the depth on z and no cut at its
   range, or no memory.

   MADE: [0] the triangles left, in *PLACES; [1] those the cull left, before
   the guard lines cut them; [2] of [0] those wholly past one side of the
   rectangle (port_named_inside takes them out); [3] the vertices now; [4]
   1 where a coordinate the draw reads is no number at some vertex.

   HALO2_PORT_RASTER_NAMED: unset or 1, so; 0, this call takes no draw. */
static int port_named_mode_value = -1;
static float (*port_corner_from)[2];           /* each vertex's x and y before the step */
static unsigned char *port_corner_marks;       /* and its sides (bits 0 to 3), whether a cut may touch it (16), and
                                                  whether it lies before the near plane that cuts the draw (32) */
static float *port_corner_x, *port_corner_y;   /* the places in the order the draw names them */
static unsigned char *port_corner_named;       /* the marks in that order */
static unsigned (*port_corner_places)[3];
static unsigned port_corner_vertices_room, port_corner_named_room, port_corner_places_room;
#define PORT_CORNER_CUT 16u
#define PORT_CORNER_BEFORE 32u

int port_named_on(void)
{
	if (port_named_mode_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_NAMED");
		port_named_mode_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_named_mode_value;
}

/* for the tests: the setting changed, the one before returned */
int port_named_choose(int mode)
{
	int const before = port_named_on();
	port_named_mode_value = mode != 0;
	return before;
}

/* what a draw's triangles share */
struct port_corner_draw
{
	struct port_vertex_out *vertices;
	unsigned const *order;
	unsigned used, room, count;
	DWORD mode;                /* D3DRS_CULLMODE */
	int culls, depth, z_range;
	float near;
	__m128 low, high;          /* the rectangle's sides, a pixel out */
	unsigned stages[PORT_TEXTURE_STAGES], stage_count;
	__m128 sum;                /* the coordinates read, each less itself */
	unsigned kept, culled, none, left, past, later;
};

/* the places at their step (graphics_target_draw.c's port_target_step_corners,
   on a place no further out than the guard lines) and the sides past */
static inline __attribute__((always_inline)) __m128 port_corner_stepped(__m128 at)
{
	__m128 const half = _mm_set1_ps(0.5f);
	return _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(at, half), _mm_set1_ps(256.0f)))),
		_mm_set1_ps(1.0f / 256.0f)), half);
}

static inline __attribute__((always_inline)) unsigned port_corner_sides(struct port_corner_draw const *draw, __m128 at)
{
	at = _mm_movelh_ps(at, at);
	return (unsigned)_mm_movemask_ps(_mm_or_ps(_mm_cmplt_ps(at, draw->low), _mm_cmpgt_ps(at, draw->high)));
}

static int port_corner_room_for(unsigned vertices, unsigned count, unsigned places)
{
	if (port_corner_vertices_room < vertices)
	{
		unsigned const room = vertices + vertices / 2 + 64;
		void *from = realloc(port_corner_from, (size_t)room * sizeof(*port_corner_from));
		void *marks;
		if (!from)
			return 0;
		port_corner_from = from;
		if (!(marks = realloc(port_corner_marks, room)))
			return 0;
		port_corner_marks = marks;
		port_corner_vertices_room = room;
	}
	if (port_corner_named_room < count)
	{
		unsigned const room = count + count / 2 + 64;
		void *x = realloc(port_corner_x, (size_t)room * sizeof(float)), *y, *named;
		if (!x)
			return 0;
		port_corner_x = x;
		if (!(y = realloc(port_corner_y, (size_t)room * sizeof(float))))
			return 0;
		port_corner_y = y;
		if (!(named = realloc(port_corner_named, room)))
			return 0;
		port_corner_named = named;
		port_corner_named_room = room;
	}
	if (port_corner_places_room < places)
	{
		unsigned const room = places + places / 2 + 64;
		void *more = realloc(port_corner_places, (size_t)room * sizeof(*port_corner_places));
		if (!more)
			return 0;
		port_corner_places = more;
		port_corner_places_room = room;
	}
	return 1;
}

/* Every vertex once. The marks of all of them together. */
static unsigned port_corner_look(struct port_corner_draw *draw)
{
	/* the bounds of port_assemble_places */
	__m128 const from = _mm_setr_ps(-PORT_GUARD, -PORT_GUARD, -FLT_MAX, port_early_w_least());
	__m128 const to = _mm_setr_ps(PORT_GUARD, PORT_GUARD, FLT_MAX, FLT_MAX);
	__m128 sum = _mm_setzero_ps();
	unsigned i, s, any = 0;
	for (i = 0; i < draw->used; i++)
	{
		struct port_vertex_out *v = &draw->vertices[i];
		__m128 const at = _mm_loadu_ps(&v->x);
		int in = _mm_movemask_ps(_mm_and_ps(_mm_cmpge_ps(at, from), _mm_cmple_ps(at, to))) == 15;
		_mm_storel_pi((__m64 *)(void *)port_corner_from[i], at);
		if (draw->z_range && in)
			in = port_depth_bound_distance(v->z, v->w, 1, 0.0f) >= 0.0f &&
				port_depth_bound_distance(v->z, v->w, 0, (float)PORT_DEPTH_MAX) >= 0.0f;
		if (__builtin_expect(in, 1))
		{
			__m128 const on = port_corner_stepped(at);
			_mm_storel_pi((__m64 *)(void *)&v->x, on);
			port_corner_marks[i] = (unsigned char)port_corner_sides(draw, on);
		}
		else
		{
			port_corner_marks[i] = draw->depth == 2 && v->w < draw->near ? PORT_CORNER_CUT | PORT_CORNER_BEFORE :
				PORT_CORNER_CUT;
		}
		any |= port_corner_marks[i];
		for (s = 0; s < draw->stage_count; s++)
		{
			__m128 const part = _mm_loadu_ps(v->texture[draw->stages[s]]);
			sum = _mm_add_ps(sum, _mm_sub_ps(part, part));
		}
	}
	draw->sum = sum;
	return any;
}

/* the triangle of three vertices through the device's cuts, its pieces'
   corners behind the vertices; 0 where the draw cannot be taken */
static __attribute__((noinline)) int port_corner_cut(struct port_corner_draw *draw, unsigned a, unsigned b, unsigned c)
{
	unsigned const place[3] = { a, b, c };
	struct port_triangle one, pieces[8], between[4], ends[8];
	unsigned made = 1, i, k, s, t;
	int finite = 1, eye = 0;
	port_triangle_of(&one, &draw->vertices[a], &draw->vertices[b], &draw->vertices[c]);
	for (k = 0; k < 3; k++)
	{
		one.x[k] = port_corner_from[place[k]][0];
		one.y[k] = port_corner_from[place[k]][1];
		finite &= isfinite(one.x[k]) && isfinite(one.y[k]) && isfinite(one.z[k]) && isfinite(one.w[k]);
		eye |= !(one.w[k] > 0.0f);
	}
	pieces[0] = one;
	if (draw->depth == 2)
	{
		if (!finite)
			return 0;
		made = port_clip_near(&one, 1, pieces, draw->near);
	}
	else if (draw->depth == 1 && port_depth_culled())
		made = port_clip_depth_range(&one, 1, pieces, between, (float)PORT_DEPTH_MAX);
	else if (draw->depth == 0)
		made = port_clip_eye(&one, 1, pieces);
	else if (!finite || eye)
		return 0;
	made = port_cull(pieces, made, draw->mode);
	draw->left += made;
	if (!made && !draw->kept && !draw->later)
	{
		/* (whether port_assemble would have left it out itself, which
		   decides what it does with a list left empty) */
		struct port_early_cull early = { 1, draw->mode, port_early_w_least(), draw->z_range, 0, 0, { NULL, NULL, NULL },
			0, 0.0f, 0, { NULL, NULL, NULL } };
		struct port_vertex_out corner[3];
		for (k = 0; k < 3; k++)
		{
			corner[k].x = one.x[k];
			corner[k].y = one.y[k];
			corner[k].z = one.z[k];
			corner[k].w = one.w[k];
		}
		draw->later = !port_early_drops(&early, &corner[0], &corner[1], &corner[2]);
	}
	else
		draw->later = 1;
	for (i = 0; i < made; i++)
	{
		unsigned const last = port_clip_guard(&pieces[i], 1, ends, PORT_GUARD);
		if (draw->used + 3 * last > draw->room || !port_corner_room_for(draw->used + 3 * last, 0,
			draw->kept + last + draw->count + 4))
			return 0;
		for (t = 0; t < last; t++)
		{
			for (k = 0; k < 3; k++)
			{
				struct port_vertex_out *v = &draw->vertices[draw->used];
				__m128 const at = _mm_setr_ps(ends[t].x[k], ends[t].y[k], 0.0f, 0.0f);
				__m128 on = port_corner_stepped(at);
				/* (a corner the guard lines could not cut keeps its place) */
				__m128 const near = _mm_cmplt_ps(_mm_andnot_ps(_mm_set1_ps(-0.0f), at), _mm_set1_ps(1048576.0f));
				on = _mm_or_ps(_mm_and_ps(near, on), _mm_andnot_ps(near, at));
				_mm_storel_pi((__m64 *)(void *)&v->x, on);
				v->z = ends[t].z[k];
				v->w = ends[t].w[k];
				memcpy(v->color, ends[t].color[k], sizeof(v->color));
				memcpy(v->specular, ends[t].specular[k], sizeof(v->specular));
				memcpy(v->texture, ends[t].texture[k], sizeof(v->texture));
				v->fog = ends[t].fog[k];
				v->point_size = 1.0f;
				for (s = 0; s < draw->stage_count; s++)
				{
					__m128 const part = _mm_loadu_ps(v->texture[draw->stages[s]]);
					draw->sum = _mm_add_ps(draw->sum, _mm_sub_ps(part, part));
				}
				port_corner_marks[draw->used] = (unsigned char)port_corner_sides(draw, on);
				port_corner_places[draw->kept][k] = draw->used++;
			}
			draw->past += (port_corner_marks[draw->used - 1] & port_corner_marks[draw->used - 2] &
				port_corner_marks[draw->used - 3] & 15u) != 0;
			draw->kept++;
		}
	}
	return 1;
}

/* COUNT triangles wholly before the near plane: what port_corner_cut would
   do with each (port_assemble leaves none of them out as a culled one) */
static inline __attribute__((always_inline)) void port_corner_before(struct port_corner_draw *draw, unsigned count)
{
	port_pixel_counts.near_cut += count;
	draw->later = 1;
}

/* one triangle, its corners by their numbers in the draw's order */
static inline __attribute__((always_inline)) int port_corner_one(struct port_corner_draw *draw, unsigned a, unsigned b,
	unsigned c)
{
	unsigned const *order = draw->order;
	unsigned *place = port_corner_places[draw->kept];
	unsigned const marks = port_corner_named[a] | port_corner_named[b] | port_corner_named[c];
	float const *x = port_corner_x, *y = port_corner_y;
	if (__builtin_expect(marks & PORT_CORNER_CUT, 0))
	{
		if (port_corner_named[a] & port_corner_named[b] & port_corner_named[c] & PORT_CORNER_BEFORE)
		{
			port_corner_before(draw, 1);
			return 1;
		}
		return port_corner_cut(draw, order ? order[a] : a, order ? order[b] : b, order ? order[c] : c);
	}
	place[0] = order ? order[a] : a;
	place[1] = order ? order[b] : b;
	place[2] = order ? order[c] : c;
	if (draw->culls && port_cull_drops(x[a], y[a], x[b], y[b], x[c], y[c], draw->mode))
		draw->culled++;
	else if (port_cull_no_area(x[a], y[a], x[b], y[b], x[c], y[c]))
		draw->none++;
	else
	{
		draw->past += (port_corner_named[a] & port_corner_named[b] & port_corner_named[c]) != 0;
		draw->kept++;
		draw->left++;
	}
	return 1;
}

/* a mask of four's bits */
static unsigned char const port_corner_bits[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };

static inline unsigned port_corner_word(unsigned char const *at)
{
	unsigned word;
	memcpy(&word, at, 4);
	return word;
}

/* four triangles whose corners no cut may touch: the cull and the ones
   with no area in lanes; the lanes kept, and the counts */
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
	draw->none += port_corner_bits[none];
	return 15u & ~(drops | none);
}

/* those of the four kept that lie past a side: sides, the three corners'
   marks in common, a byte a triangle */
static inline __attribute__((always_inline)) void port_corner_kept(struct port_corner_draw *draw, unsigned keep,
	unsigned sides)
{
	draw->left += port_corner_bits[keep];
	if (sides)
		draw->past += port_corner_bits[keep & (unsigned)_mm_movemask_epi8(_mm_cmpgt_epi8(_mm_cvtsi32_si128((int)sides),
			_mm_setzero_si128()))];
}

static inline __attribute__((always_inline)) int port_corner_strip(struct port_corner_draw *draw, DWORD mode)
{
	unsigned const *order = draw->order, count = draw->count;
	unsigned i, k;
	for (i = 0; i + 5 < count; i += 4)
	{
		unsigned const m0 = port_corner_word(port_corner_named + i), m1 = port_corner_word(port_corner_named + i + 1);
		unsigned const m2 = port_corner_word(port_corner_named + i + 2);
		__m128 x0, x2, y0, y2;
		unsigned keep;
		if (__builtin_expect((m0 | m1 | m2) & 0x10101010u, 0))
		{
			if ((m0 & m1 & m2 & 0x20202020u) == 0x20202020u)
			{
				port_corner_before(draw, 4);
				continue;
			}
			for (k = i; k < i + 4; k++)
				if (!port_corner_one(draw, k + (k & 1), k + 1 - (k & 1), k + 2))
					return 0;
			continue;
		}
		x0 = _mm_loadu_ps(port_corner_x + i);
		x2 = _mm_loadu_ps(port_corner_x + i + 2);
		y0 = _mm_loadu_ps(port_corner_y + i);
		y2 = _mm_loadu_ps(port_corner_y + i + 2);
		/* (every other triangle turned round) */
		keep = port_corner_four(draw, _mm_shuffle_ps(x0, x2, _MM_SHUFFLE(2, 0, 2, 0)),
			_mm_shuffle_ps(y0, y2, _MM_SHUFFLE(2, 0, 2, 0)), _mm_shuffle_ps(x0, x0, _MM_SHUFFLE(3, 3, 1, 1)),
			_mm_shuffle_ps(y0, y0, _MM_SHUFFLE(3, 3, 1, 1)), x2, y2, mode);
		if (!keep)
			continue;
		port_corner_kept(draw, keep, m0 & m1 & m2);
		for (k = 0; k < 4; k++, keep >>= 1)
		{
			unsigned *place = port_corner_places[draw->kept];
			unsigned const at = i + k, odd = k & 1;
			place[0] = order ? order[at + odd] : at + odd;
			place[1] = order ? order[at + 1 - odd] : at + 1 - odd;
			place[2] = order ? order[at + 2] : at + 2;
			draw->kept += keep & 1;
		}
	}
	for (; i + 2 < count; i++)
		if (!port_corner_one(draw, i + (i & 1), i + 1 - (i & 1), i + 2))
			return 0;
	return 1;
}

/* every third of twelve numbers, from the first, the second and the third */
#define PORT_CORNER_THIRDS(p, a, b, c) do { \
	__m128 const l = _mm_loadu_ps(p), m = _mm_loadu_ps((p) + 4), h = _mm_loadu_ps((p) + 8); \
	__m128 const mh = _mm_shuffle_ps(m, h, _MM_SHUFFLE(2, 1, 3, 2)), lm = _mm_shuffle_ps(l, m, _MM_SHUFFLE(1, 0, 2, 1)); \
	a = _mm_shuffle_ps(l, mh, _MM_SHUFFLE(2, 0, 3, 0)); \
	b = _mm_shuffle_ps(lm, mh, _MM_SHUFFLE(3, 1, 2, 0)); \
	c = _mm_shuffle_ps(lm, h, _MM_SHUFFLE(3, 0, 3, 1)); } while (0)

static inline __attribute__((always_inline)) int port_corner_list_of(struct port_corner_draw *draw, DWORD mode)
{
	unsigned const *order = draw->order, count = draw->count;
	unsigned i, k;
	for (i = 0; i + 11 < count; i += 12)
	{
		unsigned char const *m = port_corner_named + i;
		__m128 xa, xb, xc, ya, yb, yc;
		unsigned keep, sides;
		if (__builtin_expect((port_corner_word(m) | port_corner_word(m + 4) | port_corner_word(m + 8)) & 0x10101010u, 0))
		{
			if ((port_corner_word(m) & port_corner_word(m + 4) & port_corner_word(m + 8) & 0x20202020u) == 0x20202020u)
			{
				port_corner_before(draw, 4);
				continue;
			}
			for (k = i; k < i + 12; k += 3)
				if (!port_corner_one(draw, k, k + 1, k + 2))
					return 0;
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
			unsigned *place = port_corner_places[draw->kept];
			place[0] = order ? order[k] : k;
			place[1] = order ? order[k + 1] : k + 1;
			place[2] = order ? order[k + 2] : k + 2;
			draw->kept += keep & 1;
		}
	}
	for (; i + 2 < count; i += 3)
		if (!port_corner_one(draw, i, i + 1, i + 2))
			return 0;
	return 1;
}

static int port_corner_triangles(struct port_corner_draw *draw, D3DPRIMITIVETYPE primitive)
{
	unsigned i;
	switch ((int)primitive)
	{
	case D3DPT_TRIANGLESTRIP:
		return draw->mode == D3DCULL_CCW ? port_corner_strip(draw, D3DCULL_CCW) :
			draw->mode == D3DCULL_CW ? port_corner_strip(draw, D3DCULL_CW) : port_corner_strip(draw, 0);
	case D3DPT_TRIANGLELIST:
		return draw->mode == D3DCULL_CCW ? port_corner_list_of(draw, D3DCULL_CCW) :
			draw->mode == D3DCULL_CW ? port_corner_list_of(draw, D3DCULL_CW) : port_corner_list_of(draw, 0);
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < draw->count; i++)
			if (!port_corner_one(draw, 0, i, i + 1))
				return 0;
		return 1;
	case D3DPT_QUADLIST:
		for (i = 0; i + 3 < draw->count; i += 4)
			if (!port_corner_one(draw, i, i + 1, i + 2) || !port_corner_one(draw, i, i + 2, i + 3))
				return 0;
		return 1;
	case PORT_PRIMITIVE_QUADSTRIP:
		for (i = 0; i + 3 < draw->count; i += 2)
			if (!port_corner_one(draw, i, i + 1, i + 3) || !port_corner_one(draw, i, i + 3, i + 2))
				return 0;
		return 1;
	default:
		return 0;
	}
}

/* With no cut or side to test, cull an indexed list straight from
   the original pairs, without expanding them for every index. */
static void port_corner_inside_list(struct port_corner_draw *draw)
{
	unsigned const *order = draw->order;
	unsigned i, kept = 0, culled = 0;
	for (i = 0; i + 2 < draw->count; i += 3)
	{
		float const *a = port_corner_from[order[i]], *b = port_corner_from[order[i + 1]];
		float const *c = port_corner_from[order[i + 2]];
		if (draw->culls && port_cull_drops(a[0], a[1], b[0], b[1], c[0], c[1], draw->mode))
			culled++;
		else if (!port_cull_no_area(a[0], a[1], b[0], b[1], c[0], c[1]))
			memcpy(port_corner_places[kept++], order + i, sizeof(*port_corner_places));
	}
	draw->culled = culled;
	draw->kept = draw->left = kept;
	draw->none = draw->count / 3 - kept - culled;
}

static int port_corner_ordered(struct port_corner_draw *draw, D3DPRIMITIVETYPE primitive, unsigned any)
{
	unsigned const *order = draw->order, count = draw->count, own = draw->used;
	unsigned long counts[6] = { 0, 0, 0, 0, 0, 0 };
	unsigned i;
	if (order)
		for (i = 0; i < count; i++)
		{
			unsigned const at = order[i];
			port_corner_x[i] = port_corner_from[at][0];
			port_corner_y[i] = port_corner_from[at][1];
			port_corner_named[i] = port_corner_marks[at];
		}
	else
	{
		for (i = 0; i < count; i++)
		{
			port_corner_x[i] = port_corner_from[i][0];
			port_corner_y[i] = port_corner_from[i][1];
		}
		memcpy(port_corner_named, port_corner_marks, count);
	}
	if (any & PORT_CORNER_CUT)
	{
		counts[0] = port_pixel_counts.culled;
		counts[1] = port_pixel_counts.near_cut;
		counts[2] = port_pixel_counts.depth_range_cut;
		counts[3] = port_pixel_counts.eye_cut;
		counts[4] = port_pixel_counts.eye_placeless;
		counts[5] = port_pixel_counts.guard_cut;
	}
	if (!port_corner_triangles(draw, primitive))
	{
		/* as if nothing had been asked */
		port_pixel_counts.culled = counts[0];
		port_pixel_counts.near_cut = counts[1];
		port_pixel_counts.depth_range_cut = counts[2];
		port_pixel_counts.eye_cut = counts[3];
		port_pixel_counts.eye_placeless = counts[4];
		port_pixel_counts.guard_cut = counts[5];
		for (i = 0; i < own; i++)
			memcpy(&draw->vertices[i].x, port_corner_from[i], 2 * sizeof(float));
		return 0;
	}
	return 1;
}

int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	unsigned (**places)[3], unsigned made[5])
{
	struct port_corner_draw draw;
	int const quads = (int)primitive == D3DPT_QUADLIST || (int)primitive == PORT_PRIMITIVE_QUADSTRIP;
	unsigned i, any;
	if (!port_named_on() || !port_primitive_culled(primitive) || count < (quads ? 4u : 3u) ||
		!used || !port_corner_room_for(used, count + 8, count + 8))
		return 0;
	draw.vertices = vertices;
	draw.order = order;
	draw.used = used;
	draw.room = room;
	draw.count = count;
	draw.mode = D3D__RenderState[D3DRS_CULLMODE];
	draw.culls = draw.mode == D3DCULL_CW || draw.mode == D3DCULL_CCW;
	draw.depth = pixel->depth;
	draw.near = pixel->depth_near > 0.0f ? pixel->depth_near : 1.0f;
	draw.z_range = D3D__RenderState[D3DRS_ZENABLE] == 1 && port_depth_culled();
	draw.low = _mm_setr_ps((float)rectangle[0] - 1.0f, (float)rectangle[1] - 1.0f, -INFINITY, -INFINITY);
	draw.high = _mm_setr_ps(INFINITY, INFINITY, (float)rectangle[2] + 1.0f, (float)rectangle[3] + 1.0f);
	draw.stage_count = 0;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (pixel_on && pixel->samplers[i].on)
			draw.stages[draw.stage_count++] = i;
	draw.kept = draw.culled = draw.none = draw.left = draw.past = draw.later = 0;
	any = port_corner_look(&draw);
	if (!any && order && primitive == D3DPT_TRIANGLELIST)
		port_corner_inside_list(&draw);
	else if (!port_corner_ordered(&draw, primitive, any))
		return 0;
	port_pixel_counts.culled += draw.culled;
	/* A list left empty whose first triangle has two corners at one
	   place gets it back, as port_assemble's. */
	if (!draw.kept && draw.none && !draw.later)
	{
		unsigned const last = (int)primitive == PORT_PRIMITIVE_QUADSTRIP ? 3 : 2;
		unsigned const a = order ? order[0] : 0, b = order ? order[1] : 1, c = order ? order[last] : last;
		float const *pa = port_corner_from[a], *pb = port_corner_from[b], *pc = port_corner_from[c];
		if (!(draw.culls && port_cull_drops(pa[0], pa[1], pb[0], pb[1], pc[0], pc[1], draw.mode)) &&
			port_cull_no_area(pa[0], pa[1], pb[0], pb[1], pc[0], pc[1]))
		{
			port_corner_places[0][0] = a;
			port_corner_places[0][1] = b;
			port_corner_places[0][2] = c;
			draw.kept = draw.left = 1;
			draw.past = (port_corner_marks[a] & port_corner_marks[b] & port_corner_marks[c]) != 0;
		}
	}
	*places = port_corner_places;
	made[0] = draw.kept;
	made[1] = draw.left;
	made[2] = draw.past;
	made[3] = draw.used;
	made[4] = _mm_movemask_ps(_mm_cmpunord_ps(draw.sum, draw.sum)) != 0;
	return 1;
}

/* the last draw's list without the triangles wholly past one side of the
   rectangle; how many are left */
unsigned port_named_inside(unsigned made)
{
	unsigned (*places)[3] = port_corner_places;
	unsigned char const *marks = port_corner_marks;
	unsigned t, kept = 0;
	for (t = 0; t < made; t++)
	{
		unsigned const a = places[t][0], b = places[t][1], c = places[t][2];
		places[kept][0] = a;
		places[kept][1] = b;
		places[kept][2] = c;
		kept += (marks[a] & marks[b] & marks[c] & 15u) == 0;
	}
	return kept;
}
