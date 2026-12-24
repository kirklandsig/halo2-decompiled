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
#include <emmintrin.h>   /* round 260: the corners' step four at a time */
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics.h"
#include "../window/window.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */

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
   render textures in two places. small_render_targets_create makes two 64 x 64
   textures (texture_create_2d with bitmap format 11, one level), whose
   level 0 surfaces are surface_select_with_viewport's targets 16, 29 and 17; and
   render_targets_initialize makes render entries 13, 21 and 22 swizzled (entry 13:
   render_target_create(13, 2, 256, 256, false, false, 3, ...), 256 x 256 with
   three levels, each level with a header of its own: Common 0x50001, the
   level's data, no size word, texture_pack_format's format word with the
   level's shape; surface_select_with_viewport's case 13 binds one of its levels as the
   colour target with no depth buffer, render_target_get_level_surface(13, element)). The
   whole game's runs draw into small_render_targets_create's (round 347's scratch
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
   on), and back to the memory in bitmap_get_swizzled_offsets's order.
   Round 369 (lane 2's request of its round 254): with the software path
   alone both copies go into lane 2's queue, in the draws' order
   (port_raster_swizzled_open and _close, graphics.h), and the rows are
   then lane 2's; the device's thread waits for nothing. The device's own
   copies below, each after a wait for every queued draw, stay for the
   backend (which brings its newer pixels to the memory first) and for
   whatever the queue does not take: a visibility test counting, the
   queue off, a ninth size. */
static BYTE *port_swizzled_rows;
static size_t port_swizzled_room;

/* HALO2_PORT_SWIZZLED_QUEUE (round 369): unset or 1, the two copies in
   lane 2's queue; 0, the device's own after a wait each, as before;
   check, in the queue, and after each the device waits for every queued
   draw and compares the copy with what its own would be: the rows with
   the memory's words after the copy in, the memory's words with the rows
   after the copy back (compared and different counted for the notes; the
   waits put the check's run back to the old pace); open, the copy into
   rows in the queue and the copy back the device's own after a wait, from
   the queue's rows: the way the device takes when the queue does not take
   a copy back, which a test asks for with this */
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

/* round 354 (lane 2's request of its round 239; graphics.h): every draw
   the software path has queued drawn before the device reads or writes
   memory a queued draw may still write (graphics_raster.c's
   port_raster_finish, lane 2's), counted for the notes. Round 365: the
   weak stand-ins that answered for port_raster_finish (round 354) and for
   lane 2's round 250 calls (round 364) are gone: graphics_raster.c
   defines all six on main */
/* round 370: STEP is the device's step that asks, for the notes */
static struct port_step_counts port_step_counts;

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

/* round 357: the memory's epoch (graphics.h); it starts at 1, so a
   texture entry's 0 is never current */
unsigned long port_memory_epoch = 1;

void port_memory_changes(void)
{
	/* (0 says "none" in a texture's entry: not when the count comes round) */
	if (!++port_memory_epoch)
		port_memory_epoch = 1;
}

/* round 362: the epoch moved for some memory alone (graphics.h): only the
   Vulkan backend keeps copies the epoch stands for */
unsigned port_memory_changes_of(void const *bits, size_t bytes)
{
	return port_vulkan_on() ? port_vulkan_memory_marked(bits, bytes) : 0;
}

static int port_swizzled_open(struct port_target const *swizzled, struct port_target *rows)
{
	size_t bytes = (size_t)swizzled->width * swizzled->height * 4;
	DWORD x, y;
	DWORD const *memory = (DWORD const *)swizzled->bits;
	DWORD *linear;
	/* round 369: the copy into rows queued (lane 2's rows in ROWS) */
	if (!port_vulkan_on() && port_swizzled_queue() && port_raster_swizzled_open(swizzled, rows))
	{
		port_target_counts.swizzled_queued++;
		if (port_swizzled_queue_mode == 2)
			port_swizzled_compare(swizzled, rows->bits);
		return 1;
	}
	/* round 354: a draw still queued on the copy in rows (one copy for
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

/* ROWS: what port_swizzled_open gave (the device's copy, or lane 2's) */
static void port_swizzled_close(struct port_target const *swizzled, struct port_target const *rows)
{
	DWORD x, y;
	DWORD *memory = (DWORD *)swizzled->bits;
	DWORD const *linear = (DWORD const *)rows->bits;
	/* round 369: rows that are lane 2's go back in the queue's order too,
	   after the draws queued on them; the memory changes then (round
	   357). Where the queue does not take the copy back, the wait below
	   leaves every draw on those rows drawn and the device copies them
	   itself */
	if (rows->bits != port_swizzled_rows && port_swizzled_queue_mode != 3 &&
		port_raster_swizzled_close(swizzled, rows))
	{
		if (port_swizzled_queue_mode == 2)
			port_swizzled_compare(swizzled, rows->bits);
		port_memory_changes();
		return;
	}
	/* round 354: the draws on the copy drawn before it goes back */
	port_raster_wait(PORT_STEP_SWIZZLED);
	for (y = 0; y < swizzled->height; y++)
		for (x = 0; x < swizzled->width; x++)
			memory[port_swizzle(x, y, swizzled->width, swizzled->height)] = linear[(size_t)y * swizzled->width + x];
	/* round 357: the memory changed (graphics.h) */
	port_memory_changes();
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

void port_queued_copy_counts(unsigned long counts[4])
{
	counts[0] = port_target_counts.swizzled_queued;
	counts[1] = port_target_counts.frames_queued;
	counts[2] = port_target_counts.swizzled_queue_checked;
	counts[3] = port_target_counts.swizzled_queue_different;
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

/* ---- a frame left out (round 371, graphics_frames.c) ----

   Whether the draw or the clear the game asks for now, in a frame that is
   not drawn, is passed over: the frame's own targets (the back buffer,
   the depth buffer, the scene's and the blooms' targets) are drawn anew
   in every frame that is drawn, so what a frame left out would have put
   there is never read. A swizzled target is drawn all the same: its
   pixels are a texture the game keeps.

   Round 374: and so is a colour target that neither of the last two
   drawn frames drew into (two, as some change places from frame to
   frame). The game makes some pictures in one frame alone and reads them
   in later ones: at a cut between two scenes it keeps the old one's last
   picture and fades it into the new one. Passed over, the first frame
   drawn after the cut read memory nothing was ever drawn into, a band of
   noise at the top of the screen (lane 3's report of its round 408).

   Round 375: but not in frame after frame. A target the game asks for in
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
	/* round 375: */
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

/* round 375: the frame the game is in asks for the target (DRAWN frames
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
	/* lane 2's round 250: the clear taken in the queue's order, after the
	   draws queued before it and before those queued after (each band of
	   rows sets its own rows): nothing to wait for and nothing to set
	   here */
	if (port_raster_clear(target, x, y, width, height, mask, color))
	{
		port_memory_changes();
		return;
	}
	/* round 354: the clear comes after the draws queued before it */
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
	/* round 357: the memory changed (graphics.h) */
	port_memory_changes();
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
	/* round 371: a clear of a frame left out is passed over */
	if (port_frames_fewer && port_target_passed(1))
		return;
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
			port_swizzled_close(&target, &rows);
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
	   (the backend's clear writes all four) where the backend cannot draw
	   it (round 353, below); with the backend on, the image's pixels come
	   to the memory first and go back afterwards */
	else if (port_vulkan_on())
	{
		/* round 353: on the image too, through the drawing pipeline of
		   the clear's channels (port_vulkan_clear_some); else (the
		   switch off, no image) counted by kind for the notes */
		int done = mask ? port_vulkan_clear_some(&target, x0, y0, x1 - x0, y1 - y0, mask, color) : 0;
		if (done)
			port_target_counts.backend_clears++;
		if (done == 1)
			return;
		if (!done)
		{
			port_vulkan_clear_kind(target.physical, mask);
			port_vulkan_memory_range(target.physical, target.pitch * target.height, PORT_DOWNLOAD_CLEAR, 1);
		}
	}
	port_software_clear(&target, x0, y0, x1 - x0, y1 - y0, mask, color);
	port_target_counts.software_clears++;
}

/* ---- drawing ---- */

/* the colour word's bytes the game lets a draw write: one bit per byte of
   the word in D3DRS_COLORWRITEENABLE (the game writes 0x1010101 for all
   four and 0x10101 for the colours without the alpha, the top byte:
   light_transfer_set_section_offsets's passes) */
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
/* (written after it) */
static void port_target_software(struct port_target const *target, struct port_triangle const *triangles, unsigned made,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel);
static int port_target_draw_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target const *target, DWORD mask);
static void port_places_compare(struct port_triangle const *triangles, unsigned count, unsigned vertex_count,
	struct port_pixel_state const *pixel, DWORD x0, DWORD y0, DWORD x1, DWORD y1);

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
		port_swizzled_close(target, &rows);
	}
	/* round 357: the memory changed, or will by the next wait (a queued
	   draw): every compare after this is in the next epoch, and waits
	   before it reads (graphics.h) */
	port_memory_changes();
	port_time_leave();
	return pixels;
}

static void port_target_draw_timed(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count);

/* the draw's different vertices and the order it names them in, while
   port_target_draw_named has one: the backend's draw is made from them
   (port_target_draw_corners); any other way of drawing takes the list with
   every vertex written out where the draw names it */
static struct
{
	struct port_vertex_out *vertices;
	unsigned const *order;
	unsigned used, room;
} port_named;

void port_target_draw_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count)
{
	port_named.vertices = vertices;
	port_named.order = order;
	port_named.used = used;
	port_named.room = room;
	port_target_draw(primitive, vertices, count);
	port_named.vertices = NULL;
}

/* the named draw's list written out, NULL with no memory */
static struct port_vertex_out const *port_named_list(struct port_vertex_out const *vertices, unsigned count)
{
	static struct port_vertex_out *list;
	static unsigned room;
	unsigned i;
	if (!port_named.vertices || !port_named.order)
		return vertices;
	if (room < count)
	{
		struct port_vertex_out *more = realloc(list, (size_t)count * sizeof(*more));
		if (!more)
			return NULL;
		list = more;
		room = count;
	}
	for (i = 0; i < count; i++)
		list[i] = vertices[port_named.order[i]];
	return list;
}

/* round 349: a draw's time (its parts take theirs out: graphics_time.c) */
void port_target_draw(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count)
{
	port_time_enter(PORT_TIME_DRAW);
	port_stop_begin();
	if (port_passed_asked())
		port_passed_draw(primitive);
	port_target_draw_timed(primitive, vertices, count);
	port_stop_end();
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

/* round 361: 1 where some triangle has a corner whose w is not at or past
   near (graphics_raster.c's port_clip_w's own test, so a w of no number
   among them). Only then does the near plane's cut change the list: where
   none has, port_clip_near gives every triangle as it is, in the same
   order, and counts no cut, so the draw goes on with its own list (before,
   each was copied into the cut's room and back) */
static int port_near_cut_needed(struct port_triangle const *triangles, unsigned count, float near)
{
	unsigned t;
	for (t = 0; t < count; t++)
		if (!(triangles[t].w[0] >= near && triangles[t].w[1] >= near && triangles[t].w[2] >= near))
			return 1;
	return 0;
}

/* round 361: a cut's triangles become the draw's: its list and the cut's
   room trade places (both the draw's own, made by realloc and kept from
   draw to draw), where before the cut's triangles were copied back into
   the list (on map A about 27 KB a draw, the largest of the main thread's
   copies). The cut's room holds every triangle the cut made */
static void port_target_swap(struct port_triangle **triangles, unsigned *room, struct port_triangle **cut,
	unsigned *cut_room)
{
	struct port_triangle *list = *triangles;
	unsigned list_room = *room;
	*triangles = *cut;
	*room = *cut_room;
	*cut = list;
	*cut_room = list_room;
}

/* round 370: the triangles that cannot touch a pixel of the draw's
   rectangle are left out before either path sees them, and a draw with no
   other triangle is not made at all. In the easy run's hall past volume 8
   about a sixth of the draws covered no pixel (whole objects beside the
   view, which the game's own test lets through), and on the backend each
   still cost its record, its state and the host device's own look at it.
   A triangle is left out where its three corners lie more than a pixel
   outside the same side of the rectangle: a pixel is drawn where its
   middle lies in the triangle, so neither path has one there, however its
   corners are rounded. A corner at or behind the eye makes no
   difference: with no depth test and on w the cuts above leave none, and
   on z both paths draw at the corners' window places. One of no number
   keeps its triangle. The list is packed only where at least one in eight
   goes, since the triangles after the first one left out are moved. A
   draw a visibility test counts keeps its list where all would go, so
   the test still has its answer.

   With the backend's check on, the memory's twin of the draw is made with
   the whole list (port_outside_whole), so a pixel lost here would show in
   the check. HALO2_PORT_OUTSIDE: unset or 1, so; 0, every triangle drawn,
   as before. -1 not read yet */
static int port_outside_mode = -1;
/* triangles left out, draws not made */
static unsigned long port_outside_counts[2];
static struct port_triangle *port_outside_whole;
static unsigned port_outside_room, port_outside_count;   /* the count: 0 where the draw's own list is the whole */

static int port_outside_on(void)
{
	if (port_outside_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_OUTSIDE");
		port_outside_mode = !(v && !strcmp(v, "0"));
	}
	return port_outside_mode;
}

/* for the test (outside_test.cpp) */
int port_outside_choose(int mode)
{
	int const before = port_outside_on();
	port_outside_mode = mode != 0;
	return before;
}

void port_outside_counts_of(unsigned long counts[2])
{
	counts[0] = port_outside_counts[0];
	counts[1] = port_outside_counts[1];
}

static int port_triangle_outside(struct port_triangle const *t, float left, float top, float right, float bottom)
{
	return (t->x[0] < left && t->x[1] < left && t->x[2] < left) || (t->x[0] > right && t->x[1] > right && t->x[2] > right) ||
		(t->y[0] < top && t->y[1] < top && t->y[2] < top) || (t->y[0] > bottom && t->y[1] > bottom && t->y[2] > bottom);
}

/* the triangles of the list left to draw, packed at its start */
static unsigned port_target_inside(struct port_triangle *triangles, unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	float const left = (float)x0 - 1.0f, top = (float)y0 - 1.0f, right = (float)x1 + 1.0f, bottom = (float)y1 + 1.0f;
	unsigned t, first = count, out = 0, made;
	port_outside_count = 0;
	if (!port_outside_on())
		return count;
	for (t = 0; t < count; t++)
		if (port_triangle_outside(&triangles[t], left, top, right, bottom))
		{
			if (!out++)
				first = t;
		}
	if (!out || out < count / 8 || (out == count && port_visibility_serial()))
		return count;
	if (port_vulkan_on() && port_vulkan_checking())
	{
		if (port_outside_room < count)
		{
			struct port_triangle *more = realloc(port_outside_whole, (size_t)count * sizeof(*more));
			if (!more)
				return count;
			port_outside_whole = more;
			port_outside_room = count;
		}
		memcpy(port_outside_whole, triangles, (size_t)count * sizeof(*triangles));
		port_outside_count = count;
	}
	port_outside_counts[0] += out;
	if (out == count)
	{
		port_outside_counts[1]++;
		return 0;
	}
	for (made = first, t = first + 1; t < count; t++)
		if (!port_triangle_outside(&triangles[t], left, top, right, bottom))
			triangles[made++] = triangles[t];
	return made;
}

/* round 260 (lane 1's review): each corner at the 1/256 step both
   rasterisers cover pixels by (port_raster_snap; a place too far out stays
   as it is), so that the planes of the depth, the colours and the
   coordinates are taken through the corners the pixels are chosen by. They
   were taken through the places before the step, and a thin triangle's
   pixels then lay outside its planes' corners: a depth up to a tenth of the
   range off. A corner on its step already stays as it is */
static void port_target_step_corners(struct port_triangle *triangles, unsigned count)
{
	typedef char port_triangle_places_in_a_row[offsetof(struct port_triangle, y) == 12 &&
		offsetof(struct port_triangle, z) == 24 ? 1 : -1];
	__m128 const half = _mm_set1_ps(0.5f), steps = _mm_set1_ps(256.0f), back = _mm_set1_ps(1.0f / 256.0f);
	__m128 const most = _mm_set1_ps(1048576.0f), sign = _mm_set1_ps(-0.0f);
	unsigned i;
	(void)sizeof(port_triangle_places_in_a_row);
	for (i = 0; i < count; i++)
	{
		/* x of the three corners and y of the first; y of the other two */
		__m128 a = _mm_loadu_ps(triangles[i].x), b = _mm_castpd_ps(_mm_load_sd((double const *)&triangles[i].y[1]));
		__m128 near_a = _mm_cmplt_ps(_mm_andnot_ps(sign, a), most), near_b = _mm_cmplt_ps(_mm_andnot_ps(sign, b), most);
		__m128 on_a = _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(a, half), steps))),
			back), half);
		__m128 on_b = _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(b, half), steps))),
			back), half);
		_mm_storeu_ps(triangles[i].x, _mm_or_ps(_mm_and_ps(near_a, on_a), _mm_andnot_ps(near_a, a)));
		_mm_store_sd((double *)&triangles[i].y[1],
			_mm_castps_pd(_mm_or_ps(_mm_and_ps(near_b, on_b), _mm_andnot_ps(near_b, b))));
	}
}

