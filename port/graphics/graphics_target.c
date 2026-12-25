/* port/graphics/graphics_target.c: the device's colour targets and its depth and stencil buffer: which surfaces of the
   game's it can work on, where their pixels are, and the clear. The headless device clears in the target's own memory.
   The drawing backend (graphics_vulkan.c) clears on an image of its own, and this file keeps that image and the memory
   in step: the image's pixels come to the memory before the game reads or writes it, and the memory's go to the image
   before the backend works on it again. With HALO2_PORT_GRAPHICS_CHECK the clear is done both ways.

   What the game's code shows:
   - The clear covers the viewport: render_target_clear calls render_target_clear_full_screen
     first when the picture is letterboxed (g_frame_storage.scaled), which sets the
     viewport to the whole 640 x 480, clears, and sets the saved viewport
     back before the caller's own clear. Every caller passes no rectangles
     (count 0, a null pointer).
   - The flag word: render_target_clear builds it from the game's own flags:
     its bit 0 gives 0xf0 (the colour), its bits 1 to 4 give 0x10, 0x20,
     0x40 and 0x80 (one colour channel each), its bits 5 and 6 give 1 and
     2 (depth and stencil, cleared to the depth and stencil arguments).
     The word is the graphics unit's clear word; the public register
     descriptions of that unit give the channels as red 0x10, green 0x20,
     blue 0x40 and alpha 0x80.
   - The colour is a 32-bit word with alpha in the top byte, then red,
     green and blue (the game clears a normal map's target to 0x8080ff,
     the flat normal: x and y a half, z one), and a 32-bit frame buffer
     pixel is the same word (screen_overlay_draw writes one word a pixel,
     back_buffer_swap copies frame buffer rows into 32-bit bitmaps).
   - The back buffer is linear, 32 bits a pixel, and the game makes its
     own headers over the frame buffers' memory (frame_buffers_create: the back
     buffer's words over the depth buffer's data as a colour target), so a
     target is known by where its data is, not by its header.
   - The depth and stencil buffer is format 0x2a (render_device_create_basic, and
     render_device_configure unless g_runtime_device_configuration.flags asks for 0x2b), 32 bits a pixel
     (back_buffer_swap reads it at 4 bytes a pixel); the clear's depth is a
     float from 0 to 1 (every caller passes 1.0, render_target_clear passes its
     caller's) and its stencil a byte (render_target_clear's argument). The
     public register descriptions of the graphics unit give a 24-bit
     depth above an 8-bit stencil in each word of such a buffer, the depth
     as a fraction of the largest 24-bit number; the device keeps that
     word. The floating-point depth (0x2b) is counted, not cleared. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_target_internal.h"
#include "graphics_vulkan.h"
#include "graphics_frames.h"
#include "graphics_time.h"

struct port_target_counts port_target_counts;

/* ---- targets ---- */

/* the linear 32-bit colour formats: 0x12 and 0x1e, the linear twins of
   the game's bitmap formats 11 and 10 in g_texture_hardware_format_table (render_device_create_basic asks
   for the back buffer in 6, whose twin is 0x12; frame_buffers_create's views of
   the frame buffers carry 0x12; back_buffer_swap reads frame buffer rows
   into bitmaps of formats 10 and 11) */
static int port_target_format(DWORD format)
{
	return format == 0x12 || format == 0x1e;
}

/* where a colour target's pixels may be: in the device's video memory
   (the frame buffers and what the game creates through the device), or in
   the game's own physical memory, 0x61000 up to the device's window
   (physical_memory_reserve_game_range), where the game puts its own render targets:
   render_target_create_permanent takes them from the top of its physical allocator and
   render_target_create makes linear headers over them (render_targets_initialize: one of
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
	/* 0x2a, and the game's own depth surface, 0x2e (the
	   shadow map, entry 9: PORT_SHADOW_FORMAT), whose word is the same */
	format = (surface->Format >> 8) & 0xff;
	if ((format != PORT_DEPTH_FORMAT && format != PORT_SHADOW_FORMAT) || !port_container_level(surface, 0, 0, &level))
		return 0;
	/* where a colour target may be: the game's own depth surface, entry 9, lies in its physical memory, below
	   the device's window, as its colour targets do */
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

