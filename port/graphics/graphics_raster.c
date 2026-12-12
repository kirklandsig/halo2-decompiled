/* port/graphics/graphics_raster.c: the triangles of a draw. A primitive's
   vertices, as the vertex stage left them (graphics_program.c), become
   triangles in the window, and the software rasteriser draws them into a
   target's memory: the headless device's drawing, and the reference the
   drawing backend's pipeline is checked against (graphics_vulkan.c draws
   the same triangles, and with HALO2_PORT_GRAPHICS_CHECK every frame is
   compared byte for byte).

   The rules both follow, the common ones of the public graphics
   interfaces (the backend's device follows them itself):
   - A pixel is drawn when its centre is inside the triangle. The game's
     programs put a pixel's centre at its corner plus a half: function_12fa0
     adds 0.5 to the window offset it gives the program (register -85).
   - A corner's place is taken to 1/256 of a pixel (the nearest step,
     ties to the even one), as the backend's software device does.
   - A centre exactly on an edge is drawn for the triangle whose top or
     left edge it is, so two triangles that share an edge draw each pixel
     along it once.
   - The colour is the corners' colours, weighed by where the centre lies
     (plane equations through the three corners, taken from the first
     corner, in single precision), as a byte: the value times 255 to the
     nearest whole number, a value exactly half-way going to the lower
     (PORT_RASTER_NUDGE, graphics.h). The backend's device weighs in its
     own way; where the two land either side of a rounding point the byte
     differs by one (the test's frame of 300 random triangles and 21
     blended polygons: one pixel in 307,200), which the check counts apart
     from real differences.
   Without the pixel stage each pixel gets the colour; with it (a pixel
   program, a blend or the alpha test set: graphics_pixel.c) the colour
   goes through the textures and the program, then the alpha test and the
   blend with the pixel already there. No depth test yet. Then the colour
   word's bytes the game's write mask covers alone
   (D3DRS_COLORWRITEENABLE: one bit per byte of the word, 0x1010101 the
   four, 0x10101 the three colours without the alpha at the top). */

#define _GNU_SOURCE
#include <math.h>
#include <string.h>

#include "graphics.h"

/* ---- assembling ---- */

static void port_triangle_of(struct port_triangle *out, struct port_vertex_out const *a, struct port_vertex_out const *b,
	struct port_vertex_out const *c)
{
	struct port_vertex_out const *corner[3];
	int i;
	corner[0] = a;
	corner[1] = b;
	corner[2] = c;
	for (i = 0; i < 3; i++)
	{
		out->x[i] = corner[i]->x;
		out->y[i] = corner[i]->y;
		out->z[i] = corner[i]->z;
		out->w[i] = corner[i]->w;
		memcpy(out->color[i], corner[i]->color, sizeof(out->color[i]));
		memcpy(out->specular[i], corner[i]->specular, sizeof(out->specular[i]));
		memcpy(out->texture[i], corner[i]->texture, sizeof(out->texture[i]));
	}
}

/* the cull mode: the game draws its text and its screen rectangles with
   0x901 (function_35b90, function_043a40) as quads and fans whose corners
   go round clockwise on the screen (function_1f3a0: top left, top right,
   bottom right, bottom left; function_36880 the same), and those are
   drawn: so 0x901 drops the triangles that turn the other way, and 0x900
   (function_116b00 writes it as 0x901 - 1) those that turn clockwise. The
   turn is taken from the corners in the window, y downwards. */
