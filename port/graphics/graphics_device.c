/* port/graphics/graphics_device.c: creates, resets and releases the graphics
   device and handles its drawing targets and presentation settings.
   Start at port_Direct3D_CreateDevice to see how the device gets its back,
   front and depth buffers. Follow port_D3DDevice_Swap to see how a frame
   reaches the presentation layer (graphics_present.c) and when the buffers
   change places. The presentation layer shows frames when the window is on.
   The first section runs the device's vertical blank thread at the requested
   rate. The last section handles surfaces, targets, the viewport and clears. */

#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_vulkan.h"
#include "graphics_frames.h"
#include "graphics_second.h"
#include "graphics_time.h"
#include "graphics_passed.h"
#include "../sound/waits.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */

struct port_graphics_state port_graphics;

/* ---- the vertical blank ---- */

/* main_frame_timing_reset hands the device main_vblank_callback (a C call), which counts the blanks in
   g_vertical_blank_counts.current (render_device_count_vblanks) and compares the data's word +4 with the
   one it saw last, counting the blanks between presented frames. main_time_wait_for_vblank sleeps
   until one blank before its target. The device's thread calls the callback for each blank it gives
   the game, with +0 the blank's number and +4 the number of swaps (D3DDevice_Swap). */
static pthread_t port_vblank_thread;
static int port_vblank_running;
static volatile int port_vblank_stopping;
static port_d3dvblankcallback volatile port_vblank_callback;
static D3DVBLANKDATA port_vblank_data;

/* the blanks the thread has counted, and the one assigned to the last
   paced swap, for D3DDevice_Swap's pace */
static pthread_mutex_t port_blank_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_blank_signal = PTHREAD_COND_INITIALIZER;
/* the same lock's: the thread has finished with a blank, callback or none */
static pthread_cond_t port_blank_told = PTHREAD_COND_INITIALIZER;
/* (the tests start the count just below 2^32: PORT_BLANKS_FROM) */
#ifndef PORT_BLANKS_FROM
#define PORT_BLANKS_FROM 0
#endif
static unsigned long port_blanks = PORT_BLANKS_FROM;
static unsigned long port_pacing_blank = PORT_BLANKS_FROM;

/* What port_host_fault_stack reports for the vertical blank thread, or -1
   before the thread first runs, for the tests (port_vblank_fault_stack).
   On Linux, 1 means the thread has room for a fault report. On Windows,
   1 means the startup code that requests room is present. */
static volatile int port_vblank_stack = -1;

int port_vblank_fault_stack(void)
{
	return port_vblank_stack;
}

/* A stop is the time the game's thread spends inside a call of the device that draws,
   presents or waits for the host (port_stop_begin to port_stop_end). During stops the
   game's callback gets at most a quarter of a second's worth of blanks from one present
   to the next. The blanks past that are held back (port_stop_blank). Outside a stop
   every blank is given, however long the frame.

   The reason: the game takes a frame's length from its count of blanks
   (main_time_advance_frame, at most 10 seconds) and hands all of it to what goes by
   seconds: the view turned by the stick, the fades. (Its ticks have a limit of their
   own, normally two a frame: game_time_compute_frame_ticks.) On the console a frame is
   late by a blank or two. Here the host's driver can hold one draw for seconds (it makes
   shaders, or draws on a slow or busy processor). Without the limit the next frame would
   turn the view by all of those seconds at once. The game cannot be waiting for a blank
   during a stop. The device's own count (port_blanks, D3DDevice_Swap's pace) goes on by
   the clock. */
static int port_stop_depth;                  /* calls of the device the game is in now */
static unsigned long port_stop_blanks;       /* blanks inside these calls since the last present, including those held back */
static struct port_stop_counts port_stop_counted;

/* the sound goes on meanwhile (port/sound/waits.h); the tests of this
   folder have none */
extern __typeof__(sound_game_waits) sound_game_waits __attribute__((weak));
extern __typeof__(sound_game_back) sound_game_back __attribute__((weak));

void port_stop_begin(void)
{
	/* (the game goes on beside the second thread's calls; its own waits for them are stops) */
	if (port_second_here())
		return;
	__atomic_add_fetch(&port_stop_depth, 1, __ATOMIC_RELAXED);
	if (sound_game_waits)
		sound_game_waits();
}

void port_stop_end(void)
{
	if (port_second_here())
		return;
	if (sound_game_back)
		sound_game_back();
	__atomic_sub_fetch(&port_stop_depth, 1, __ATOMIC_RELAXED);
}

void port_stop_counts_get(struct port_stop_counts *out)
{
	*out = port_stop_counted;
}

/* Return 1 if the vertical blank thread may call the game's callback for
   this blank. Outside a device stop, every blank qualifies. During stops,
   count all blanks since the last present, including those held back.
   Allow up to a quarter of a second's worth of blanks during those stops. */
