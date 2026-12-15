/* port/graphics/graphics_target.c: the pixels of the device's colour
   targets and of its depth and stencil buffer, and the frame that is
   presented. The headless device does the
   clear in the target's own memory, so the memory the game locks holds what
   a working device would show for a clear and the game's own writes; the
   drawing backend (graphics_vulkan.c, off by default) does the clear on an
   image of its own instead, and this file keeps that image and the memory
   in step: the image's pixels come to the memory before the game reads or
   writes it, and the memory's pixels go to the image before the backend
   works on it again and when the frame is presented. With
   HALO2_PORT_FRAME_FILE naming a file, presented frames are written to it
   as a picture, from the backend's image when the backend is on and from
   the device's memory when it is not, so the two can be compared byte for
   byte. With HALO2_PORT_GRAPHICS_CHECK the two are kept side by side in
   one run: the clear is done both ways, and every presented frame's image
   is compared with the memory (graphics_vulkan.c).

   What the game's code shows:
   - The clear covers the viewport: function_14b60 calls function_14ac0
     first when the picture is letterboxed (g_485607), which sets the
     viewport to the whole 640 x 480, clears, and sets the saved viewport
     back before the caller's own clear. Every caller passes no rectangles
     (count 0, a null pointer).
   - The flag word: function_14b60 builds it from the game's own flags:
     its bit 0 gives 0xf0 (the colour), its bits 1 to 4 give 0x10, 0x20,
     0x40 and 0x80 (one colour channel each), its bits 5 and 6 give 1 and
     2 (depth and stencil, cleared to the depth and stencil arguments).
     The word is the graphics unit's clear word; the public register
     descriptions of that unit give the channels as red 0x10, green 0x20,
     blue 0x40 and alpha 0x80.
   - The colour is a 32-bit word with alpha in the top byte, then red,
     green and blue (the game clears a normal map's target to 0x8080ff,
     the flat normal: x and y a half, z one), and a 32-bit frame buffer
     pixel is the same word (function_13d80 writes one word a pixel,
     function_13f10 copies frame buffer rows into 32-bit bitmaps).
   - The back buffer is linear, 32 bits a pixel, and the game makes its
     own headers over the frame buffers' memory (function_14600: the back
     buffer's words over the depth buffer's data as a colour target), so a
     target is known by where its data is, not by its header.
   - The depth and stencil buffer is format 0x2a (function_12490, and
     function_128c0 unless g_485ac8 asks for 0x2b), 32 bits a pixel
     (function_13f10 reads it at 4 bytes a pixel); the clear's depth is a
     float from 0 to 1 (every caller passes 1.0, function_14b60 passes its
     caller's) and its stencil a byte (function_14b60's argument). The
     public register descriptions of the graphics unit give a 24-bit
     depth above an 8-bit stencil in each word of such a buffer, the depth
     as a fraction of the largest 24-bit number; the device keeps that
     word. The floating-point depth (0x2b) is counted, not cleared. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics.h"
#include "../window/window.h"

struct port_target_counts port_target_counts;

/* ---- targets ---- */

/* the linear 32-bit colour formats: 0x12 and 0x1e, the linear twins of
   the game's bitmap formats 11 and 10 in g_450768 (function_12490 asks
   for the back buffer in 6, whose twin is 0x12; function_14600's views of
   the frame buffers carry 0x12; function_13f10 reads frame buffer rows
   into bitmaps of formats 10 and 11) */
static int port_target_format(DWORD format)
{
	return format == 0x12 || format == 0x1e;
}

/* where a colour target's pixels may be: in the device's video memory
   (the frame buffers and what the game creates through the device), or in
   the game's own physical memory, 0x61000 up to the device's window
   (function_12b400), where the game puts its own render targets:
   function_1db10 takes them from the top of its physical allocator and
   function_1df20 makes linear headers over them (function_1d770: one of
   640 x 480, several of 320 x 240, two of 160 x 120), which the scene's
   passes draw into and later passes read as textures. Both are reached
   at | 0x80000000. */
static int port_target_memory(DWORD physical, size_t bytes)
{
	if (port_video_contains(physical, bytes))
		return 1;
	return physical >= 0x61000u && physical < PORT_VIDEO_PHYSICAL_START && bytes <= PORT_VIDEO_PHYSICAL_START - physical;
}

int port_target_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	struct port_level level;
	DWORD format;
	if (!surface || !surface->Size || !surface->Data)
		return 0;
	format = (surface->Format >> 8) & 0xff;
	if (!port_target_format(format) || !port_container_level(surface, 0, 0, &level))
		return 0;
	if (level.pitch < level.width * 4 || (level.pitch & 3) ||
		!port_target_memory(surface->Data, (size_t)level.pitch * level.height))
		return 0;
	out->physical = surface->Data;
	out->bits = (BYTE *)port_video_pointer(surface->Data);
	out->width = level.width;
	out->height = level.height;
	out->pitch = level.pitch;
	out->format = format;
	out->depth = 0;
	out->swizzled = 0;
	return 1;
}

int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	struct port_level level;
	DWORD format;
	if (!surface || !surface->Size || !surface->Data)
		return 0;
	/* 0x2a, and since round 344 the game's own depth surface, 0x2e (the
	   shadow map, entry 9: PORT_SHADOW_FORMAT), whose word is the same */
	format = (surface->Format >> 8) & 0xff;
	if ((format != PORT_DEPTH_FORMAT && format != PORT_SHADOW_FORMAT) || !port_container_level(surface, 0, 0, &level))
		return 0;
	/* where a colour target may be (round 344: the game's own depth
	   surface, entry 9, lies in its physical memory, as its colour
	   targets do; a scratch print in the game found it at 0x02b1b000,
	   below the device's window, which this test refused before) */
	if (level.pitch < level.width * 4 || (level.pitch & 3) ||
		!port_target_memory(surface->Data, (size_t)level.pitch * level.height))
		return 0;
	out->physical = surface->Data;
	out->bits = (BYTE *)port_video_pointer(surface->Data);
	out->width = level.width;
	out->height = level.height;
	out->pitch = level.pitch;
	out->format = PORT_DEPTH_FORMAT;
	out->depth = 1;
	out->swizzled = 0;
	return 1;
}

/* round 346: a swizzled 32-bit colour target. The game makes swizzled
   render textures in two places. function_14850 makes two 64 x 64
   textures (function_0158f0 with bitmap format 11, one level), whose
   level 0 surfaces are function_14bc0's targets 16, 29 and 17; and
   function_1d770 makes render entries 13, 21 and 22 swizzled (entry 13:
   function_1df20(13, 2, 256, 256, false, false, 3, ...), 256 x 256 with
   three levels, each level with a header of its own: Common 0x50001, the
   level's data, no size word, function_1d6f0's format word with the
   level's shape; function_14bc0's case 13 binds one of its levels as the
   colour target with no depth buffer, function_01dd20(13, element)). The
   whole game's runs draw into function_14850's (round 347's scratch
   print: one target, the format word 0x06610629, its data in the
   textures' memory and not in the render entries'; 50 draws and clears
   before the second level, the rest from its start).
   Such a target is 0x06 or 0x07 (the swizzled twins of 0x12 and 0x1e,
   port_format_linear_of), one flat level whose shape the format word
   gives, where a colour target may be. Since round 348 the drawing
   backend draws and clears it as any other target, on an image of its
   own in rows whose pixels go to and from the memory in the swizzled
   order (graphics_vulkan.c), and reads that image itself when a later
   draw reads the level as a texture. The software path (the headless
   device, a draw the backend does not take, the check's twin) works on
   a copy in rows (port_swizzled_open), and the copy goes back to the
   memory in the swizzled order (port_swizzled_close); the game reads
   the memory as a texture, as it reads any swizzled texture. */