/* round 260 (lane 1's review): the depth bias (D3DRS_ZBIAS), which the game
   sets for what it lays on a surface already drawn (function_04ede0 and
   function_04ebd0: 1; function_01e930: 8): each step of it brings a
   triangle towards the eye by one step of the depth word and by the change
   of its depth across one pixel, so its pixels are no further than the
   surface's own, whose triangles are cut another way. The console's own
   step is not known here: this one is a choice (port/speed/README.md). On
   z the three depths move; on w the three w do, by a part in some
   thousands at most, and never past the near plane. Both paths draw these
   corners */
static void port_target_bias(struct port_triangle *triangles, unsigned count, struct port_pixel_state const *pixel, DWORD bias)
{
	float const steps = (float)(bias > 16 ? 16 : bias);
	unsigned t, k;
	for (t = 0; t < count; t++)
	{
		struct port_triangle *g = &triangles[t];
		float at[3], x1 = g->x[1] - g->x[0], y1 = g->y[1] - g->y[0], x2 = g->x[2] - g->x[0], y2 = g->y[2] - g->y[0];
		float twice = x1 * y2 - x2 * y1, across, down, most;
		for (k = 0; k < 3; k++)
			at[k] = pixel->depth == 2 ? 1.0f / g->w[k] : g->z[k];
		across = ((at[1] - at[0]) * y2 - (at[2] - at[0]) * y1) / twice;
		down = ((at[2] - at[0]) * x1 - (at[1] - at[0]) * x2) / twice;
		most = fabsf(across) > fabsf(down) ? fabsf(across) : fabsf(down);
		/* (no area, or a corner of no number: nothing to draw or no slope) */
		if (!(most < 1.0e30f))
			most = 0.0f;
		for (k = 0; k < 3; k++)
			if (pixel->depth == 2)
			{
				/* the change of w across a pixel, from that of 1/w; and the
				   last bits a w that large loses in single precision */
				float w = g->w[k], by = steps * (1.0f + w * w * most + w * (1.0f / 4194304.0f));
				if (by > w * (1.0f / 64.0f))
					by = w * (1.0f / 64.0f);
				if (w - by >= pixel->depth_near && w > by)
					g->w[k] = w - by;
			}
			else
			{
				g->z[k] -= steps * (1.0f + most);
				if (g->z[k] < 0.0f)
					g->z[k] = 0.0f;
			}
	}
}

/* round 260: a texture coordinate that is no number. One that is not a
   number, or infinite, at a corner makes the whole triangle's none, and the
   weights its texels are weighed by. What came of it was an accident of each
   path's arithmetic: a colour of no number, drawn as 0 by the one and at
   times as 1 by the other. The campaign's fourth level began with such
   draws while the starting values of the game's light frame were not in the
   source (they are now): the light of its objects' shadows had no distance, and the
   draw that darkens the floor under an object by the shadow texture made all
   of the floor black in the software path and left it as it was in the
   backend.

   The port's choice, for both paths (port/speed/README.md): it is a place
   far before the texture's first texel, the whole triangle over, so
   each address mode answers as for any place out there (the border mode the
   border's colour, here the white that darkens nothing). The fourth part,
   which divides the others, is 1. In the stages the draw reads alone */
#define PORT_TARGET_NOWHERE -1073741824.0f

static __attribute__((noinline)) void port_target_place(struct port_triangle *t, unsigned stage)
{
	unsigned part;
	for (part = 0; part < 4; part++)
		if (!isfinite(t->texture[0][stage][part]) || !isfinite(t->texture[1][stage][part]) ||
			!isfinite(t->texture[2][stage][part]))
			t->texture[0][stage][part] = t->texture[1][stage][part] = t->texture[2][stage][part] =
				part == 3 ? 1.0f : PORT_TARGET_NOWHERE;
	port_graphics_note("graphics: a texture coordinate that is no number was read as a place off the texture");
}

static void port_target_places(struct port_triangle *triangles, unsigned count, struct port_pixel_state const *pixel)
{
	unsigned stage, i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!pixel->samplers[stage].on)
			continue;
		for (i = 0; i < count; i++)
		{
			__m128 a = _mm_loadu_ps(triangles[i].texture[0][stage]), b = _mm_loadu_ps(triangles[i].texture[1][stage]);
			__m128 c = _mm_loadu_ps(triangles[i].texture[2][stage]);
			/* (a number less itself is 0; one that is none, or infinite, is
			   none after it, and so is a sum with it) */
			a = _mm_add_ps(_mm_sub_ps(a, a), _mm_add_ps(_mm_sub_ps(b, b), _mm_sub_ps(c, c)));
			if (__builtin_expect(_mm_movemask_ps(_mm_cmpunord_ps(a, a)) != 0, 0))
				port_target_place(&triangles[i], stage);
		}
	}
}

static int port_target_draw_corners(D3DPRIMITIVETYPE primitive, unsigned count, struct port_target const *target, DWORD mask,
	struct port_pixel_state *pixel, int *pixel_on);
static void port_target_draw_on(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target target)
{
	static struct port_triangle *triangles;
	static unsigned room;
	struct port_pixel_state pixel;
	DWORD x0, y0, x1, y1, mask = port_write_mask();
	unsigned made;
	int pixel_on = -1;
	/* round 363 (lane 8's request of its round 340): the window takes its
	   waiting events within a long frame (port/window/window.h; at once
	   and nothing done off the presenting thread, with no window, or
	   within 50 ms of the last time); round 365: only while the window is
	   wanted (port_target_window_answer) */
	port_target_window_answer();
	/* round 373: by its triangles' places, where no cut touches it */
	/* (its triangles are the vertices' own numbers, with one colour a
	   vertex: not with the back's colours on) */
	if (!port_two_sided() && port_named.vertices &&
		port_target_draw_corners(primitive, count, &target, mask, &pixel, &pixel_on))
		return;
	if (!(vertices = port_named_list(vertices, count)))
	{
		port_target_counts.undrawn++;
		return;
	}
	if (pixel_on < 0 && !port_two_sided() && port_target_draw_places(primitive, vertices, count, &target, mask))
		return;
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
	if (pixel_on < 0)
		pixel_on = port_pixel_begin(&pixel);
	/* round 361: the cut only where a triangle has a corner short of the
	   near plane (port_near_cut_needed) */
	if (pixel.depth == 2 &&
		port_near_cut_needed(triangles, made, pixel.depth_near > 0.0f ? pixel.depth_near : 1.0f))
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
		port_target_swap(&triangles, &room, &cut, &cut_room);
	}
	/* round 345: with the depth test on z and D3DRS_DEPTHCLIPCONTROL's
	   bit 0 set (the light passes that draw the casters into the shadow
	   map: shadow_map_states_begin sets 1, or 0x10 when g_render_view_storage.flags's bit 4 is set;
	   shadow_compare_states_begin sets 0x10 for the passes that read the map, and
	   shadow_map_states_end, depth_range_apply_parameters and shadow_compare_states_end 0), a pixel
	   whose depth lies outside 0 to the largest is left out: the
	   triangles are cut at that range before they are drawn, for both
	   paths alike (graphics_raster.c), which leaves out their parts at or
	   behind the eye too. Under any other value a depth outside the range
	   is held at its end, as before */
	else if (pixel.depth == 1 && port_depth_culled())
	{
		static struct port_triangle *cut, *between;
		static unsigned cut_room, between_room;   /* round 361: each its own (the cut's trades with the list's) */
		if (cut_room < 8 * made)
		{
			struct port_triangle *more = realloc(cut, (size_t)8 * made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			cut = more;
			cut_room = 8 * made;
		}
		if (between_room < 4 * made)
		{
			struct port_triangle *more = realloc(between, (size_t)4 * made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			between = more;
			between_room = 4 * made;
		}
		made = port_clip_depth_range(triangles, made, cut, between, (float)PORT_DEPTH_MAX);
		port_target_swap(&triangles, &room, &cut, &cut_room);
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
		port_target_swap(&triangles, &room, &cut, &cut_room);
	}
	/* round 346: on z without the cut at the depth range, the triangles
	   with a corner at or behind the eye, which no cut leaves out, counted
	   for the notes (whole games' runs found none) */
	if (pixel.depth == 1 && !port_depth_culled())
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
			port_target_swap(&triangles, &room, &guarded, &guarded_room);
		}
	}
	port_target_step_corners(triangles, made);
	if (pixel_on && pixel.depth && D3D__RenderState[D3DRS_ZBIAS])
		port_target_bias(triangles, made, &pixel, D3D__RenderState[D3DRS_ZBIAS]);
	if (pixel_on)
		port_target_places(triangles, made, &pixel);
	/* the draw stays within the viewport, as the clear does */
	port_viewport_rectangle(&target, &x0, &y0, &x1, &y1);
	/* round 370: only the triangles that can touch it */
	made = port_target_inside(triangles, made, x0, y0, x1, y1);
	port_places_compare(triangles, made, count, pixel_on ? &pixel : NULL, x0, y0, x1, y1);
	if (!made)
	{
		/* (the check's twin draws them in the memory, where no pixel may
		   change) */
		if (port_outside_count)
			port_target_drawn(port_target_raster(&target, port_outside_whole, port_outside_count, x0, y0, x1, y1, mask,
				pixel_on ? &pixel : NULL), 0);
		return;
	}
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
					port_target_drawn(port_target_raster(&target, port_outside_count ? port_outside_whole : triangles,
						port_outside_count ? port_outside_count : made, x0, y0, x1, y1, mask, pixel_on ? &pixel : NULL), 0);
					port_target_counts.software_draws++;
					port_vulkan_software_drew(&target, x0, y0, x1, y1, &pixel);
					return;
				}
				port_target_software(&target, triangles, made, x0, y0, x1, y1, mask, pixel_on ? &pixel : NULL);
				return;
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
		port_target_drawn(port_target_raster(&target, port_outside_count ? port_outside_whole : triangles,
			port_outside_count ? port_outside_count : made, x0, y0, x1, y1, mask, NULL), done == 0);
		port_target_counts.software_draws++;
	}
}

/* a draw the backend did not take, by the software path in the memory
   (pixel: NULL for none) */
static void port_target_software(struct port_target const *target, struct port_triangle const *triangles, unsigned made,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	/* the software path reads the textures in memory: a render target's
	   image brings its pixels there first (a read) */
	if (pixel)
	{
		DWORD stage, level;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			/* round 374 (lane 1's review): every image over any of the
			   texture, not only one over its first byte: another target
			   may lie over a later face, level or row of it */
			struct port_sampler const *read = &pixel->samplers[stage];
			DWORD span = read->size;
			if (!read->on || !read->bits)
				continue;
			for (level = 1; level < read->mip_levels; level++)
				if (read->mips[level].offset + read->mips[level].size > span)
					span = read->mips[level].offset + read->mips[level].size;
			if (read->cube)
				span += 5 * read->face_bytes;
			port_vulkan_memory_range(read->physical, span, PORT_DOWNLOAD_TEXTURE, 0);
		}
	}
	port_vulkan_memory_range(target->physical, target->pitch * target->height, PORT_DOWNLOAD_SOFTWARE, 1);
	port_pixel_counts.software_for_backend++;
	if (pixel && (pixel->depth || pixel->stencil))
		port_vulkan_memory_range(pixel->depth_physical, pixel->depth_pitch * pixel->depth_height, PORT_DOWNLOAD_SOFTWARE, 1);
	port_target_drawn(port_target_raster(target, triangles, made, x0, y0, x1, y1, mask, pixel), 1);
	port_target_counts.software_draws++;
}