/* a swizzled 32-bit colour target. The game makes swizzled render textures in two
   places. small_render_targets_create makes two 64 x 64 textures (texture_create_2d
   with bitmap format 11, one level), whose level 0 surfaces are
   surface_select_with_viewport's targets 16, 29 and 17; and render_targets_initialize
   makes render entries 13, 21 and 22 swizzled (entry 13: render_target_create(13, 2,
   256, 256, false, false, 3, ...), 256 x 256 with three levels, each level with a
   header of its own: Common 0x50001, the level's data, no size word,
   texture_pack_format's format word with the level's shape;
   surface_select_with_viewport's case 13 binds one of its levels as the colour target
   with no depth buffer, render_target_get_level_surface(13, element)). Such a target
   is 0x06 or 0x07 (the swizzled twins of 0x12 and 0x1e, port_format_linear_of), one
   flat level whose shape the format word gives, where a colour target may be. The
   drawing backend draws and clears it as any other target, on an image of its own in
   rows whose pixels go to and from the memory in the swizzled order
   (graphics_vulkan.c), and reads that image itself when a later draw reads the level
   as a texture. The software path (the headless device, a draw the backend does not
   take, the check's twin) works on a copy in rows (port_swizzled_open), and the copy
   goes back to the memory in the swizzled order (port_swizzled_close); the game reads
   the memory as a texture, as it reads any swizzled texture. */
int port_swizzled_describe(struct D3DPixelContainer const *surface, struct port_target *out)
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
   on), and back to the memory in bitmap_get_swizzled_offsets's order. With
   the software path alone both copies go into the software path's queue, in
   the draws' order (port_raster_swizzled_open and _close, graphics_raster.h), and
   the rows are then the queue's; the device's thread waits for nothing. The
   device's own copies below, each after a wait for every queued draw, stay
   for the backend (which brings its newer pixels to the memory first) and
   for whatever the queue does not take: a visibility test counting, the
   queue off, a ninth size. */
static BYTE *port_swizzled_rows;
static size_t port_swizzled_room;

/* HALO2_PORT_SWIZZLED_QUEUE: unset or 1, the two copies in the queue; 0, the device's
   own after a wait each; check, in the queue, and after each the device waits for every
   queued draw and compares the copy with what its own would be: the rows with the
   memory's words after the copy in, the memory's words with the rows after the copy back
   (compared and different counted for the notes); open, the copy into rows in the queue
   and the copy back the device's own after a wait, from the queue's rows: the way the
   device takes when the queue does not take a copy back, which a test asks for with
   this */
static int port_swizzled_queue_mode = -1;

static int port_swizzled_queue(void)
{
	if (port_swizzled_queue_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_SWIZZLED_QUEUE");
		port_swizzled_queue_mode = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 :
			v && !strcmp(v, "open") ? 3 : 1;
	}
	return port_swizzled_queue_mode;
}

/* the check: every queued draw drawn, then each pixel of the rows against
   the memory's word at its swizzled place */
static void port_swizzled_compare(struct port_target const *swizzled, BYTE const *rows)
{
	DWORD const *memory = (DWORD const *)swizzled->bits, *linear = (DWORD const *)rows;
	DWORD x, y;
	int different = 0;
	port_raster_wait(PORT_STEP_CHECK);
	for (y = 0; y < swizzled->height && !different; y++)
		for (x = 0; x < swizzled->width; x++)
			if (linear[(size_t)y * swizzled->width + x] != memory[port_swizzle(x, y, swizzled->width, swizzled->height)])
			{
				different = 1;
				break;
			}
	port_target_counts.swizzled_queue_checked++;
	if (different && !port_target_counts.swizzled_queue_different++)
		port_graphics_note("graphics: a swizzled target's copy made in the queue differs from the device's own");
}

