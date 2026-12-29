/* port/graphics/graphics_triangles_cut.c: a draw's triangles cut where a part
   of them has no place in the picture, for both ways of drawing.

   Start at port_clip_pieces to see how one plane cuts a triangle.
   port_guard_pieces shows how four lines cut a triangle around the window.

   The device (graphics_target_draw.c) clips at the near plane for a
   depth test on w. With no depth test, it clips at the eye's plane.
   For a depth test on z, it clips at the eye's plane and then at both
   ends of the depth range, or skips all three cuts if depth clipping
   is off. After culling, it clips against the four lines far outside
   the window. A triangle
   wholly inside passes through unchanged. One wholly outside drops out.
   Where an edge crosses a plane, the new corner gets a weighted average
   of the values at the two ends.

   The game's vertex programs end in the window: x times a scale over w plus a
   centre, for x, y and z (render_view_set_constants's registers -86 and -85,
   which the programs read as constants 10 and 11 in their last instructions; the
   built-in g_vertex_shader_builtin_code ends with the same transform). Along an
   edge of a triangle only the numbers before that division change evenly. So a
   corner goes back to its place before the division (the window place less the
   centre, times w over the scale), the edges are cut there, and the pieces come
   forward to the window the same way. */

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "graphics_triangles_internal.h"

/* ---- a corner before the division ---- */

#define PORT_CLIP_PARTS 29   /* x, y, z, w, then what else a corner carries */
#define PORT_CLIP_CARRIED 4  /* where that begins: colour 4, specular 4, textures 16, fog */

static void port_pack_corner_attributes(struct port_triangle const *t, int i, float parts[PORT_CLIP_PARTS])
{
	float *to = parts + PORT_CLIP_CARRIED;
	memcpy(to, t->color[i], 4 * sizeof(float));
	memcpy(to + 4, t->specular[i], 4 * sizeof(float));
	memcpy(to + 8, t->texture[i], 16 * sizeof(float));
	to[24] = t->fog[i];
}

static void port_unpack_corner_attributes(struct port_triangle *t, int i, float const parts[PORT_CLIP_PARTS])
{
	float const *from = parts + PORT_CLIP_CARRIED;
	memcpy(t->color[i], from, 4 * sizeof(float));
	memcpy(t->specular[i], from + 4, 4 * sizeof(float));
	memcpy(t->texture[i], from + 8, 16 * sizeof(float));
	t->fog[i] = from[24];
}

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

/* Interpolates every component of a corner along an edge and writes it to out.
   A fraction of 0 starts at first and 1 reaches second. */
static void port_clip_between(float const first[PORT_CLIP_PARTS], float const second[PORT_CLIP_PARTS], float along,
	float out[PORT_CLIP_PARTS])
{
	int k;
	for (k = 0; k < PORT_CLIP_PARTS; k++)
		out[k] = first[k] + (second[k] - first[k]) * along;
}

static void port_unproject(struct port_triangle const *t, int i, float const scale[3], float const centre[3],
	float out[PORT_CLIP_PARTS])
{
	out[0] = (t->x[i] - centre[0]) * t->w[i] / scale[0];
	out[1] = (t->y[i] - centre[1]) * t->w[i] / scale[1];
	out[2] = (t->z[i] - centre[2]) * t->w[i] / scale[2];
	out[3] = t->w[i];
	port_pack_corner_attributes(t, i, out);
}

static void port_project(struct port_triangle *t, int i, float const in[PORT_CLIP_PARTS], float const scale[3],
	float const centre[3])
{
	float over = 1.0f / in[3];
	t->x[i] = in[0] * scale[0] * over + centre[0];
	t->y[i] = in[1] * scale[1] * over + centre[1];
	t->z[i] = in[2] * scale[2] * over + centre[2];
	t->w[i] = in[3];
	port_unpack_corner_attributes(t, i, in);
}

/* ---- the planes ---- */

/* Clips one triangle against one plane, writes the pieces to out and
   returns their count (0 to 2). inside says which corners to keep.
   If distance is NULL, the plane is at w = near.
   Otherwise distance gives each corner's signed distance from the plane.
   The plane is at distance zero, and near sets the minimum w for a new
   corner. Near the eye, rounding can give a new corner a w of zero,
   which leaves it without a position in the window. */