/* ---- round 373: a draw by its triangles' places ----

   Every draw wrote its triangles out, 348 bytes each, and the backend's
   record read them back from there: the assembly's writes and the
   record's reads of them were most of what the two cost. Where no cut
   touches a draw, its triangles are only its vertices in another order,
   so lane 2's port_assemble_places (its round 257) gives them as their
   three vertices' numbers, after the same cull, and the record reads the
   vertices themselves. The draw is the same: the same triangles in the
   same order, the same ones left out beside the rectangle, the same
   counts.

   The draws the backend draws take it, with its check off (the check's
   twin in the memory needs the triangles). A draw the call hands back (a
   cut may touch it, or it is of lines or points) goes the old way, and
   one the backend hands back has its triangles written out for the
   software path then.

   HALO2_PORT_PLACES: unset or 1, so; 0, every draw's triangles written
   out, as before; check, both, every triangle of the places' list compared
   with the one written out, byte for byte, and the written out list drawn.
   -1 not read yet */
static int port_places_mode = -1;
static unsigned long port_places_counts[5];

static int port_places_on(void)
{
	if (port_places_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_PLACES");
		port_places_mode = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return port_places_mode;
}

void port_target_places_counts(unsigned long counts[5])
{
	int i;
	for (i = 0; i < 5; i++)
		counts[i] = port_places_counts[i];
}

/* the triangle at a place, written out (graphics_raster.c's
   port_triangle_of) */
static void port_place_triangle(struct port_vertex_out const *vertices, unsigned const place[3], struct port_triangle *out)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		struct port_vertex_out const *corner = &vertices[place[i]];
		out->x[i] = corner->x;
		out->y[i] = corner->y;
		out->z[i] = corner->z;
		out->w[i] = corner->w;
		memcpy(out->color[i], corner->color, sizeof(out->color[i]));
		memcpy(out->specular[i], corner->specular, sizeof(out->specular[i]));
		memcpy(out->texture[i], corner->texture, sizeof(out->texture[i]));
		out->fog[i] = corner->fog;
	}
}

/* port_target_inside of a list of places: a vertex's sides of the
   rectangle it lies past, a bit each, once; a triangle is left out where
   its three share one */
static unsigned port_places_inside(struct port_vertex_out const *vertices, unsigned vertex_count, unsigned (*places)[3],
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	static unsigned char *sides;
	static unsigned room;
	float const left = (float)x0 - 1.0f, top = (float)y0 - 1.0f, right = (float)x1 + 1.0f, bottom = (float)y1 + 1.0f;
	unsigned t, first = count, out = 0, made;
	unsigned any = 0;
	if (!port_outside_on())
		return count;
	if (room < vertex_count)
	{
		unsigned char *more = realloc(sides, vertex_count);
		if (!more)
			return count;
		sides = more;
		room = vertex_count;
	}
	for (t = 0; t < vertex_count; t++)
	{
		float const x = vertices[t].x, y = vertices[t].y;
		any |= sides[t] = (unsigned char)((x < left) | (x > right) << 1 | (y < top) << 2 | (y > bottom) << 3);
	}
	if (!any)
		return count;
	for (t = 0; t < count; t++)
		if (sides[places[t][0]] & sides[places[t][1]] & sides[places[t][2]])
		{
			if (!out++)
				first = t;
		}
	if (!out || out < count / 8 || (out == count && port_visibility_serial()))
		return count;
	port_outside_counts[0] += out;
	if (out == count)
	{
		port_outside_counts[1]++;
		return 0;
	}
	for (made = first, t = first + 1; t < count; t++)
		if (!(sides[places[t][0]] & sides[places[t][1]] & sides[places[t][2]]))
		{
			places[made][0] = places[t][0];
			places[made][1] = places[t][1];
			places[made++][2] = places[t][2];
		}
	return made;
}

/* the list of places a draw is made from; the check keeps it for
   port_places_compare */
static unsigned (*port_places)[3];
static unsigned port_places_room, port_places_made;
static struct port_vertex_out const *port_places_vertices;   /* the check's draw, NULL for none */

/* round 374: what lane 2's round 260 does to a draw's triangles before
   either path draws them, for a draw made from its places: each corner at
   the step the pixels are covered by, and a texture coordinate that is no
   number read as a place far off the texture. A corner's step hangs on its
   own place alone, so the vertices take it themselves (they are this
   draw's own, written anew for the next: graphics_draw.c). A coordinate of
   no number is a matter of the whole triangle, which shares its corners
   with others: such a draw is written out. The third, the depth bias, is
   the triangle's own slope: a draw with one is written out from the
   start */
static void port_places_step(struct port_vertex_out const *vertices, unsigned count)
{
	struct port_vertex_out *own = (struct port_vertex_out *)vertices;
	struct port_triangle three;
	unsigned i, k;
	/* (three vertices at a time by the triangles' own step, so there is one
	   rule of it) */
	for (i = 0; i < count; i += 3)
	{
		unsigned const n = count - i < 3 ? count - i : 3;
		for (k = 0; k < 3; k++)
		{
			three.x[k] = k < n ? own[i + k].x : 0.0f;
			three.y[k] = k < n ? own[i + k].y : 0.0f;
		}
		port_target_step_corners(&three, 1);
		for (k = 0; k < n; k++)
		{
			own[i + k].x = three.x[k];
			own[i + k].y = three.y[k];
		}
	}
}

/* 1 where a coordinate the draw reads is no number at some vertex */
static int port_places_nowhere(struct port_vertex_out const *vertices, unsigned count, struct port_pixel_state const *pixel)
{
	unsigned stage, i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		__m128 sum = _mm_setzero_ps();
		if (!pixel->samplers[stage].on)
			continue;
		for (i = 0; i < count; i++)
		{
			__m128 const at = _mm_loadu_ps(vertices[i].texture[stage]);
			sum = _mm_add_ps(sum, _mm_sub_ps(at, at));
		}
		if (_mm_movemask_ps(_mm_cmpunord_ps(sum, sum)))
			return 1;
	}
	return 0;
}

static void port_target_give_places(struct port_vertex_out const *vertices, unsigned (*places)[3], unsigned made, int nowhere,
	struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	int pixel_on);
/* 1 when the draw was made from its places (or none of its triangles was
   left to make) */
static int port_target_draw_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target const *target, DWORD mask)
{
	struct port_pixel_state pixel;
	DWORD x0, y0, x1, y1;
	unsigned made;
	int pixel_on, nowhere = 0;
	port_places_vertices = NULL;
	if (!port_places_on() || !port_vulkan_weighs() || port_vulkan_checking() || D3D__RenderState[D3DRS_ZBIAS])
		return 0;
	if (port_places_room < count)
	{
		void *more = realloc(port_places, (size_t)count * sizeof(*port_places));
		if (!more)
			return 0;
		port_places = more;
		port_places_room = count;
	}
	if (port_places_mode == 2)
	{
		/* (the call counts what it culls: the draw goes on to count it
		   again) */
		unsigned long const culled = port_pixel_counts.culled;
		if (port_assemble_places(primitive, vertices, count, port_places, port_places_room, &port_places_made))
			port_places_vertices = vertices;
		port_pixel_counts.culled = culled;
		return 0;
	}
	if (!port_assemble_places(primitive, vertices, count, port_places, port_places_room, &made))
		return 0;
	pixel_on = port_pixel_begin(&pixel);
	port_visibility_draw(1, made);
	if (!made)
		return 1;
	port_target_counts.triangles += made;
	port_places_step(vertices, count);
	nowhere = pixel_on && port_places_nowhere(vertices, count, &pixel);
	port_viewport_rectangle(target, &x0, &y0, &x1, &y1);
	made = port_places_inside(vertices, count, port_places, made, x0, y0, x1, y1);
	if (!made)
		return 1;
	port_target_give_places(vertices, port_places, made, nowhere, target, x0, y0, x1, y1, mask, &pixel, pixel_on);
	return 1;
}

/* a draw's places to the backend, or its triangles written out to the
   software path */
static void port_target_give_places(struct port_vertex_out const *vertices, unsigned (*places)[3], unsigned made, int nowhere,
	struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	int pixel_on)
{
	int done = 0;
	unsigned i;
	port_places_counts[0]++;
	port_places_counts[1] += made;
	if (!nowhere)
		done = port_vulkan_pixel_draw_places(target, vertices, (unsigned const (*)[3])places, made, x0, y0, x1, y1,
			mask, pixel);
	if (!done)
	{
		/* its triangles written out: for the software path, and first for
		   the backend where the coordinates needed it */
		static struct port_triangle *triangles;
		static unsigned room;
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
		for (i = 0; i < made; i++)
			port_place_triangle(vertices, (unsigned const *)places[i], &triangles[i]);
		if (nowhere)
		{
			port_target_places(triangles, made, pixel);
			done = port_vulkan_pixel_draw(target, triangles, made, x0, y0, x1, y1, mask, pixel);
		}
		if (!done)
		{
			port_places_counts[2]++;
			port_target_software(target, triangles, made, x0, y0, x1, y1, mask, pixel_on ? pixel : NULL);
			return;
		}
	}
	port_target_counts.backend_draws++;
	port_visibility_draw(2, 0);
}

/* a named draw (port_target_draw_named) by graphics_raster.c's
   port_assemble_named: the cut triangles too, and every step of the list
   above in one look at each different vertex. 1 when the draw is done
   with; pixel and pixel_on: the draw's pixel state, begun here (-1 left
   where it was not) */
static int port_target_draw_corners(D3DPRIMITIVETYPE primitive, unsigned count, struct port_target const *target, DWORD mask,
	struct port_pixel_state *pixel, int *pixel_on)
{
	DWORD at[4];
	unsigned (*places)[3], made[5], left;
	if (port_places_on() != 1 || !port_named_on() || !port_vulkan_weighs() || port_vulkan_checking() ||
		D3D__RenderState[D3DRS_ZBIAS] || !port_primitive_culled(primitive) || count < 3)
		return 0;
	*pixel_on = port_pixel_begin(pixel);
	port_viewport_rectangle(target, &at[0], &at[1], &at[2], &at[3]);
	if (!port_assemble_named(primitive, port_named.vertices, port_named.used, port_named.room, port_named.order, count,
		pixel, *pixel_on, at, &places, made))
		return 0;
	port_visibility_draw(1, made[1]);
	port_target_counts.triangles += made[1];
	left = made[0];
	/* (port_places_inside's rule) */
	if (port_outside_on() && made[2] && made[2] >= left / 8 && !(made[2] == left && port_visibility_serial()))
	{
		port_outside_counts[0] += made[2];
		if (made[2] == left)
		{
			port_outside_counts[1]++;
			return 1;
		}
		left = port_named_inside(left);
	}
	if (left)
		port_target_give_places(port_named.vertices, places, left, made[4], target, at[0], at[1], at[2], at[3], mask, pixel,
			*pixel_on);
	return 1;
}

/* the check: the list written out, as it goes to the backend, against the
   places' */
static void port_places_compare(struct port_triangle const *triangles, unsigned count, unsigned vertex_count,
	struct port_pixel_state const *pixel, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	unsigned long before[2] = { port_outside_counts[0], port_outside_counts[1] };
	struct port_triangle one;
	unsigned made, i;
	int same;
	if (!port_places_vertices)
		return;
	port_places_step(port_places_vertices, vertex_count);
	made = port_places_inside(port_places_vertices, vertex_count, port_places, port_places_made, x0, y0, x1, y1);
	port_outside_counts[0] = before[0];
	port_outside_counts[1] = before[1];
	same = made == count;
	for (i = 0; i < made && same; i++)
	{
		port_place_triangle(port_places_vertices, (unsigned const *)port_places[i], &one);
		if (pixel)
			port_target_places(&one, 1, pixel);
		same = !memcmp(&one, &triangles[i], sizeof(one));
	}
	port_places_counts[3]++;
	if (!same && port_places_counts[4]++ < 8)
		fprintf(stderr, "graphics: a draw's %u places are not its %u triangles written out (at %u)\n", made, count, i);
	port_places_vertices = NULL;
}

/* ---- the game's own reads and writes ---- */