static int port_swizzled_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	struct port_level level;
	DWORD format, linear;
	if (!surface || surface->Size || !surface->Data)
		return 0;
	format = (surface->Format >> 8) & 0xff;
	linear = port_format_linear_of(format);
	if (linear == format || !port_target_format(linear) || (surface->Format & PORT_FORMAT_CUBEMAP) ||
		!port_container_level(surface, 0, 0, &level) || level.depth > 1 ||
		!port_target_memory(surface->Data, (size_t)level.width * level.height * 4))
		return 0;
	out->physical = surface->Data;
	out->bits = (BYTE *)port_video_pointer(surface->Data);
	out->width = level.width;
	out->height = level.height;
	out->pitch = level.width * 4;
	out->format = linear;
	out->depth = 0;
	out->swizzled = 1;
	return 1;
}

/* the swizzled target's pixels in rows (the copy the draw or clear works
   on), and back to the memory in function_358d0's order */
static BYTE *port_swizzled_rows;
static size_t port_swizzled_room;

static int port_swizzled_open(struct port_target const *swizzled, struct port_target *rows)
{
	size_t bytes = (size_t)swizzled->width * swizzled->height * 4;
	DWORD x, y;
	DWORD const *memory = (DWORD const *)swizzled->bits;
	DWORD *linear;
	if (port_swizzled_room < bytes)
	{
		BYTE *more = realloc(port_swizzled_rows, bytes);
		if (!more)
			return 0;
		port_swizzled_rows = more;
		port_swizzled_room = bytes;
	}
	/* with the backend on: what it holds of the memory comes there first
	   (it keeps no image of a swizzled target, so nothing does) */
	if (port_vulkan_on())
		port_vulkan_memory_access(swizzled->physical, PORT_DOWNLOAD_SWIZZLED);
	linear = (DWORD *)port_swizzled_rows;
	for (y = 0; y < swizzled->height; y++)
		for (x = 0; x < swizzled->width; x++)
			linear[(size_t)y * swizzled->width + x] = memory[port_swizzle(x, y, swizzled->width, swizzled->height)];
	*rows = *swizzled;
	rows->bits = port_swizzled_rows;
	return 1;
}

static void port_swizzled_close(struct port_target const *swizzled)
{
	DWORD x, y;
	DWORD *memory = (DWORD *)swizzled->bits;
	DWORD const *linear = (DWORD const *)port_swizzled_rows;
	for (y = 0; y < swizzled->height; y++)
		for (x = 0; x < swizzled->width; x++)
			memory[port_swizzle(x, y, swizzled->width, swizzled->height)] = linear[(size_t)y * swizzled->width + x];
}

/* round 347: a draw (clear 0) or a clear (1) counted under the swizzled
   target's shape, for the notes */
static void port_swizzled_count(struct port_target const *swizzled, int clear)
{
	unsigned i;
	for (i = 0; i < 8; i++)
	{
		struct port_swizzled_shape *shape = &port_target_counts.swizzled_shapes[i];
		if (!shape->width)
		{
			shape->width = swizzled->width;
			shape->height = swizzled->height;
		}
		if (shape->width == swizzled->width && shape->height == swizzled->height)
		{
			if (clear)
				shape->clears++;
			else
				shape->draws++;
			return;
		}
	}
}

/* the draws and clears counted under a swizzled target's shape, for the
   tests (0 and 0 for a shape not met) */
void port_swizzled_shape_counts(DWORD width, DWORD height, unsigned long counts[2])
{
	unsigned i;
	counts[0] = counts[1] = 0;
	for (i = 0; i < 8; i++)
	{
		struct port_swizzled_shape const *shape = &port_target_counts.swizzled_shapes[i];
		if (shape->width == width && shape->height == height && width)
		{
			counts[0] = shape->draws;
			counts[1] = shape->clears;
		}
	}
}

/* round 348: the swizzled targets' counts, for the tests (graphics.h) */
void port_swizzled_counts(unsigned long counts[7])
{
	counts[0] = port_target_counts.swizzled_backend_draws;
	counts[1] = port_target_counts.swizzled_backend_clears;
	counts[2] = port_target_counts.swizzled_draws - port_target_counts.swizzled_backend_draws;
	counts[3] = port_target_counts.swizzled_clears - port_target_counts.swizzled_backend_clears;
	counts[4] = port_target_counts.swizzled_checked;
	counts[5] = port_target_counts.swizzled_different;
	counts[6] = port_target_counts.swizzled_near;
}

/* for the tests (round 344): whether the device takes a surface's
   header as a depth target (1) and as a colour target (2); the memory is
   not touched */
int port_surface_taken(void const *surface)
{
	struct port_target target;
	return (port_depth_describe((struct D3DPixelContainer const *)surface, &target) ? 1 : 0) |
		(port_target_describe((struct D3DPixelContainer const *)surface, &target) ? 2 : 0);
}

DWORD port_depth_of(float z)
{
	if (!(z > 0.0f))
		return 0;
	if (z >= 1.0f)
		return PORT_DEPTH_MAX;
	return (DWORD)((double)z * PORT_DEPTH_MAX + 0.5);
}

/* ---- the clear ---- */

/* the bytes of a pixel each colour flag covers (see the top of the file) */
static DWORD port_clear_mask(DWORD flags)
{
	return ((flags & 0x10) ? 0x00ff0000u : 0) | ((flags & 0x20) ? 0x0000ff00u : 0) |
		((flags & 0x40) ? 0x000000ffu : 0) | ((flags & 0x80) ? 0xff000000u : 0);
}

/* the software clear: the masked bytes of every pixel of the rectangle */
static void port_software_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD mask, D3DCOLOR color)
{
	DWORD row, column;
	for (row = 0; row < height; row++)
	{
		DWORD *pixels = (DWORD *)(target->bits + (size_t)(y + row) * target->pitch) + x;
		if (mask == 0xffffffffu)
			for (column = 0; column < width; column++)
				pixels[column] = color;
		else
			for (column = 0; column < width; column++)
				pixels[column] = (pixels[column] & ~mask) | (color & mask);
	}
}

/* the viewport's rectangle, kept inside the target */
static void port_viewport_rectangle(struct port_target const *target, DWORD *x0, DWORD *y0, DWORD *x1, DWORD *y1)
{
	D3DVIEWPORT8 const *viewport = &port_graphics.viewport;
	*x0 = viewport->X < target->width ? viewport->X : target->width;
	*y0 = viewport->Y < target->height ? viewport->Y : target->height;
	*x1 = viewport->Width < target->width - *x0 ? *x0 + viewport->Width : target->width;
	*y1 = viewport->Height < target->height - *y0 ? *y0 + viewport->Height : target->height;
}

/* the depth (flag 1) and stencil (flag 2) parts on the depth target,
   within the viewport, as the colour part: in memory, or by the backend
   on its image (which clears either part alone, keeping the other) */