static struct port_step_counts port_step_counts;

/* every draw the software path has queued drawn before the device reads or writes memory a queued draw may still
   write (graphics_queue.c's port_raster_finish); STEP: the device's step that asks, for the notes */
void port_raster_wait(int step)
{
	uint64_t began = step == PORT_STEP_BACKEND ? 0 : port_time_clock(), took;
	port_target_counts.raster_waits++;
	port_step_counts.waits[step]++;
	port_stop_begin();
	port_raster_finish();
	port_stop_end();
	if (!began)
		return;
	took = port_time_clock() - began;
	port_step_counts.ns[step] += took;
	if (took >= 20000)
		port_step_counts.longer[step]++;
}

void port_raster_wait_counts(struct port_step_counts *out)
{
	*out = port_step_counts;
}

/* the memory's epoch (graphics_target.h); it starts at 1, so a
   texture entry's 0 is never current */
unsigned long port_memory_epoch = 1;

void port_memory_changes(void)
{
	/* (0 says "none" in a texture's entry: not when the count comes round) */
	if (!++port_memory_epoch)
		port_memory_epoch = 1;
}

/* the epoch moved for some memory alone (graphics_target.h): only the
   Vulkan backend keeps copies the epoch stands for */
unsigned port_memory_changes_of(void const *bits, size_t bytes)
{
	return port_vulkan_on() ? port_vulkan_memory_marked(bits, bytes) : 0;
}

int port_swizzled_open(struct port_target const *swizzled, struct port_target *rows)
{
	size_t bytes = (size_t)swizzled->width * swizzled->height * 4;
	DWORD x, y;
	DWORD const *memory = (DWORD const *)swizzled->bits;
	DWORD *linear;
	/* the copy into rows queued */
	if (!port_vulkan_on() && port_swizzled_queue() && port_raster_swizzled_open(swizzled, rows))
	{
		port_target_counts.swizzled_queued++;
		if (port_swizzled_queue_mode == 2)
			port_swizzled_compare(swizzled, rows->bits);
		return 1;
	}
	/* a draw still queued on the copy in rows (one copy for
	   every swizzled target) is drawn and given back first */
	port_raster_wait(PORT_STEP_SWIZZLED);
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
		port_vulkan_memory_range(swizzled->physical, swizzled->width * swizzled->height * 4, PORT_DOWNLOAD_SWIZZLED, 1);
	linear = (DWORD *)port_swizzled_rows;
	for (y = 0; y < swizzled->height; y++)
		for (x = 0; x < swizzled->width; x++)
			linear[(size_t)y * swizzled->width + x] = memory[port_swizzle(x, y, swizzled->width, swizzled->height)];
	*rows = *swizzled;
	rows->bits = port_swizzled_rows;
	return 1;
}

/* ROWS: what port_swizzled_open gave (the device's copy, or the queue's) */
void port_swizzled_close(struct port_target const *swizzled, struct port_target const *rows)
{
	DWORD x, y;
	DWORD *memory = (DWORD *)swizzled->bits;
	DWORD const *linear = (DWORD const *)rows->bits;
	/* rows that are the queue's go back in its order too, after the draws queued on them; the memory
	   changes then. Where the queue does not take the copy back, the wait below leaves every draw on those
	   rows drawn and the device copies them itself */
	if (rows->bits != port_swizzled_rows && port_swizzled_queue_mode != 3 &&
		port_raster_swizzled_close(swizzled, rows))
	{
		if (port_swizzled_queue_mode == 2)
			port_swizzled_compare(swizzled, rows->bits);
		port_memory_changes();
		return;
	}
	/* the draws on the copy drawn before it goes back */
	port_raster_wait(PORT_STEP_SWIZZLED);
	for (y = 0; y < swizzled->height; y++)
		for (x = 0; x < swizzled->width; x++)
			memory[port_swizzle(x, y, swizzled->width, swizzled->height)] = linear[(size_t)y * swizzled->width + x];
	/* the memory changed (graphics_target.h) */
	port_memory_changes();
}