static int port_stop_blank(long period)
{
	unsigned long most = (unsigned long)(PORT_STOP_NANOSECONDS / period), previous_blanks;
	if (__atomic_load_n(&port_stop_depth, __ATOMIC_RELAXED) <= 0)
		return 1;
	previous_blanks = __atomic_fetch_add(&port_stop_blanks, 1, __ATOMIC_RELAXED);
	if (previous_blanks < most)
		return 1;
	if (previous_blanks == most)
		port_stop_counted.stops++;
	port_stop_counted.held++;
	return 0;
}

/* Return the time between vertical blanks in nanoseconds. Use 60 Hz if
   the requested rate is outside 24 to 240 Hz. Read the rate at every
   blank so a reset changes the next interval.
   render_device_create_basic and render_device_configure pass
   g_video_refresh_rate. For PAL, video_settings_read sets it to 60 or
   50. For other standards it leaves it unchanged. render_globals_set_defaults
   sets a zero rate to 60. */
static long port_vblank_period(void)
{
	UINT rate = port_graphics.parameters.FullScreen_RefreshRateInHz;
	if (rate < 24 || rate > 240)
		rate = 60;
	return 1000000000L / (long)rate;
}

/* Moves *next, the time of the last blank, to now when now is more than a quarter of a second past
   it. The blanks missed are then neither given nor counted. The device's own count leaves them out
   too, so D3DDevice_Swap's pace goes on from where it was.

   The thread waits for each blank's own time and makes up for one it wakes late for, so that a busy
   computer loses none. After a night asleep that would give every blank of the night at once
   (Windows' steady clock counts the sleep; on Linux a program stopped and let go on is the same),
   and the game's clock would run through them. The limit is the quarter of a second that a stop
   inside the device's calls may give (port_stop_blank). */
static void port_vblank_missed(struct timespec *next)
{
	struct timespec now;
	long long late;
	clock_gettime(CLOCK_MONOTONIC, &now);
	late = (now.tv_sec - next->tv_sec) * 1000000000LL + (now.tv_nsec - next->tv_nsec);
	if (late <= PORT_STOP_NANOSECONDS)
		return;
	*next = now;
	port_stop_counted.sleeps++;
}

#ifdef PORT_APP
static void port_app_blank(void *argument)
{
	port_d3dvblankcallback callback = argument;
	PORT_APP_WORD(&port_vblank_data);
	callback(&port_vblank_data);
}
#endif

/* Tells the game of a blank. In the app the game's code runs on its own side of the library (port_app_callback). */
static void port_blank_tell(port_d3dvblankcallback callback)
{
#ifdef PORT_APP
	port_app_callback(port_app_blank, callback);
#else
	callback(&port_vblank_data);
#endif
}

static void *port_vblank_main(void *unused)
{
	struct timespec next;
	(void)unused;
	/* this thread's room for a fault report first, so the runtime can
	   report a stack overflow on it */
	port_vblank_stack = port_host_fault_stack();
	clock_gettime(CLOCK_MONOTONIC, &next);
	while (!port_vblank_stopping)
	{
		port_d3dvblankcallback callback;
		long period = port_vblank_period();
		int given;
		port_vblank_missed(&next);
		next.tv_nsec += period;
		while (next.tv_nsec >= 1000000000L)
		{
			next.tv_nsec -= 1000000000L;
			next.tv_sec++;
		}
		while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL) == EINTR)
		{
		}
		pthread_mutex_lock(&port_blank_lock);
		port_blanks++;
		pthread_cond_broadcast(&port_blank_signal);
		pthread_mutex_unlock(&port_blank_lock);
		given = port_stop_blank(period);
		port_vblank_data.port_vblanks++;
		port_vblank_data.port_swaps = (DWORD)__atomic_load_n(&port_graphics.swaps, __ATOMIC_ACQUIRE);
		callback = port_vblank_callback;
		if (callback && given && !port_vblank_stopping)
			port_blank_tell(callback);
		pthread_mutex_lock(&port_blank_lock);
		pthread_cond_broadcast(&port_blank_told);
		pthread_mutex_unlock(&port_blank_lock);
	}
	return NULL;
}

void port_vblank_start(void)
{
	if (port_vblank_running)
		return;
	port_vblank_stopping = 0;
	if (pthread_create(&port_vblank_thread, NULL, port_vblank_main, NULL) == 0)
		port_vblank_running = 1;
	else
		/* (main_time_wait_for_vblank then waits for a count that never moves,
		   with nothing else to tell why) */
		port_graphics_note("graphics: the host gave no thread for the vertical blank: the game's frames wait for it "
			"and will not come. End other programs and start the game again");
}

void port_vblank_stop(void)
{
	if (!port_vblank_running)
		return;
	port_vblank_stopping = 1;
	pthread_mutex_lock(&port_blank_lock);
	pthread_cond_broadcast(&port_blank_signal);
	pthread_mutex_unlock(&port_blank_lock);
	pthread_join(port_vblank_thread, NULL);
	port_vblank_running = 0;
}