static unsigned port_clip_pieces(struct port_triangle const *triangle, int const inside[3], float const *distance,
	float near, struct port_triangle *out)
{
	float const *scale = port_graphics.vertex_constants[10], *centre = port_graphics.vertex_constants[11];
	float corner[3][PORT_CLIP_PARTS], polygon[4][PORT_CLIP_PARTS];
	unsigned made = 0;
	int i, n = 0;
	if ((!inside[0] && !inside[1] && !inside[2]) || scale[0] == 0.0f || scale[1] == 0.0f || scale[2] == 0.0f)
		return 0;
	for (i = 0; i < 3; i++)
		port_unproject(triangle, i, scale, centre, corner[i]);
	/* the corners inside, in order, and where each edge crosses the plane */
	for (i = 0; i < 3; i++)
	{
		int const j = (i + 1) % 3;
		if (inside[i])
			memcpy(polygon[n++], corner[i], sizeof(corner[i]));
		if (inside[i] != inside[j])
		{
			int const first = port_clip_before(corner[i], corner[j]) ? i : j, second = first == i ? j : i;
			float const *a = corner[first], *b = corner[second];
			port_clip_between(a, b, distance ? distance[first] / (distance[first] - distance[second]) :
				(near - a[3]) / (b[3] - a[3]), polygon[n]);
			if (!distance || !(polygon[n][3] >= near))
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
	return made;
}

/* Keep the parts of the triangles where w is at least near. Write them
   to out and return the number of triangles written. Increment *cuts
   for each input triangle with any corner outside, even if none survives. */
static unsigned port_clip_w(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near,
	unsigned long *cuts)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		int inside[3];
		if (port_triangle_at_or_beyond(triangle, near, inside))
		{
			out[made++] = *triangle;
			continue;
		}
		(*cuts)++;
		made += port_clip_pieces(triangle, inside, NULL, near, out + made);
	}
	return made;
}

unsigned port_clip_near(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near)
{
	return port_clip_w(triangles, count, out, near, &port_pixel_counts.near_cut);
}

/* ---- the eye's plane ----

   For draws with no depth test and before the cut at the depth range on z.
   A corner behind the eye (w below 0) has a window place mirrored through
   the centre: drawn from the corners'
   window places, a triangle across the eye's plane would go through infinity (its
   corners' places joined the wrong way round, over the part of the screen it does
   not reach), and one wholly behind the eye would be drawn mirrored. No device
   draws either: what lies at or behind the eye has no place on the screen. The
   game does give such triangles, millions of them in the second level's draws
   with no depth test, most with corners of NaN at all.

   So, before the cull and for both paths alike: a triangle with a corner whose x,
   y, z or w is no finite number has no place and is left out; the rest are cut
   where w reaches PORT_EYE_NEAR, a little before the eye: those wholly short
   of it are left out, those across it cut into one or two whose new corners
   may lie far out (the guard lines cut them after the cull). A draw whose
   corners all lie past it is left as it is. */

/* Checks whether any corner falls short of the eye's plane or has a nonfinite coordinate. */
int port_eye_cut_needed(struct port_triangle const *triangles, unsigned count)
{
	unsigned t;
	for (t = 0; t < count; t++)
	{
		int inside[3];
		if (!port_triangle_at_or_beyond(&triangles[t], PORT_EYE_NEAR, inside) ||
			!port_triangle_placed(&triangles[t]))
			return 1;
	}
	return 0;
}

unsigned port_clip_eye(struct port_triangle const *triangles, unsigned count, struct port_triangle *out)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		if (!port_triangle_placed(&triangles[t]))
		{
			port_pixel_counts.eye_placeless++;
			continue;
		}
		made += port_clip_w(&triangles[t], 1, out + made, PORT_EYE_NEAR, &port_pixel_counts.eye_cut);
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