void port_swizzled_count(struct port_target const *swizzled, int clear)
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

/* the swizzled targets' counts, for the tests (graphics_test_calls.h) */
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

void port_queued_copy_counts(unsigned long counts[4])
{
	counts[0] = port_target_counts.swizzled_queued;
	counts[1] = port_target_counts.frames_queued;
	counts[2] = port_target_counts.swizzled_queue_checked;
	counts[3] = port_target_counts.swizzled_queue_different;
}

/* for the tests: whether the device takes a surface's header as a depth target (1) and as a colour target (2); the
   memory is not touched */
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

/* ---- a frame left out (graphics_frames.c) ----

   Whether the draw or the clear the game asks for now, in a frame that is
   not drawn, is passed over: the frame's own targets (the back buffer,
   the depth buffer, the scene's and the blooms' targets) are drawn anew
   in every frame that is drawn, so what a frame left out would have put
   there is never read. A swizzled target is drawn all the same: its
   pixels are a texture the game keeps.

   And so is a colour target that neither of the last two
   drawn frames drew into (two, as some change places from frame to
   frame). The game makes some pictures in one frame alone and reads them
   in later ones: at a cut between two scenes it keeps the old one's last
   picture and fades it into the new one. Passed over, the first frame
   drawn after the cut read memory nothing was ever drawn into, a band of
   noise at the top of the screen.

   But not in frame after frame. A target the game asks for in
   every frame is one it draws anew before it reads it, and what frames
   left out put there costs the host device as much as a drawn frame's
   own: on the fourth level, with water in view, the sky's mirror in it
   and its copy (512 x 256, 11 draws a frame), with enemies near, the
   motion sensor's 64 x 64 (up to 34), all swizzled; and at a level's
   start the new scene's own (31). So a
   target in rows is made by the first alone of the frames that ask for it
   in a row, and a swizzled one, a texture that may be kept, by the first
   PORT_LATE_ROW of them; both again when neither of the two frames before
   asked. A picture asked for longer than that and read after the game
   stopped making it is the last drawn frame's, at most an interval old.
   The runs show one: target 18, a copy of the scene's picture
   (saved_screen_fade_draw), which a frame left out does not draw anyway. */
#define PORT_LATE_ROW 32
#define PORT_LATE_TARGETS 64
static struct port_late_target
{
	DWORD low, bytes;       /* its memory */
	unsigned long drawn;    /* the last drawn frame that drew into it, by the count of drawn frames; 0 none */
	int swizzled;
	unsigned long asked;    /* the last frame that asked for it, drawn or left out, by its present; 0 none */
	unsigned row;           /* the frames in a row that asked for it before that one */
	int made;               /* whether that frame makes it if it is left out */
} port_late_targets[PORT_LATE_TARGETS];
static unsigned port_late_count;

/* the target's place in the list; a new one takes the place of the one
   asked for longest ago when the list is full */
static struct port_late_target *port_late_target_of(struct port_target const *target)
{
	DWORD const bytes = target->pitch * target->height;
	unsigned i, oldest = 0;
	for (i = 0; i < port_late_count; i++)
	{
		if (port_late_targets[i].low == target->physical && port_late_targets[i].bytes == bytes &&
			port_late_targets[i].swizzled == target->swizzled)
			return &port_late_targets[i];
		if (port_late_targets[i].asked < port_late_targets[oldest].asked)
			oldest = i;
	}
	i = port_late_count < PORT_LATE_TARGETS ? port_late_count++ : oldest;
	memset(&port_late_targets[i], 0, sizeof(port_late_targets[i]));
	port_late_targets[i].low = target->physical;
	port_late_targets[i].bytes = bytes;
	port_late_targets[i].swizzled = target->swizzled;
	return &port_late_targets[i];
}