/* the game's own wait for a blank (blank_wait.cpp), once a turn of its main
   loop: until COUNT, the game's count of the blanks it was told of, has come to
   UNTIL. The thread sleeps; the console's stood in a loop, which here would keep
   a processor busy for most of a picture, and a phone warm. While it sleeps, a
   drawing thread may use its processor (port_raster_device_sleeps). The time of
   the wait is the picture's pace, as D3DDevice_Swap's wait is */
void port_blank_wait(long long const volatile *count, long long until)
{
	port_time_blank_wait();
	port_time_enter(PORT_TIME_PACE);
	pthread_mutex_lock(&port_blank_lock);
	if (*count < until)
	{
		port_raster_device_sleeps(1);
		while (*count < until)
			pthread_cond_wait(&port_blank_told, &port_blank_lock);
		port_raster_device_sleeps(0);
	}
	pthread_mutex_unlock(&port_blank_lock);
	port_time_leave();
}

/* D3DDevice_SetVerticalBlankCallback keeps the function that the vertical blank's
   thread calls for each blank it gives the game. main_frame_timing_reset calls it
   once at start-up with main_vblank_callback (see above). The callback stays
   when the device is released and created again. */
PORT_GFX_CALL(D3DDevice_SetVerticalBlankCallback);
void WINAPI port_D3DDevice_SetVerticalBlankCallback(port_d3dvblankcallback callback)
{
	port_vblank_callback = callback;
}

/* ---- the frame buffers ---- */

/* Keep a frame buffer's old memory when a reset changes its size or format.
   The game's views may still point at it. Each saved block gets its own header.
   Creating a buffer with the same size word frees one matching block.
   Releasing the device frees all the saved blocks. Switching back and forth
   between two sizes therefore takes no more memory after the first switch.
   The game rebuilds its views after a reset (frame_buffers_create).
   If all eight slots are full or a header cannot be allocated, the old
   memory stays allocated without an entry here to free it. */
#define PORT_KEPT_FRAMES 8
static struct port_resource *port_kept_frames[PORT_KEPT_FRAMES];

static void port_kept_frame(struct port_resource const *r)
{
	int i;
	for (i = 0; i < PORT_KEPT_FRAMES; i++)
		if (!port_kept_frames[i])
		{
			struct port_resource *kept = port_resource_new(PORT_COMMON_TYPE_SURFACE, 0);
			if (kept)
			{
				kept->header.surface = r->header.surface;
				kept->memory = r->memory;
				port_kept_frames[i] = kept;
			}
			return;
		}
}

/* Creates a frame buffer: a linear surface with memory of its own. Its one
   reference belongs to the device. A kept block with the same size word is
   freed first (port_kept_frames). Returns NULL if the allocation fails.
   The game's own views of the back and depth buffers are linear headers over
   the same data (frame_buffers_create). The back buffer's view has format 0x12,
   the linear twin of the presentation's 6 in g_texture_hardware_format_table. */
static struct port_resource *port_frame_buffer(DWORD format, DWORD width, DWORD height)
{
	DWORD format_word, size;
	DWORD const pitch = port_linear_layout(format, width, height, &format_word, &size);
	struct port_resource *r;
	int i;
	for (i = 0; i < PORT_KEPT_FRAMES; i++)
		if (port_kept_frames[i] && port_kept_frames[i]->header.surface.Size == size)
		{
			port_resource_free(port_kept_frames[i]);
			port_kept_frames[i] = NULL;
			break;
		}
	r = port_resource_new(PORT_COMMON_TYPE_SURFACE, (size_t)pitch * height);
	if (!r)
		return NULL;
	r->header.surface.Format = format_word;
	r->header.surface.Size = size;
	r->header.surface.Parent = PORT_STORE(NULL);
	return r;
}

static void port_frame_buffers_free(void)
{
	int i;
	for (i = 0; i < PORT_KEPT_FRAMES; i++)
	{
		port_resource_free(port_kept_frames[i]);
		port_kept_frames[i] = NULL;
	}
	port_resource_free(port_graphics.back_buffer);
	port_resource_free(port_graphics.front_buffer);
	port_resource_free(port_graphics.depth_buffer);
	port_graphics.back_buffer = port_graphics.front_buffer = port_graphics.depth_buffer = NULL;
	port_graphics.render_target = port_graphics.depth_target = NULL;
}

/* Create the back and front buffers and the requested depth buffer.
   Return 1 when the back buffer and any depth buffer are selected as targets
   and the viewport covers the back buffer. Return 0 on failure.
   render_device_create_basic asks for 640 x 480 (format 6, depth 0x2a).
   render_device_configure uses the game's display rectangle
   (g_render_display_setup.screen_rectangles) and depth 0x2a or 0x2b.
   A zero width defaults to 640 and a zero height to 480. */