/* ---- the depth range on z ----

   With the depth test on the window z (D3DRS_ZENABLE 1) and
   D3DRS_DEPTHCLIPCONTROL 0 or 1 (port_depth_culled; the light passes that draw
   the casters into the shadow map set 1, or 0x10 when g_render_view_storage.flags's
   bit 4 is set: shadow_map_states_begin), a pixel whose depth lies before 0
   or past the largest is left out, not held at the end. The cut is made on the
   triangle, before the division, as the near plane's: a corner's window z times
   its w, z w, is its place's z before the division times the scale plus w times
   the centre, and so changes evenly along an edge as that place does; the depth
   range is 0 <= z w <= largest w. The cut at the eye's plane first leaves out
   every part of a triangle at or behind the eye, which the window place of
   such a corner cannot show: a light's casters in the second level reach
   behind the light, and their corners have window z near -2e9 and 3e9.
   Where w and z w are both 0 the two bounds meet, but the corner has no
   window place. */

enum port_depth_bound { PORT_DEPTH_BOUND_ZERO, PORT_DEPTH_BOUND_LARGEST };

/* Clip to one depth bound and return the number of pieces written to out.
   The lower cut keeps z w >= 0 and the upper cut keeps z w <= largest w.
   Every corner lies past the eye's plane. Only the upper cut uses largest. */
static unsigned port_clip_depth_bound(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	enum port_depth_bound bound, float largest)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		float distance[3];
		int inside[3], i;
		for (i = 0; i < 3; i++)
		{
			distance[i] = port_depth_bound_distance(triangle->z[i], triangle->w[i],
				bound == PORT_DEPTH_BOUND_ZERO, largest);
			inside[i] = distance[i] >= 0.0f;
		}
		if (inside[0] && inside[1] && inside[2])
		{
			out[made++] = *triangle;
			continue;
		}
		port_pixel_counts.depth_range_cut++;
		made += port_clip_pieces(triangle, inside, distance, PORT_EYE_NEAR, out + made);
	}
	return made;
}

/* Cuts the triangles to the depth range from 0 to LARGEST, writes what is left
   to out and returns how many that is.
   Clip to the eye plane before the two depth bounds. They meet at w = 0.
   The eye cut removes the parts at or behind the eye. Each depth cut also
   keeps a new corner's w at least PORT_EYE_NEAR before projection.
   Each cut can double the triangle count, so out needs room for eight triangles
   per input triangle and between needs four. */
unsigned port_clip_depth_range(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	struct port_triangle *between, float largest)
{
	unsigned made = port_clip_eye(triangles, count, out);
	made = port_clip_depth_bound(out, made, between, PORT_DEPTH_BOUND_ZERO, largest);
	return port_clip_depth_bound(between, made, out, PORT_DEPTH_BOUND_LARGEST, largest);
}

/* ---- the guard lines ----

   A triangle with a corner far outside the window (the ground under the eye, cut
   at the near plane, has corners thousands of pixels out) is cut at four lines,
   PORT_GUARD pixels either side of the window's first pixel in x and in y. The
   drawing backend's viewport reaches a pixel further (graphics_vulkan.c), so its
   host device need not clip the pieces made here at the viewport edges.
   Both paths draw these pieces from the same corners. The
   headless device draws them too: the picture does not depend on which path
   draws, and a corner too far out for the rasteriser's steps (port_snap_with)
   does not drop its triangle.

   A new corner on an edge is worked from the edge's two ends alone and always
   from the same end first (port_clip_before), so two triangles that share the
   edge get the same corner and their pieces still meet along it. A triangle with
   a corner at or behind the eye, or with a place that is NaN, is left as it
   is. */

struct port_guard_corner
{
	float part[PORT_CLIP_PARTS];   /* x w, y w, z w, w, then what the corner carries */
	int source;                    /* the triangle's own corner (0 to 2); -1: one the cut made */
};

/* how far a corner lies inside a line: the side where SIGN times x (AXIS 0) or
   y (AXIS 1) is at most the guard, times w */
static float port_guard_distance(struct port_guard_corner const *corner, int axis, float sign, float guard)
{
	return guard * corner->part[3] - sign * corner->part[axis];
}

/* one line: what it keeps of the N corners of IN, into OUT (room for n + 1); how
   many are left */
