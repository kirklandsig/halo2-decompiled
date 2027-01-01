/* port/graphics/graphics_target.c describes and clears the device's color targets and depth and stencil buffers.
   Start at port_target_clear for a clear. port_target_describe, port_depth_describe and port_swizzled_describe
   say which surfaces the device can use and where their pixels are.

   The software path clears the target's own memory. The drawing backend (graphics_vulkan.c) clears its own image.
   Before the game reads or writes the memory, it gets the image's newer pixels. Before the backend uses the image
   again, it gets any changes from memory. With HALO2_PORT_GRAPHICS_CHECK the software path also
   clears memory for comparison when the backend requests it.

   Start at port_raster_wait for queued draws and port_memory_changes for texture comparisons after a write.
   port_target_passed decides which draws and clears to keep in a skipped frame. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics_target_internal.h"
#include "graphics_vulkan.h"
#include "graphics_frames.h"
#include "graphics_time.h"

struct port_target_counts port_target_counts;

/* ---- targets ----

   A target is known by where its data is, not by its header: the game makes headers of its own over the frame buffers'
   memory (frame_buffers_create has one over the depth buffer's data as a color target). */

/* Return 1 for a color format in rows with 32 bits a pixel: 0x12 or 0x1e, the twins of the game's bitmap formats 11 and 10
   (g_texture_hardware_format_table). render_device_create_basic asks for the back buffer in 6, whose twin is 0x12, and
   frame_buffers_create's views of the frame buffers carry 0x12.

   A pixel is one word, alpha in the top byte, then red, green and blue: the game clears a normal map's target to
   0x8080ff, the flat normal; screen_overlay_draw writes one word a pixel; back_buffer_swap copies frame buffer rows
   into bitmaps of formats 10 and 11 */
static int port_target_format(DWORD format)
{
	return format == 0x12 || format == 0x1e;
}

/* whether a target's pixels may lie there: in the device's video memory (the frame buffers and what the game creates
   through the device), or in the game's own physical memory, from 0x61000 up to the device's
   (physical_memory_reserve_game_range). The game has its own render targets there: render_target_create_permanent takes
   them from the top of its physical allocator, and render_target_create makes headers in rows over them
   (render_targets_initialize: one of 640 x 480, several of 320 x 240, two of 160 x 120). The scene's passes draw into
   them, and later ones read them as textures */
static int port_target_memory(DWORD physical, size_t bytes)
{
	if (port_video_contains(physical, bytes))
		return 1;
	return physical >= PORT_PHYSICAL_START && physical < PORT_VIDEO_PHYSICAL_START && bytes <= PORT_VIDEO_PHYSICAL_START - physical;
}

/* what the kinds of target below have in common: the surface's first level, its rows PITCH bytes apart */
static void port_target_describe_as(struct D3DPixelContainer const *surface, struct port_level const *level, DWORD pitch,
	DWORD format, struct port_target *out)
{
	out->physical = surface->Data;
	out->bits = (BYTE *)port_video_pointer(surface->Data);
	out->width = level->width;
	out->height = level->height;
	out->pitch = pitch;
	out->format = format;
	out->depth = 0;
	out->swizzled = 0;
}

/* Return the format of a surface in rows, or zero if it is swizzled or has no data.
   A linear 1 by 1 surface can have a zero size word.
   Neither color nor depth targets in rows use format zero. */
static inline __attribute__((always_inline)) DWORD port_row_target_format(struct D3DPixelContainer const *surface)
{
	if (!surface || !surface->Data || (!surface->Size && !port_format_linear((surface->Format >> 8) & 0xff)))
		return 0;
	return (surface->Format >> 8) & 0xff;
}

/* Describe a 32-bit target only if its rows fit the pitch and the whole image fits in memory. */
static inline __attribute__((always_inline)) int port_describe_rows(struct D3DPixelContainer const *surface,
	DWORD format, struct port_target *out)
{
	struct port_level level;
	if (!port_container_level(surface, 0, 0, &level) || level.pitch < level.width * 4 || (level.pitch & 3) ||
		!port_target_memory(surface->Data, (size_t)level.pitch * level.height))
		return 0;
	port_target_describe_as(surface, &level, level.pitch, format, out);
	return 1;
}