/* the frame the game is in asks for the target (DRAWN frames
   were drawn so far): 1 when it makes it should it be left out. In rows:
   neither of the last two drawn frames drew into it, and neither of the
   two frames before this one asked for it. Swizzled: fewer than
   PORT_LATE_ROW frames in a row did. The answer holds for the whole frame,
   whose later draws add to the first */
static int port_late_target_asked(struct port_target const *target, unsigned long drawn)
{
	struct port_late_target *late = port_late_target_of(target);
	unsigned long const now = port_graphics.swaps + 1;
	if (late->asked != now)
	{
		late->row = late->asked && now - late->asked <= 2 ? late->row + 1 : 0;
		late->made = late->swizzled ? late->row < PORT_LATE_ROW :
			(!late->drawn || drawn - late->drawn > 1) && !late->row;
		late->asked = now;
	}
	if (!port_frame_left_out)
		late->drawn = drawn;
	return late->made;
}

/* the back or the front buffer's memory: a drawn frame begins with it
   whatever was there (graphics_frames.c) */
static int port_target_is_the_frame(struct port_target const *target)
{
	struct port_resource const *back = port_graphics.back_buffer, *front = port_graphics.front_buffer;
	return (back && back->header.surface.Data == target->physical) ||
		(front && front->header.surface.Data == target->physical);
}

int port_target_passed(int clear)
{
	struct D3DPixelContainer const *surface = (struct D3DPixelContainer const *)port_graphics.render_target;
	struct port_target target;
	struct port_frames_counts frames;
	int kept;
	port_frames_counts_of(&frames);
	kept = (port_swizzled_describe(surface, &target) ||
		(port_target_describe(surface, &target) && !port_target_is_the_frame(&target))) &&
		port_late_target_asked(&target, frames.drawn);
	if (!port_frame_left_out)
		return 0;
	port_frames_passed(kept ? 2 : clear != 0);
	return !kept;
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
	/* the clear taken in the queue's order, after the
	   draws queued before it and before those queued after (each band of
	   rows sets its own rows): nothing to wait for and nothing to set
	   here */
	if (port_raster_clear(target, x, y, width, height, mask, color))
	{
		port_memory_changes();
		return;
	}
	/* the clear comes after the draws queued before it */
	port_raster_wait(PORT_STEP_CLEAR);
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
	/* the memory changed (graphics_target.h) */
	port_memory_changes();
}

void port_viewport_rectangle(struct port_target const *target, DWORD *x0, DWORD *y0, DWORD *x1, DWORD *y1)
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

/* the colour part on a swizzled target; 0 with no memory for its copy in rows. The backend clears its own image of the
   target where the clear writes the whole word, as for any target. The copy in rows is for the check's twin, for a
   clear of some channels and for the software path */
static int port_swizzled_clear(struct port_target const *target, DWORD mask, D3DCOLOR color)
{
	struct port_target rows;
	DWORD x0, y0, x1, y1;
	int done = 0;
	port_viewport_rectangle(target, &x0, &y0, &x1, &y1);
	if (mask == 0xffffffffu && port_vulkan_on())
		done = port_vulkan_clear(target, x0, y0, x1 - x0, y1 - y0, color);
	if (done)
	{
		port_target_counts.backend_clears++;
		port_target_counts.swizzled_backend_clears++;
	}
	if (done != 1)
	{
		/* (this brings the backend's newer pixels to the memory first) */
		if (!port_swizzled_open(target, &rows))
			return 0;
		port_software_clear(&rows, x0, y0, x1 - x0, y1 - y0, mask, color);
		port_swizzled_close(target, &rows);
		port_target_counts.software_clears++;
	}
	port_target_counts.swizzled_clears++;
	port_swizzled_count(target, 1);
	return 1;
}

