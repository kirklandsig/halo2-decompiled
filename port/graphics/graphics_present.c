/* port/graphics/graphics_present.c sends finished frames to the window
   (port/window) and the frame file (graphics_frame_file.c). The pixels
   come from memory or the drawing backend's image. Each frame uses the
   brightness curve the game last set when it presented that frame.

   Start at port_target_present. port_target_present_drawn handles a new
   picture. port_target_present_left_out can deliver a pending copy of an
   earlier picture when the game skips a frame. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_present.h"
#include "graphics_vulkan.h"
#include "graphics_look.h"
#include "graphics_frames.h"
#include "graphics_second.h"
#include "graphics_time.h"
#include "../window/window.h"
#ifdef PORT_ANDROID_APP
#include "../android/host/screen.h"
#include "../window/window_backend.h"

int port_android_direct_picture(void);
int port_vulkan_direct(struct port_target const *target, D3DGAMMARAMP const *curve);
#endif

/* ---- the back buffer and the depth buffer ---- */

static int port_back_buffer_target(struct port_target *out)
{
	return port_graphics.exists && port_graphics.back_buffer &&
		port_target_describe(&port_graphics.back_buffer->header.container, out);
}

static int port_depth_buffer_target(struct port_target *out)
{
	return port_graphics.exists && port_graphics.depth_buffer &&
		port_depth_describe(&port_graphics.depth_buffer->header.container, out);
}

/* Copy the target into rows of width * 4 bytes and return the byte count.
   Return 0 if out is NULL or the rows do not fit.
   First try the backend's image after sending it newer pixels from the
   game's writes and the software draws. Use memory if there is no image.
   If the device failed during the read, memory may still hold an older frame. */
static unsigned port_target_read(struct port_target const *target, unsigned char *out, unsigned room)
{
	size_t const row = (size_t)target->width * 4, bytes = row * target->height;
	DWORD y;
	if (!out || room < bytes)
		return 0;
	if (port_vulkan_on())
	{
		if (port_vulkan_sync(target) && port_vulkan_read(target, out))
			return (unsigned)bytes;
		if (!port_vulkan_on())
			return 0;
	}
	for (y = 0; y < target->height; y++)
		memcpy(out + y * row, target->bits + (size_t)y * target->pitch, row);
	return (unsigned)bytes;
}

/* Read the back buffer or depth buffer and return the number of bytes
   copied, or 0 if the read fails. Wait for all queued draws first, as
   the game's reads do. Tests can call these functions without a preceding
   device call. */
unsigned port_backend_read_back_buffer(unsigned char *pixels, unsigned room)
{
	struct port_target target;
	port_raster_wait(PORT_STEP_CHECK);
	return port_back_buffer_target(&target) ? port_target_read(&target, pixels, room) : 0;
}