int port_target_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	DWORD const format = port_row_target_format(surface);
	return port_target_format(format) && port_describe_rows(surface, format, out);
}

int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out)
{
	DWORD const format = port_row_target_format(surface);
	/* The game's shadow map lives in its own physical memory but uses the same word as the depth buffer. */
	if (format != PORT_DEPTH_FORMAT && format != PORT_SHADOW_FORMAT)
		return 0;
	if (!port_describe_rows(surface, PORT_DEPTH_FORMAT, out))
		return 0;
	out->depth = 1;
	return 1;
}

/* Checks whether the surface is a swizzled color target and fills out its description in the corresponding
   linear format. Each surface describes one flat level. Its size word is zero and its format word gives
   the dimensions. Formats 0x06 and 0x07 correspond to linear formats 0x12 and 0x1e, respectively.

   small_render_targets_create makes two 64 x 64 textures. Targets 16 and 29 share the first, and 17
   uses the second. render_targets_initialize creates entries 13, 21 and 22. Each of entry 13's three
   levels has its own surface header so surface_select_with_viewport can bind any one without a depth buffer. */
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
	port_target_describe_as(surface, &level, level.width * 4, linear, out);
	out->swizzled = 1;
	return 1;
}

/* ---- the waits for the queued draws, and the memory's epoch ---- */

static struct port_step_counts port_step_counts;

/* Wait until every draw the software path has queued is drawn (graphics_queue.c's port_raster_finish), and count the
   wait under this step. The device waits before it reads or writes memory a queued draw may still write.
   For a known range it can instead call port_raster_wait_memory to wait for draws that touch that range. */
void port_raster_wait(int step)
{
	uint64_t began, took;
	port_target_counts.raster_waits++;
	port_step_counts.waits[step]++;
	/* Skip the wait if no drawing thread has started and no texture level or written
	   range has ever been kept. A level's frame asks some 2,000 times. */
	if (port_raster_unused())
		return;
	began = step == PORT_STEP_BACKEND ? 0 : port_time_clock();
	port_stop_begin();
	port_raster_finish();
	port_stop_end();
	if (!began)
		return;
	took = port_time_clock() - began;
	port_step_counts.ns[step] += took;
	if (took >= 20000)      /* 20 microseconds */
		port_step_counts.longer[step]++;
}

void port_raster_wait_counts(struct port_step_counts *out)
{
	*out = port_step_counts;
}

/* (from 1 on: 0 says "none" in a texture's entry) */
unsigned long port_memory_epoch = 1;

void port_memory_changes(void)
{
	if (!++port_memory_epoch)
		port_memory_epoch = 1;
}

/* Marks Vulkan textures whose pixels or palette overlap this range for comparison at their next draw.
   Returns the number newly marked. The global epoch stays unchanged. */
unsigned port_memory_changes_of(void const *bits, size_t bytes)
{
	return port_vulkan_on() ? port_vulkan_memory_marked(bits, bytes) : 0;
}

/* ---- a swizzled target's pixels in rows ----

   Both paths draw and clear in rows. Vulkan converts between its image and swizzled memory when it copies
   pixels. The software path copies the pixels into rows at port_swizzled_open and back into the game's
   swizzled order at port_swizzled_close.

   With Vulkan off, the software queue can do both copies in draw order. It keeps a row buffer for each of
   up to eight sizes (graphics_queue_rows.c). With Vulkan on, or when a copy cannot be queued, the device thread
   waits for queued draws and does that copy itself. */

/* One row buffer shared by all swizzled targets copied by the device thread.
   Even with the software queue on, the device thread handles both copies while a visibility test counts. */
static BYTE *port_swizzled_rows;
static size_t port_swizzled_room;

/* HALO2_PORT_SWIZZLED_QUEUE: who makes the two copies */
enum
{
	PORT_SWIZZLED_DEVICE,   /* 0: the device */
	PORT_SWIZZLED_QUEUED,   /* unset or 1: the queue */
	PORT_SWIZZLED_CHECK,    /* check: wait after each queued copy and compare the rows with swizzled memory */
	PORT_SWIZZLED_OPEN      /* open: queue the copy into rows and test the device's fallback for the copy back */
};
static int port_swizzled_queue_mode = -1;        /* not read yet */