static int port_frame_buffers_create(D3DPRESENT_PARAMETERS const *parameters)
{
	DWORD width = parameters->BackBufferWidth ? parameters->BackBufferWidth : 640;
	DWORD height = parameters->BackBufferHeight ? parameters->BackBufferHeight : 480;
	DWORD format = port_format_linear_of(parameters->BackBufferFormat ? parameters->BackBufferFormat : D3DFMT_A8R8G8B8);
	if (width > PORT_FRAME_SIDE_MOST || height > PORT_FRAME_SIDE_MOST)
		return 0;
	port_graphics.back_buffer = port_frame_buffer(format, width, height);
	port_graphics.front_buffer = port_frame_buffer(format, width, height);
	if (parameters->EnableAutoDepthStencil)
		port_graphics.depth_buffer = port_frame_buffer(parameters->AutoDepthStencilFormat, width, height);
	if (!port_graphics.back_buffer || !port_graphics.front_buffer ||
		(parameters->EnableAutoDepthStencil && !port_graphics.depth_buffer))
	{
		port_frame_buffers_free();
		return 0;
	}
	port_graphics.render_target = &port_graphics.back_buffer->header.surface;
	port_graphics.depth_target = port_graphics.depth_buffer ? &port_graphics.depth_buffer->header.surface : NULL;
	/* the whole back buffer, depths 0 to 1 (as render_target_clear_full_screen sets it) */
	port_graphics.viewport.X = 0;
	port_graphics.viewport.Y = 0;
	port_graphics.viewport.Width = width;
	port_graphics.viewport.Height = height;
	port_graphics.viewport.MinZ = 0.0f;
	port_graphics.viewport.MaxZ = 1.0f;
	return 1;
}

/* ---- creating, resetting and releasing ---- */

/* Direct3D_CreateDevice creates the device, its push buffer and its frame
   buffers. On success, *device and D3D__pDevice point to the same object.
   If creation fails, *device is null. A second creation without a release
   reuses the device and creates its frame buffers again.

   render_device_create_basic and render_device_configure pass the
   presentation block and the address of g_render_device when it is null.
   They check only that g_render_device becomes nonnull. The game then
   writes through D3D__pDevice and gets the frame buffers. */
PORT_GFX_CALL(Direct3D_CreateDevice);
void WINAPI port_Direct3D_CreateDevice(UINT adapter, port_d3ddevtype type, void *window, DWORD flags,
	D3DPRESENT_PARAMETERS *parameters, PORT_ADDRESS(struct D3DDevice *) *device)
{
	(void)adapter;
	(void)type;
	(void)window;
	(void)flags;
	if (!device)
		return;
	*device = PORT_STORE(NULL);
	if (!parameters)
		return;
	if (port_graphics.exists)
	{
		port_frame_buffers_free();
		port_graphics.parameters = *parameters;
		if (!port_frame_buffers_create(parameters))
			return;
		*device = PORT_STORE((struct D3DDevice *)port_graphics.device);
		return;
	}
	if (!port_graphics.device)
		port_graphics.device = calloc(1, PORT_DEVICE_SIZE);
	if (!port_graphics.device)
		return;
	memset(port_graphics.device, 0, PORT_DEVICE_SIZE);
	port_graphics.parameters = *parameters;
	if (!port_push_create())
		return;
	if (!port_frame_buffers_create(parameters))
	{
		port_push_destroy();
		return;
	}
	port_graphics.exists = 1;
	/* If the write mask is zero, enable every byte of a color (the mask the
	   game sets when it wants all four, 0x1010101, graphics_target_draw.c).
	   A nonzero mask survives device recreation. The game sets the mask
	   itself before its passes that want fewer bytes. */
	if (!D3D__RenderState[D3DRS_COLORWRITEENABLE])
		D3D__RenderState[D3DRS_COLORWRITEENABLE] = PORT_WRITE_RGBA;
	D3D__pDevice = PORT_STORE(port_graphics.device);
	*device = PORT_STORE((struct D3DDevice *)port_graphics.device);
	/* the drawing backend, when the switch asks for it, starts with the
	   first device (and says so once) */
	port_vulkan_on();
	port_vblank_start();
}

/* Install the three frame buffers after a reset attempt and select the available drawing targets. */
static void port_frame_buffers_install(struct port_resource *const buffers[3])
{
	port_graphics.back_buffer = buffers[0];
	port_graphics.front_buffer = buffers[1];
	port_graphics.depth_buffer = buffers[2];
	port_graphics.render_target = buffers[0] ? &buffers[0]->header.surface : NULL;
	port_graphics.depth_target = buffers[2] ? &buffers[2]->header.surface : NULL;
}

