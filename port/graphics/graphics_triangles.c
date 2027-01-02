/* port/graphics/graphics_triangles.c: a draw's vertices become triangles in
   the window, for both ways of drawing.

   The vertex stage (graphics_program.c) gives each vertex its window
   position and the values it carries. Start with port_assemble to see
   how each kind of primitive becomes triangles. A line or point makes
   two triangles unless the line rounds to zero width or length,
   or the point's size is zero, negative or NaN.

   The depth settings tell the device (graphics_target_draw.c) which
   cut to make first. It clips at the near plane, at the eye's plane,
   or at the eye's plane and both ends of the depth range. With the
   depth test on z and depth clipping off, it skips these cuts.
   For triangle and quad primitives, port_cull then drops triangles that turn in the direction
   the cull mode selects. It also removes triangles with two corners at
   the same position. Lines and points skip this step.

   The device then clips triangles that reach far past the window
   if all positions are finite and every w is positive.
   Both clipping steps use graphics_triangles_cut.c. The device sends
   the list to the software drawing code (graphics_queue.c) or to the
   graphics card (graphics_vulkan.c).

   Nearly every draw goes a shorter way to the same list
   (graphics_triangles_named.c). This one is for lines and points and for what
   that way gives back, and it is what that way is checked against. A triangle
   written out has 348 bytes, and in a level most of them are dropped again. */

#include <math.h>

#include "graphics_triangles_internal.h"

/* ---- the cull ---- */

unsigned port_cull(struct port_triangle *triangles, unsigned count, DWORD mode)
{
	unsigned kept = 0, i;
	for (i = 0; i < count; i++)
	{
		struct port_triangle const *t = &triangles[i];
		if (port_cull_drops(t->x[0], t->y[0], t->x[1], t->y[1], t->x[2], t->y[2], mode))
		{
			port_pixel_counts.culled++;
			continue;
		}
		if (port_cull_coincident_corners(t->x[0], t->y[0], t->x[1], t->y[1], t->x[2], t->y[2]))
			continue;
		if (kept != i)
			triangles[kept] = triangles[i];
		kept++;
	}
	return kept;
}

/* Save and restore the triangle counts so a check or a second attempt at
   the same draw does not count the first attempt twice. Use these calls
   only on the device thread so nothing else changes the counts meanwhile. */
void port_triangle_counts_read(struct port_triangle_counts *to)
{
	to->culled = port_pixel_counts.culled;
	to->near_cut = port_pixel_counts.near_cut;
	to->depth_range_cut = port_pixel_counts.depth_range_cut;
	to->eye_cut = port_pixel_counts.eye_cut;
	to->eye_placeless = port_pixel_counts.eye_placeless;
	to->guard_cut = port_pixel_counts.guard_cut;
}

void port_triangle_counts_set(struct port_triangle_counts const *from)
{
	port_pixel_counts.culled = from->culled;
	port_pixel_counts.near_cut = from->near_cut;
	port_pixel_counts.depth_range_cut = from->depth_range_cut;
	port_pixel_counts.eye_cut = from->eye_cut;
	port_pixel_counts.eye_placeless = from->eye_placeless;
	port_pixel_counts.guard_cut = from->guard_cut;
}

/* ---- lines and points ---- */

/* Split a line or point along the diagonal from corner 0 to corner 2, preserving winding. */
static inline __attribute__((always_inline)) unsigned port_write_quad(struct port_triangle *out,
	struct port_vertex_out const corner[4])
{
	port_triangle_of(&out[0], &corner[0], &corner[1], &corner[2]);
	port_triangle_of(&out[1], &corner[0], &corner[2], &corner[3]);
	return 2;
}

#define PORT_LINE_SUBPIXELS 16.0f   /* steps per pixel when placing the ends of a line */

/* The game sets D3DRS_LINEWIDTH in pixels, for rain in weather_particles_render.
   The device rounds to eighths. Limit the width before converting it to an integer. */
static int port_line_eighths(float width)
{
	if (!(width >= 0.0f))
		return 8;   /* one pixel for a negative width or NaN */
	if (width >= 511.0f / 8.0f)
		return 511;
	return (int)(width * 8.0f + 0.5f);
}

/* Writes a line from a to b as two triangles into OUT and returns how many, 2 or 0. Both paths draw these same triangles, so
   the drawing backend and the software path give a line the same pixels.

   The two make a rectangle about the line, whose ends are square to it and lie on the line's ends. The rule for it is read out
   of public pictures of lines from an eighth of a pixel to 8 pixels wide, made on the console's hardware:
   - An end's place is cut down to a sixteenth of a pixel.
   - The rectangle is width times (long + short / 2) / length wide, for the line's extents along its longer and its shorter
     axis and its own length. That is a quick stand-in for the width across: right for a line along an axis, and up to an
     eighth more for a slanting one.
   - A pixel whose center lies right on the right-hand side is drawn, and on the left-hand side not. That is the other way
     round from a triangle, so the corners are a step of the rasterizer to the right. Above and below it is as for a triangle:
     the top is drawn, the bottom not.
   With these rules the sixteen lines of a picture have their pixels but for one or two in a thousand.

   The two corners at an end carry that end's vertex, its depth, colors, coordinates and fog, so a value changes along the line
   alone. If the ends coincide after rounding or the width rounds to zero, there is no triangle. */