static int port_swizzled_queue(void)
{
	if (port_swizzled_queue_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_SWIZZLED_QUEUE");
		port_swizzled_queue_mode = v && !strcmp(v, "0") ? PORT_SWIZZLED_DEVICE :
			v && !strcmp(v, "check") ? PORT_SWIZZLED_CHECK : v && !strcmp(v, "open") ? PORT_SWIZZLED_OPEN :
			PORT_SWIZZLED_QUEUED;
	}
	return port_swizzled_queue_mode;
}

/* the check: with every queued draw drawn, each pixel of the rows against the memory's word at its swizzled place */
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

int port_swizzled_open(struct port_target const *swizzled, struct port_target *rows)
{
	size_t bytes = (size_t)swizzled->width * swizzled->height * 4;
	DWORD y;
	if (!port_vulkan_on() && port_swizzled_queue() && port_raster_swizzled_open(swizzled, rows))
	{
		port_target_counts.swizzled_queued++;
		if (port_swizzled_queue_mode == PORT_SWIZZLED_CHECK)
			port_swizzled_compare(swizzled, rows->bits);
		return 1;
	}
	/* (a draw may still be queued on the device's own rows) */
	port_raster_wait(PORT_STEP_SWIZZLED);
	if (port_swizzled_room < bytes)
	{
		BYTE *more = realloc(port_swizzled_rows, bytes);
		if (!more)
			return 0;
		port_swizzled_rows = more;
		port_swizzled_room = bytes;
	}
	/* the backend's image of the target may be newer than the memory */
	if (port_vulkan_on())
		port_vulkan_memory_range(swizzled->physical, swizzled->width * swizzled->height * 4, PORT_DOWNLOAD_SWIZZLED, 1);
	for (y = 0; y < swizzled->height; y++)
		port_swizzled_row((DWORD *)swizzled->bits, y, swizzled->width, swizzled->height,
			(DWORD *)port_swizzled_rows + (size_t)y * swizzled->width, 0);
	*rows = *swizzled;
	rows->bits = port_swizzled_rows;
	return 1;
}

/* Copies the rows back to the target in swizzled order. Pass the rows that port_swizzled_open returns,
   whether they belong to the device or the queue. */