/* D3DDevice_Reset applies new presentation settings to an existing device.
   render_device_configure supplies the size, depth format, swap effect and
   interval. The game keeps its frame buffer surfaces and the views it makes
   of their data (frame_buffers_create).
   Each buffer present before and after the reset keeps its surface object.
   If its size and format match, it also keeps its memory. Otherwise the
   surface gets new memory. The old memory stays allocated for views that
   may still point at it (see port_kept_frames for when it is freed).
   A buffer no longer requested is released. */
PORT_GFX_CALL(D3DDevice_Reset);
void WINAPI port_D3DDevice_Reset(D3DPRESENT_PARAMETERS *parameters)
{
	struct port_resource *old[3], *fresh[3];
	int i;
	if (!parameters || !port_graphics.exists)
		return;
	old[0] = port_graphics.back_buffer;
	old[1] = port_graphics.front_buffer;
	old[2] = port_graphics.depth_buffer;
	port_graphics.back_buffer = port_graphics.front_buffer = port_graphics.depth_buffer = NULL;
	if (!port_frame_buffers_create(parameters))
	{
		port_frame_buffers_install(old);
		return;
	}
	port_graphics.parameters = *parameters;
	fresh[0] = port_graphics.back_buffer;
	fresh[1] = port_graphics.front_buffer;
	fresh[2] = port_graphics.depth_buffer;
	for (i = 0; i < 3; i++)
	{
		if (old[i] && fresh[i])
		{
			if (old[i]->header.surface.Format == fresh[i]->header.surface.Format &&
				old[i]->header.surface.Size == fresh[i]->header.surface.Size)
			{
				/* unchanged: keep the old surface and its memory */
				port_resource_free(fresh[i]);
			}
			else
			{
				/* the same header, the new memory (the old memory stays
				   allocated: a view may still read it, port_kept_frame) */
				port_kept_frame(old[i]);
				old[i]->header.surface.Format = fresh[i]->header.surface.Format;
				old[i]->header.surface.Size = fresh[i]->header.surface.Size;
				old[i]->header.surface.Data = fresh[i]->header.surface.Data;
				old[i]->memory = fresh[i]->memory;
				fresh[i]->memory = NULL;
				port_resource_free(fresh[i]);
			}
			fresh[i] = old[i];
		}
		else if (old[i])
			port_resource_free(old[i]);
	}
	port_frame_buffers_install(fresh);
}

/* D3DDevice_Release stops the vertical blank thread, frees the push
   buffer and frame buffers, and sets D3D__pDevice to null. It clears
   the device's words for reuse. The vertical blank callback and push
   buffer size survive for the next device.

   Each stage releases its textures and palettes so the next device
   starts with none set. This can free a resource the game has already
   released.

   render_device_show_blank_frame releases the device it creates for the
   first frame and sets g_render_device to null. render_device_initialize
   can then create another device. At shutdown, render_device_dispose
   releases its surfaces before it releases the device and clears the pointer. */
PORT_GFX_CALL(D3DDevice_Release);
PORT_GFX_CALL(D3DDevice_SetTexture);
PORT_GFX_CALL(D3DDevice_SetPalette);
void WINAPI port_D3DDevice_Release(void)
{
	DWORD stage;
	if (!port_graphics.exists)
		return;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_D3DDevice_SetTexture(stage, NULL);
		port_D3DDevice_SetPalette(stage, NULL);
	}
	port_vblank_stop();
	port_target_forget_all();
	port_frame_buffers_free();
	port_push_destroy();
	port_graphics.exists = 0;
	D3D__pDevice = PORT_STORE(NULL);
	memset(port_graphics.device, 0, PORT_DEVICE_SIZE);
}

/* ---- presenting ---- */

/* A picture became ready while the game was waiting for a blank. */
void port_pace_wake(void)
{
	pthread_mutex_lock(&port_blank_lock);
	pthread_cond_signal(&port_blank_signal);
	pthread_mutex_unlock(&port_blank_lock);
}

/* Wait for the presentation interval to pass since the last paced swap.
   Record the blank from which the next swap measures its interval.
   If the frame is already due, return at once. Count it against the
   current blank if bit 0x80000000 is set, or the next blank otherwise.
   While this thread sleeps, a drawing thread may use its processor
   (port_raster_device_sleeps).

   render_device_configure requests one or two blanks per frame in
   modes 1 and 2. It adds 0x80000000 when the settings allow a late
   frame to appear at once. Its default interval of 0 means one blank.
   An interval of more than four blanks counts as four.
   The immediate bit alone means no wait. Mode 0 and the first device
   that render_device_create_basic creates use this setting.

   loading_progress_frame_draw, loading_screen_idle and
   render_draw_and_present_frame call main_time_wait_for_vblank before
   presenting. That call waits only if the game's target is more than
   one blank ahead of the count. Without a wait here, these loops can
   run as fast as the host allows. */