static unsigned port_line_triangles(struct port_triangle *out, struct port_vertex_out const *a,
	struct port_vertex_out const *b, float width, float near)
{
	struct port_vertex_out corner[4];
	float const half = port_line_eighths(width) / 16.0f;
	float dx, dy, across, down, reach;
	int i;
	corner[0] = *a;
	corner[1] = *b;
	/* Across the eye the sides trade places. Cut the center line before giving it width.
	   Only x, y and z have been divided by w, with a limited reciprocal even at zero (port_rcc). */
	if (near > 0 && (a->w < near || b->w < near))
	{
		enum { PARTS = offsetof(struct port_vertex_out, point_size) / sizeof(float) };
		struct port_vertex_out *cut = &corner[a->w < near ? 0 : 1];
		struct port_vertex_out const *in = a->w < near ? b : a;
		float from[PARTS], to[PARTS];
		if (!(in->w > near))
			return 0;
		float const along = (in->w - near) / (in->w - cut->w);
		float const w = __builtin_copysignf(fmaxf(fabsf(cut->w), 1.0f / 1.884467e19f), cut->w);
		float const projected = along * w / near;
		memcpy(from, in, sizeof(from));
		memcpy(to, cut, sizeof(to));
		for (i = 0; i < PARTS; i++)
			to[i] = from[i] + (to[i] - from[i]) * (i < 3 ? projected : along);
		memcpy(cut, to, sizeof(to));
		cut->w = near;
	}
	for (i = 0; i < 2; i++)
	{
		corner[i].x = floorf(corner[i].x * PORT_LINE_SUBPIXELS) * (1.0f / PORT_LINE_SUBPIXELS);
		corner[i].y = floorf(corner[i].y * PORT_LINE_SUBPIXELS) * (1.0f / PORT_LINE_SUBPIXELS);
	}
	dx = corner[1].x - corner[0].x;
	dy = corner[1].y - corner[0].y;
	if (half == 0.0f || (dx == 0.0f && dy == 0.0f))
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
	return port_write_quad(out, corner);
}

/* Writes a point as a square of two triangles into OUT and returns how many, 2 or 0.

   The square's sides are the point's size, its center is the point's place, and every corner carries the
   point's vertex. The rasterizer's rules decide its pixels: a point one pixel square gets the one pixel
   whose center it holds.
   - The size is port_vertex_out's point_size: the vertex program's point size output, else one pixel. A size
     not above 0, or NaN, draws nothing.
   - A size above the console's largest is drawn at the largest, PORT_POINT_LARGEST. The weather's program
     gives a flake its size over its distance, hundreds of pixels for one before the eye. The console draws no
     point wider than its point size word holds, 511 eighths of a pixel. Public tests on the console's hardware
     read, for a point at a pixel's center, 63 by 63 pixels for every size a program writes from 62.5 up.
   - The size is the program's alone, whatever the point scale's factors: A, B and C
     (view_projection_and_weather.cpp) are not read here. The same tests find this while the point scale switch
     is on, as the game has it for every point it draws.
   - A pixel whose center lies right on the square's right or bottom edge is the point's too when the point is
     larger than a pixel. Hence those two edges lie a step of the rasterizer further out. The tests' pictures
     have, for a point at a whole pixel's corner, one pixel for the size 1, the one before it, but 4 by 4 for 3
     and 6 by 6 for 5.
   - With SPRITES set (D3DRS_POINTSPRITEENABLE, which the weather's points turn on in
     view_projection_and_weather.cpp), stage 3's texture coordinates run across the square from 0, 0 at its top
     left corner to 1, 1 at its bottom right, with 0, 1 in the last two parts. The weather's pixel program reads
     its texture on stage 3 alone for points (weather_particles_set_shader: stage 3's mode is the flat
     texture's, its texel times the color), so that stage is the sprite's. */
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
	return port_write_quad(out, corner);
}

/* ---- the assembly ---- */

/* Return whether the primitive uses the cull mode. port_cull tests its triangles after clipping. */
int port_primitive_culled(D3DPRIMITIVETYPE primitive)
{
	return primitive == D3DPT_TRIANGLELIST || primitive == D3DPT_TRIANGLESTRIP || primitive == D3DPT_TRIANGLEFAN ||
		primitive == D3DPT_QUADLIST || (int)primitive == PORT_PRIMITIVE_QUADSTRIP;
}