unsigned port_cull(struct port_triangle *triangles, unsigned count, DWORD mode)
{
	unsigned kept = 0, i;
	if (mode != D3DCULL_CW && mode != D3DCULL_CCW)
		return count;
	for (i = 0; i < count; i++)
	{
		struct port_triangle const *t = &triangles[i];
		float area = (t->x[1] - t->x[0]) * (t->y[2] - t->y[0]) - (t->x[2] - t->x[0]) * (t->y[1] - t->y[0]);
		int clockwise = area > 0.0f;
		if ((mode == D3DCULL_CCW && !clockwise) || (mode == D3DCULL_CW && clockwise))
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
   being function_12fa0's registers -86 and -85 (the game's programs read
   them as constants 10 and 11 in their last instructions, the window
   transform the built-in g_43f2b0 ends with too). So a corner's place
   before the division is the window place less the centre, times w over
   the scale; a triangle is cut where w reaches the near plane along its
   edges (every output weighed there as well), and the pieces go back to
   the window the same way. */
#define PORT_CLIP_PARTS 28   /* x, y, z, w, colour 4, specular 4, textures 16 */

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
}

unsigned port_clip_near(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near)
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
		port_pixel_counts.near_cut++;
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
				float along = (near - corner[i][3]) / (corner[j][3] - corner[i][3]);
				for (k = 0; k < PORT_CLIP_PARTS; k++)
					polygon[n][k] = corner[i][k] + (corner[j][k] - corner[i][k]) * along;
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