static void port_depth_clear(DWORD flags, float z, DWORD stencil)
{
	struct port_target target;
	DWORD aspects = flags & 3, word, mask, x0, y0, x1, y1;
	if (!aspects)
		return;
	if (!port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &target))
	{
		/* no depth target, the floating-point depth (0x2b), or memory
		   that is not the device's: counted */
		if (port_graphics.depth_target &&
			((((struct D3DPixelContainer const *)port_graphics.depth_target)->Format >> 8) & 0xff) == 0x2b)
			port_graphics_note("graphics: the floating-point depth buffer (0x2b) is not cleared: counted");
		port_target_counts.depth_uncleared++;
		return;
	}
	port_viewport_rectangle(&target, &x0, &y0, &x1, &y1);
	word = PORT_DEPTH_WORD(port_depth_of(z), stencil);
	if (port_vulkan_on())
	{
		int done = port_vulkan_clear_depth(&target, x0, y0, x1 - x0, y1 - y0, aspects, word);
		if (done)
			port_target_counts.depth_backend_clears++;
		if (done == 1)
			return;
	}
	mask = ((aspects & 1) ? 0xffffff00u : 0) | ((aspects & 2) ? 0xffu : 0);
	port_software_clear(&target, x0, y0, x1 - x0, y1 - y0, mask, word);
	port_target_counts.depth_software_clears++;
}

void port_target_clear(DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	struct port_target target;
	DWORD mask = port_clear_mask(flags);
	DWORD x0, y0, x1, y1;
	port_depth_clear(flags, z, stencil);
	/* round 346: a swizzled target, cleared in its copy in rows. Round
	   348: by the drawing backend on its image of the target when the
	   clear writes the whole word, as for any target; the copy in rows
	   for the check's twin, a clear of some channels, or with the backend
	   off */
	if (mask && !port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target) &&
		port_swizzled_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		struct port_target rows;
		port_viewport_rectangle(&target, &x0, &y0, &x1, &y1);
		if (mask == 0xffffffffu && port_vulkan_on())
		{
			int done = port_vulkan_clear(&target, x0, y0, x1 - x0, y1 - y0, color);
			if (done)
			{
				port_target_counts.backend_clears++;
				port_target_counts.swizzled_backend_clears++;
			}
			if (done == 1)
			{
				port_target_counts.swizzled_clears++;
				port_swizzled_count(&target, 1);
				return;
			}
		}
		/* the copy in rows brings the backend's newer pixels to the
		   memory first (port_swizzled_open) */
		if (port_swizzled_open(&target, &rows))
		{
			port_software_clear(&rows, x0, y0, x1 - x0, y1 - y0, mask, color);
			port_swizzled_close(&target);
			port_target_counts.swizzled_clears++;
			port_swizzled_count(&target, 1);
			port_target_counts.software_clears++;
			return;
		}
	}
	if (!mask || !port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		/* no colour asked (depth and stencil alone), or a target the
		   device cannot work on (a 16-bit render texture): counted */
		port_target_counts.uncleared++;
		return;
	}
	port_viewport_rectangle(&target, &x0, &y0, &x1, &y1);
	if (mask == 0xffffffffu && port_vulkan_on())
	{
		int done = port_vulkan_clear(&target, x0, y0, x1 - x0, y1 - y0, color);
		if (done)
			port_target_counts.backend_clears++;
		if (done == 1)
			return;
		/* 2: the check keeps the headless device's memory alongside, so
		   the clear is done there as well; 0: the backend is off */
	}
	/* in memory: the headless device, and a clear of some channels only
	   (the backend's clear writes all four); with the backend on, the
	   image's pixels come to the memory first and go back afterwards */
	else if (port_vulkan_on())
		port_vulkan_memory_access(target.physical, PORT_DOWNLOAD_CLEAR);
	port_software_clear(&target, x0, y0, x1 - x0, y1 - y0, mask, color);
	port_target_counts.software_clears++;
}

/* ---- drawing ---- */

/* the colour word's bytes the game lets a draw write: one bit per byte of
   the word in D3DRS_COLORWRITEENABLE (the game writes 0x1010101 for all
   four and 0x10101 for the colours without the alpha, the top byte:
   function_023540's passes) */
static DWORD port_write_mask(void)
{
	return (D3D__RenderState[D3DRS_COLORWRITEENABLE] & 0x01010101u) * 0xffu;
}

/* the software rasteriser drew a draw: its pixels (those that passed the
   draw's tests) are counted, and go to a visibility test that counts
   (graphics_visibility.c): as the test's answer when the software path
   alone drew the draw, as the check's twin when the backend drew it too */
static void port_target_drawn(unsigned long pixels, int answer)
{
	if (answer)
		port_visibility_draw(2, 0);
	port_target_counts.pixels += pixels;
	port_visibility_software(pixels, answer);
}

/* a draw on a target */
static void port_target_draw_on(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target target);

/* round 348: the software rasteriser's draw on a target; on a swizzled
   one in its copy in rows, which goes back to the memory in the swizzled
   order (the copy brings the backend's newer pixels to the memory first);
   the pixels drawn */
static unsigned long port_target_raster(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_target rows;
	unsigned long pixels;
	/* round 349: the software rasteriser's time */
	port_time_enter(PORT_TIME_RASTER);
	if (!target->swizzled)
		pixels = port_raster(target, triangles, count, x0, y0, x1, y1, mask, pixel);
	else if (!port_swizzled_open(target, &rows))
	{
		port_target_counts.undrawn++;
		pixels = 0;
	}
	else
	{
		pixels = port_raster(&rows, triangles, count, x0, y0, x1, y1, mask, pixel);
		port_swizzled_close(target);
	}
	port_time_leave();
	return pixels;
}

static void port_target_draw_timed(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count);

/* round 349: a draw's time (its parts take theirs out: graphics_time.c) */
void port_target_draw(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count)
{
	port_time_enter(PORT_TIME_DRAW);
	port_target_draw_timed(primitive, vertices, count);
	port_time_leave();
}

static void port_target_draw_timed(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count)
{
	struct port_target target;
	port_visibility_draw(0, 0);
	if (count && port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		port_target_draw_on(primitive, vertices, count, target);
		return;
	}
	/* round 346: a swizzled target, drawn in its copy in rows by the
	   software path. Round 348: drawn as any target, by the drawing
	   backend on its image of the target when it takes the draw, else by
	   the software path in the copy in rows (port_target_raster) */
	if (count && port_swizzled_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		unsigned long backend = port_target_counts.backend_draws;
		port_target_draw_on(primitive, vertices, count, target);
		port_target_counts.swizzled_draws++;
		port_swizzled_count(&target, 0);
		if (port_target_counts.backend_draws != backend)
			port_target_counts.swizzled_backend_draws++;
		return;
	}
	port_target_counts.undrawn++;
}