static int port_guard_line(struct port_guard_corner const *in, int n, struct port_guard_corner *out, int axis,
	float sign, float guard)
{
	int made = 0, i;
	for (i = 0; i < n; i++)
	{
		struct port_guard_corner const *a = &in[i], *b = &in[(i + 1) % n];
		float const da = port_guard_distance(a, axis, sign, guard), db = port_guard_distance(b, axis, sign, guard);
		if (da >= 0.0f)
			out[made++] = *a;
		if ((da >= 0.0f) != (db >= 0.0f))
		{
			if (port_clip_before(a->part, b->part))
				port_clip_between(a->part, b->part, da / (da - db), out[made].part);
			else
				port_clip_between(b->part, a->part, db / (db - da), out[made].part);
			out[made++].source = -1;
		}
	}
	return made;
}

/* 1 when every corner is on the kept side of a line: port_guard_line would then
   give the same corners in the same order */
static int port_guard_keeps_all(struct port_guard_corner const *in, int n, int axis, float sign, float guard)
{
	int i;
	for (i = 0; i < n; i++)
		if (!(port_guard_distance(&in[i], axis, sign, guard) >= 0.0f))
			return 0;
	return 1;
}

/* corner I of a piece of the triangle FROM: one of its own keeps its place to the
   last bit */
static void port_guard_corner_of(struct port_triangle *piece, int i, struct port_guard_corner const *corner,
	struct port_triangle const *from)
{
	int const c = corner->source;
	piece->x[i] = c >= 0 ? from->x[c] : corner->part[0] / corner->part[3];
	piece->y[i] = c >= 0 ? from->y[c] : corner->part[1] / corner->part[3];
	piece->z[i] = c >= 0 ? from->z[c] : corner->part[2] / corner->part[3];
	piece->w[i] = corner->part[3];
	port_unpack_corner_attributes(piece, i, corner->part);
}

/* port_guard_cuts returns 1 if any corner lies beyond a guard line,
   all twelve coordinates are finite and all three w values are positive.
   Otherwise it returns 0. The order of these tests does not matter.

   Three vectors hold the twelve consecutive floats for x, y, z and w.
   A float is finite if its exponent bits are not all set, as in isfinite.
   For finite w, the signed integer formed from its bits is positive
   exactly when w is positive. This keeps even a tiny positive w when
   floating-point arithmetic treats denormals as zero.
   The last comparison tests the absolute values of x and y against guard. */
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

/* Clip a triangle to the four guard lines, write the pieces to out
   and return their count. The two arrays take turns holding the polygon
   before and after each cut. Each line can add at most one corner, so
   the three starting corners grow to at most seven. Each array has
   one spare slot. Joining the first corner to each successive pair
   of other corners makes at most five triangles. */
static unsigned port_guard_pieces(struct port_triangle const *triangle, struct port_triangle *out, float guard)
{
	enum { TRIANGLE_CORNERS = 3, GUARD_LINES = 4, CORNER_CAPACITY = TRIANGLE_CORNERS + GUARD_LINES + 1 };
	struct port_guard_corner a[CORNER_CAPACITY], b[CORNER_CAPACITY], *in = a, *other = b, *swap;
	unsigned made = 0;
	int n = TRIANGLE_CORNERS, i, line;
	for (i = 0; i < TRIANGLE_CORNERS; i++)
	{
		a[i].part[0] = triangle->x[i] * triangle->w[i];
		a[i].part[1] = triangle->y[i] * triangle->w[i];
		a[i].part[2] = triangle->z[i] * triangle->w[i];
		a[i].part[3] = triangle->w[i];
		port_pack_corner_attributes(triangle, i, a[i].part);
		a[i].source = i;
	}
	for (line = 0; line < GUARD_LINES; line++)
	{
		int const axis = line >> 1;
		float const sign = (line & 1) ? -1.0f : 1.0f;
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
	return made;
}

unsigned port_clip_guard(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float guard)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		if (!port_guard_cuts(&triangles[t], guard))
		{
			out[made++] = triangles[t];
			continue;
		}
		port_pixel_counts.guard_cut++;
		made += port_guard_pieces(&triangles[t], out + made, guard);
	}
	return made;
}