/* Replace the color and specular color at all three corners of a
   back-facing triangle with the back colors from outputs 7 and 8.
   The caller enables this step when D3DRS_TWOSIDEDLIGHTING is on.
   D3DRS_FRONTFACE selects the front face. The game uses 0x900 for
   clockwise. The other setting, 0x901, selects counterclockwise.
   Use the same signed area as the cull, but determine the face before
   clipping. Each corner behind the eye (w below zero) reverses the sign
   of the projected area. Correct for each reversal so the pieces after
   clipping all use the colors of the original face. */
static inline __attribute__((always_inline)) void port_triangle_back_colors(struct port_triangle *out,
	struct port_vertex_out const *a, struct port_vertex_out const *b, struct port_vertex_out const *c)
{
	float const area = port_triangle_signed_double_area(a->x, a->y, b->x, b->y, c->x, c->y);
	int const turned = (a->w < 0.0f) ^ (b->w < 0.0f) ^ (c->w < 0.0f);
	int const clockwise = turned ? area < 0.0f : area > 0.0f;
	if (clockwise == (D3D__RenderState[D3DRS_FRONTFACE] != D3DCULL_CCW))
		return;
	_mm_storeu_ps(out->color[0], _mm_loadu_ps(a->back[0]));
	_mm_storeu_ps(out->specular[0], _mm_loadu_ps(a->back[1]));
	_mm_storeu_ps(out->color[1], _mm_loadu_ps(b->back[0]));
	_mm_storeu_ps(out->specular[1], _mm_loadu_ps(b->back[1]));
	_mm_storeu_ps(out->color[2], _mm_loadu_ps(c->back[0]));
	_mm_storeu_ps(out->specular[2], _mm_loadu_ps(c->back[1]));
}

static inline __attribute__((always_inline)) void port_assemble_one(struct port_triangle *out,
	struct port_vertex_out const *a, struct port_vertex_out const *b, struct port_vertex_out const *c)
{
	port_triangle_of(out, a, b, c);
	if (port_two_sided())
		port_triangle_back_colors(out, a, b, c);
}

unsigned port_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_triangle *out, unsigned room, float stroke_width, int sprites, float line_near)
{
	unsigned made = 0, i;
	switch ((int)primitive)
	{
	case D3DPT_POINTLIST:
		for (i = 0; i < count && made + 1 < room; i++)
			made += port_point_triangles(&out[made], &vertices[i], sprites);
		break;
	case D3DPT_LINELIST:
		for (i = 0; i + 1 < count && made + 1 < room; i += 2)
			made += port_line_triangles(&out[made], &vertices[i], &vertices[i + 1], stroke_width, line_near);
		break;
	case D3DPT_LINESTRIP:
		for (i = 0; i + 1 < count && made + 1 < room; i++)
			made += port_line_triangles(&out[made], &vertices[i], &vertices[i + 1], stroke_width, line_near);
		break;
	case D3DPT_TRIANGLELIST:
		for (i = 0; i + 2 < count && made < room; i += 3)
			port_assemble_one(&out[made++], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLESTRIP:
		/* every other triangle turned round, so all keep one winding */
		for (i = 0; i + 2 < count && made < room; i++)
			if (i & 1)
				port_assemble_one(&out[made++], &vertices[i + 1], &vertices[i], &vertices[i + 2]);
			else
				port_assemble_one(&out[made++], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < count && made < room; i++)
			port_assemble_one(&out[made++], &vertices[0], &vertices[i], &vertices[i + 1]);
		break;
	case D3DPT_QUADLIST:
		/* a quad's four corners in order: two triangles over its first
		   corner's diagonal (submit_quad_vertices, render_queue.cpp, gives
		   the water's quad so, corner after corner) */
		for (i = 0; i + 3 < count && made + 1 < room; i += 4)
		{
			port_assemble_one(&out[made++], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
			port_assemble_one(&out[made++], &vertices[i], &vertices[i + 2], &vertices[i + 3]);
		}
		break;
	case PORT_PRIMITIVE_QUADSTRIP:
		/* two corners a step, each two after the first making a quad with
		   the two before them (weather_layer_draw's fog layers: the window's
		   left and right corners, the top's, then the bottom's), which is
		   split over its first corner's diagonal as a list's quad is */
		for (i = 0; i + 3 < count && made + 1 < room; i += 2)
		{
			port_assemble_one(&out[made++], &vertices[i], &vertices[i + 1], &vertices[i + 3]);
			port_assemble_one(&out[made++], &vertices[i], &vertices[i + 3], &vertices[i + 2]);
		}
		break;
	default:
		port_graphics_note("graphics: a kind of primitive the device does not know: not drawn");
		break;
	}
	return made;
}