static void port_target_draw_on(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target target)
{
	static struct port_triangle *triangles;
	static unsigned room;
	struct port_pixel_state pixel;
	DWORD x0, y0, x1, y1, mask = port_write_mask();
	unsigned made;
	int pixel_on;
	/* a list of n vertices makes at most 2n triangles, whatever its kind
	   (a strip of lines two for each line) */
	if (room < 2 * count)
	{
		struct port_triangle *more = realloc(triangles, (size_t)2 * count * sizeof(*more));
		if (!more)
		{
			port_target_counts.undrawn++;
			return;
		}
		triangles = more;
		room = 2 * count;
	}
	{
		/* the line width state, a float (graphics_raster.c's
		   port_line_triangles) */
		float stroke_width;
		DWORD bits = D3D__RenderState[D3DRS_LINEWIDTH];
		memcpy(&stroke_width, &bits, sizeof(stroke_width));
		made = port_assemble(primitive, vertices, count, triangles, room, stroke_width,
			D3D__RenderState[D3DRS_POINTSPRITEENABLE] != 0);
	}
	if (!made)
	{
		port_target_counts.undrawn++;
		return;
	}
	if (primitive == D3DPT_POINTLIST)
		port_target_counts.point_draws++;
	else if (!port_primitive_culled(primitive))
		port_target_counts.line_draws++;
	/* the pixel stage's state; with the depth test on w the triangles are
	   cut at the near plane first (graphics_raster.c), then culled */
	pixel_on = port_pixel_begin(&pixel);
	if (pixel.depth == 2)
	{
		static struct port_triangle *cut;
		static unsigned cut_room;
		if (cut_room < 2 * made)
		{
			struct port_triangle *more = realloc(cut, (size_t)2 * made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			cut = more;
			cut_room = 2 * made;
		}
		made = port_clip_near(triangles, made, cut, pixel.depth_near > 0.0f ? pixel.depth_near : 1.0f);
		if (room < made)
		{
			struct port_triangle *more = realloc(triangles, (size_t)made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			triangles = more;
			room = made;
		}
		memcpy(triangles, cut, (size_t)made * sizeof(*triangles));
	}
	/* round 345: with the depth test on z and D3DRS_DEPTHCLIPCONTROL's
	   bit 0 set (the light passes that draw the casters into the shadow
	   map: function_0495e0 sets 1, or 0x10 when g_4ba014's bit 4 is set;
	   function_0496f0 sets 0x10 for the passes that read the map, and
	   function_0496a0, function_13450 and function_049740 0), a pixel
	   whose depth lies outside 0 to the largest is left out: the
	   triangles are cut at that range before they are drawn, for both
	   paths alike (graphics_raster.c), which leaves out their parts at or
	   behind the eye too. Under any other value a depth outside the range
	   is held at its end, as before */
	else if (pixel.depth == 1 && (D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] & 1))
	{
		static struct port_triangle *cut, *between;
		static unsigned cut_room;
		if (cut_room < 4 * made)
		{
			struct port_triangle *more = realloc(cut, (size_t)4 * made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			cut = more;
			more = realloc(between, (size_t)2 * made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			between = more;
			cut_room = 4 * made;
		}
		made = port_clip_depth_range(triangles, made, cut, between, (float)PORT_DEPTH_MAX);
		if (room < made)
		{
			struct port_triangle *more = realloc(triangles, (size_t)made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			triangles = more;
			room = made;
		}
		memcpy(triangles, cut, (size_t)made * sizeof(*triangles));
	}
	/* round 346: with no depth test, the triangles with a corner of no
	   finite place are left out and the rest cut at the eye's plane (w at
	   PORT_EYE_NEAR), for both paths alike (graphics_raster.c): a whole
	   game's run found millions with a corner at or behind the eye in the
	   second level's draws with no depth test, drawn through infinity */
	else if (pixel.depth == 0 && port_eye_cut_needed(triangles, made))
	{
		static struct port_triangle *cut;
		static unsigned cut_room;
		if (cut_room < 2 * made)
		{
			struct port_triangle *more = realloc(cut, (size_t)2 * made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			cut = more;
			cut_room = 2 * made;
		}
		made = port_clip_eye(triangles, made, cut);
		if (room < made)
		{
			struct port_triangle *more = realloc(triangles, (size_t)made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			triangles = more;
			room = made;
		}
		memcpy(triangles, cut, (size_t)made * sizeof(*triangles));
	}
	/* round 346: on z without the cut at the depth range, the triangles
	   with a corner at or behind the eye, which no cut leaves out, counted
	   for the notes (whole games' runs found none) */
	if (pixel.depth == 1 && !(D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] & 1))
	{
		unsigned i;
		for (i = 0; i < made; i++)
			if (!(triangles[i].w[0] > 0.0f && triangles[i].w[1] > 0.0f && triangles[i].w[2] > 0.0f))
				port_pixel_counts.behind_eye_z++;
	}
	/* lines and points are drawn whichever way they turn */
	if (port_primitive_culled(primitive))
		made = port_cull(triangles, made, D3D__RenderState[D3DRS_CULLMODE]);
	port_visibility_draw(1, made);
	if (!made)
		return;
	port_target_counts.triangles += made;
	/* the triangles with a corner far outside the window are cut at the
	   guard lines (graphics_raster.c), for both paths alike */
	{
		unsigned cuts = port_guard_count(triangles, made, PORT_GUARD);
		if (cuts)
		{
			static struct port_triangle *guarded;
			static unsigned guarded_room;
			unsigned needed = made + 4 * cuts;
			if (guarded_room < needed)
			{
				struct port_triangle *more = realloc(guarded, (size_t)needed * sizeof(*more));
				if (!more)
				{
					port_target_counts.undrawn++;
					return;
				}
				guarded = more;
				guarded_room = needed;
			}
			made = port_clip_guard(triangles, made, guarded, PORT_GUARD);
			if (!made)
				return;
			if (room < made)
			{
				struct port_triangle *more = realloc(triangles, (size_t)made * sizeof(*more));
				if (!more)
				{
					port_target_counts.undrawn++;
					return;
				}
				triangles = more;
				room = made;
			}
			memcpy(triangles, guarded, (size_t)made * sizeof(*triangles));
		}
	}
	/* the draw stays within the viewport, as the clear does */
	port_viewport_rectangle(&target, &x0, &y0, &x1, &y1);
	/* a draw whose pixels need the pixel stage (textures, the pixel
	   program, the alpha test, the blend, the depth or the stencil test),
	   and with the drawing backend on a draw with a triangle whose corners
	   have different w (weighed through 1/w), goes to the backend's pixel
	   stage first (graphics_vulkan.c): every such draw, so the depths an
	   equal-depth test compares later were written by one rasteriser. So
	   does every other draw where that stage weighs a pixel's colours in
	   the software path's own steps (port_vulkan_weighs): the plain
	   pipeline's colours are weighed by the host device's interpolation,
	   which can put a pixel a step from the software path's (round 342:
	   one pixel of draw_test's fifth frame). One the backend does not take
	   is drawn by the software path, in memory: the backend's images of
	   the target and the depth buffer come to the memory first, as for the
	   game's own writes, and the memory goes back to them before the
	   backend works on them again. */
	{
		int routed = 0;
		if (!pixel_on && port_vulkan_on())
		{
			unsigned i;
			routed = port_vulkan_weighs();
			for (i = 0; i < made && !routed; i++)
				routed = port_triangle_perspective(&triangles[i]);
		}
		if (pixel_on || routed)
		{
			if (port_vulkan_on())
			{
				int done = port_vulkan_pixel_draw(&target, triangles, made, x0, y0, x1, y1, mask, &pixel);
				if (done)
				{
					port_target_counts.backend_draws++;
					port_visibility_draw(2, 0);
					if (done == 1)
						return;
					/* 2: the check wants the same draw in memory, and the
					   kept copies follow it */
					port_target_drawn(port_target_raster(&target, triangles, made, x0, y0, x1, y1, mask,
						pixel_on ? &pixel : NULL), 0);
					port_target_counts.software_draws++;
					port_vulkan_software_drew(&target, x0, y0, x1, y1, &pixel);
					return;
				}
				/* the software path reads the textures in memory: a render
				   target's image brings its pixels there first (a read) */
				if (pixel_on)
				{
					DWORD stage;
					for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
						if (pixel.samplers[stage].on && pixel.samplers[stage].bits)
							port_vulkan_memory_read(pixel.samplers[stage].physical);
				}
				port_vulkan_memory_access(target.physical, PORT_DOWNLOAD_SOFTWARE);
				port_pixel_counts.software_for_backend++;
				if (pixel.depth || pixel.stencil)
					port_vulkan_memory_access(pixel.depth_physical, PORT_DOWNLOAD_SOFTWARE);
			}
			port_target_drawn(port_target_raster(&target, triangles, made, x0, y0, x1, y1, mask,
				pixel_on ? &pixel : NULL), 1);
			port_target_counts.software_draws++;
			return;
		}
	}
	{
		int done = port_vulkan_on() ? port_vulkan_draw(&target, triangles, made, x0, y0, x1, y1, mask) : 0;
		if (done)
		{
			port_target_counts.backend_draws++;
			port_visibility_draw(2, 0);
		}
		if (done == 1)
			return;
		/* 2: the check draws in the memory as well */
		port_target_drawn(port_target_raster(&target, triangles, made, x0, y0, x1, y1, mask, NULL), done == 0);
		port_target_counts.software_draws++;
	}
}

/* ---- the game's own reads and writes ---- */

void port_target_memory_access(struct D3DPixelContainer const *container, int why)
{
	if (container && container->Data && port_vulkan_on())
		port_vulkan_memory_access(container->Data, why);
}

void port_target_forget(void const *memory)
{
	if (memory && port_vulkan_on())
		port_vulkan_forget(port_video_physical(memory));
}

void port_target_forget_all(void)
{
	if (port_vulkan_on())
		port_vulkan_forget_all();
}

/* ---- the frame ---- */

static int port_back_buffer_target(struct port_target *out)
{
	return port_graphics.exists && port_graphics.back_buffer &&
		port_target_describe(&port_graphics.back_buffer->header.container, out);
}

char const *port_backend_name(void)
{
	static char name[320];
	if (!port_vulkan_on())
		return "headless";
	snprintf(name, sizeof(name), port_vulkan_checking() ? "vulkan, checked against the device's memory: %s" : "vulkan: %s",
		port_vulkan_device_name());
	return name;
}

unsigned port_backend_read_back_buffer(unsigned char *pixels, unsigned room)
{
	struct port_target target;
	DWORD row;
	size_t bytes;
	if (!pixels || !port_back_buffer_target(&target))
		return 0;
	bytes = (size_t)target.width * target.height * 4;
	if (room < bytes)
		return 0;
	/* what the backend would present now: the memory's newer pixels (the
	   game's own writes, the draws the pixel stage made there) go to the
	   image first */
	if (port_vulkan_on() && port_vulkan_sync(&target) && port_vulkan_read(&target, pixels))
		return (unsigned)bytes;
	for (row = 0; row < target.height; row++)
		memcpy(pixels + (size_t)row * target.width * 4, target.bits + (size_t)row * target.pitch, target.width * 4);
	return (unsigned)bytes;
}

static int port_depth_buffer_target(struct port_target *out)
{
	return port_graphics.exists && port_graphics.depth_buffer &&
		port_depth_describe(&port_graphics.depth_buffer->header.container, out);
}

unsigned port_backend_read_depth_buffer(unsigned char *words, unsigned room)
{
	struct port_target target;
	DWORD row;
	size_t bytes;
	if (!words || !port_depth_buffer_target(&target))
		return 0;
	bytes = (size_t)target.width * target.height * 4;
	if (room < bytes)
		return 0;
	/* the backend's image, once what the pixel stage wrote in memory (the
	   depth test's writes) has gone to it */
	if (port_vulkan_on() && port_vulkan_sync(&target) && port_vulkan_read(&target, words))
		return (unsigned)bytes;
	for (row = 0; row < target.height; row++)
		memcpy(words + (size_t)row * target.width * 4, target.bits + (size_t)row * target.pitch, target.width * 4);
	return (unsigned)bytes;
}

void port_backend_depth_counts(unsigned long counts[5])
{
	counts[0] = port_target_counts.depth_software_clears;
	counts[1] = port_target_counts.depth_backend_clears;
	counts[2] = port_target_counts.depth_uncleared;
	counts[3] = port_target_counts.depth_checked;
	counts[4] = port_target_counts.depth_different;
}

void port_backend_draw_counts(unsigned long counts[10])
{
	counts[0] = port_target_counts.software_draws;
	counts[1] = port_target_counts.backend_draws;
	counts[2] = port_target_counts.undrawn;
	counts[3] = port_target_counts.triangles;
	counts[4] = port_target_counts.pixels;
	port_program_counts(&counts[5], &counts[6]);
	counts[7] = port_target_counts.frames_near;
	port_push_counts(&counts[8], &counts[9]);
}

void port_backend_counts(unsigned long counts[8])
{
	counts[6] = port_target_counts.frames_checked;
	counts[7] = port_target_counts.frames_different;
	counts[0] = port_target_counts.software_clears;
	counts[1] = port_target_counts.backend_clears;
	counts[2] = port_target_counts.uncleared;
	counts[3] = port_target_counts.uploads;
	counts[4] = port_target_counts.downloads;
	counts[5] = port_target_counts.frames_written;
}

/* the frame file: HALO2_PORT_FRAME_FILE names it. With
   HALO2_PORT_FRAME_NUMBER (1 for the first frame presented since the
   program started) that frame alone is written; without it the first
   frame is written and then the newest one at most once a second. The
   file is a 32-bit bitmap picture (the common BMP form: a 54-byte header,
   then the rows from the bottom one up, four bytes a pixel: blue, green,
   red and the pixel's fourth byte), so it holds every byte of the frame
   in the order the frame buffer has them. It is written under a
   temporary name and renamed, so a reader never sees half a file. Beside
   it, under the same name with ".txt" added, go the backend's name, the
   frame's number and size and the target layer's counts at that moment
   (what a run's frames did: clears by where they were done, copies,
   frames checked). */
static void port_put32(unsigned char *at, DWORD value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

static int port_frame_write(char const *path, unsigned char const *pixels, DWORD width, DWORD height)
{
	unsigned char header[54];
	char temporary[1024];
	DWORD bytes = width * height * 4, row;
	FILE *file;
	int ok;
	if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= (int)sizeof(temporary))
		return 0;
	file = fopen(temporary, "wb");
	if (!file)
		return 0;
	memset(header, 0, sizeof(header));
	header[0] = 'B';
	header[1] = 'M';
	port_put32(header + 2, 54 + bytes);    /* the file's size */
	port_put32(header + 10, 54);           /* where the pixels start */
	port_put32(header + 14, 40);           /* the size of the picture's own header */
	port_put32(header + 18, width);
	port_put32(header + 22, height);       /* positive: the bottom row first */
	header[26] = 1;                        /* one plane */
	header[28] = 32;                       /* bits a pixel; no compression */
	port_put32(header + 34, bytes);
	ok = fwrite(header, 1, sizeof(header), file) == sizeof(header);
	for (row = height; ok && row-- > 0;)
		ok = fwrite(pixels + (size_t)row * width * 4, 1, width * 4, file) == width * 4;
	if (fclose(file) != 0)
		ok = 0;
	if (ok && rename(temporary, path) != 0)
		ok = 0;
	if (!ok)
		remove(temporary);
	return ok;
}

/* a notes line of the numbers counted (round 344): "number: count"
   for each one counted, else "none" */
static void port_frame_unread(FILE *file, char const *what, unsigned long const *counts, unsigned n)
{
	unsigned i;
	int any = 0;
	fprintf(file, "%s\t", what);
	for (i = 0; i < n; i++)
		if (counts[i])
		{
			fprintf(file, "%s%u: %lu", any ? ", " : "", i, counts[i]);
			any = 1;
		}
	fprintf(file, "%s\n", any ? "" : "none");
}

static void port_frame_notes(char const *path, struct port_target const *target)
{
	char name[1024], temporary[1040];
	FILE *file;
	if (snprintf(name, sizeof(name), "%s.txt", path) >= (int)sizeof(name))
		return;
	snprintf(temporary, sizeof(temporary), "%s.tmp", name);
	file = fopen(temporary, "w");
	if (!file)
		return;
	fprintf(file, "backend\t%s\n", port_backend_name());
	fprintf(file, "frame\t%lu\n", port_graphics.swaps + 1);
	/* round 349: the flips so far (graphics_device.c's port_flip) */
	fprintf(file, "flips before this frame (the back and front buffers' memory exchanged)\t%lu\n", port_graphics.flips);
	fprintf(file, "size\t%lu x %lu\n", (unsigned long)target->width, (unsigned long)target->height);
	fprintf(file, "clears in memory\t%lu\n", port_target_counts.software_clears);
	fprintf(file, "clears by the drawing backend\t%lu\n", port_target_counts.backend_clears);
	fprintf(file, "clears not drawn (depth and stencil alone, or a target not worked on)\t%lu\n",
		port_target_counts.uncleared);
	fprintf(file, "copies of the memory to the backend's image\t%lu\n", port_target_counts.uploads);
	fprintf(file, "copies of the backend's image to the memory\t%lu\n", port_target_counts.downloads);
	/* round 349 */
	fprintf(file, "of them, by what asked: a lock, the surface found within a texture, a clear of some channels, a "
		"draw the software path took, a swizzled target's rows, a texture read from a target's memory, an image "
		"retired for another target over its memory, an image retired for room\t%lu, %lu, %lu, %lu, %lu, %lu, %lu, %lu\n", port_target_counts.downloads_by[PORT_DOWNLOAD_LOCK],
		port_target_counts.downloads_by[PORT_DOWNLOAD_FIND], port_target_counts.downloads_by[PORT_DOWNLOAD_CLEAR],
		port_target_counts.downloads_by[PORT_DOWNLOAD_SOFTWARE],
		port_target_counts.downloads_by[PORT_DOWNLOAD_SWIZZLED],
		port_target_counts.downloads_by[PORT_DOWNLOAD_TEXTURE], port_target_counts.downloads_by[PORT_DOWNLOAD_RETIRED],
		port_target_counts.downloads_by[PORT_DOWNLOAD_ROOM]);
	fprintf(file, "the game's memory handed on (its page-protection calls), the backend's images dropped then, "
		"not copied back\t%lu, %lu\n", port_target_counts.memory_handed_on, port_target_counts.images_dropped);
	fprintf(file, "of them, images whose pixels were newer than the memory (a write-back the drop kept out)\t%lu\n",
		port_target_counts.images_dropped_newer);
	/* round 350 */
	{
		unsigned long submits[3] = {0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_submit_counts(submits);
		fprintf(file, "presents whose commands went to the host device without a wait, command buffers waited for "
			"before recording into them again or for the window's frame, frames the window got from their copies "
			"(a frame behind while presents go without a wait)\t%lu, %lu, %lu\n", submits[0], submits[1], submits[2]);
	}
	fprintf(file, "frame files written\t%lu\n", port_target_counts.frames_written);
	fprintf(file, "frames checked against the memory\t%lu\n", port_target_counts.frames_checked);
	fprintf(file, "frames that differed\t%lu\n", port_target_counts.frames_different);
	fprintf(file, "frames that differed by one step in a byte, in few pixels\t%lu\n", port_target_counts.frames_near);
	fprintf(file, "depth clears in memory\t%lu\n", port_target_counts.depth_software_clears);
	fprintf(file, "depth clears by the drawing backend\t%lu\n", port_target_counts.depth_backend_clears);
	fprintf(file, "depth clears not done (no depth target, or one not worked on)\t%lu\n",
		port_target_counts.depth_uncleared);
	fprintf(file, "depth buffers checked against the memory\t%lu\n", port_target_counts.depth_checked);
	fprintf(file, "depth buffers that differed\t%lu\n", port_target_counts.depth_different);
	{
		unsigned long runs, faults;
		port_program_counts(&runs, &faults);
		fprintf(file, "vertices through the vertex stage\t%lu\n", runs);
		fprintf(file, "vertex program operations not known\t%lu\n", faults);
	}
	fprintf(file, "primitives drawn in memory\t%lu\n", port_target_counts.software_draws);
	fprintf(file, "primitives drawn by the drawing backend\t%lu\n", port_target_counts.backend_draws);
	fprintf(file, "primitives not drawn (no program, no target worked on, nothing to draw)\t%lu\n",
		port_target_counts.undrawn);
	fprintf(file, "primitives drawn and clears done on a swizzled target\t%lu, %lu\n",
		port_target_counts.swizzled_draws, port_target_counts.swizzled_clears);
	fprintf(file, "of them, by the drawing backend on its image (the rest in rows, by the software path)\t%lu, %lu\n",
		port_target_counts.swizzled_backend_draws, port_target_counts.swizzled_backend_clears);
	fprintf(file, "the check: images of swizzled targets compared with the memory at a frame, different, one step "
		"apart at most\t%lu, %lu, %lu\n", port_target_counts.swizzled_checked, port_target_counts.swizzled_different,
		port_target_counts.swizzled_near);
	{
		unsigned i;
		fprintf(file, "of them, by the target's shape (width x height: draws, clears)\t");
		for (i = 0; i < 8 && port_target_counts.swizzled_shapes[i].width; i++)
			fprintf(file, "%s%lu x %lu: %lu, %lu", i ? "; " : "",
				(unsigned long)port_target_counts.swizzled_shapes[i].width,
				(unsigned long)port_target_counts.swizzled_shapes[i].height,
				port_target_counts.swizzled_shapes[i].draws, port_target_counts.swizzled_shapes[i].clears);
		fprintf(file, "%s\n", port_target_counts.swizzled_shapes[0].width ? "" : "none");
	}
	fprintf(file, "draws of lines, of points (each line or point two triangles)\t%lu, %lu\n",
		port_target_counts.line_draws, port_target_counts.point_draws);
	fprintf(file, "triangles\t%lu\n", port_target_counts.triangles);
	fprintf(file, "pixels drawn in memory\t%lu\n", port_target_counts.pixels);
	{
		unsigned long read, passed;
		port_push_counts(&read, &passed);
		fprintf(file, "push words the game wrote, read\t%lu\n", read);
		fprintf(file, "of them passed over (methods not run yet)\t%lu\n", passed);
	}
	{
		unsigned long drawn, vertices, undrawn;
		port_stream_counts(&drawn, &vertices, &undrawn);
		fprintf(file, "draws from vertex streams\t%lu\n", drawn);
		fprintf(file, "vertices read from the streams\t%lu\n", vertices);
		fprintf(file, "stream draws not drawn (no table, a buffer the device cannot read, an attribute type not "
			"known)\t%lu\n", undrawn);
	}
	/* the pixel stage (graphics_pixel.c) */
	fprintf(file, "pixels through a pixel program\t%lu\n", port_pixel_counts.shaded);
	fprintf(file, "pixels blended\t%lu\n", port_pixel_counts.blended);
	fprintf(file, "pixels the alpha test kept out\t%lu\n", port_pixel_counts.alpha_tested_out);
	fprintf(file, "triangles the cull mode dropped\t%lu\n", port_pixel_counts.culled);
	fprintf(file, "draws with a texture of a format not read yet\t%lu\n", port_pixel_counts.formats_unknown);
	fprintf(file, "draws with a volume texture where a cube map is read (its first slice read as every face)\t%lu\n",
		port_pixel_counts.volume_as_cube);
	fprintf(file, "draws with a cube map where a flat texture is read (its first face read)\t%lu\n",
		port_pixel_counts.cube_faces_flat);
	fprintf(file, "draws with a flat texture where a cube map is read (read as every face)\t%lu\n",
		port_pixel_counts.flat_as_cube);
	fprintf(file, "draws with a volume where a flat texture is read (its first slice read), with a flat texture where "
		"a volume is read (read as one slice)\t%lu, %lu\n", port_pixel_counts.volume_as_flat,
		port_pixel_counts.flat_as_volume);
	fprintf(file, "draws with a stage in a texture mode not run yet\t%lu\n", port_pixel_counts.texture_modes_unknown);
	/* round 344: which modes and formats those were (number: draws) */
	port_frame_unread(file, "of them, by the stage's texture mode (mode: draws)", port_pixel_unread.modes, 32);
	port_frame_unread(file, "draws with a texture of a format not read yet, by its format code (code: draws)",
		port_pixel_unread.formats, 256);
	fprintf(file, "draws the drawing backend handed to the pixel stage\t%lu\n",
		port_pixel_counts.software_for_backend);
	fprintf(file, "pixels the depth test kept out\t%lu\n", port_pixel_counts.depth_tested_out);
	fprintf(file, "pixels outside the depth clip planes\t%lu\n", port_pixel_counts.depth_clipped);
	fprintf(file, "triangles the near plane cut (the depth test on w)\t%lu\n", port_pixel_counts.near_cut);
	fprintf(file, "triangles cut at the depth range (the depth test on z, the depth clip's bit 0)\t%lu\n",
		port_pixel_counts.depth_range_cut);
	fprintf(file, "triangles cut at the guard lines (a corner far outside the window)\t%lu\n",
		port_pixel_counts.guard_cut);
	fprintf(file, "triangles with no depth test cut at the eye's plane (a corner at or behind the eye), and left out "
		"with a corner of no finite place\t%lu, %lu\n", port_pixel_counts.eye_cut, port_pixel_counts.eye_placeless);
	fprintf(file, "triangles with a corner at or behind the eye on z without the cut at the depth range (drawn as "
		"they are)\t%lu\n", port_pixel_counts.behind_eye_z);
	fprintf(file, "draws with the stencil test on\t%lu\n", port_pixel_counts.stencil_draws);
	fprintf(file, "pixels the stencil test kept out\t%lu\n", port_pixel_counts.stencil_tested_out);
	fprintf(file, "triangles weighed through 1/w (colours and texture coordinates)\t%lu\n",
		port_pixel_counts.perspective);
	fprintf(file, "pixels read from a cube map\t%lu\n", port_pixel_counts.cube_lookups);
	fprintf(file, "pixels read through a dot-product texture mode\t%lu\n", port_pixel_counts.dot_lookups);
	fprintf(file, "pixels read from a volume\t%lu\n", port_pixel_counts.volume_lookups);
	fprintf(file, "draws that read a depth texture through the shadow compare, pixels so read\t%lu, %lu\n",
		port_pixel_counts.shadow_draws, port_pixel_counts.shadow_lookups);
	fprintf(file, "of the two, read under the minifying filter (past level 0), in memory\t%lu (%lu)\n",
		port_pixel_counts.lookups_minified, port_pixel_counts.lookups_past_level0);
	fprintf(file, "draws with fog on whose pixel program reads the fog register (the vertex program's fog factor)\t%lu\n",
		port_pixel_counts.fog_reads);
	fprintf(file, "vertices whose program wrote no fog output (the factor read as 1)\t%lu\n",
		port_pixel_counts.fog_unwritten);
	fprintf(file, "triangles that read a texture past level 0 (its mip levels)\t%lu\n",
		port_pixel_counts.past_level0);
	fprintf(file, "triangles with the level of detail worked out at each pixel (weighed through 1/w, in memory)\t%lu\n",
		port_pixel_counts.lod_per_pixel);
	fprintf(file, "pixels read from two levels weighed (the linear mip filter, in memory)\t%lu\n",
		port_pixel_counts.mip_weighed);
	fprintf(file, "draws with a level bias that is no number within 16 levels (read as 0)\t%lu\n",
		port_pixel_counts.lod_biases_unknown);
	{
		unsigned long shared;
		unsigned threads;
		port_raster_thread_counts(&shared, &threads);
		fprintf(file, "draws shared between the drawing threads (threads)\t%lu (%u)\n", shared, threads);
	}
	{
		unsigned long shaders[3];
		port_vulkan_shader_counts(shaders);
		fprintf(file, "pixel stage shapes the drawing backend's host device took as shaders (refused, past its room)"
			"\t%lu (%lu, %lu)\n", shaders[0], shaders[1], shaders[2]);
		fprintf(file, "of them, shapes that weigh a pixel's colours and coordinates in the software path's steps"
			"\t%lu\n", port_vulkan_weighing_shapes());
		fprintf(file, "of them, shapes that blend a pixel with the target's in the software path's steps"
			"\t%lu\n", port_vulkan_blending_shapes());
	}
	{
		unsigned long c[PORT_VULKAN_PIXEL_COUNTS];
		port_vulkan_pixel_counts(c);
		fprintf(file, "draws through the drawing backend's pixel stage\t%lu\n", c[0]);
		fprintf(file, "of them, drawn in the depth buffer's pass alone (no colour written)\t%lu\n", c[30]);
		fprintf(file, "of them left to the software path: shader refused, texture, border colour, depth buffer, "
			"other\t%lu, %lu, %lu, %lu, %lu\n", c[1], c[2], c[3], c[4], c[5]);
		fprintf(file, "the backend's texture images made, texture uploads, samplers\t%lu, %lu, %lu\n", c[6], c[7], c[8]);
		fprintf(file, "the backend's pixel stage pipelines made (refused)\t%lu (%lu)\n", c[9], c[10]);
		fprintf(file, "checked pixels apart from the memory by one step at most, two to four, more\t%lu, %lu, %lu\n",
			c[11], c[12], c[13]);
		fprintf(file, "of the checked pixels one step apart and two to four, where the software path blended the "
			"pixel with the target's\t%lu, %lu\n", c[28], c[29]);
		fprintf(file, "frames one step apart at most in more than a few pixels (filtered and weighed colours)\t%lu\n",
			c[14]);
		fprintf(file, "depth buffers one depth step apart at most, the stencils the same (the depth from 1/w)\t%lu\n",
			c[15]);
		fprintf(file, "depths more than a step apart: where the alpha test was within a step of its reference, at the "
			"near plane's test, at the far plane, at a depth test a step apart, where the alpha test was within four "
			"steps, none of these\t%lu, %lu, %lu, %lu, %lu, %lu\n", c[17], c[18], c[19], c[20], c[21], c[22]);
		fprintf(file, "pixels of the checked depth buffers the software path decided on such a close call, in the same "
			"order\t%lu, %lu, %lu, %lu, %lu\n", c[23], c[24], c[25], c[26], c[27]);
		fprintf(file, "render targets the backend's pixel stage read as textures from their own images\t%lu\n", c[16]);
	}
	{
		/* the visibility tests (graphics_visibility.c) */
		unsigned long v[PORT_VISIBILITY_COUNTS];
		port_visibility_counts(v);
		fprintf(file, "visibility tests ended, results read, ended with no clear before\t%lu, %lu, %lu\n", v[0], v[1],
			v[7]);
		fprintf(file, "visibility results whose backend and software counts differed (the check), the largest "
			"difference\t%lu, %lu\n", v[2], v[3]);
		fprintf(file, "the backend's pixel count queries made, read, lost (precise)\t%lu, %lu, %lu (%s)\n", v[4], v[5],
			v[6], port_vulkan_queries_precise() ? "yes" : "no");
	}
	{
		/* round 349: where the frames' time went (graphics_time.c); these
		   lines all start with "time:" (they differ from run to run) */
		struct port_time_totals t;
		int part, any = 0;
		port_time_totals_get(&t);
		fprintf(file, "time: frames ended, their seconds, the mean and the slowest frame in milliseconds\t%lu, %.3f, "
			"%.3f, %.3f\n", t.frames, (double)t.frame_ns * 1e-9,
			t.frames ? (double)t.frame_ns * 1e-6 / (double)t.frames : 0.0, (double)t.slowest_ns * 1e-6);
		fprintf(file, "time: the drawing thread's seconds by part (game: the game's own code)\t");
		for (part = 0; part < PORT_TIME_PARTS; part++)
			fprintf(file, "%s%s %.3f", part ? ", " : "", port_time_part_name(part), (double)t.ns[part] * 1e-9);
		fprintf(file, "\n");
		fprintf(file, "time: the waits for the host device by the part that asked (part waits seconds)\t");
		for (part = 0; part < PORT_TIME_PARTS; part++)
			if (t.waits[part])
				fprintf(file, "%s%s %lu %.3f", any++ ? ", " : "", port_time_part_name(part), t.waits[part],
					(double)t.wait_ns[part] * 1e-9);
		fprintf(file, "%s\n", any ? "" : "none");
		fprintf(file, "time: parts entered on a thread not measured\t%lu\n", t.other_threads);
	}
	if (fclose(file) != 0 || rename(temporary, name) != 0)
		remove(temporary);
}

static void port_frame_file(struct port_target const *target)
{
	static int asked = -1;
	static char const *path;
	static unsigned long number;
	static struct timespec written;
	static int any;
	struct timespec now;
	unsigned char *pixels;
	size_t bytes = (size_t)target->width * target->height * 4;
	if (asked < 0)
	{
		char const *value = getenv("HALO2_PORT_FRAME_NUMBER");
		path = getenv("HALO2_PORT_FRAME_FILE");
		asked = path && *path;
		number = value ? strtoul(value, NULL, 10) : 0;
	}
	if (!asked)
		return;
	/* this frame's number: the frames presented before it, and itself */
	if (number)
	{
		if (port_graphics.swaps + 1 != number)
			return;
	}
	else
	{
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (any && (now.tv_sec - written.tv_sec) * 1000000000LL + (now.tv_nsec - written.tv_nsec) < 1000000000LL)
			return;
		written = now;
	}
	pixels = malloc(bytes);
	if (!pixels)
		return;
	if (port_backend_read_back_buffer(pixels, (unsigned)bytes) == bytes &&
		port_frame_write(path, pixels, target->width, target->height))
	{
		any = 1;
		port_target_counts.frames_written++;
		port_frame_notes(path, target);
	}
	else
		port_graphics_note("graphics: the frame file could not be written");
	free(pixels);
}

/* round 350: the frame the window was handed, written to a file
   (HALO2_PORT_WINDOW_FRAME_FILE, the frame numbered HALO2_PORT_FRAME_NUMBER
   alone), so a test can compare it with the frame file's frame */
static void port_window_frame_file(unsigned char const *pixels, DWORD width, DWORD height, DWORD pitch,
	unsigned long number)
{
	static int asked = -1;
	static char const *path;
	static unsigned long wanted;
	unsigned char *rows;
	DWORD row;
	if (asked < 0)
	{
		char const *value = getenv("HALO2_PORT_FRAME_NUMBER");
		path = getenv("HALO2_PORT_WINDOW_FRAME_FILE");
		wanted = value ? strtoul(value, NULL, 10) : 0;
		asked = path && *path && wanted;
	}
	if (!asked || number != wanted)
		return;
	rows = malloc((size_t)width * height * 4);
	if (!rows)
		return;
	for (row = 0; row < height; row++)
		memcpy(rows + (size_t)row * width * 4, pixels + (size_t)row * pitch, (size_t)width * 4);
	if (!port_frame_write(path, rows, width, height))
		port_graphics_note("graphics: the window's frame file could not be written");
	free(rows);
}

/* round 350: whether this present's commands carry a copy of the back
   buffer's image for the window (port_vulkan_present) */
static int port_window_copied;

/* round 350: the window (port/window), handed the frame as the frame file
   has it, once per presented frame on the presenting thread (Swap's
   thread), before the flip. The window is off unless HALO2_PORT_WINDOW
   is 1; port_window_wanted() is then 0 and nothing else is done here (no
   copy, no read-back, no library loaded). The headless path hands over
   the back buffer's memory as it is (its rows pitch bytes apart). On the
   Vulkan backend the present's own commands copied the image into a
   buffer of host memory (port_vulkan_present), and the window gets the
   frame before this one if it has not had it yet (its commands waited
   for if need be), else this one when its commands were waited for at
   the present (with the check, or a copy back the present needed); so
   every presented frame reaches the window in order, a frame behind
   while presents go without a wait, and the present does not wait for
   the host device for it. Where there was no
   copy (no image yet: nothing the backend drew), the frame is read back
   as the frame file does. The window shows only the device's two linear
   32-bit colour formats (the back buffer's) and never fails the
   caller. */
static void port_window_frame(struct port_target const *target)
{
	static unsigned char *pixels;
	static size_t room;
	static unsigned long shown;
	unsigned long number = port_graphics.swaps + 1;
	size_t bytes = (size_t)target->width * target->height * 4;
	if (!port_window_wanted())
		return;
	if (!port_vulkan_on())
	{
		if (port_window_present(target->bits, target->width, target->height, target->pitch, target->format))
			port_window_frame_file(target->bits, target->width, target->height, target->pitch, number);
		shown = number;
		return;
	}
	if (port_window_copied)
	{
		unsigned char const *copy;
		DWORD width, height, format;
		unsigned long frame;
		if (port_vulkan_window_frame(number, shown, &copy, &width, &height, &format, &frame))
		{
			if (port_window_present(copy, width, height, width * 4, format))
				port_window_frame_file(copy, width, height, width * 4, frame);
			shown = frame;
		}
		return;
	}
	if (bytes > room)
	{
		unsigned char *more = realloc(pixels, bytes);
		if (!more)
			return;
		pixels = more;
		room = bytes;
	}
	if (port_backend_read_back_buffer(pixels, (unsigned)room) == bytes)
	{
		if (port_window_present(pixels, target->width, target->height, target->width * 4, target->format))
			port_window_frame_file(pixels, target->width, target->height, target->width * 4, number);
		shown = number;
	}
}

static void port_target_present_timed(void);

/* round 349: the present's time; the check's and the frame file's are
   parts of their own (round 350: the window's frame is in the frame
   file's part, the frame going out) */
void port_target_present(void)
{
	port_time_enter(PORT_TIME_PRESENT);
	port_target_present_timed();
	port_time_leave();
}

static void port_target_present_timed(void)
{
	struct port_target target;
	if (!port_back_buffer_target(&target))
		return;
	/* the frame is the back buffer as the game left it: what the game
	   wrote into the memory since the backend last worked on its image
	   goes to the image now */
	if (port_vulkan_on())
	{
		struct port_target depth;
		/* round 350: with the window on, a copy of the image for it goes
		   with the frame's commands (port_window_frame below) */
		port_vulkan_present(&target, port_window_wanted(), port_graphics.swaps + 1, &port_window_copied);
		/* with the check, the depth and stencil image is compared with
		   the memory at every frame as well */
		if (port_vulkan_checking() && port_depth_buffer_target(&depth))
			port_vulkan_settle(&depth);
		/* round 348: and the images of swizzled targets */
		if (port_vulkan_checking())
		{
			port_time_enter(PORT_TIME_CHECK);
			port_vulkan_check_swizzled();
			port_time_leave();
		}
	}
	port_time_enter(PORT_TIME_FILE);
	port_frame_file(&target);
	port_window_frame(&target);
	port_time_leave();
}