void port_target_memory_access(struct D3DPixelContainer const *container, int why)
{
	if (container && container->Data && port_vulkan_on())
	{
		/* round 374 (lane 1's review): the whole container, as another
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
	/* round 357 (lane 2's request 1 of its round 242): the tests read
	   through these hooks with no device call before them, so every
	   queued software draw is drawn first, as at the game's reads */
	port_raster_wait(PORT_STEP_CHECK);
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
	/* round 357: every queued draw drawn first (as above) */
	port_raster_wait(PORT_STEP_CHECK);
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
	/* round 357: the counts with every queued draw in them (as above) */
	port_raster_wait(PORT_STEP_CHECK);
	counts[0] = port_target_counts.depth_software_clears;
	counts[1] = port_target_counts.depth_backend_clears;
	counts[2] = port_target_counts.depth_uncleared;
	counts[3] = port_target_counts.depth_checked;
	counts[4] = port_target_counts.depth_different;
}

void port_backend_draw_counts(unsigned long counts[10])
{
	/* round 357: the counts with every queued draw in them (as above) */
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
	/* round 357: the counts with every queued draw in them (as above) */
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

/* the frame file: HALO2_PORT_FRAME_FILE names it. With
   HALO2_PORT_FRAME_NUMBER (1 for the first frame presented since the
   program started) that frame alone is written; without it the first
   frame is written and then the newest one at most once a second
   (HALO2_PORT_FRAME_FILE_SECONDS gives another interval, in seconds). The
   file is a 32-bit bitmap picture (the common BMP form: a 54-byte header,
   then the rows from the bottom one up, four bytes a pixel: blue, green,
   red and the pixel's fourth byte), so it holds every byte of the frame
   in the order the frame buffer has them. It is written under a
   temporary name and renamed, so a reader never sees half a file. Beside
   it, under the same name with ".txt" added, go the backend's name, the
   frame's number and size and the target layer's counts at that frame's
   present (what a run's frames did: clears by where they were done,
   copies, frames checked).

   Round 351: the file is off the frame's path. The numbered frame and a
   run's first frame are written by the presenting thread as before (a
   test reads the numbered file right after, and a run has a picture from
   its first frame on). Every later frame is written by a thread of its
   own: the presenting thread copies the frame's pixels into the picture
   file's bytes and builds the notes' text in memory, and the writer makes
   the two files, each with one write. While the writer still has a frame
   no other is taken; the next present tries again. On the Vulkan backend
   the pixels are not read back with a wait either: the present's own
   commands copy the image into host memory, as for the window
   (port_vulkan_present), and the copy is taken at the next present, when
   the host device has had a frame's time for it; the notes built at the
   frame's own present go with it, so the picture and its notes are one
   frame's. When the program ends through exit, a frame the writer has is
   finished first. HALO2_PORT_FRAME_FILE_THREAD=0 keeps every frame on the
   presenting thread, read back with a wait, as before round 351.

   Round 352 (lane 2's request): HALO2_PORT_FRAME_NOTES=1 writes the notes
   alone, at the frames the pictures would be written at (the numbered
   frame, or the first and then one an interval), with no picture: no
   pixels are copied, read back or written, and no writer thread is
   started. The notes are built and written by the presenting thread
   (a few kilobytes, under a temporary name and renamed, as always). */
static void port_put32(unsigned char *at, DWORD value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

/* the notes' text, built in memory (round 351): PORT_NOTE adds to it what
   fprintf would write; a text past the room is cut, and with no room
   (no memory) nothing is added */
struct port_notes
{
	char *text;
	size_t used, room;
};
#define PORT_NOTES_ROOM 65536
#define PORT_NOTE(notes, ...) \
	do \
	{ \
		struct port_notes *port_note_to = (notes); \
		size_t port_note_left = port_note_to->room - port_note_to->used; \
		int port_note_length = port_note_left > 1 ? \
			snprintf(port_note_to->text + port_note_to->used, port_note_left, __VA_ARGS__) : 0; \
		if (port_note_length > 0) \
			port_note_to->used += (size_t)port_note_length < port_note_left ? (size_t)port_note_length : \
				port_note_left - 1; \
	} while (0)

/* a frame on its way to the two files: the picture file's bytes, whole,
   and the notes' text */
struct port_frame_job
{
	unsigned char *picture;
	size_t picture_bytes, picture_room;
	struct port_notes notes;
};

/* the gamma ramp (D3DDevice_SetGammaRamp) works on the picture that is
   shown, never on the back buffer's memory. The window and the frame file
   can be handed a frame a few presents late, so each present keeps the ramp
   it was made with, by its number (port_gamma_present). NULL: no ramp was
   sent, or it leaves every colour as it is; and for the number 0, a picture
   that has been through its ramp already */
enum { PORT_GAMMA_KEPT = 64 };
static struct { int bent; D3DGAMMARAMP ramp; } port_gamma_kept[PORT_GAMMA_KEPT];

static void port_gamma_present(void)
{
	unsigned const at = (unsigned)((port_graphics.swaps + 1) % PORT_GAMMA_KEPT);
	D3DGAMMARAMP const *ramp = &port_graphics.gamma;
	int i, bent = 0;
	for (i = 0; port_graphics.gamma_set && i < 256 && !bent; i++)
		bent = ramp->red[i] != i || ramp->green[i] != i || ramp->blue[i] != i;
	port_gamma_kept[at].bent = bent;
	if (bent)
		port_gamma_kept[at].ramp = *ramp;
}

static D3DGAMMARAMP const *port_gamma_of(unsigned long frame)
{
	return frame && port_gamma_kept[frame % PORT_GAMMA_KEPT].bent ? &port_gamma_kept[frame % PORT_GAMMA_KEPT].ramp : NULL;
}

/* a row of 32-bit pixels (blue first) through a ramp */
static void port_gamma_row(D3DGAMMARAMP const *ramp, unsigned char *to, unsigned char const *from, DWORD width)
{
	DWORD x;
	for (x = 0; x < width; x++, to += 4, from += 4)
	{
		to[0] = ramp->blue[from[0]];
		to[1] = ramp->green[from[1]];
		to[2] = ramp->red[from[2]];
		to[3] = from[3];
	}
}

/* the frame through its ramp, in memory of its own; the pixels as they are
   where it has none (or there is no memory for them) */
static void const *port_gamma_picture(void const *pixels, DWORD width, DWORD height, DWORD *pitch, unsigned long frame)
{
	static unsigned char *shown;
	static size_t room;
	D3DGAMMARAMP const *ramp = port_gamma_of(frame);
	size_t const bytes = (size_t)width * height * 4;
	DWORD row;
	if (!ramp)
		return pixels;
	if (bytes > room)
	{
		unsigned char *more = realloc(shown, bytes);
		if (!more)
			return pixels;
		shown = more;
		room = bytes;
	}
	for (row = 0; row < height; row++)
		port_gamma_row(ramp, shown + (size_t)row * width * 4, (unsigned char const *)pixels + (size_t)row * *pitch, width);
	*pitch = width * 4;
	return shown;
}

/* the picture file's bytes from a frame's rows (the top row first, pitch
   bytes apart, width * 4 bytes of each), through the frame's ramp */
static int port_frame_picture(struct port_frame_job *job, unsigned char const *pixels, DWORD width, DWORD height,
	size_t pitch, unsigned long frame)
{
	D3DGAMMARAMP const *const ramp = port_gamma_of(frame);
	size_t bytes = (size_t)width * height * 4, row;
	unsigned char *header;
	if (job->picture_room < 54 + bytes)
	{
		unsigned char *more = realloc(job->picture, 54 + bytes);
		if (!more)
			return 0;
		job->picture = more;
		job->picture_room = 54 + bytes;
	}
	header = job->picture;
	memset(header, 0, 54);
	header[0] = 'B';
	header[1] = 'M';
	port_put32(header + 2, (DWORD)(54 + bytes));   /* the file's size */
	port_put32(header + 10, 54);           /* where the pixels start */
	port_put32(header + 14, 40);           /* the size of the picture's own header */
	port_put32(header + 18, width);
	port_put32(header + 22, height);       /* positive: the bottom row first */
	header[26] = 1;                        /* one plane */
	header[28] = 32;                       /* bits a pixel; no compression */
	port_put32(header + 34, (DWORD)bytes);
	for (row = 0; row < height; row++)
		if (ramp)
			port_gamma_row(ramp, job->picture + 54 + (size_t)(height - 1 - row) * width * 4, pixels + row * pitch, width);
		else
			memcpy(job->picture + 54 + (size_t)(height - 1 - row) * width * 4, pixels + row * pitch, (size_t)width * 4);
	job->picture_bytes = 54 + bytes;
	return 1;
}

/* a whole file with one write, under a temporary name and renamed */
static int port_file_put(char const *path, void const *bytes, size_t count, char const *mode)
{
	char temporary[1040];
	FILE *file;
	int ok;
	if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= (int)sizeof(temporary))
		return 0;
	file = fopen(temporary, mode);
	if (!file)
		return 0;
	ok = fwrite(bytes, 1, count, file) == count;
	if (fclose(file) != 0)
		ok = 0;
	if (ok && rename(temporary, path) != 0)
		ok = 0;
	if (!ok)
		remove(temporary);
	return ok;
}

/* a picture file from rows of width * 4 bytes (the window's frame file) */
static int port_frame_write(char const *path, unsigned char const *pixels, DWORD width, DWORD height)
{
	struct port_frame_job job;
	int ok;
	memset(&job, 0, sizeof(job));
	ok = port_frame_picture(&job, pixels, width, height, (size_t)width * 4, 0) &&
		port_file_put(path, job.picture, job.picture_bytes, "wb");
	free(job.picture);
	return ok;
}

/* a job's notes beside its picture */
static void port_frame_notes_write(char const *path, struct port_frame_job const *job)
{
	char name[1024];
	if (job->notes.text && snprintf(name, sizeof(name), "%s.txt", path) < (int)sizeof(name))
		port_file_put(name, job->notes.text, job->notes.used, "w");
}

/* a notes line of the numbers counted (round 344): "number: count"
   for each one counted, else "none" */
static void port_frame_unread(struct port_notes *file, char const *what, unsigned long const *counts, unsigned n)
{
	unsigned i;
	int any = 0;
	PORT_NOTE(file, "%s\t", what);
	for (i = 0; i < n; i++)
		if (counts[i])
		{
			PORT_NOTE(file, "%s%u: %lu", any ? ", " : "", i, counts[i]);
			any = 1;
		}
	PORT_NOTE(file, "%s\n", any ? "" : "none");
}

/* round 352: HALO2_PORT_FRAME_NOTES=1, the notes with no picture (read
   with HALO2_PORT_FRAME_FILE, port_frame_file_asked) */
static int port_frame_notes_only;

/* the notes of the frame being presented, as text (round 351: built in
   memory; whoever writes the frame's picture writes them beside it) */
static void port_frame_notes(struct port_notes *file, struct port_target const *target)
{
	if (!file->text)
	{
		file->text = malloc(PORT_NOTES_ROOM);
		file->room = file->text ? PORT_NOTES_ROOM : 0;
	}
	file->used = 0;
	PORT_NOTE(file, "backend\t%s\n", port_backend_name());
	PORT_NOTE(file, "frame\t%lu\n", port_graphics.swaps + 1);
	/* round 349: the flips so far (graphics_device.c's port_flip) */
	PORT_NOTE(file, "flips before this frame (the back and front buffers' memory exchanged)\t%lu\n", port_graphics.flips);
	PORT_NOTE(file, "size\t%lu x %lu\n", (unsigned long)target->width, (unsigned long)target->height);
	PORT_NOTE(file, "clears in memory\t%lu\n", port_target_counts.software_clears);
	PORT_NOTE(file, "clears by the drawing backend\t%lu\n", port_target_counts.backend_clears);
	PORT_NOTE(file, "clears not drawn (depth and stencil alone, or a target not worked on)\t%lu\n",
		port_target_counts.uncleared);
	PORT_NOTE(file, "copies of the memory to the backend's image\t%lu\n", port_target_counts.uploads);
	PORT_NOTE(file, "copies of the backend's image to the memory\t%lu\n", port_target_counts.downloads);
	/* round 349 */
	PORT_NOTE(file, "of them, by what asked: a lock, the surface found within a texture, a clear of some channels, a "
		"draw the software path took, a swizzled target's rows, a texture read from a target's memory, an image "
		"retired for another target over its memory, an image retired for room\t%lu, %lu, %lu, %lu, %lu, %lu, %lu, %lu\n", port_target_counts.downloads_by[PORT_DOWNLOAD_LOCK],
		port_target_counts.downloads_by[PORT_DOWNLOAD_FIND], port_target_counts.downloads_by[PORT_DOWNLOAD_CLEAR],
		port_target_counts.downloads_by[PORT_DOWNLOAD_SOFTWARE],
		port_target_counts.downloads_by[PORT_DOWNLOAD_SWIZZLED],
		port_target_counts.downloads_by[PORT_DOWNLOAD_TEXTURE], port_target_counts.downloads_by[PORT_DOWNLOAD_RETIRED],
		port_target_counts.downloads_by[PORT_DOWNLOAD_ROOM]);
	PORT_NOTE(file, "the game's memory handed on (its page-protection calls), the backend's images dropped then, "
		"not copied back\t%lu, %lu\n", port_target_counts.memory_handed_on, port_target_counts.images_dropped);
	PORT_NOTE(file, "of them, images whose pixels were newer than the memory (a write-back the drop kept out)\t%lu\n",
		port_target_counts.images_dropped_newer);
	/* round 350 */
	{
		unsigned long submits[3] = {0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_submit_counts(submits);
		PORT_NOTE(file, "presents whose commands went to the host device without a wait, command buffers waited for "
			"before recording into them again or for the window's frame, frames the window got from their copies "
			"(a frame behind while presents go without a wait)\t%lu, %lu, %lu\n", submits[0], submits[1], submits[2]);
	}
	/* round 351 */
	{
		unsigned long carry[7] = {0, 0, 0, 0, 0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_carry_counts(carry);
		PORT_NOTE(file, "targets that share memory: images parked with their pixels carried on the host device, images "
			"filled over carried bytes, times carried bytes came to the memory (a wait each), parked images taken up "
			"again, targets not filled because their first use cleared all of them\t%lu, %lu, %lu, %lu, %lu\n",
			carry[0], carry[1], carry[2], carry[3], carry[4]);
		PORT_NOTE(file, "copies of a target made on the host device for a draw into it that reads it as a texture\t%lu\n",
			carry[5]);
		PORT_NOTE(file, "times a ring's part was used up and the commands went on to the host device without a wait\t%lu\n",
			carry[6]);
		/* round 352 */
		{
			unsigned long depth_colour[2] = {0, 0};
			if (port_vulkan_on())
				port_vulkan_depth_colour_counts(depth_colour);
			PORT_NOTE(file, "depth buffers made colour bytes on the host device for a draw that reads them as a texture, "
				"such reads left to the way through the memory\t%lu, %lu\n", depth_colour[0], depth_colour[1]);
		}
		/* round 353 */
		{
			unsigned long raw[4] = {0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_shadow_raw_counts(raw);
			PORT_NOTE(file, "shadow maps' raw depths made on the host device for a draw that reads a depth target "
				"through the shadow compare, such reads left to the way through the memory, reads of raw depths made "
				"at an earlier draw (the map unchanged), reads of depth buffer words made at an earlier draw\t%lu, "
				"%lu, %lu, %lu\n", raw[0], raw[1], raw[2], raw[3]);
		}
		{
			unsigned long compared[4] = {0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_texture_compare_counts(compared);
			PORT_NOTE(file, "textures' bytes compared at a draw with the copy kept from their last filling, of them "
				"found changed (filled again), textures with no room for a copy (hashed), bytes the copies hold\t%lu, %lu, "
				"%lu, %lu\n", compared[0], compared[1], compared[2], compared[3]);
		}
		{
			/* round 357 (lane 2's request 7 of its round 242): the
			   memory compared with the backend's kept copies */
			unsigned long long compares[6] = {0, 0, 0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_memory_compare_counts(compares);
			PORT_NOTE(file, "the memory compared with the backend's kept copies: textures' compares at a draw and their "
				"bytes; targets' compares (at their use and the present), of them the depth buffer's (whole), of them "
				"with a change, and their bytes\t%llu, %llu, %llu, %llu, %llu, %llu\n", compares[0], compares[1],
				compares[2], compares[3], compares[4], compares[5]);
		}
		{
			/* round 357: the shapes' and pipelines' tables searched */
			unsigned long long lookups[3] = {0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_lookup_counts(lookups);
			PORT_NOTE(file, "the shapes' and the pipelines' lookups at a draw, entries passed by their key's hash, keys "
				"compared whole\t%llu, %llu, %llu\n", lookups[0], lookups[1], lookups[2]);
		}
		{
			/* round 357: the textures' compares once an epoch */
			unsigned long long epochs[4] = {0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_texture_epoch_counts(epochs);
			PORT_NOTE(file, "textures' compares left out (compared or filled in the memory's epoch, which moves on where the "
				"memory may change), with the epoch's check those it would leave out and of them with a change, the "
				"epoch\t%llu, %llu, %llu, %llu\n", epochs[0], epochs[1], epochs[2], epochs[3]);
		}
		{
			/* round 362: the busy tests (graphics_resources.c's port_busy_memory) */
			unsigned long long busy[5];
			port_busy_counts(busy);
			PORT_NOTE(file, "resources' busy tests of a texture or a surface that marked its own memory alone, the kept "
				"textures the marks marked, busy tests of the geometry's vertex words (type 0) and of any other kind that "
				"moved the whole memory's epoch, and of the vertex words that marked their first page alone\t%llu, %llu, "
				"%llu, %llu, %llu\n", busy[0], busy[1], busy[2], busy[3], busy[4]);
		}
		{
			/* round 359: the levels of detail on the flat stages alone */
			unsigned long long flat[5] = {0, 0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_flat_lod_counts(flat);
			PORT_NOTE(file, "triangles' levels of detail worked out on the flat stages alone, stages worked out at each "
				"pixel among them, of those with the logarithm for the count past level 0, with the check triangles "
				"compared and different\t%llu, %llu, %llu, %llu, %llu\n", flat[0], flat[1], flat[2], flat[3], flat[4]);
		}
		{
			/* round 367: the record's planes for the stages read alone */
			unsigned long long planes[6] = {0, 0, 0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_record_plane_counts(planes);
			PORT_NOTE(file, "triangles' planes of the coordinates over w made for the stages the shaders read alone, "
				"stages made, stages left out, triangles whose planes lane 2's call made (a number not a number), with "
				"the check triangles compared and different\t%llu, %llu, %llu, %llu, %llu, %llu\n", planes[0], planes[1],
				planes[2], planes[3], planes[4], planes[5]);
		}
		{
			/* round 368: the triangles' records in one pass */
			unsigned long long records[4] = {0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_record_wide_counts(records);
			PORT_NOTE(file, "triangles whose corners and record were written in one pass from the SSE registers, one "
				"number at a time, with the check triangles compared and different\t%llu, %llu, %llu, %llu\n", records[0],
				records[1], records[2], records[3]);
		}
		{
			/* round 360: the textures' images of bytes */
			unsigned long long bytes[4] = {0, 0, 0, 0}, fours[2] = {0, 0};
			if (port_vulkan_on())
			{
				port_vulkan_texture_byte_counts(bytes);
				port_vulkan_texture_four_counts(fours);
			}
			PORT_NOTE(file, "textures' images made of bytes, of four floats, fillings of bytes, made again of four floats "
				"(a channel not a whole number over its divisor), images made of fours, fillings of fours\t%llu, %llu, "
				"%llu, %llu, %llu, %llu\n", bytes[0], bytes[1], bytes[2], bytes[3], fours[0], fours[1]);
		}
		{
			/* round 374: the textures kept */
			unsigned long long room[4] = {0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_texture_room_counts(room);
			PORT_NOTE(file, "textures the backend has room for, the most kept at one time, the most bytes of their images, "
				"let go to make room for another\t%llu, %llu, %llu, %llu\n", room[0], room[1], room[2], room[3]);
		}
		{
			/* round 375: the blanks of a stop (graphics_device.c) */
			struct port_stop_counts stops;
			port_stop_counts_get(&stops);
			PORT_NOTE(file, "frames in which the device's calls took longer than the vertical blanks the game is given "
				"for them, the blanks held back\t%lu, %lu\n", stops.stops, stops.held);
			/* round 376 */
			PORT_NOTE(file, "times the program did not run (a PC that slept), whose vertical blanks were left out\t%lu\n",
				stops.sleeps);
		}
		{
			/* round 376: the host's device lost (graphics_vulkan.c) */
			unsigned long losses[3];
			port_vulkan_loss_counts(losses);
			PORT_NOTE(file, "graphics devices lost while the program ran, opened again, tries that failed, frames not "
				"shown for it\t%lu, %lu, %lu, %lu\n", losses[0], losses[1], losses[2], port_frames_kept_back());
		}
		/* round 375: what frames left out still draw (port_target_passed) */
		PORT_NOTE(file, "frames left out whose draws went to the host device at their own present\t%lu\n",
			port_vulkan_on() ? port_vulkan_given_left_out() : 0ul);
		{
			/* round 364: the texture table's hint */
			unsigned long long hint[4] = {0, 0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_texture_hint_counts(hint);
			PORT_NOTE(file, "textures found through the table's hint, the table searched, with the check hints compared "
				"and different\t%llu, %llu, %llu, %llu\n", hint[0], hint[1], hint[2], hint[3]);
		}
		{
			/* round 365: the pixel stage's descriptor sets */
			unsigned long long sets[3] = {0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_set_counts(sets);
			PORT_NOTE(file, "the pixel stage's descriptor sets made, kept sets taken again, pools reset\t%llu, %llu, "
				"%llu\n", sets[0], sets[1], sets[2]);
		}
		{
			/* round 365: the pixel stage's state commands */
			unsigned long long states[2] = {0, 0};
			if (port_vulkan_on())
				port_vulkan_state_counts(states);
			PORT_NOTE(file, "the pixel stage's state commands recorded, left out as already recorded\t%llu, %llu\n",
				states[0], states[1]);
		}
		{
			/* round 371: draws made as one */
			unsigned long long merged[3] = {0, 0, 0};
			if (port_vulkan_on())
				port_vulkan_merge_counts(merged);
			PORT_NOTE(file, "the pixel stage's draw commands, draws added to the one before as their state is the same "
				"(HALO2_PORT_VULKAN_MERGE), their triangles\t%llu, %llu, %llu\n", merged[0], merged[1], merged[2]);
		}
		/* round 361: whether the pixel stage's shaders read the
		   triangle's flat numbers from the subgroup's first lane, and the
		   subgroup's lanes then */
		PORT_NOTE(file, "pixel stage's shaders reading the triangle's flat numbers from the subgroup's first lane, "
			"the subgroup's lanes\t%d, %lu\n", port_vulkan_on() ? port_vulkan_first_lane() : 0,
			port_vulkan_on() ? port_vulkan_subgroup_lanes() : 0ul);
	}
	/* round 353 */
	{
		char kinds[1536];
		kinds[0] = 0;
		if (port_vulkan_on())
			port_vulkan_back_kinds_text(kinds, sizeof(kinds));
		PORT_NOTE(file, "copies back for a texture read of a target's memory, a clear of some channels or an image parked "
			"for another target over its memory, by kind\t%s\n",
			kinds[0] ? kinds : "none");
		PORT_NOTE(file, "clears of some channels drawn on the host device (no copy back)\t%lu\n",
			port_vulkan_on() ? port_vulkan_clear_some_done() : 0ul);
		PORT_NOTE(file, "depth images parked for another target over their memory with their words carried on the "
			"host device (no copy back)\t%lu\n", port_vulkan_on() ? port_vulkan_depth_carried() : 0ul);
	}
	/* round 354 */
	PORT_NOTE(file, "waits for the software path's queued draws (port_raster_finish), of them at the top of a "
		"present\t%lu, %lu\n", port_target_counts.raster_waits, port_target_counts.raster_waits_presenting);
	/* round 370 */
	{
		static char const *const names[PORT_STEPS] = {"locks", "palette locks", "busy tests of vertex memory",
			"other busy tests", "waits for a resource", "the device's busy test", "callbacks", "memory given back",
			"clears", "swizzled copies", "visibility tests", "frames for the file or the window", "checks",
			"the drawing backend"};
		char steps[1536];
		size_t used = 0;
		int i;
		for (i = 0; i < PORT_STEPS; i++)
			if (port_step_counts.waits[i] && used < sizeof(steps))
				used += (size_t)snprintf(steps + used, sizeof(steps) - used, "%s%s %lu (%lu long, %llu ms)",
					used ? ", " : "", names[i], port_step_counts.waits[i], port_step_counts.longer[i],
					port_step_counts.ns[i] / 1000000ull);
		PORT_NOTE(file, "time: waits for every queued draw by the step that asked (those of 20 us or more, their time)\t%s\n",
			used ? steps : "none");
		{
			unsigned long own[3];
			port_resource_wait_counts(own);
			PORT_NOTE(file, "locks and busy tests of vertex memory that waited for that memory's queued draws alone "
				"(HALO2_PORT_RESOURCE_WAITS), with the check compared after every draw, and different\t%lu, %lu, %lu\n",
				own[0], own[1], own[2]);
		}
	}
	PORT_NOTE(file, "triangles left out as they lie outside the draw's rectangle (HALO2_PORT_OUTSIDE), draws not made as all "
		"their triangles do\t%lu, %lu\n", port_outside_counts[0], port_outside_counts[1]);
	/* round 371 */
	{
		struct port_frames_counts frames;
		unsigned long visibility[PORT_VISIBILITY_COUNTS];
		port_frames_counts_of(&frames);
		port_visibility_counts(visibility);
		PORT_NOTE(file, "frames drawn, frames left out (HALO2_PORT_DRAW_FRAMES), the draws and clears passed over in them, "
			"those made in them as their target is kept\t%lu, %lu, %lu, %lu, %lu\n", frames.drawn, frames.left_out,
			frames.draws, frames.clears, frames.kept);
		PORT_NOTE(file, "visibility tests ended in a frame left out, reads answered with the last count known "
			"(HALO2_PORT_VISIBILITY_WAIT)\t%lu, %lu\n", visibility[8], visibility[9]);
	}
	/* round 372 */
	{
		struct port_vulkan_waits waits;
		int i, any = 0;
		port_vulkan_waits_of(&waits);
		PORT_NOTE(file, "visibility reads whose count was not taken yet: found finished, waited for with the submission that "
			"holds it, with everything given to the host device\t%lu, %lu, %lu\n", waits.settles[0], waits.settles[1],
			waits.settles[2]);
		PORT_NOTE(file, "textures let go: with nothing left that reads them, once the submission that does was finished, once "
			"everything given to the host device was, too early (never)\t%lu, %lu, %lu, %lu\n", waits.lets[0], waits.lets[1],
			waits.lets[2], waits.lets[3]);
		PORT_NOTE(file, "time: waits for everything the host device was given, by what asked (waits, ms)\t");
		for (i = 0; i < PORT_VULKAN_DRAINS; i++)
			if (waits.drains[i])
				PORT_NOTE(file, "%s%s %lu %lu", any++ ? ", " : "", waits.names[i], waits.drains[i], waits.milliseconds[i]);
		PORT_NOTE(file, "%s\n", any ? "" : "none");
	}
	PORT_NOTE(file, "frame files written\t%lu\n", port_target_counts.frames_written);
	/* round 352 */
	PORT_NOTE(file, "frame pictures\t%s\n", port_frame_notes_only ? "none: the notes alone (HALO2_PORT_FRAME_NOTES=1)" :
		"written with the notes");
	PORT_NOTE(file, "frames checked against the memory\t%lu\n", port_target_counts.frames_checked);
	PORT_NOTE(file, "frames that differed\t%lu\n", port_target_counts.frames_different);
	PORT_NOTE(file, "frames that differed by one step in a byte, in few pixels\t%lu\n", port_target_counts.frames_near);
	PORT_NOTE(file, "depth clears in memory\t%lu\n", port_target_counts.depth_software_clears);
	PORT_NOTE(file, "depth clears by the drawing backend\t%lu\n", port_target_counts.depth_backend_clears);
	PORT_NOTE(file, "depth clears not done (no depth target, or one not worked on)\t%lu\n",
		port_target_counts.depth_uncleared);
	PORT_NOTE(file, "depth buffers checked against the memory\t%lu\n", port_target_counts.depth_checked);
	PORT_NOTE(file, "depth buffers that differed\t%lu\n", port_target_counts.depth_different);
	{
		unsigned long runs, faults;
		port_program_counts(&runs, &faults);
		PORT_NOTE(file, "vertices through the vertex stage\t%lu\n", runs);
		PORT_NOTE(file, "vertex program operations not known\t%lu\n", faults);
	}
	/* round 352 */
	{
		unsigned long reused, reuse_checked, reuse_different, checked, different, four_runs, four_lanes;
		port_stream_reuse_counts(&reused, &reuse_checked, &reuse_different);
		port_program_check_counts(&checked, &different);
		port_program_four_counts(&four_runs, &four_lanes);
		PORT_NOTE(file, "vertices of draws through indices taken from the draw's earlier run of the same index, of "
			"them run again by the check, of those that differed\t%lu, %lu, %lu\n", reused, reuse_checked,
			reuse_different);
		PORT_NOTE(file, "vertices run by the decoded program and by the words' interpreter and compared (the vertex "
			"plan's check), of them that differed\t%lu, %lu\n", checked, different);
		/* round 357 */
		PORT_NOTE(file, "vertices run four at once (draws from the streams): the runs, and the vertices they ran\t"
			"%lu, %lu\n", four_runs, four_lanes);
	}
	/* round 358 */
	{
		unsigned long wide, lanes;
		port_program_wide_counts(&wide, &lanes);
		PORT_NOTE(file, "scalar steps of the runs four at once: on all four lanes at once, lane by lane\t%lu, %lu\n",
			wide, lanes);
	}
	/* round 366 */
	{
		unsigned long rows, groups, plans;
		port_program_row_counts(&rows, &groups, &plans);
		PORT_NOTE(file, "vertex blocks run in rows, by round 365's runner (HALO2_PORT_VERTEX_ROWS=0), and the rows' "
			"plans made (one a program loaded or selected and then run)\t%lu, %lu, %lu\n", rows, groups, plans);
	}
	/* round 368 */
	{
		unsigned long code[6];
		port_program_code_counts(code);
		PORT_NOTE(file, "vertex blocks run by their program's own code (HALO2_PORT_VERTEX_CODE), programs written, found "
			"again when loaded, refused, with the check blocks run by the loops too and compared, and different\t"
			"%lu, %lu, %lu, %lu, %lu, %lu\n", code[0], code[1], code[2], code[3], code[4], code[5]);
	}
	{
		unsigned long draws, checked, different;
		port_stream_plan_counts(&draws, &checked, &different);
		PORT_NOTE(file, "draws from the streams with their reads worked out once, vertices whose reads were checked "
			"(the stream plan's check), of them that differed\t%lu, %lu, %lu\n", draws, checked, different);
		/* round 368 */
		port_stream_rows_counts(&draws, &checked, &different);
		PORT_NOTE(file, "vertex blocks whose attributes were read straight into the vertex stage's rows "
			"(HALO2_PORT_STREAM_ROWS), vertices whose registers were also read at the vertex and compared (its check), of "
			"them that differed\t%lu, %lu, %lu\n", draws, checked, different);
	}
	PORT_NOTE(file, "primitives drawn in memory\t%lu\n", port_target_counts.software_draws);
	PORT_NOTE(file, "primitives drawn by the drawing backend\t%lu\n", port_target_counts.backend_draws);
	PORT_NOTE(file, "primitives not drawn (no program, no target worked on, nothing to draw)\t%lu\n",
		port_target_counts.undrawn);
	PORT_NOTE(file, "primitives drawn and clears done on a swizzled target\t%lu, %lu\n",
		port_target_counts.swizzled_draws, port_target_counts.swizzled_clears);
	PORT_NOTE(file, "of them, by the drawing backend on its image (the rest in rows, by the software path)\t%lu, %lu\n",
		port_target_counts.swizzled_backend_draws, port_target_counts.swizzled_backend_clears);
	PORT_NOTE(file, "copies of a swizzled target into rows made in the software path's queue (the rest after a wait), "
		"frames for the file copied in the queue; the queued copies' check (HALO2_PORT_SWIZZLED_QUEUE=check): copies "
		"compared, different; the queued frames' check (HALO2_PORT_FRAME_FILE_QUEUE=check): frames compared, "
		"different\t%lu, %lu, %lu, %lu, %lu, %lu\n", port_target_counts.swizzled_queued,
		port_target_counts.frames_queued, port_target_counts.swizzled_queue_checked,
		port_target_counts.swizzled_queue_different, port_target_counts.frames_queue_checked,
		port_target_counts.frames_queue_different);
	PORT_NOTE(file, "the check: images of swizzled targets compared with the memory at a frame, different, one step "
		"apart at most\t%lu, %lu, %lu\n", port_target_counts.swizzled_checked, port_target_counts.swizzled_different,
		port_target_counts.swizzled_near);
	{
		unsigned i;
		PORT_NOTE(file, "of them, by the target's shape (width x height: draws, clears)\t");
		for (i = 0; i < 8 && port_target_counts.swizzled_shapes[i].width; i++)
			PORT_NOTE(file, "%s%lu x %lu: %lu, %lu", i ? "; " : "",
				(unsigned long)port_target_counts.swizzled_shapes[i].width,
				(unsigned long)port_target_counts.swizzled_shapes[i].height,
				port_target_counts.swizzled_shapes[i].draws, port_target_counts.swizzled_shapes[i].clears);
		PORT_NOTE(file, "%s\n", port_target_counts.swizzled_shapes[0].width ? "" : "none");
	}
	PORT_NOTE(file, "draws of lines, of points (each line or point two triangles)\t%lu, %lu\n",
		port_target_counts.line_draws, port_target_counts.point_draws);
	PORT_NOTE(file, "triangles\t%lu\n", port_target_counts.triangles);
	/* round 373: with those of the queue's drawn draws the count does not
	   have yet, asked for without a wait (lane 2's round 257): before, a
	   note left them out until the next wait for every draw */
	PORT_NOTE(file, "pixels drawn in memory\t%lu\n", port_target_counts.pixels + port_raster_queued_pixels());
	{
		unsigned long places[5];
		port_target_places_counts(places);
		PORT_NOTE(file, "draws by their triangles' places (HALO2_PORT_PLACES), their triangles, handed back by the "
			"backend; with its check draws compared with the triangles written out, different\t%lu, %lu, %lu, %lu, %lu\n",
			places[0], places[1], places[2], places[3], places[4]);
	}
	PORT_NOTE(file, "draws through a stipple pattern with a hole, by the drawing backend\t%lu\n",
		port_vulkan_stipple_draws());
	{
		unsigned long read, passed;
		port_push_counts(&read, &passed);
		PORT_NOTE(file, "push words the game wrote, read\t%lu\n", read);
		PORT_NOTE(file, "of them passed over (methods not run yet)\t%lu\n", passed);
	}
	{
		unsigned long drawn, vertices, undrawn;
		port_stream_counts(&drawn, &vertices, &undrawn);
		PORT_NOTE(file, "draws from vertex streams\t%lu\n", drawn);
		PORT_NOTE(file, "vertices read from the streams\t%lu\n", vertices);
		PORT_NOTE(file, "stream draws not drawn (no table, a buffer the device cannot read, an attribute type not "
			"known)\t%lu\n", undrawn);
	}
	/* the pixel stage (graphics_pixel.c) */
	PORT_NOTE(file, "pixels through a pixel program\t%lu\n", port_pixel_counts.shaded);
	PORT_NOTE(file, "pixels blended\t%lu\n", port_pixel_counts.blended);
	PORT_NOTE(file, "pixels the alpha test kept out\t%lu\n", port_pixel_counts.alpha_tested_out);
	PORT_NOTE(file, "triangles the cull mode dropped\t%lu\n", port_pixel_counts.culled);
	PORT_NOTE(file, "draws with a texture of a format not read yet\t%lu\n", port_pixel_counts.formats_unknown);
	PORT_NOTE(file, "draws with a volume texture where a cube map is read (its first slice read as every face)\t%lu\n",
		port_pixel_counts.volume_as_cube);
	PORT_NOTE(file, "draws with a cube map where a flat texture is read (its first face read)\t%lu\n",
		port_pixel_counts.cube_faces_flat);
	PORT_NOTE(file, "draws with a flat texture where a cube map is read (read as every face)\t%lu\n",
		port_pixel_counts.flat_as_cube);
	PORT_NOTE(file, "draws with a volume where a flat texture is read (its first slice read), with a flat texture where "
		"a volume is read (read as one slice)\t%lu, %lu\n", port_pixel_counts.volume_as_flat,
		port_pixel_counts.flat_as_volume);
	PORT_NOTE(file, "draws with a stage in a texture mode not run yet\t%lu\n", port_pixel_counts.texture_modes_unknown);
	/* round 344: which modes and formats those were (number: draws) */
	port_frame_unread(file, "of them, by the stage's texture mode (mode: draws)", port_pixel_unread.modes, 32);
	port_frame_unread(file, "draws with a texture of a format not read yet, by its format code (code: draws)",
		port_pixel_unread.formats, 256);
	PORT_NOTE(file, "draws the drawing backend handed to the pixel stage\t%lu\n",
		port_pixel_counts.software_for_backend);
	PORT_NOTE(file, "pixels the depth test kept out\t%lu\n", port_pixel_counts.depth_tested_out);
	PORT_NOTE(file, "pixels outside the depth clip planes\t%lu\n", port_pixel_counts.depth_clipped);
	PORT_NOTE(file, "triangles the near plane cut (the depth test on w)\t%lu\n", port_pixel_counts.near_cut);
	PORT_NOTE(file, "triangles cut at the depth range (the depth test on z, the depth clip's bit 0)\t%lu\n",
		port_pixel_counts.depth_range_cut);
	PORT_NOTE(file, "triangles cut at the guard lines (a corner far outside the window)\t%lu\n",
		port_pixel_counts.guard_cut);
	PORT_NOTE(file, "triangles with no depth test cut at the eye's plane (a corner at or behind the eye), and left out "
		"with a corner of no finite place\t%lu, %lu\n", port_pixel_counts.eye_cut, port_pixel_counts.eye_placeless);
	PORT_NOTE(file, "triangles with a corner at or behind the eye on z without the cut at the depth range (drawn as "
		"they are)\t%lu\n", port_pixel_counts.behind_eye_z);
	PORT_NOTE(file, "draws with the stencil test on\t%lu\n", port_pixel_counts.stencil_draws);
	PORT_NOTE(file, "pixels the stencil test kept out\t%lu\n", port_pixel_counts.stencil_tested_out);
	PORT_NOTE(file, "triangles weighed through 1/w (colours and texture coordinates)\t%lu\n",
		port_pixel_counts.perspective);
	PORT_NOTE(file, "pixels read from a cube map\t%lu\n", port_pixel_counts.cube_lookups);
	PORT_NOTE(file, "pixels read through a dot-product texture mode\t%lu\n", port_pixel_counts.dot_lookups);
	PORT_NOTE(file, "pixels read from a volume\t%lu\n", port_pixel_counts.volume_lookups);
	PORT_NOTE(file, "draws that read a depth texture through the shadow compare, pixels so read\t%lu, %lu\n",
		port_pixel_counts.shadow_draws, port_pixel_counts.shadow_lookups);
	PORT_NOTE(file, "of the two, read under the minifying filter (past level 0), in memory\t%lu (%lu)\n",
		port_pixel_counts.lookups_minified, port_pixel_counts.lookups_past_level0);
	PORT_NOTE(file, "draws with fog on whose pixel program reads the fog register (the vertex program's fog factor)\t%lu\n",
		port_pixel_counts.fog_reads);
	PORT_NOTE(file, "vertices whose program wrote no fog output (the factor read as 1)\t%lu\n",
		port_pixel_counts.fog_unwritten);
	PORT_NOTE(file, "triangles that read a texture past level 0 (its mip levels)\t%lu\n",
		port_pixel_counts.past_level0);
	PORT_NOTE(file, "triangles with the level of detail worked out at each pixel (weighed through 1/w, in memory)\t%lu\n",
		port_pixel_counts.lod_per_pixel);
	PORT_NOTE(file, "pixels read from two levels weighed (the linear mip filter, in memory)\t%lu\n",
		port_pixel_counts.mip_weighed);
	PORT_NOTE(file, "draws with a level bias that is no number within 16 levels (read as 0)\t%lu\n",
		port_pixel_counts.lod_biases_unknown);
	{
		unsigned long shared;
		unsigned threads;
		port_raster_thread_counts(&shared, &threads);
		PORT_NOTE(file, "draws shared between the drawing threads (threads)\t%lu (%u)\n", shared, threads);
	}
	{
		unsigned long shaders[3];
		port_vulkan_shader_counts(shaders);
		PORT_NOTE(file, "pixel stage shapes the drawing backend's host device took as shaders (refused, past its room)"
			"\t%lu (%lu, %lu)\n", shaders[0], shaders[1], shaders[2]);
		PORT_NOTE(file, "of them, shapes that weigh a pixel's colours and coordinates in the software path's steps"
			"\t%lu\n", port_vulkan_weighing_shapes());
		PORT_NOTE(file, "of them, shapes that blend a pixel with the target's in the software path's steps"
			"\t%lu\n", port_vulkan_blending_shapes());
		PORT_NOTE(file, "of them, shapes that test the depth early, before the pixel's colours (round 355)"
			"\t%lu\n", port_vulkan_depth_reading_shapes());
	}
	{
		unsigned long c[PORT_VULKAN_PIXEL_COUNTS];
		port_vulkan_pixel_counts(c);
		PORT_NOTE(file, "draws through the drawing backend's pixel stage\t%lu\n", c[0]);
		PORT_NOTE(file, "of them, drawn in the depth buffer's pass alone (no colour written)\t%lu\n", c[30]);
		PORT_NOTE(file, "of them left to the software path: shader refused, texture, border colour, depth buffer, "
			"other\t%lu, %lu, %lu, %lu, %lu\n", c[1], c[2], c[3], c[4], c[5]);
		PORT_NOTE(file, "the backend's texture images made, texture uploads, samplers\t%lu, %lu, %lu\n", c[6], c[7], c[8]);
		PORT_NOTE(file, "the backend's pixel stage pipelines made (refused)\t%lu (%lu)\n", c[9], c[10]);
		{
			/* round 373 */
			unsigned long shapes[5];
			port_vulkan_shapes_counts(shapes);
			PORT_NOTE(file, "shapes kept from earlier runs, made ahead, taken by a draw, waited for; made at a draw"
				"\t%lu, %lu, %lu, %lu; %lu\n", shapes[0], shapes[1], shapes[2], shapes[3], shapes[4]);
		}
		{
			unsigned long code[3];
			port_vulkan_code_counts(code);
			PORT_NOTE(file, "the driver's finished code: bytes this run began with, bytes written last, times written\t%lu, "
				"%lu, %lu\n", code[0], code[1], code[2]);
		}
		{
			/* round 378 */
			unsigned long own[3];
			port_vulkan_own_counts(own);
			PORT_NOTE(file, "shapes of the game's own passes on the list, made ahead, taken by a draw\t%lu, %lu, %lu\n", own[0],
				own[1], own[2]);
		}
		{
			/* round 377 */
			struct port_vulkan_level_counts level;
			struct port_level_counts read;
			unsigned long given[5];
			port_vulkan_level_counts(&level);
			port_level_counts_of(&read);
			port_vulkan_pipeline_counts(given);
			PORT_NOTE(file, "the last level's shapes, worked out from its materials (levels so far; materials, their "
				"passes, different)\t%lu; %lu, %lu, %lu\n", level.levels, read.materials, read.passes, read.different);
			PORT_NOTE(file, "of them put on the list, there already, left out, made ahead, made before the level's first "
				"frame; ms gone through and waited\t%lu, %lu, %lu, %lu, %lu; %.1f, %.1f\n", level.told, level.had, level.over,
				level.made, level.in_time, (double)level.walk / 1000.0, (double)level.waited / 1000.0);
			PORT_NOTE(file, "the level's draws: shapes on the list, found made, drawn with an open one at first, made at the "
				"draw\t%lu, %lu, %lu, %lu\n", level.met, level.taken, level.stood, level.own);
			PORT_NOTE(file, "pipelines given back: drawn with, undrawn, an earlier level's; made again; there now, drawn "
				"with and made ahead\t%lu, %lu, %lu; %lu; %lu, %lu\n", given[0], given[1], level.unused, given[2], given[3],
				given[4]);
			{
				/* round 380 */
				unsigned long handed[2], asked[3];
				port_vulkan_level_handed(handed);
				port_vulkan_room_asks(asked);
				PORT_NOTE(file, "pipelines undrawn when their level went: taken by the next one, kept for a later one\t%lu, "
					"%lu\n", handed[0], handed[1]);
				PORT_NOTE(file, "the window's questions for a free piece of the host device's memory; those that had something "
					"let go first; those answered no\t%lu, %lu, %lu\n", asked[0], asked[1], asked[2]);
			}
		}
		PORT_NOTE(file, "checked pixels apart from the memory by one step at most, two to four, more\t%lu, %lu, %lu\n",
			c[11], c[12], c[13]);
		PORT_NOTE(file, "of the checked pixels one step apart and two to four, where the software path blended the "
			"pixel with the target's\t%lu, %lu\n", c[28], c[29]);
		PORT_NOTE(file, "frames one step apart at most in more than a few pixels (filtered and weighed colours)\t%lu\n",
			c[14]);
		PORT_NOTE(file, "depth buffers one depth step apart at most, the stencils the same (the depth from 1/w)\t%lu\n",
			c[15]);
		PORT_NOTE(file, "depths more than a step apart: where the alpha test was within a step of its reference, at the "
			"near plane's test, at the far plane, at a depth test a step apart, where the alpha test was within four "
			"steps, none of these\t%lu, %lu, %lu, %lu, %lu, %lu\n", c[17], c[18], c[19], c[20], c[21], c[22]);
		PORT_NOTE(file, "pixels of the checked depth buffers the software path decided on such a close call, in the same "
			"order\t%lu, %lu, %lu, %lu, %lu\n", c[23], c[24], c[25], c[26], c[27]);
		PORT_NOTE(file, "render targets the backend's pixel stage read as textures from their own images\t%lu\n", c[16]);
	}
	{
		/* the visibility tests (graphics_visibility.c) */
		unsigned long v[PORT_VISIBILITY_COUNTS];
		port_visibility_counts(v);
		PORT_NOTE(file, "visibility tests ended, results read, ended with no clear before\t%lu, %lu, %lu\n", v[0], v[1],
			v[7]);
		PORT_NOTE(file, "visibility results whose backend and software counts differed (the check), the largest "
			"difference\t%lu, %lu\n", v[2], v[3]);
		PORT_NOTE(file, "the backend's pixel count queries made, read; counts that came after their test was gone (a query's, or a "
			"queued draw's of the software path), lost (precise)\t%lu, %lu, %lu (%s)\n", v[4], v[5],
			v[6], port_vulkan_queries_precise() ? "yes" : "no");
	}
	{
		/* round 349: where the frames' time went (graphics_time.c); these
		   lines all start with "time:" (they differ from run to run) */
		struct port_time_totals t;
		int part, any = 0;
		port_time_totals_get(&t);
		PORT_NOTE(file, "time: frames ended, their seconds, the mean and the slowest frame in milliseconds\t%lu, %.3f, "
			"%.3f, %.3f\n", t.frames, (double)t.frame_ns * 1e-9,
			t.frames ? (double)t.frame_ns * 1e-6 / (double)t.frames : 0.0, (double)t.slowest_ns * 1e-6);
		PORT_NOTE(file, "time: the drawing thread's seconds by part (game: the game's own code)\t");
		for (part = 0; part < PORT_TIME_PARTS; part++)
			PORT_NOTE(file, "%s%s %.3f", part ? ", " : "", port_time_part_name(part), (double)t.ns[part] * 1e-9);
		PORT_NOTE(file, "\n");
		PORT_NOTE(file, "time: the waits for the host device by the part that asked (part waits seconds)\t");
		for (part = 0; part < PORT_TIME_PARTS; part++)
			if (t.waits[part])
				PORT_NOTE(file, "%s%s %lu %.3f", any++ ? ", " : "", port_time_part_name(part), t.waits[part],
					(double)t.wait_ns[part] * 1e-9);
		PORT_NOTE(file, "%s\n", any ? "" : "none");
		PORT_NOTE(file, "time: parts entered on a thread not measured\t%lu\n", t.other_threads);
	}
}

/* ---- the frame file's writer (round 351) ----

   One job at a time: the presenting thread fills port_frame_job only while
   the writer has none (port_frame_handed 0), hands it over, and does not
   touch it again until the writer has given it back. */
static pthread_mutex_t port_frame_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_frame_turn = PTHREAD_COND_INITIALIZER;   /* a job handed over, or one given back */
static struct port_frame_job port_frame_job;
static int port_frame_handed;           /* the job is the writer's: waiting for it, or being written */
static int port_frame_writer;           /* 0 not started, 1 running, -1 none: no thread could be made */

/* what HALO2_PORT_FRAME_FILE and its companions ask for, read once */
static int port_frame_asked = -1;
static char const *port_frame_path;
static unsigned long port_frame_number;  /* HALO2_PORT_FRAME_NUMBER: that frame alone */
static long long port_frame_interval;    /* nanoseconds between two files */
static int port_frame_threaded;          /* later frames by the writer */
static int port_frame_any;               /* the first frame's file is written */
static struct timespec port_frame_written;
/* the frame whose pixels come with the next present's copy from the
   Vulkan backend (0: none): its notes are in port_frame_job already */
static unsigned long port_frame_awaited;

/* round 363: what port_host_fault_stack gave the frame file's writer
   thread (1 an alternate signal stack, 0 none), -1 before it first ran;
   for the tests (port_frame_writer_fault_stack) */
static volatile int port_frame_writer_stack = -1;

int port_frame_writer_fault_stack(void)
{
	return port_frame_writer_stack;
}

static void *port_frame_writer_run(void *unused)
{
	(void)unused;
	/* round 363 (lane 12's request of its round 290): this thread's own
	   alternate signal stack first (port/runtime/host_faults.h) */
	port_frame_writer_stack = port_host_fault_stack();
	pthread_mutex_lock(&port_frame_lock);
	for (;;)
	{
		int written;
		while (!port_frame_handed)
			pthread_cond_wait(&port_frame_turn, &port_frame_lock);
		pthread_mutex_unlock(&port_frame_lock);
		written = port_file_put(port_frame_path, port_frame_job.picture, port_frame_job.picture_bytes, "wb");
		if (written)
			port_frame_notes_write(port_frame_path, &port_frame_job);
		else
		{
			/* once (not through port_graphics_note, whose table is the
			   presenting thread's) */
			static int said;
			if (!said)
				fprintf(stderr, "graphics: the frame file could not be written\n");
			said = 1;
		}
		pthread_mutex_lock(&port_frame_lock);
		port_frame_handed = 0;
		pthread_cond_broadcast(&port_frame_turn);
	}
	return NULL;
}

/* round 375 (lane 12's request of its round 308): a wait up to a time of the
   steady clock, which a change of the calendar's does not make longer or
   shorter. The Windows runtime has the call from that round on; until it is
   there for every build, the wait there is by the calendar, as before */
#ifdef _WIN32
#define PORT_FRAME_CLOCK CLOCK_REALTIME
#define port_frame_wait(until) pthread_cond_timedwait(&port_frame_turn, &port_frame_lock, until)
#else
#define PORT_FRAME_CLOCK CLOCK_MONOTONIC
#define port_frame_wait(until) pthread_cond_clockwait(&port_frame_turn, &port_frame_lock, CLOCK_MONOTONIC, until)
#endif

/* at exit: the frame the writer has is finished first (a few seconds at
   most), so no half-written temporary file is left behind */
static void port_frame_writer_finish(void)
{
	struct timespec until;
	clock_gettime(PORT_FRAME_CLOCK, &until);
	until.tv_sec += 5;
	pthread_mutex_lock(&port_frame_lock);
	while (port_frame_handed && port_frame_wait(&until) == 0)
	{
	}
	pthread_mutex_unlock(&port_frame_lock);
}

/* the writer, started when first needed; 0 when there is none */
static int port_frame_writer_ready(void)
{
	if (port_frame_writer == 0)
	{
		pthread_t thread;
		port_frame_writer = -1;
		if (pthread_create(&thread, NULL, port_frame_writer_run, NULL) == 0)
		{
			pthread_detach(thread);
			atexit(port_frame_writer_finish);
			port_frame_writer = 1;
		}
		else
			port_graphics_note("graphics: no thread for the frame file: the presenting thread writes it");
	}
	return port_frame_writer > 0;
}

static int port_frame_writer_idle(void)
{
	int idle;
	pthread_mutex_lock(&port_frame_lock);
	idle = !port_frame_handed;
	pthread_mutex_unlock(&port_frame_lock);
	return idle;
}

/* the job, filled, goes to the writer */
static void port_frame_hand(void)
{
	pthread_mutex_lock(&port_frame_lock);
	port_frame_handed = 1;
	pthread_cond_broadcast(&port_frame_turn);
	pthread_mutex_unlock(&port_frame_lock);
}

static int port_frame_file_asked(void)
{
	if (port_frame_asked < 0)
	{
		char const *value = getenv("HALO2_PORT_FRAME_NUMBER");
		char const *seconds = getenv("HALO2_PORT_FRAME_FILE_SECONDS");
		char const *thread = getenv("HALO2_PORT_FRAME_FILE_THREAD");
		char const *notes = getenv("HALO2_PORT_FRAME_NOTES");
		port_frame_path = getenv("HALO2_PORT_FRAME_FILE");
		port_frame_number = value ? strtoul(value, NULL, 10) : 0;
		port_frame_interval = 1000000000LL;
		if (seconds && *seconds)
		{
			double asked = strtod(seconds, NULL);
			if (asked >= 0.0 && asked <= 86400.0)
				port_frame_interval = (long long)(asked * 1e9);
		}
		port_frame_threaded = !(thread && thread[0] == '0' && !thread[1]);
		port_frame_notes_only = notes && notes[0] == '1' && !notes[1];
		port_frame_asked = port_frame_path && *port_frame_path;
	}
	return port_frame_asked;
}

/* round 369 (lane 2's request of its round 254): the headless device's
   frame for the writer, copied in the software path's queue between the
   draws queued before its present and after it (port_raster_copy, as the
   window's frame since lane 2's round 250), so the presenting thread does
   not wait for every queued draw when the file takes a frame (about 50 ms
   once a second on map C by lane 2's measure). The copy is whole once its
   ticket is drawn: the next present waits for that alone and hands the
   picture to the writer, with the notes kept since the frame's own
   present. Where the queue does not take the copy, the frame comes from
   the memory after a wait, as before. */
static struct
{
	unsigned char *pixels;    /* the copy: height rows of width * 4 bytes */
	size_t room;
	unsigned long ticket;
	DWORD width, height;
	int queued;               /* a copy is out: its notes are in port_frame_job */
	unsigned long frame;      /* the frame it is of */
} port_frame_queued;

/* HALO2_PORT_FRAME_FILE_QUEUE: unset or 1, the copy in the queue; 0, the
   wait and the memory, as before round 369; check, the copy in the queue,
   and then the device waits for every queued draw and compares the copy
   with the target's memory, which is that frame until the next draw
   (compared and different counted for the notes; the wait puts the
   check's run back to the old pace) */
static int port_frame_queue_on(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *v = getenv("HALO2_PORT_FRAME_FILE_QUEUE");
		on = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return on;
}

/* the check: every queued draw drawn (the copy with them), then the
   copy's rows against the target's */
static void port_frame_queued_compare(struct port_target const *target)
{
	size_t const row = (size_t)target->width * 4;
	DWORD y;
	int different = 0;
	port_raster_wait(PORT_STEP_CHECK);
	for (y = 0; y < target->height && !different; y++)
		different = memcmp(port_frame_queued.pixels + y * row, (BYTE const *)target->bits + (size_t)y * target->pitch,
			row) != 0;
	port_target_counts.frames_queue_checked++;
	if (different && !port_target_counts.frames_queue_different++)
		port_graphics_note("graphics: a frame for the file copied in the queue differs from the memory after a wait");
}

/* the queued copy, whole, to the writer (the presenting thread, at the
   present after the copy's own) */
static void port_frame_queued_hand(void)
{
	if (!port_frame_queued.queued)
		return;
	port_raster_copy_wait(port_frame_queued.ticket);
	port_frame_queued.queued = 0;
	if (port_frame_picture(&port_frame_job, port_frame_queued.pixels, port_frame_queued.width, port_frame_queued.height,
		(size_t)port_frame_queued.width * 4, port_frame_queued.frame))
		port_frame_hand();
	else
	{
		port_target_counts.frames_written--;
		port_graphics_note("graphics: the frame file could not be written");
	}
}

/* Whether this present's frame is one for the file, asked before the
   present so that the Vulkan backend's commands can carry its copy:
   0 no (no file asked, the one numbered frame, the first frame, a frame
   within the interval, a copy still awaited, the writer still busy);
   1 yes, the writer's; 2 yes, the presenting thread's (no writer). */
static int port_frame_due(void)
{
	struct timespec now;
	if (!port_frame_file_asked() || port_frame_number || !port_frame_any || port_frame_awaited ||
		port_frame_queued.queued)
		return 0;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if ((now.tv_sec - port_frame_written.tv_sec) * 1000000000LL + (now.tv_nsec - port_frame_written.tv_nsec) <
		port_frame_interval)
		return 0;
	if (port_frame_notes_only || !port_frame_threaded || !port_frame_writer_ready())
		return 2;
	return port_frame_writer_idle() ? 1 : 0;
}

/* at each present, after the backend's: DUE is port_frame_due's answer,
   COPIED whether the present's commands carry a copy of the frame */
static void port_frame_file(struct port_target const *target, int due, int copied)
{
	unsigned char *pixels;
	size_t bytes = (size_t)target->width * target->height * 4;
	if (!port_frame_file_asked())
		return;
	/* round 369: the copy queued at the present before goes to the writer
	   (no frame is due while one is out: port_frame_due) */
	port_frame_queued_hand();
	/* an awaited copy that never came (the backend went off, or the copy
	   was passed over) is let go, and the next frame due is taken */
	if (port_frame_awaited && (!port_vulkan_on() || port_graphics.swaps + 1 > port_frame_awaited + 4))
	{
		port_frame_awaited = 0;
		port_target_counts.frames_written--;
	}
	/* this frame's number: the frames presented before it, and itself */
	if (port_frame_number)
	{
		if (port_graphics.swaps + 1 != port_frame_number)
			return;
	}
	else if (port_frame_any && !due)
		return;
	/* round 369: the writer's frame on the headless device, copied in the
	   queue's order: no wait. Its notes are taken now, so the counts the
	   drawing threads add when a draw is drawn (the pixels) may leave out
	   draws still queued; every other count is this present's */
	if (due == 1 && !port_vulkan_on() && !port_frame_notes_only && !port_frame_number && port_frame_queue_on())
	{
		if (port_frame_queued.room < bytes)
		{
			unsigned char *more = realloc(port_frame_queued.pixels, bytes);
			if (more)
			{
				port_frame_queued.pixels = more;
				port_frame_queued.room = bytes;
			}
		}
		if (port_frame_queued.room >= bytes &&
			port_raster_copy(target, port_frame_queued.pixels, &port_frame_queued.ticket))
		{
			clock_gettime(CLOCK_MONOTONIC, &port_frame_written);
			port_frame_queued.queued = 1;
			port_frame_queued.frame = port_graphics.swaps + 1;
			port_frame_queued.width = target->width;
			port_frame_queued.height = target->height;
			port_target_counts.frames_written++;
			port_target_counts.frames_queued++;
			if (port_frame_queue_on() == 2)
				port_frame_queued_compare(target);
			port_frame_notes(&port_frame_job.notes, target);
			return;
		}
	}
	/* round 354: the file's pixels with every queued draw in them (lane
	   2's round 250: for a frame the file takes, where it was for every
	   present) */
	port_raster_wait(PORT_STEP_FRAME);
	if (!port_frame_number)
		clock_gettime(CLOCK_MONOTONIC, &port_frame_written);
	/* round 352: the notes alone */
	if (port_frame_notes_only)
	{
		port_frame_any = 1;
		port_target_counts.frames_written++;
		port_frame_notes(&port_frame_job.notes, target);
		port_frame_notes_write(port_frame_path, &port_frame_job);
		return;
	}
	if (due == 1)
	{
		/* the writer's frame: the notes now, in memory */
		port_target_counts.frames_written++;
		port_frame_notes(&port_frame_job.notes, target);
		if (port_vulkan_on() && copied)
		{
			/* the pixels come with the next present (port_frame_copy) */
			port_frame_awaited = port_graphics.swaps + 1;
			return;
		}
		if (!port_vulkan_on())
		{
			/* the headless device: the back buffer's memory as it is */
			if (port_frame_picture(&port_frame_job, target->bits, target->width, target->height, target->pitch,
				port_graphics.swaps + 1))
			{
				port_frame_hand();
				return;
			}
		}
		else if ((pixels = malloc(bytes)) != NULL)
		{
			/* no copy went with the present (no image yet): read back */
			int taken = port_backend_read_back_buffer(pixels, (unsigned)bytes) == bytes &&
				port_frame_picture(&port_frame_job, pixels, target->width, target->height, (size_t)target->width * 4,
					port_graphics.swaps + 1);
			free(pixels);
			if (taken)
			{
				port_frame_hand();
				return;
			}
		}
		port_target_counts.frames_written--;
		port_graphics_note("graphics: the frame file could not be written");
		return;
	}
	/* the presenting thread's: the numbered frame, the first frame, or
	   every frame when there is no writer */
	pixels = malloc(bytes);
	if (!pixels)
		return;
	if (port_backend_read_back_buffer(pixels, (unsigned)bytes) == bytes &&
		port_frame_picture(&port_frame_job, pixels, target->width, target->height, (size_t)target->width * 4,
			port_graphics.swaps + 1) &&
		port_file_put(port_frame_path, port_frame_job.picture, port_frame_job.picture_bytes, "wb"))
	{
		port_frame_any = 1;
		port_target_counts.frames_written++;
		port_frame_notes(&port_frame_job.notes, target);
		port_frame_notes_write(port_frame_path, &port_frame_job);
	}
	else
		port_graphics_note("graphics: the frame file could not be written");
	free(pixels);
}

/* round 351: a frame's copy came from the Vulkan backend (rows of width *
   4 bytes, valid during the call): when it is the frame the file awaits,
   it goes to the writer with the notes kept since that frame's present */
static void port_frame_copy(unsigned char const *pixels, DWORD width, DWORD height, unsigned long frame)
{
	if (!port_frame_awaited || frame < port_frame_awaited)
		return;
	if (frame == port_frame_awaited && port_frame_picture(&port_frame_job, pixels, width, height, (size_t)width * 4, frame))
		port_frame_hand();
	else
		port_target_counts.frames_written--;
	port_frame_awaited = 0;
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
/* round 365: whether the draws let the window take its events
   (port_target_window_answer): the window's answer at the last present
   (port_window_wanted), -1 before the first. The window's own call reads
   the clock and takes its lock before it finds there is no window, and
   the device called it at every draw and every push run (round 363): on
   map C about 35,000 times a second, the main thread's largest number of
   clock reads by far (round 365's count). A window that is not wanted at
   a present (off, failed or closed) answers nothing until the next
   present, where the window opens if it opens at all (port_window_present
   at the first frame), so the draws in between leave the call out */
static int port_window_answering = -1;
static unsigned long long port_window_answer_counts[2];   /* calls made, left out */

void port_target_window_answer(void)
{
	if (port_window_answering < 0)
		port_window_answering = port_window_wanted();
	port_window_answer_counts[!port_window_answering]++;
	if (port_window_answering)
		port_window_answer();
}

void port_target_window_answer_counts(unsigned long long counts[2])
{
	counts[0] = port_window_answer_counts[0];
	counts[1] = port_window_answer_counts[1];
}

static int port_window_show(void const *pixels, DWORD width, DWORD height, DWORD pitch, DWORD format,
	unsigned long frame)
{
	pixels = port_gamma_picture(pixels, width, height, &pitch, frame);
	if (!port_window_present(pixels, width, height, pitch, format))
		return 0;
	port_window_frame_file(pixels, width, height, pitch, frame);
	return 1;
}

static void port_window_frame(struct port_target const *target)
{
	static unsigned char *pixels;
	static size_t room;
	static unsigned long shown;
	static int queued[2];
	unsigned long number = port_graphics.swaps + 1;
	size_t bytes = (size_t)target->width * target->height * 4;
	int window = port_window_wanted();
	port_window_answering = window;
	/* round 351: the frame file takes its frames from the same copies (a
	   copy it awaits, with the window on or off) */
	if (!window && !(port_frame_awaited && port_vulkan_on()))
		return;
	if (!port_vulkan_on())
	{
		/* lane 2's round 250: the present in the queue's order. The frame
		   is copied by the software path's queue between the draws queued
		   before this present and after it (port_raster_copy: each band of
		   rows copies its own rows in its turn), so the presenting thread
		   does not wait for this frame's draws; the window gets the frame
		   before this one, whole once its copy's ticket is drawn (a frame
		   behind the present, as on the drawing backend). Where the copy
		   cannot be queued the frame comes from the memory after a wait,
		   as before. */
		static unsigned char *copies[2];
		static size_t rooms[2];
		static unsigned long tickets[2], numbers[2];
		static DWORD widths[2], heights[2], formats[2];
		unsigned which = (unsigned)(number & 1), other = which ^ 1;
		if (queued[other])
		{
			port_raster_copy_wait(tickets[other]);
			port_window_show(copies[other], widths[other], heights[other], widths[other] * 4, formats[other], numbers[other]);
			shown = numbers[other];
			queued[other] = 0;
		}
		/* round 364: a copy of this slot's last turn still queued (no
		   hand-over came between: the window was off or not open at the
		   frame after it) is waited for and dropped before its buffer is
		   used again: the queue writes it until its ticket is drawn */
		if (queued[which])
		{
			port_raster_copy_wait(tickets[which]);
			queued[which] = 0;
		}
		if (bytes > rooms[which])
		{
			unsigned char *more = realloc(copies[which], bytes);
			if (more)
			{
				copies[which] = more;
				rooms[which] = bytes;
			}
		}
		if (rooms[which] >= bytes && port_raster_copy(target, copies[which], &tickets[which]))
		{
			queued[which] = 1;
			numbers[which] = number;
			widths[which] = target->width;
			heights[which] = target->height;
			formats[which] = target->format;
			return;
		}
		port_raster_wait(PORT_STEP_FRAME);
		port_window_show(target->bits, target->width, target->height, target->pitch, target->format, number);
		shown = number;
		return;
	}
	/* round 376: the backend is on, after a time without it perhaps (a lost
	   device opened again, with every queued copy drawn): what the queue
	   copied then is older than what the window has */
	queued[0] = queued[1] = 0;
	if (port_window_copied || !window)
	{
		unsigned char const *copy;
		DWORD width, height, format;
		unsigned long frame;
		if (port_vulkan_window_frame(number, shown, &copy, &width, &height, &format, &frame))
		{
			if (window)
				port_window_show(copy, width, height, width * 4, format, frame);
			port_frame_copy(copy, width, height, frame);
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
		port_window_show(pixels, target->width, target->height, target->width * 4, target->format, number);
		shown = number;
	}
}

static void port_target_present_timed(void);

/* round 376: the devices lost by the end of the last present, and the frames
   not shown because one was lost in them */
static unsigned long port_present_losses, port_present_kept_back;

static unsigned long port_losses_now(void)
{
	unsigned long losses[3];
	port_vulkan_loss_counts(losses);
	return losses[0];
}

unsigned long port_frames_kept_back(void)
{
	return port_present_kept_back;
}

/* round 349: the present's time; the check's and the frame file's are
   parts of their own (round 350: the window's frame is in the frame
   file's part, the frame going out) */
void port_target_present(void)
{
	port_time_enter(PORT_TIME_PRESENT);
	port_target_present_timed();
	/* round 376: a lost device is opened again here, between two frames */
	port_vulkan_again();
	port_present_losses = port_losses_now();
	port_time_leave();
}

/* round 362: HALO2_PORT_VULKAN_PRESENT_EPOCH: 0, a present leaves the
   memory's epoch where it is, so a texture drawn in several frames is
   compared again only after one of the other waits; 1, a present moves
   the epoch (round 357). Round 363 makes 0 the default (unset or any
   value but 1): it is exact where the game writes no texture's memory
   between two frames without one of those waits before the write and
   after the last draw that reads that memory (a lock, an unlock, a busy
   test of that memory, a block, a callback, the device's busy test), and
   the game's code holds to that: every write of its own into a texture's memory
   follows a lock in the same function (bitmap_lock_pixels's glyphs and level
   images, placeholder_textures_create, light_transfer_set_section_offsets's curve, bink_decode_frame's
   movie frames, a palette's lock); the texture cache reads a bitmap only
   into blocks whose earlier textures were busy-tested when they went
   (texture_cache_block_delete, physical_memory_allocator_reserve); and a map's in-place
   bitmaps are read again (texture_cache_load_shared_data) only after the
   old map's going called the device's busy test (texture_cache_empty_everything), with
   no draw of that memory between. -1 not read yet */
static int port_present_epoch = -1;

/* round 371: the present of a frame left out: the frame file and the
   window have nothing new. The last drawn frame's copy goes on to them as
   soon as the host device has finished it (asked with no wait); the
   software path's queue does not say what it has finished, so its copy
   goes at the eighth such present, and a copy still out at the next
   drawn frame's present goes there first (below) */
static unsigned long port_presents_left_out;   /* since the last drawn frame's */

static void port_target_present_left_out(void)
{
	struct port_target target;
	port_presents_left_out++;
	/* round 375: what this frame drew into the targets the game keeps
	   goes to the host device now */
	if (port_vulkan_on())
		port_vulkan_give();
	port_target_window_answer();
	port_time_enter(PORT_TIME_FILE);
	if (port_vulkan_on())
	{
		if ((port_frame_awaited || port_window_answering > 0) && port_vulkan_window_ready() &&
			port_back_buffer_target(&target))
		{
			port_window_copied = 1;
			port_window_frame(&target);
		}
	}
	else if (port_presents_left_out == 8)
		port_frame_queued_hand();
	port_time_leave();
}

static void port_target_present_timed(void)
{
	struct port_target target;
	int file_due;
	if (port_frame_left_out)
	{
		port_target_present_left_out();
		return;
	}
	/* round 354: the frame holds every draw queued before the present.
	   Lane 2's round 250: nothing below reads the back buffer's memory
	   without a wait of its own (the frame file waits when it takes a
	   frame, the drawing backend before it reads the memory), so the
	   queued draws go on behind the present, in their order, and the next
	   frame's are queued after them */
	/* (and the window's hand-over takes a copy made in the queue's order,
	   or waits itself: port_window_frame) */
	/* round 357: a present ends the frame's epoch (graphics.h); round
	   363: only with HALO2_PORT_VULKAN_PRESENT_EPOCH=1 (above) */
	if (port_present_epoch < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_PRESENT_EPOCH");
		port_present_epoch = v && v[0] == '1' && !v[1];
	}
	if (port_present_epoch)
		port_memory_changes();
	if (!port_back_buffer_target(&target))
		return;
	/* round 371: after frames left out, the drawn frame before them goes
	   to the frame file and the window first, waited for if need be */
	if (port_presents_left_out && port_vulkan_on() && (port_frame_awaited || port_window_answering > 0))
	{
		port_window_copied = 1;
		port_window_frame(&target);
	}
	port_presents_left_out = 0;
	port_window_copied = 0;
	port_gamma_present();
	file_due = port_frame_due();
	/* the frame is the back buffer as the game left it: what the game
	   wrote into the memory since the backend last worked on its image
	   goes to the image now */
	if (port_vulkan_on())
	{
		struct port_target depth;
		/* round 350: with the window on, a copy of the image for it goes
		   with the frame's commands (port_window_frame below); round 351:
		   and when the frame is one for the frame file's writer */
		port_vulkan_present(&target, port_window_wanted() || (file_due == 1 && !port_frame_notes_only),
			port_graphics.swaps + 1,
			&port_window_copied);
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
	/* round 376: the device was lost in this frame, and what it had drawn of
	   it went with it: the window and the frame file keep the frame before,
	   and the next one is drawn whole, by the device or the software path */
	if (port_losses_now() != port_present_losses)
	{
		port_present_kept_back++;
		return;
	}
	port_time_enter(PORT_TIME_FILE);
	port_frame_file(&target, file_due, port_window_copied);
	port_window_frame(&target);
	port_time_leave();
}

#ifdef PORT_APP
void port_app_drain(void)
{
	port_raster_wait(PORT_STEP_FRAME);
	if (port_frame_writer > 0)
		port_frame_writer_finish();
}
#endif