void port_swizzled_close(struct port_target const *swizzled, struct port_target const *rows)
{
	DWORD y;
	/* the queue's rows go back in its order too, after the draws queued on them. Where it does not take the copy, the
	   wait below has those draws drawn and the device copies the rows itself */
	if (rows->bits != port_swizzled_rows && port_swizzled_queue_mode != PORT_SWIZZLED_OPEN &&
		port_raster_swizzled_close(swizzled, rows))
	{
		if (port_swizzled_queue_mode == PORT_SWIZZLED_CHECK)
			port_swizzled_compare(swizzled, rows->bits);
		port_memory_changes();
		return;
	}
	port_raster_wait(PORT_STEP_SWIZZLED);
	for (y = 0; y < swizzled->height; y++)
		port_swizzled_row((DWORD *)swizzled->bits, y, swizzled->width, swizzled->height,
			(DWORD *)rows->bits + (size_t)y * swizzled->width, 1);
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

/* ---- a frame left out (graphics_frames.c) ----

   A skipped frame can still produce a texture that a later frame reads. For example, the game saves a
   scene's last picture to fade into the next scene. If the device skips that picture, the first drawn
   frame after the cut reads unwritten memory and shows a band of noise at the top of the screen.
   Targets it redraws every frame, such as the motion sensor, need no such update.

   Count frames that request each target, including drawn frames. Two frames without a request start a
   new run. In a skipped frame, keep the draws and clears for:

   - a swizzled target during the first PORT_LATE_SWIZZLED_LIMIT requests of a run, counting once per frame;
   - a linear color target on the first request, if neither of the last two drawn frames used it.
     Some targets alternate between two buffers, so we check both frames.

   Linear views of the front and back buffers are skipped. After the limit, the game may see an older picture.
   It can be more than one drawing interval old if drawn frames do not update the target.

   A late target is one in the list below, port_late_targets: a target that a later frame may read. Its entry
   holds the last frame that asked for it and the last drawn frame that asked for it. */
#define PORT_LATE_SWIZZLED_LIMIT 32
#define PORT_LATE_TARGETS 64
static struct port_late_target
{
	DWORD low, bytes;       /* its memory */
	unsigned long drawn;    /* the last drawn frame that asks for it, by the count of drawn frames. 0 means none. */
	int swizzled;
	unsigned long asked;    /* the last frame that asked for it, drawn or left out, by its present; 0 none */
	unsigned previous_request_frames;  /* in this run, allowing a one-frame gap */
	int made;               /* whether draws and clears into it are kept if that frame is skipped */
} port_late_targets[PORT_LATE_TARGETS];
static unsigned port_late_count;

/* the target's place in the list. With the list full a new one takes the place of the one asked for longest ago */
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

/* Records a request for the target and decides whether to keep drawing into it if the frame is skipped.
   Requests for it in the same frame reuse the answer while its entry remains in the list.
   drawn counts drawn frames, swaps all completed frames. */
static int port_late_target_asked(struct port_target const *target, unsigned long drawn)
{
	struct port_late_target *late = port_late_target_of(target);
	unsigned long const now = port_graphics.swaps + 1;
	if (late->asked != now)
	{
		if (late->asked && now - late->asked <= 2)
			late->previous_request_frames++;
		else
			late->previous_request_frames = 0;
		late->made = late->swizzled ? late->previous_request_frames < PORT_LATE_SWIZZLED_LIMIT :
			(!late->drawn || drawn - late->drawn > 1) && !late->previous_request_frames;
		late->asked = now;
	}
	if (!port_frame_left_out)
		late->drawn = drawn;
	return late->made;
}

/* whether the target is the back or the front buffer's memory. A swap exchanges the two. */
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
	port_frames_count_operation(kept ? PORT_FRAME_KEPT_OPERATION :
		clear ? PORT_FRAME_SKIPPED_CLEAR : PORT_FRAME_SKIPPED_DRAW);
	return !kept;
}

/* ---- the clear ----

   A clear covers the viewport; every caller passes no rectangles. When g_frame_storage.scaled requests
   viewport scaling and the main target is the frame buffer, render_target_clear first calls
   render_target_clear_full_screen if any clear flag applies. The helper sets the viewport to
   the whole 640 x 480, clears, and puts the saved viewport back.

   The flags are the graphics unit's clear word. render_target_clear makes it of the game's own flags: bit 0 gives 0xf0
   (the color), bits 1 to 4 give 0x10, 0x20, 0x40 and 0x80 (a channel each), bits 5 and 6 give 1 (the depth) and 2 (the
   stencil). */

/* the bytes of a pixel's word that the color flags cover, by the channels that the public register descriptions of the
   unit give them: red 0x10, green 0x20, blue 0x40, alpha 0x80 */
static DWORD port_clear_mask(DWORD flags)
{
	return ((flags & 0x10) ? 0x00ff0000u : 0) | ((flags & 0x20) ? 0x0000ff00u : 0) |
		((flags & 0x40) ? 0x000000ffu : 0) | ((flags & 0x80) ? 0xff000000u : 0);
}

/* Converts a clear value to the nearest 24-bit depth. Values at or below 0 and NaN give 0.
   Values at or above 1 give PORT_DEPTH_MAX. The public register descriptions express depth as a fraction
   of the largest 24-bit number. Every depth clear uses 1.0 except render_target_clear, which passes along
   its caller's value. */
DWORD port_depth_of(float z)
{
	if (!(z > 0.0f))
		return 0;
	if (z >= 1.0f)
		return PORT_DEPTH_MAX;
	return (DWORD)((double)z * PORT_DEPTH_MAX + 0.5);
}