static void port_present_wait(int queued)
{
	DWORD interval = port_graphics.parameters.FullScreen_PresentationInterval;
	DWORD blanks = interval & ~(DWORD)D3DPRESENT_INTERVAL_IMMEDIATE;
	int late_at_once = (interval & D3DPRESENT_INTERVAL_IMMEDIATE) != 0;
	unsigned long target;
	if (!port_vblank_running || (late_at_once && blanks == 0))
		return;
	if (blanks == 0)
		blanks = 1;
	if (blanks > 4)
		blanks = 4;
	pthread_mutex_lock(&port_blank_lock);
	target = port_pacing_blank + blanks;
	/* by the difference of the two. With a 32-bit long the count comes
	   round after 2^32 blanks, about 828 days at 60 Hz, and a frame late
	   just there would wait for all of them again */
	if ((long)(port_blanks - target) >= 0)
		port_pacing_blank = late_at_once ? port_blanks : port_blanks + 1;
	else
	{
		if (!queued)
			port_raster_device_sleeps(1);
		while ((long)(port_blanks - target) < 0 && !port_vblank_stopping)
		{
			if (queued && port_second_window_waiting())
			{
				pthread_mutex_unlock(&port_blank_lock);
				port_second_take_window();
				pthread_mutex_lock(&port_blank_lock);
			}
			else
				pthread_cond_wait(&port_blank_signal, &port_blank_lock);
		}
		if (!queued)
			port_raster_device_sleeps(0);
		port_pacing_blank = port_blanks;
	}
	pthread_mutex_unlock(&port_blank_lock);
}

/* the flip: the back and front buffers exchange their memory, so the frame just presented is the
   front buffer's and the back buffer is the memory shown before it. The game follows which memory is
   which by the parity of its frame count: frame_buffers_create makes a texture view over each buffer's
   memory once (g_frame_buffer_textures[0] over the back buffer's, [1] over the front buffer's, from
   GetBackBuffer(0) and (-1) into g_frame_buffer_surfaces), and texture_stage_bind_render_target reads
   "the back buffer" as g_frame_buffer_textures[(g_render_frame_count - 1) % 2] (its cases 0 and 23) and
   "the last frame" as g_frame_buffer_textures[g_render_frame_count % 2] (case 4), where
   g_render_frame_count starts at 1 (shader_pass_parameters.cpp) and back_buffer_swap counts it up right
   after its Swap; surface_select_with_viewport's target 0 is g_frame_buffer_surfaces[0] and its target
   4 g_frame_buffer_surfaces[1]. The surfaces stay the same headers (the game holds them); their data
   words and memory change places. The backend keeps an image per memory, so each image goes with its
   memory. */
static void port_flip(void)
{
	struct port_resource *back = port_graphics.back_buffer, *front = port_graphics.front_buffer;
	DWORD data;
	void *memory;
	if (!back || !front)
		return;
	data = back->header.surface.Data;
	back->header.surface.Data = front->header.surface.Data;
	front->header.surface.Data = data;
	memory = back->memory;
	back->memory = front->memory;
	front->memory = memory;
	port_graphics.flips++;
}

/* D3DDevice_Swap presents and exchanges the front and back buffers'
   memory. Only a direct swap waits here. For a queued swap the caller
   takes care of the push words and the pace (port_swap_pace), while
   this thread presents and counts the swap for the vertical blank.

   First, run pending push commands. With the push recorder on, the words
   the game has written so far belong to this frame. For a drawn frame,
   the target layer updates the backend's image from the back buffer and
   handles any requested frame file (graphics_present.c). A skipped frame
   supplies no new picture but can deliver pending copies of an earlier one.
   Then port_flip exchanges the buffers' memory as the console does.

   render_device_show_blank_frame passes flags 0 just after creating the
   first device. At the end of each frame, back_buffer_swap calls
   screen_overlay_draw to write the overlay into the back buffer just
   before it calls D3DDevice_Swap. */
PORT_GFX_CALL(D3DDevice_Swap);
void WINAPI port_D3DDevice_Swap(DWORD flags)
{
	int const queued = port_second_here();
	(void)flags;
	if (!queued)
	{
		port_push_run();
		port_record_frame();
		port_stop_begin();
#ifdef PORT_ANDROID_APP
		port_android_begin_picture();
#endif
	}
	port_target_present();
	if (!queued)
		port_stop_end();
	port_flip();
	if (!queued)
	{
		port_time_enter(PORT_TIME_PACE);
		port_present_wait(0);
		port_time_leave();
	}
	__atomic_add_fetch(&port_graphics.swaps, 1, __ATOMIC_RELEASE);
	if (!queued)
	{
		__atomic_store_n(&port_stop_blanks, 0, __ATOMIC_RELAXED);
		port_swap_finish(0);
	}
}

/* Publish the swap before waiting. Only the game's thread advances the
   pace, once per picture, from the same blank as a direct swap. A late
   present therefore costs only the part still left after the next tick. */