/* the colour part by the drawing backend on its image: whole words by its clear, some channels by a draw that writes
   them alone. 1 when nothing is left to do in the memory; 0 where the memory is cleared too: for the check, or as the
   backend is off or did not take it */
static int port_backend_clear(struct port_target const *target, DWORD const at[4], DWORD mask, D3DCOLOR color)
{
	DWORD const width = at[2] - at[0], height = at[3] - at[1];
	int const whole = mask == 0xffffffffu;
	int done;
	if (!port_vulkan_on())
		return 0;
	done = whole ? port_vulkan_clear(target, at[0], at[1], width, height, color) :
		port_vulkan_clear_some(target, at[0], at[1], width, height, mask, color);
	if (done)
		port_target_counts.backend_clears++;
	else if (!whole)
	{
		/* some channels, cleared in the memory: the image's pixels come there first, and go back afterwards */
		port_vulkan_clear_kind(target->physical, mask);
		port_vulkan_memory_range(target->physical, target->pitch * target->height, PORT_DOWNLOAD_CLEAR, 1);
	}
	return done == 1;
}

void port_target_clear(DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	struct D3DPixelContainer const *const surface = (struct D3DPixelContainer const *)port_graphics.render_target;
	DWORD const mask = port_clear_mask(flags);
	struct port_target target;
	DWORD at[4];      /* the rectangle: left, top, right, bottom */
	/* a clear of a frame left out is passed over */
	if (port_frames_fewer && port_target_passed(1))
		return;
	port_depth_clear(flags, z, stencil);
	if (!mask || !port_target_describe(surface, &target))
	{
		/* no colour asked (depth and stencil alone), or a target the device cannot work on (a 16-bit render texture)
		   is counted */
		if (!mask || !port_swizzled_describe(surface, &target) || !port_swizzled_clear(&target, mask, color))
			port_target_counts.uncleared++;
		return;
	}
	port_viewport_rectangle(&target, &at[0], &at[1], &at[2], &at[3]);
	if (port_backend_clear(&target, at, mask, color))
		return;
	port_software_clear(&target, at[0], at[1], at[2] - at[0], at[3] - at[1], mask, color);
	port_target_counts.software_clears++;
}

/* ---- the game's own reads and writes ---- */

void port_target_memory_access(struct D3DPixelContainer const *container, int why)
{
	if (container && container->Data && port_vulkan_on())
	{
		/* the whole container, as another
		   target's image may lie over a later face, level or row of it */
		DWORD bytes = port_container_bytes(container);
		if (bytes)
			port_vulkan_memory_range(container->Data, bytes, why, 1);
		else
			port_vulkan_memory_access(container->Data, why);
	}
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

/* ---- the counts, for the tests ---- */

void port_backend_depth_counts(unsigned long counts[5])
{
	/* the counts with every queued draw in them (as above) */
	port_raster_wait(PORT_STEP_CHECK);
	counts[0] = port_target_counts.depth_software_clears;
	counts[1] = port_target_counts.depth_backend_clears;
	counts[2] = port_target_counts.depth_uncleared;
	counts[3] = port_target_counts.depth_checked;
	counts[4] = port_target_counts.depth_different;
}

void port_backend_draw_counts(unsigned long counts[10])
{
	/* the counts with every queued draw in them (as above) */
	port_raster_wait(PORT_STEP_CHECK);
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
	/* the counts with every queued draw in them (as above) */
	port_raster_wait(PORT_STEP_CHECK);
	counts[6] = port_target_counts.frames_checked;
	counts[7] = port_target_counts.frames_different;
	counts[0] = port_target_counts.software_clears;
	counts[1] = port_target_counts.backend_clears;
	counts[2] = port_target_counts.uncleared;
	counts[3] = port_target_counts.uploads;
	counts[4] = port_target_counts.downloads;
	counts[5] = port_target_counts.frames_written;
}