/* the software clear: the masked bytes of every pixel of the rectangle */
static void port_software_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD mask, D3DCOLOR color)
{
	DWORD row, column;
	/* The clear follows earlier draws in the queue. The caller may wait for a free place. */
	if (port_raster_clear(target, x, y, width, height, mask, color))
	{
		port_memory_changes();
		return;
	}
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

/* the depth (flag 1) and the stencil (flag 2) within the viewport: in the memory, or by the backend on its image, which
   clears either and keeps the other */
static void port_depth_clear(DWORD flags, float z, DWORD stencil)
{
	struct port_target target;
	DWORD aspects = flags & 3, word, mask, x0, y0, x1, y1;
	if (!aspects)
		return;
	if (!port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &target))
	{
		/* The depth target is missing or its header, pitch or memory range is unusable. */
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

/* The color part on a swizzled target; 0 with no memory for its copy in rows. The backend can clear its image when
   the clear writes the whole word. The copy in rows is for the check's twin, for a clear of some channels and for the
   software path */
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
		port_target_counts.swizzled_clears++;
	}
	if (done != 1)
	{
		if (!port_swizzled_open(target, &rows))
			return 0;
		port_software_clear(&rows, x0, y0, x1 - x0, y1 - y0, mask, color);
		port_swizzled_close(target, &rows);
		port_target_counts.software_clears++;
	}
	if (!done)
		port_target_counts.swizzled_clears++;
	port_swizzled_count(target, 1);
	return 1;
}

/* Requests a color clear on the Vulkan image, with a clear for all channels or a masked draw for some.
   at holds the left, top, right and bottom edges. Returns 0 if the caller must clear memory for the check
   or because Vulkan did not handle the clear. */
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
		/* the memory is cleared, and the image's pixels come there first */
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
	if (port_frames_fewer && port_target_passed(1))
		return;
	port_depth_clear(flags, z, stencil);
	if (!mask || !port_target_describe(surface, &target))
	{
		/* Count a missing color request, an unsupported target or a failed allocation for swizzled rows. */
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
		/* the whole container, as another target's image may lie over a later face, level or row of it */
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

/* ---- the counts, for the tests (graphics_test_calls.h) ---- */

/* Gives the draw and clear counts for swizzled targets of this size, both zero if the size is unrecorded. */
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

/* Gives the backend's draws and clears on swizzled targets, the other draws and clears, and the check's counts. */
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

/* Returns a mask of the targets the surface header describes without reading pixels.
   Bit 1 (value 2) means a usable color target in rows. Bit 0 (value 1) means a usable depth target.
   Zero means neither. */
int port_surface_taken(void const *surface)
{
	struct port_target target;
	return (port_depth_describe((struct D3DPixelContainer const *)surface, &target) ? 1 : 0) |
		(port_target_describe((struct D3DPixelContainer const *)surface, &target) ? 2 : 0);
}

/* The next three functions report depth counts, draw counts and backend counts.
   Each waits for all queued draws to finish before reading the counts. */
void port_backend_depth_counts(unsigned long counts[5])
{
	port_raster_wait(PORT_STEP_CHECK);
	counts[0] = port_target_counts.depth_software_clears;
	counts[1] = port_target_counts.depth_backend_clears;
	counts[2] = port_target_counts.depth_uncleared;
	counts[3] = port_target_counts.depth_checked;
	counts[4] = port_target_counts.depth_different;
}

void port_backend_draw_counts(unsigned long counts[10])
{
	port_raster_wait(PORT_STEP_CHECK);
	counts[0] = port_target_counts.software_draws;
	counts[1] = port_target_counts.backend_draws;
	counts[2] = port_target_counts.undrawn;
	counts[3] = port_target_counts.triangles;
	counts[4] = port_target_counts.pixels;
	port_program_counts(&counts[5], &counts[6]);
	counts[7] = port_target_counts.frames_one_step_off;
	port_push_counts(&counts[8], &counts[9]);
}

void port_backend_counts(unsigned long counts[PORT_BACKEND_COUNTS])
{
	port_raster_wait(PORT_STEP_CHECK);
	counts[PORT_BACKEND_FRAMES_CHECKED] = port_target_counts.frames_checked;
	counts[PORT_BACKEND_FRAMES_DIFFERENT] = port_target_counts.frames_different;
	counts[0] = port_target_counts.software_clears;
	counts[1] = port_target_counts.backend_clears;
	counts[2] = port_target_counts.uncleared;
	counts[3] = port_target_counts.uploads;
	counts[4] = port_target_counts.downloads;
	counts[5] = port_target_counts.frames_written;
}