void port_swap_pace(void)
{
#ifdef PORT_ANDROID_APP
	port_android_begin_picture();
#endif
	port_time_queue_swap();
	port_second_go();
	port_time_enter(PORT_TIME_PACE);
	port_present_wait(1);
	/* The window and the last blank may both have signaled. */
	port_second_take_window();
	port_time_leave();
	__atomic_store_n(&port_stop_blanks, 0, __ATOMIC_RELAXED);
	port_time_paced();
}

/* Called directly, or when the game takes back the device. No new
   clear, change of size, app pause or teardown can pass this point. */
void port_swap_finish(int queued)
{
	if (queued)
	{
		port_time_enter(PORT_TIME_PRESENT);
		port_present_complete();
		port_time_leave();
	}
	port_time_frame();
#ifdef PORT_APP
	/* (after the frame's times are counted: a pause or a stop can take the
	   thread here) */
	port_app_frame();
#endif
	/* whether the frame that begins here is drawn
	   (graphics_frames.c) */
	port_frames_next();
}

/* D3DDevice_PersistDisplay counts the request only. */
PORT_GFX_CALL(D3DDevice_PersistDisplay);
void WINAPI port_D3DDevice_PersistDisplay(void)
{
	port_graphics.persist_requests++;
}

/* Store the flicker filter level and the soft display filter setting.
   The port applies neither filter: nothing reads the stored values.
   When the settings change, back_buffer_swap passes
   g_runtime_device_configuration.flicker_filter_level (0 to 5) and
   the byte in g_runtime_device_configuration.soft_picture_filter. */
PORT_GFX_CALL(D3DDevice_SetFlickerFilter);
void WINAPI port_D3DDevice_SetFlickerFilter(DWORD filter)
{
	port_graphics.flicker_filter = filter;
}

PORT_GFX_CALL(D3DDevice_SetSoftDisplayFilter);
void WINAPI port_D3DDevice_SetSoftDisplayFilter(BOOL enable)
{
	port_graphics.soft_picture_filter = enable;
}

/* Store the horizontal and vertical scale of the back buffer.
   The port does not apply it. A scale other than 1.0 is only counted
   when the list of what is passed over is on (graphics_passed.c).
   back_buffer_swap sets both to 1.0 around each Swap. */
PORT_GFX_CALL(D3DDevice_SetBackBufferScale);
void WINAPI port_D3DDevice_SetBackBufferScale(float x, float y)
{
	port_graphics.back_buffer_scale[0] = x;
	port_graphics.back_buffer_scale[1] = y;
	if ((x != 1.0f || y != 1.0f) && port_passed_asked())
		port_passed_other(PORT_PASSED_SCALE);
}

/* Copy the gamma ramp into the device because the caller's copy
   goes away when it returns. frame_apply_parameters builds the
   0x300-byte ramp on its stack and passes it with the immediate flag
   (graphics_setup.h). Red, green and blue each have 256 steps. */
PORT_GFX_CALL(D3DDevice_SetGammaRamp);
void WINAPI port_D3DDevice_SetGammaRamp(DWORD flags, D3DGAMMARAMP const *ramp)
{
	(void)flags;
	if (ramp)
	{
		port_graphics.gamma = *ramp;
		port_graphics.gamma_set = 1;
	}
}

/* ---- surfaces and targets ---- */

/* the frame buffer a back-buffer index names: 0 the back buffer, -1 the
   front one (frame_buffers_create asks for both) */
static struct port_resource *port_frame_buffer_at(int index)
{
	if (!port_graphics.exists)
		return NULL;
	if (index == -1)
		return port_graphics.front_buffer;
	if (index == 0)
		return port_graphics.back_buffer;
	return NULL;
}

/* Store the surface or NULL and add a reference only for a surface returned to the caller. */
static void port_give_surface(struct port_resource *r, PORT_ADDRESS(struct D3DSurface *) *out)
{
	if (!out)
		return;
	*out = PORT_STORE(r ? &r->header.surface : NULL);
	if (r)
		r->header.surface.Common++;
}

/* D3DDevice_GetBackBuffer stores the frame buffer that index names in *out:
   0 the back buffer, -1 the front one, NULL where there is none. It adds a
   reference, because the game releases each one it got (frame_buffers_release,
   back_buffer_swap).
   frame_buffers_create asks for 0 and -1 into g_frame_buffer_surfaces[0] and [1],
   tests both for null, reads their data words and copies the back buffer's six
   words. back_buffer_swap reads the back buffer's description and locks it. */
PORT_GFX_CALL(D3DDevice_GetBackBuffer);
void WINAPI port_D3DDevice_GetBackBuffer(int index, DWORD type, PORT_ADDRESS(struct D3DSurface *) *out)
{
	struct port_resource *r = port_frame_buffer_at(index);
	(void)type;
	port_give_surface(r, out);
}