unsigned port_backend_read_depth_buffer(unsigned char *words, unsigned room)
{
	struct port_target target;
	port_raster_wait(PORT_STEP_CHECK);
	return port_depth_buffer_target(&target) ? port_target_read(&target, words, room) : 0;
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

/* ---- the gamma ramp ---- */

/* the gamma ramp (D3DDevice_SetGammaRamp) works on the picture that is
   shown, never on the back buffer's memory. The window and the frame file
   can be handed a frame a few presents late, so each drawn frame keeps
   its ramp by number (port_gamma_present). bent is 1 if the
   game set a ramp that changes at least one channel value */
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

D3DGAMMARAMP const *port_gamma_of(unsigned long frame)
{
	return frame && port_gamma_kept[frame % PORT_GAMMA_KEPT].bent ? &port_gamma_kept[frame % PORT_GAMMA_KEPT].ramp : NULL;
}

void port_gamma_row(D3DGAMMARAMP const *ramp, unsigned char *to, unsigned char const *from, DWORD width)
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

/* Return 1 if the buffer can hold BYTES, keeping the old buffer and capacity on failure. */
int port_grow_pixels(unsigned char **pixels, size_t *room, size_t bytes)
{
	unsigned char *more;
	if (bytes <= *room)
		return 1;
	more = realloc(*pixels, bytes);
	if (!more)
		return 0;
	*pixels = more;
	*room = bytes;
	return 1;
}

/* Return the frame with its gamma ramp applied and set *pitch to
   width * 4. The next call can reuse or replace the shared buffer.
   If there is no ramp or the buffer cannot grow, return the original
   pixels and leave *pitch unchanged. */
static void const *port_gamma_picture(void const *pixels, DWORD width, DWORD height, DWORD *pitch, unsigned long frame)
{
	static unsigned char *shown;
	static size_t room;
	D3DGAMMARAMP const *ramp = port_gamma_of(frame);
	size_t const bytes = (size_t)width * height * 4;
	DWORD row;
	if (!ramp || !port_grow_pixels(&shown, &room, bytes))
		return pixels;
	for (row = 0; row < height; row++)
		port_gamma_row(ramp, shown + (size_t)row * width * 4, (unsigned char const *)pixels + (size_t)row * *pitch, width);
	*pitch = width * 4;
	return shown;
}

/* ---- the window (port/window) ----

   The game thread hands it drawn frames before the flip. It is off unless HALO2_PORT_WINDOW is 1,
   except on Android where it is on unless the setting is 0. With the window off, only the frame file can need a
   copy here. The window shows only the device's two linear 32-bit color formats (the back buffer's) and never fails
   the caller. */

/* Whether to answer window events, or -1 before the first check here. port_target_window_answer reads it to decide
   whether to let the window take its waiting events (port_window_answer). The draws and push runs come there tens of
   thousands of times a second. When the window was not wanted (off, failed or closed) that call is left out: a window
   opens only at a present (port_window_present) */
static int port_window_answering = -1;
static unsigned long long port_window_answer_counts[2];   /* calls made, left out */

static int port_window_last_wanted(void)
{
	return __atomic_load_n(&port_window_answering, __ATOMIC_RELAXED);
}

void port_target_window_answer(void)
{
	/* (the window is the game's thread's) */
	if (port_second_here())
		return;
	int answering = port_window_last_wanted();
	if (answering < 0)
	{
		answering = port_window_wanted();
		__atomic_store_n(&port_window_answering, answering, __ATOMIC_RELAXED);
	}
	port_window_answer_counts[!answering]++;
	if (answering)
		port_window_answer();
}

void port_target_window_answer_counts(unsigned long long counts[2])
{
	counts[0] = port_window_answer_counts[0];
	counts[1] = port_window_answer_counts[1];
}

struct port_window_delivery
{
	void const *pixels;
	DWORD width, height, pitch, format;
	int shown;
#ifdef PORT_ANDROID_APP
	D3DGAMMARAMP const *curve;
#endif
};

#ifdef PORT_ANDROID_APP
/* Keep corrected rows while checking for the first visible picture
   and for a window capture. Otherwise lend the window the saved curve. */
static int port_window_lend_curve(struct port_window_delivery *picture, unsigned long frame)
{
	static unsigned long capture;
	static int asked;
	if (!asked)
	{
		char const *path = getenv("HALO2_PORT_WINDOW_FRAME_FILE");
		if (path && *path)
			capture = port_frame_requested_number();
		asked = 1;
	}
	if (frame == capture || port_android_waiting_for_picture())
		return 0;
	picture->curve = port_gamma_of(frame);
	return 1;
}

static void port_window_deliver(void *argument)
{
	struct port_window_delivery *p = argument;
	if (p->curve)
	{
		struct port_curve const curve = {p->curve->blue, p->curve->green, p->curve->red};
		p->shown = port_android_present(p->pixels, p->width, p->height, p->pitch, p->format, &curve);
		return;
	}
	p->shown = port_window_present(p->pixels, p->width, p->height, p->pitch, p->format);
}

/* The app keeps window lines in its report. Count only pictures the
   window accepted, including uploads before the first visible frame. */
static void port_window_route(int direct)
{
	static unsigned long shown[2];
	static int last = -1;
	shown[direct]++;
	if (last != direct || (shown[0] + shown[1]) % 600 == 0)
		fprintf(stderr, "window: showing pictures, %lu uploaded, %lu direct\n", shown[0], shown[1]);
	last = direct;
}

static void port_window_uploaded(struct port_window_delivery const *picture, unsigned long frame)
{
	port_window_route(0);
	port_android_shown(frame, picture->pixels, picture->width, picture->height, picture->pitch);
}
#else
static int port_window_lend_curve(struct port_window_delivery *picture, unsigned long frame)
{
	(void)picture;
	(void)frame;
	return 0;
}

static void port_window_deliver(void *argument)
{
	struct port_window_delivery *p = argument;
	p->shown = port_window_present(p->pixels, p->width, p->height, p->pitch, p->format);
}

static void port_window_uploaded(struct port_window_delivery const *picture, unsigned long frame)
{
	(void)picture;
	(void)frame;
}
#endif

/* Apply the frame's gamma ramp and record the frame only if the window accepts it. */
static void port_window_show(void const *pixels, DWORD width, DWORD height, DWORD pitch, DWORD format,
	unsigned long frame)
{
	struct port_window_delivery picture = {.pixels = pixels, .width = width, .height = height, .pitch = pitch,
		.format = format};
	if (!port_window_lend_curve(&picture, frame))
		picture.pixels = port_gamma_picture(pixels, width, height, &picture.pitch, frame);
	/* Even on Android, showing the frame checks for a pending close
	   and may have to ask the game to leave its level. */
	if (port_second_here())
	{
		port_time_enter(PORT_TIME_GAME); /* reader idle during the loan */
		port_second_show_window(port_window_deliver, &picture);
		port_time_leave();
	}
	else
		port_window_deliver(&picture);
	if (!picture.shown)
		return;
	port_window_uploaded(&picture, frame);
	port_window_frame_file(picture.pixels, width, height, picture.pitch, frame);
}

/* The software path's frames for the window, in the queue's order. The frame
   is copied by the queue between the draws queued before this present and
   after it (port_raster_copy: each band of rows copies its own rows in its
   turn). Before queuing this copy, show any pending frame in the other
   slot, waiting for its ticket if necessary. Normally that frame is one
   present behind, as on the drawing backend. */
static struct port_window_copy
{
	unsigned char *pixels;
	size_t room;
	unsigned long ticket, number;
	DWORD width, height, format;
	int queued;
} port_window_copies[2];
static unsigned long port_window_taken;  /* the last frame taken for the window or the backend's file copy */

static void port_window_frame_queued(struct port_target const *target, unsigned long number, size_t bytes)
{
	struct port_window_copy *copy = &port_window_copies[number & 1], *before = &port_window_copies[~number & 1];
	if (before->queued)
	{
		port_raster_copy_wait(before->ticket);
		port_window_show(before->pixels, before->width, before->height, before->width * 4, before->format, before->number);
		port_window_taken = before->number;
		before->queued = 0;
	}
	/* Skipped presents can leave this slot's last copy queued. Wait
	   for its ticket before dropping it and reusing its buffer. */
	if (copy->queued)
	{
		port_raster_copy_wait(copy->ticket);
		copy->queued = 0;
	}
	if (port_grow_pixels(&copy->pixels, &copy->room, bytes) &&
		port_raster_copy(target, copy->pixels, &copy->ticket))
	{
		copy->queued = 1;
		copy->number = number;
		copy->width = target->width;
		copy->height = target->height;
		copy->format = target->format;
		return;
	}
	/* no copy could be queued: the frame from the memory, after a wait */
	port_raster_wait(PORT_STEP_FRAME);
	port_window_show(target->bits, target->width, target->height, target->pitch, target->format, number);
	port_window_taken = number;
}

/* the drawing backend's frame for the window and for the frame file. The backend copies the image into host memory
   (port_vulkan_present). Take the newest earlier copy still due, waited for if need be, or this present's own if
   already finished. The window normally runs a frame behind while presents go without a wait. */
static void port_window_frame_copied(unsigned long number, int window)
{
	unsigned char const *copy;
	DWORD width, height, format;
	unsigned long frame;
	if (!port_vulkan_window_frame(number, port_window_taken, &copy, &width, &height, &format, &frame))
		return;
	if (window)
		port_window_show(copy, width, height, width * 4, format, frame);
	port_frame_copy(copy, width, height, frame);
	port_vulkan_window_shown();
	port_window_taken = frame;
}

/* the frame read back with a wait, where the present's commands carried no copy of it (no image yet, or the
   backend could not make the copy) */
static void port_window_frame_read(struct port_target const *target, unsigned long number, size_t bytes)
{
	static unsigned char *pixels;
	static size_t room;
	if (!port_grow_pixels(&pixels, &room, bytes))
		return;
	if (port_backend_read_back_buffer(pixels, (unsigned)room) != bytes)
		return;
	port_window_show(pixels, target->width, target->height, target->width * 4, target->format, number);
	port_window_taken = number;
}

/* Deliver a frame to the window or the frame file. With Vulkan, collect_copy
   tells us to collect a copy the backend has already submitted. It may
   be from an earlier present. With the window off, we still collect a
   copy if the frame file awaits one. */
static void port_window_frame(struct port_target const *target, int collect_copy)
{
	unsigned long const number = port_graphics.swaps + 1;
	size_t const bytes = (size_t)target->width * target->height * 4;
	int const window = port_window_wanted();
	__atomic_store_n(&port_window_answering, window, __ATOMIC_RELAXED);
	/* (the frame file can use the same Vulkan copies, with the window on or off) */
	if (!window && !(port_frame_file_awaits() && port_vulkan_on()))
		return;
	if (!port_vulkan_on())
	{
		port_window_frame_queued(target, number, bytes);
		return;
	}
	/* the backend is on, after a time without it perhaps (a lost device opened again, with every queued copy drawn):
	   drop any software copies still waiting for the window */
	port_window_copies[0].queued = port_window_copies[1].queued = 0;
	if (collect_copy || !window)
		port_window_frame_copied(number, window);
	else
		port_window_frame_read(target, number, bytes);
}

/* ---- the present ---- */

/* the devices lost by the end of the last present, and the frames not shown because one was lost in them */
static unsigned long port_present_losses, port_present_kept_back;
static unsigned long port_presents_left_out;   /* since the last drawn frame's */

static unsigned long port_losses_now(void)
{
	unsigned long losses[3];
	port_vulkan_loss_counts(losses);
	return losses[0];
}

int port_present_lost(void)
{
	return port_losses_now() != port_present_losses;
}

unsigned long port_frames_kept_back(void)
{
	return port_present_kept_back;
}

/* Handle a skipped frame and deliver pending copies of the last drawn
   frame. There is no new picture for the frame file or the window.
   Check for finished backend copies without waiting and deliver them
   to both as needed.
   The software path does not check whether its copies are ready.
   It hands the file copy to the writer at the eighth skipped present.
   At the next drawn frame, port_window_frame_queued shows the pending
   window copy if it occupies the other slot. If the new frame needs
   the same slot, it waits for the old copy and drops it. */
static void port_target_present_left_out(void)
{
	struct port_target target;
	port_presents_left_out++;
	/* what this frame drew into the targets the game keeps goes to the
	   host device now */
	if (port_vulkan_on())
		port_vulkan_give();
	port_target_window_answer();
	port_time_enter(PORT_TIME_FILE);
	if (port_vulkan_on())
	{
		if ((port_frame_file_awaits() || port_window_last_wanted() > 0) && port_vulkan_window_ready() &&
			port_back_buffer_target(&target))
			port_window_frame(&target, 1);
	}
	else if (port_presents_left_out == 8)
		port_frame_queued_hand();
	port_time_leave();
}

/* Bring the drawing backend's image up to date with what the game wrote into the memory, and submit the frame's
   commands. Return 1 when these commands carry a copy of the image, for the window or for the frame file's writer.
   With the check on, compare the depth buffer and the swizzled targets with the memory too. */
static int port_present_backend(struct port_target const *target, enum port_frame_due due)
{
	struct port_target depth;
	int copied = 0;
	port_vulkan_present(target, port_window_wanted() || due == PORT_FRAME_FOR_WRITER, port_graphics.swaps + 1, &copied);
	if (!port_vulkan_checking())
		return copied;
	if (port_depth_buffer_target(&depth))
		port_vulkan_settle(&depth);
	port_time_enter(PORT_TIME_CHECK);
	port_vulkan_check_swizzled();
	port_time_leave();
	return copied;
}

#ifdef PORT_ANDROID_APP
/* Use the same handoff as for pixels. The reader has finished the last
   draw and holds no lock while the game thread records and submits the
   window commands. Keep the close and save checks on the game thread. */
struct port_direct_delivery
{
	struct port_target const *target;
	unsigned long number;
	int shown;
};

static void port_direct_deliver(void *argument)
{
	struct port_direct_delivery *picture = argument;
	picture->shown = port_vulkan_direct(picture->target, port_gamma_of(picture->number));
	if (picture->shown > 0)
	{
		port_window_answer();
		port_window_room_step(port_window_clock());
	}
}

static int port_direct_window(struct port_target const *target)
{
	static int asked = -1;
	if (asked < 0)
	{
		char const *value = getenv("HALO2_PORT_WINDOW_DIRECT");
		/* Captures and checksums inspect the actual delivered rows. */
		char const *capture = getenv("HALO2_PORT_WINDOW_FRAME_FILE");
		char const *counts = getenv("HALO2_PORT_WINDOW_COUNTS");
		char const *file = getenv("HALO2_PORT_FRAME_FILE");
		asked = value && !strcmp(value, "1") && !(capture && *capture) &&
			!(counts && strtoul(counts, NULL, 10)) && !(file && *file);
	}
	if (!asked || !port_android_direct_picture() || !port_window_wanted() ||
		(target->format != PORT_WINDOW_FORMAT_LINEAR_ARGB8888 && target->format != PORT_WINDOW_FORMAT_LINEAR_XRGB8888))
		return 0;
	struct port_direct_delivery picture = {target, port_graphics.swaps + 1, 0};
	if (port_second_here())
	{
		port_time_enter(PORT_TIME_GAME);
		port_second_show_window(port_direct_deliver, &picture);
		port_time_leave();
	}
	else
		port_direct_deliver(&picture);
	if (picture.shown > 0)
	{
		/* An outstanding upload from the first-picture check must never
		   appear after this newer picture. */
		if (picture.shown == 1)
			port_window_route(1);
		port_window_taken = picture.number;
		port_window_copies[0].queued = port_window_copies[1].queued = 0;
		__atomic_store_n(&port_window_answering, 1, __ATOMIC_RELAXED);
	}
	return picture.shown;
}

/* Return 1 if the window took this present, including a skipped picture.
   Otherwise report whether the usual delivery has a copy to collect. */
static int port_present_on_card(struct port_target const *target, enum port_frame_due due, int *copied)
{
	int const direct = port_direct_window(target);
	if (direct > 0)
		return 1;
	if (!port_vulkan_on())
		return 0;
	if (direct < 0)
	{
		/* Retry this very frame. No older copy and no wait on the
		   next frame for a copy that may never be collected. */
		port_graphics_note("window: direct presentation failed, retrying with an upload");
		port_vulkan_present(target, 0, port_graphics.swaps + 1, copied);
	}
	else
		*copied = port_present_backend(target, due);
	return 0;
}
#else
static int port_present_on_card(struct port_target const *target, enum port_frame_due due, int *copied)
{
	*copied = port_present_backend(target, due);
	return 0;
}
#endif

/* Present a drawn frame. Direct window delivery comes before the
   loss check that can withhold the usual window and file delivery.
   The frame includes every draw queued before this present. The backend
   waits before reading the back buffer's memory. The file and the window
   also wait unless the queue makes their copies in draw order.
   While those draws run, the game can present the frame and append
   the next frame's draws to the queue. */
static void port_target_present_drawn(void)
{
	struct port_target target;
	enum port_frame_due due;
	int copied = 0;
	if (!port_back_buffer_target(&target))
		return;
	/* After skipped frames, collect the pending Vulkan copy first if the
	   file or window needs it. Wait if necessary. On the software path,
	   port_window_frame_queued shows the old window copy or drops it
	   if the new frame needs the same slot. */
	if (port_presents_left_out && port_vulkan_on() && (port_frame_file_awaits() || port_window_last_wanted() > 0))
		port_window_frame(&target, 1);
	port_presents_left_out = 0;
	port_gamma_present();
	due = port_frame_due();
	int const on_card = port_vulkan_on();
	if (on_card && port_present_on_card(&target, due, &copied))
		return;
	/* A loss since the last present may have cost us some of this frame.
	   Leave the window and the frame file with their last frame. */
	if (!port_present_lost())
	{
		port_time_enter(PORT_TIME_FILE);
		port_frame_file(&target, due, copied);
		/* A capture can lose the device before the window reads the same frame. */
		if (!port_present_lost() && (!on_card || port_vulkan_on()))
			port_window_frame(&target, copied);
		port_time_leave();
	}
	if (port_present_lost())
		port_present_kept_back++;
}

int port_film_came_last;

/* The movie player tells the input code when a film opens and closes.
   Tests that omit the runtime have no film player. */
extern int port_gamepad_film_shown(void) __attribute__((weak));

int port_film_on_screen(void)
{
	return port_gamepad_film_shown && port_gamepad_film_shown();
}

/* Handle the game's present for a drawn or skipped frame. Give Vulkan
   a chance to reopen a lost device before the next frame.
   The check and the frame file have separate timers. The file timer
   here covers the usual window delivery, but excludes direct delivery
   and the first collection after skipped presents. */
void port_target_present(void)
{
	port_time_enter(PORT_TIME_PRESENT);
	if (port_frame_left_out)
		port_target_present_left_out();
	else
		port_target_present_drawn();
	unsigned const presses = port_window_look_presses();
	if (presses)
		port_look_present(presses, !port_frame_left_out && !port_present_lost());
	if (!port_second_here())
	{
		port_present_complete();
		port_film_came_last |= port_film_on_screen();
	}
	port_time_leave();
}

/* Reopening can change cards and start preparing shapes. Only the game
   thread does that, after the reader gives back the device. */
void port_present_complete(void)
{
	port_vulkan_again();
	port_present_losses = port_losses_now();
}

#ifdef PORT_APP
#ifdef __ANDROID__
static void port_app_save_programs(void)
{
	port_android_keep_programs();
}
#else
static void port_app_save_programs(void)
{
}
#endif

/* Finish the queued software draws before the app pauses (port_app_frame).
   Then wait for the frame file's writer (port_frame_file_finish).
   This does not wait for Vulkan draws to finish. */
void port_app_drain(void)
{
	port_app_save_programs();
	port_raster_wait(PORT_STEP_FRAME);
	port_frame_file_finish();
}
#endif