unsigned port_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_triangle *out, unsigned room)
{
	unsigned made = 0, i;
	switch ((int)primitive)
	{
	case D3DPT_TRIANGLELIST:
		for (i = 0; i + 2 < count && made < room; i += 3)
			port_triangle_of(&out[made++], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLESTRIP:
		/* every other triangle turned round, so all keep one winding */
		for (i = 0; i + 2 < count && made < room; i++)
			if (i & 1)
				port_triangle_of(&out[made++], &vertices[i + 1], &vertices[i], &vertices[i + 2]);
			else
				port_triangle_of(&out[made++], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < count && made < room; i++)
			port_triangle_of(&out[made++], &vertices[0], &vertices[i], &vertices[i + 1]);
		break;
	case D3DPT_QUADLIST:
		/* a quad's four corners in order: two triangles over its first
		   corner's diagonal (the game's quads, function_023540's, are
		   rectangles given corner after corner) */
		for (i = 0; i + 3 < count && made + 1 < room; i += 4)
		{
			port_triangle_of(&out[made++], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
			port_triangle_of(&out[made++], &vertices[i], &vertices[i + 2], &vertices[i + 3]);
		}
		break;
	default:
		break;
	}
	return made;
}

/* ---- rasterising ---- */

/* a place in the window to the fixed-point step: the centre at the whole
   step; 0 when it is too far out (or not a number) to work on */
static int port_snap(float value, long *out)
{
	float offset;
	if (!(fabsf(value) < 1048576.0f))
		return 0;
	/* in single precision (the build keeps floats in SSE registers, so
	   nothing is held wider), then to the nearest step, ties to even */
	offset = value - 0.5f;
	*out = lrintf(offset * (float)PORT_RASTER_STEP);
	return 1;
}

/* the edge from a to b at p: positive on the side the triangle is when its
   corners turn clockwise on the screen (y downwards) */
static long long port_edge(long ax, long ay, long bx, long by, long px, long py)
{
	return (long long)(bx - ax) * (py - ay) - (long long)(by - ay) * (px - ax);
}

/* an edge whose centres on it are drawn: a top edge (level, the
   triangle below it) or a left edge (going up the screen, the triangle to
   its right), for a triangle turned clockwise */
static int port_top_left(long ax, long ay, long bx, long by)
{
	return (ay == by && bx > ax) || by < ay;
}

/* a colour part to its byte: less the nudge, to the nearest */
static DWORD port_byte(float value)
{
	value -= PORT_RASTER_NUDGE;
	if (!(value > 0.0f))
		return 0;
	if (value >= 1.0f)
		return 255;
	return (DWORD)lrintf(value * 255.0f);
}

/* the parts the pixel stage weighs besides the colour: the second colour,
   then four stages of four texture coordinates */
#define PORT_PIXEL_PARTS 20

static float const *port_part(struct port_triangle const *triangle, int corner, int part)
{
	if (part < 4)
		return &triangle->specular[corner][part];
	return &triangle->texture[corner][(part - 4) / 4][(part - 4) % 4];
}

unsigned long port_raster(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	unsigned long written = 0;
	unsigned t;
	if (x1 > target->width)
		x1 = target->width;
	if (y1 > target->height)
		y1 = target->height;
	if (!mask || x0 >= x1 || y0 >= y1)
		return 0;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		long x[3], y[3], left, right, top, bottom, row, column;
		int order[3] = { 0, 1, 2 }, i, c;
		long long area;
		float fx[3], fy[3], dadx[4], dady[4], dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS];
		float depth0 = 0.0f, dddx = 0.0f, dddy = 0.0f;
		int ok = 1;
		/* with the depth test on w every corner is past the near plane
		   (port_clip_near); a corner at or behind the eye has no place */
		if (pixel && pixel->depth == 2 &&
			!(triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f))
			continue;
		for (i = 0; i < 3; i++)
			ok &= port_snap(triangle->x[i], &x[i]) & port_snap(triangle->y[i], &y[i]);
		if (!ok)
			continue;
		area = port_edge(x[0], y[0], x[1], y[1], x[2], y[2]);
		if (area == 0)
			continue;
		/* turned clockwise: the edges' insides are positive */
		if (area < 0)
		{
			order[1] = 2;
			order[2] = 1;
		}
		/* the pixels whose centres the triangle's box holds, within the
		   rectangle */
		left = x[0] < x[1] ? x[0] : x[1];
		left = left < x[2] ? left : x[2];
		right = x[0] > x[1] ? x[0] : x[1];
		right = right > x[2] ? right : x[2];
		top = y[0] < y[1] ? y[0] : y[1];
		top = top < y[2] ? top : y[2];
		bottom = y[0] > y[1] ? y[0] : y[1];
		bottom = bottom > y[2] ? bottom : y[2];
		/* to whole pixels: the first centre at or after, the last at or
		   before */
		left = left <= 0 ? -((-left) / PORT_RASTER_STEP) : (left + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
		top = top <= 0 ? -((-top) / PORT_RASTER_STEP) : (top + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
		right = right >= 0 ? right / PORT_RASTER_STEP : -((-right + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
		bottom = bottom >= 0 ? bottom / PORT_RASTER_STEP : -((-bottom + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
		if (left < (long)x0)
			left = (long)x0;
		if (top < (long)y0)
			top = (long)y0;
		if (right > (long)x1 - 1)
			right = (long)x1 - 1;
		if (bottom > (long)y1 - 1)
			bottom = (long)y1 - 1;
		if (left > right || top > bottom)
			continue;
		/* the colour's planes: a part at a pixel is the first corner's
		   plus dadx and dady times the pixel's distance from it (the
		   centre at the whole pixel) */
		for (i = 0; i < 3; i++)
		{
			fx[i] = triangle->x[i] - 0.5f;
			fy[i] = triangle->y[i] - 0.5f;
		}
		{
			float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
			float twice = dx01 * dy20 - dx20 * dy01;
			float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
			for (c = 0; c < 4; c++)
			{
				float da01 = triangle->color[0][c] - triangle->color[1][c];
				float da20 = triangle->color[2][c] - triangle->color[0][c];
				dadx[c] = (da01 * dy20 - dy01 * da20) * inverse;
				dady[c] = (da20 * dx01 - dx20 * da01) * inverse;
			}
			/* the pixel stage's parts, the same way */
			if (pixel)
			{
				float dtdx[4][4], dtdy[4][4];
				for (c = 0; c < PORT_PIXEL_PARTS; c++)
				{
					float da01 = *port_part(triangle, 0, c) - *port_part(triangle, 1, c);
					float da20 = *port_part(triangle, 2, c) - *port_part(triangle, 0, c);
					dpdx[c] = (da01 * dy20 - dy01 * da20) * inverse;
					dpdy[c] = (da20 * dx01 - dx20 * da01) * inverse;
				}
				memcpy(dtdx, &dpdx[4], sizeof(dtdx));
				memcpy(dtdy, &dpdy[4], sizeof(dtdy));
				port_pixel_triangle(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy);
				/* the depth's plane: the window z (weighed on the screen as
				   the colours), or one over w, which is what the screen
				   weighs evenly for w */
				if (pixel->depth)
				{
					float d[3], da01, da20;
					for (i = 0; i < 3; i++)
						d[i] = pixel->depth == 2 ? 1.0f / triangle->w[i] : triangle->z[i];
					da01 = d[0] - d[1];
					da20 = d[2] - d[0];
					depth0 = d[0];
					dddx = (da01 * dy20 - dy01 * da20) * inverse;
					dddy = (da20 * dx01 - dx20 * da01) * inverse;
				}
			}
		}
		for (row = top; row <= bottom; row++)
		{
			DWORD *pixels = (DWORD *)(target->bits + (size_t)row * target->pitch);
			long py = row * PORT_RASTER_STEP;
			for (column = left; column <= right; column++)
			{
				long px = column * PORT_RASTER_STEP;
				int inside = 1;
				float value[4];
				DWORD word;
				for (i = 0; i < 3 && inside; i++)
				{
					int a = order[i], b = order[(i + 1) % 3];
					long long e = port_edge(x[a], y[a], x[b], y[b], px, py);
					inside = e > 0 || (e == 0 && port_top_left(x[a], y[a], x[b], y[b]));
				}
				if (!inside)
					continue;
				/* the depth test, before the pixel's colour is worked out (a
				   pixel it keeps out needs none); its write after the alpha
				   test */
				DWORD *depth_word = NULL, depth = 0;
				if (pixel && pixel->depth && (DWORD)column < pixel->depth_width && (DWORD)row < pixel->depth_height)
				{
					float d = depth0 + dddx * ((float)column - fx[0]) + dddy * ((float)row - fy[0]);
					if (pixel->depth == 2)
					{
						d = d > 0.0f ? 1.0f / d : 0.0f;
						if (!(d >= pixel->depth_near && d <= pixel->depth_far))
						{
							port_pixel_counts.depth_clipped++;
							continue;
						}
					}
					depth = d <= 0.0f ? 0 : d >= 16777215.0f ? 16777215u : (DWORD)(d + 0.5f);
					depth_word = (DWORD *)(pixel->depth_bits + (size_t)row * pixel->depth_pitch) + column;
					if (!port_pixel_depth_passes(pixel, depth, *depth_word))
					{
						port_pixel_counts.depth_tested_out++;
						continue;
					}
				}
				for (c = 0; c < 4; c++)
					value[c] = triangle->color[0][c] + dadx[c] * ((float)column - fx[0]) + dady[c] * ((float)row - fy[0]);
				if (pixel)
				{
					float parts[PORT_PIXEL_PARTS], texture[4][4], shaded[4];
					for (c = 0; c < PORT_PIXEL_PARTS; c++)
						parts[c] = *port_part(triangle, 0, c) + dpdx[c] * ((float)column - fx[0]) +
							dpdy[c] * ((float)row - fy[0]);
					memcpy(texture, &parts[4], sizeof(texture));
					port_pixel_shade(pixel, value, parts, (float const (*)[4])texture, shaded);
					if (!port_pixel_finish(pixel, shaded, pixels[column]))
						continue;
					memcpy(value, shaded, sizeof(value));
					if (depth_word && pixel->writes_depth)
						*depth_word = (depth << 8) | (*depth_word & 0xffu);
				}
				/* the parts are red, green, blue, alpha; the word is alpha,
				   red, green, blue from the top byte */
				word = (port_byte(value[3]) << 24) | (port_byte(value[0]) << 16) | (port_byte(value[1]) << 8) |
					port_byte(value[2]);
				pixels[column] = (pixels[column] & ~mask) | (word & mask);
				written++;
			}
		}
	}
	return written;
}