/* D3DDevice_GetBackBuffer2 returns the back surface for index 0, the front
   surface for -1 or NULL if the requested surface is unavailable.
   The caller must release the reference it receives. screen_overlay_draw
   asks for 0, reads its description, finds its pixels, writes the overlay
   and releases it. */
PORT_GFX_CALL(D3DDevice_GetBackBuffer2);
struct D3DSurface *WINAPI port_D3DDevice_GetBackBuffer2(int index)
{
	PORT_ADDRESS(struct D3DSurface *) surface = 0;
	port_D3DDevice_GetBackBuffer(index, 0, &surface);
	return PORT_LOAD(struct D3DSurface *, surface);
}

/* D3DDevice_GetDepthStencilSurface stores the depth buffer's surface in *out, or NULL where
   there is none, and adds a reference. frame_buffers_create asks for it into
   g_frame_buffer_depth_surface (tested for null, its data word copied into three views), and
   back_buffer_swap asks for it too. Both release it. */
PORT_GFX_CALL(D3DDevice_GetDepthStencilSurface);
void WINAPI port_D3DDevice_GetDepthStencilSurface(PORT_ADDRESS(struct D3DSurface *) *out)
{
	struct port_resource *r = port_graphics.exists ? port_graphics.depth_buffer : NULL;
	port_give_surface(r, out);
}

/* D3DDevice_SetRenderTarget sets the color target and the depth target of the draws and
   clears that follow. The fast form does the same and ignores its flags (the game passes 0).
   render_target_bind_surfaces passes the game's surfaces (the frame buffers, its own targets).
   The device keeps the pointers without a reference: the game keeps its own. */
PORT_GFX_CALL(D3DDevice_SetRenderTarget);
void WINAPI port_D3DDevice_SetRenderTarget(struct D3DSurface *target, struct D3DSurface *depth)
{
	port_push_run();
	port_graphics.render_target = target;
	port_graphics.depth_target = depth;
}

PORT_GFX_CALL(D3DDevice_SetRenderTargetFast);
void WINAPI port_D3DDevice_SetRenderTargetFast(struct D3DSurface *target, struct D3DSurface *depth, DWORD flags)
{
	(void)flags;
	port_D3DDevice_SetRenderTarget(target, depth);
}

/* D3DDevice_GetViewport copies the current viewport to the caller.
   D3DDevice_SetViewport copies the caller's viewport to the device.
   Each copy takes six words. Earlier push commands run with the old
   viewport. The game thread runs them or queues them before the change.
   render_target_clear_full_screen saves the viewport, sets its own and
   restores the saved one. surface_select_with_viewport uses a small view,
   the screen dimensions, the frame bounds with any scaling, or the
   target's description. */
PORT_GFX_CALL(D3DDevice_GetViewport);
void WINAPI port_D3DDevice_GetViewport(D3DVIEWPORT8 *viewport)
{
	if (viewport)
		*viewport = port_graphics.viewport;
}

PORT_GFX_CALL(D3DDevice_SetViewport);
void WINAPI port_D3DDevice_SetViewport(D3DVIEWPORT8 const *viewport)
{
	port_push_run();
	if (viewport)
		port_graphics.viewport = *viewport;
}

/* D3DDevice_Clear clears the selected color, depth and stencil components
   inside the viewport. It ignores the rectangle list and returns nothing.
   All seven calls in five game files pass count 0 and no rectangles.

   The four bits in 0xf0 select which components of the color word fill
   the render target. Flag 1 clears depth and flag 2 clears stencil in
   the same rectangle of a supported depth target. Each preserves the
   other when used alone. Format 0x2a stores 24 bits of depth above 8 bits
   of stencil. The port leaves format 0x2b uncleared.

   depth_range_apply_parameters passes 0xf3 with depth 1.0 and stencil 0.
   render_target_clear takes depth and stencil from its caller.
   graphics_target.c identifies the game code behind these choices.
   The clear updates the targets in memory or their images on the
   drawing backend when it is active. */
PORT_GFX_CALL(D3DDevice_Clear);
void WINAPI port_D3DDevice_Clear(DWORD count, void const *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	if (count || rectangles)
		port_graphics_note("graphics: a clear with rectangles (no caller in the game passes any): the viewport is cleared");
	port_push_run();
	/* Inspect the level on the game's thread. A later queued clear
	   may run while the game is already changing maps. */
	if (!port_second_here())
	{
#ifdef PORT_ANDROID_APP
		port_android_begin_picture();
#endif
		port_vulkan_level();
	}
	/* the clear's time (graphics_time.c) */
	port_time_enter(PORT_TIME_CLEAR);
	/* (a clear can be the first thing that waits for the driver's shaders) */
	port_stop_begin();
	if (port_passed_asked())
		port_passed_clear(flags);
	port_target_clear(flags, color, z, stencil);
	port_stop_end();
	port_time_leave();
	port_graphics.clears++;
}
