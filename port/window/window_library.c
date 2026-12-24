/* port/window/window_library.c: the window through the host's window
   library, the open-source SDL library's version 2, loaded at run time by
   its file name (libSDL2-2.0.so.0 on Linux, SDL2.dll on Windows;
   HALO2_PORT_WINDOW_LIBRARY names another), the way port/sound/pulse.c
   loads the sound server's library. No header of the library is needed:
   the few calls, structures and numbers used are declared below in the
   port's own words, from the library's public documentation of its
   version 2 programming interface (its calls are C calls on both hosts).

   What it does: one window of the frame's size (centred, resizable by the
   player, and switched to full screen in the desktop's own mode on
   request; its first size chosen by window.c from the free room of the
   first display, which the library's usable-bounds call gives, less an
   allowance for the window's frame), each frame drawn in it one of two
   ways (HALO2_PORT_WINDOW_RENDERER, README.md "Two ways to draw"): by the
   library's 2-D renderer, which takes the frame at its own size into a
   texture and has the graphics card scale it to the picture's place and
   clear the bars (auto, the default, takes an accelerated renderer when
   the library makes one), or into the library's own off-screen pixel
   surface of the window, each pixel by this code (the picture fitted
   with bars, window.c), handed to the window system (surface; also
   auto's way when no accelerated renderer is made). The picture's filter
   (HALO2_PORT_WINDOW_FILTER, README.md "Sharp or smooth pixels") is the
   renderer's scaling of the frame's texture, nearest or linear, and for
   the sharp filter a pass of the renderer's into a texture at the whole
   factors' size first; the surface's is window.c's own drawing. With
   HALO2_PORT_WINDOW_VSYNC=1 the renderer is asked to wait for the
   display's refresh at each hand-over (the library's call that sets it
   for a renderer, or, in versions without that call, the renderer made
   with it); the window's surface has no such wait (one note). While
   the window is hidden or minimised nothing is drawn. The
   library's event queue is read for the
   keys (by position), the mouse's buttons, wheel and relative motion, the
   focus, the window's changes of size and uncovered parts, and the
   close, at which the window is hidden at once (window.c: the program
   may still be ending for a while after it). The library's own
   handlers for the interrupt and termination signals are turned off
   before it starts (its "no signal handlers" setting), so Ctrl+C and the
   port's own signals keep their meaning. Only the video part of the
   library is started: its joystick and game controller parts stay off,
   since the runtime reads gamepads itself (port/runtime/gamepad_evdev.c,
   gamepad_windows.c). HALO2_PORT_WINDOW_DRIVER picks the library's video
   driver (its "video driver" setting); the tests use its off-screen and
   dummy drivers, which open nothing on any display. The library keeps
   the display's screen saver off while its video is started (its own
   default, which its "allow screen saver" setting turns round); on
   Windows the process is asked to be aware of each display's density. A
   renderer whose graphics device is lost for a while (a locked screen, a
   PC that slept) is waited for before the surface takes over
   (port_library_try_later). */

#include <dlfcn.h>
#ifndef _WIN32
#include <pthread.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_backend.h"

#ifdef _WIN32
#define PORT_WINDOW_LIBRARY_FILE "SDL2.dll"
#else
#define PORT_WINDOW_LIBRARY_FILE "libSDL2-2.0.so.0"
#endif

/* ---- the library's interface, in the port's words ---- */

/* the video part of the library, for its start call */
#define PORT_LIBRARY_VIDEO 0x20u
/* a window's position: centred on the display (the first) */
#define PORT_LIBRARY_CENTRED 0x2fff0000
/* the room left round a window's inside for the frame the window system
   puts round it (title bar and borders), which the library can tell only
   once the window is there: an allowance, in pixels */
#define PORT_LIBRARY_FRAME_WIDTH 16
#define PORT_LIBRARY_FRAME_HEIGHT 64
/* window flags: shown, resizable by the player, full screen in the
   desktop's own mode (no change of the display's mode); and, as the
   window's flags call reports it, the keyboard's focus, and the window
   hidden or minimised */
#define PORT_LIBRARY_SHOWN 0x4u
#define PORT_LIBRARY_HIDDEN 0x8u
#define PORT_LIBRARY_MINIMISED 0x40u
#define PORT_LIBRARY_MAXIMISED 0x80u
#define PORT_LIBRARY_RESIZABLE 0x20u
#define PORT_LIBRARY_FULLSCREEN_DESKTOP 0x1001u
#define PORT_LIBRARY_INPUT_FOCUS 0x200u
/* pixel formats: 32-bit pixels whose bytes in memory are blue, green, red
   and an unused byte (the first) or alpha (the second), the device's own
   order */
#define PORT_LIBRARY_XRGB32 0x16161804u
#define PORT_LIBRARY_ARGB32 0x16362004u
/* event kinds, and a window event's own kinds */
#define PORT_LIBRARY_QUIT 0x100u
#define PORT_LIBRARY_WINDOW_EVENT 0x200u
#define PORT_LIBRARY_KEY_DOWN 0x300u
#define PORT_LIBRARY_KEY_UP 0x301u
#define PORT_LIBRARY_MOUSE_MOTION 0x400u
#define PORT_LIBRARY_BUTTON_DOWN 0x401u
#define PORT_LIBRARY_BUTTON_UP 0x402u
#define PORT_LIBRARY_WHEEL 0x403u
#define PORT_LIBRARY_EXPOSED 3
#define PORT_LIBRARY_PUT_AWAY 7 /* minimised, and shown again */
#define PORT_LIBRARY_RESTORED 9
#define PORT_LIBRARY_RESIZED 5
#define PORT_LIBRARY_SIZE_CHANGED 6
#define PORT_LIBRARY_FOCUS_GAINED 12
#define PORT_LIBRARY_FOCUS_LOST 13
#define PORT_LIBRARY_CLOSE 14
/* the renderer's own events: its drawing targets were lost, or its whole
   device was (every texture must then be made again) */
#define PORT_LIBRARY_TARGETS_RESET 0x2000u
#define PORT_LIBRARY_DEVICE_RESET 0x2001u
/* a wheel event's direction: 1 when the system turns the wheel round */
#define PORT_LIBRARY_WHEEL_FLIPPED 1u
/* the 2-D renderer: the kinds asked for (software, or accelerated by the
   graphics card, and its hand-over waiting for the display's refresh)
   and, as its information reports them, that wait and its drawing into
   textures; a texture the program writes often, or one the renderer
   draws into; no blending; scaling by the nearest texel, or blended from
   the four texels round a pixel's centre (linear) */
#define PORT_LIBRARY_RENDER_SOFTWARE 0x1u
#define PORT_LIBRARY_RENDER_ACCELERATED 0x2u
#define PORT_LIBRARY_RENDER_REFRESH 0x4u
#define PORT_LIBRARY_RENDER_TARGETS 0x8u
#define PORT_LIBRARY_TEXTURE_STREAMING 1
#define PORT_LIBRARY_TEXTURE_TARGET 2
#define PORT_LIBRARY_BLEND_NONE 0
#define PORT_LIBRARY_SCALE_NEAREST 0
#define PORT_LIBRARY_SCALE_LINEAR 1

/* the start of the library's pixel format record */
struct port_library_format
{
	uint32_t format;
	void *palette;
	uint8_t bits_per_pixel;
	uint8_t bytes_per_pixel;
};

/* the start of the library's pixel surface record */
struct port_library_surface
{
	uint32_t flags;
	struct port_library_format *format;
	int width, height;
	int pitch;
	void *pixels;
};

/* the library's event: a union of 56 bytes, its kind first */
union port_library_event
{
	uint32_t kind;
	struct
	{
		uint32_t kind, time, window;
		uint8_t what, unused1, unused2, unused3;
		int32_t data1, data2;
	} window;
	struct
	{
		uint32_t kind, time, window;
		uint8_t pressed, repeat, unused1, unused2;
		int32_t position; /* the key's place on the keyboard: its USB HID usage */
		int32_t symbol;
		uint16_t modifiers;
		uint32_t unused3;
	} key;
	struct
	{
		uint32_t kind, time, window, which, buttons;
		int32_t x, y, dx, dy;
	} motion;
	struct
	{
		uint32_t kind, time, window, which;
		uint8_t button, pressed, clicks, unused;
		int32_t x, y;
	} button;
	struct
	{
		uint32_t kind, time, window, which;
		int32_t x, y;
		uint32_t direction;
	} wheel;
	uint8_t bytes[56];
};

struct port_library_version
{
	uint8_t major, minor, patch;
};

/* a rectangle on the desktop, or in the window's inside */
struct port_library_rect
{
	int x, y, width, height;
};

/* a display's mode: its pixel format, size, refresh rate in hertz (0 when
   not known) and the driver's own data */
struct port_library_mode
{
	uint32_t format;
	int width, height;
	int refresh_rate;
	void *driver_data;
};

/* what the library tells of a renderer: its name, its kinds (the flags
   above), the texture formats it takes, its largest texture */
struct port_library_renderer_info
{
	const char *name;
	uint32_t flags;
	uint32_t format_count;
	uint32_t formats[16];
	int largest_width, largest_height;
};

static void *port_library;
static void *port_library_window;
static const char *port_library_file;

static int (*port_library_start)(uint32_t parts);
static void (*port_library_stop)(void);
static const char *(*port_library_error)(void);
static int (*port_library_set)(const char *name, const char *value);
static void *(*port_library_create_window)(const char *title, int x, int y, int width, int height, uint32_t flags);
static void (*port_library_set_size)(void *window, int width, int height);
static void (*port_library_get_size)(void *window, int *width, int *height);
static void (*port_library_minimum_size)(void *window, int width, int height);
static int (*port_library_set_fullscreen)(void *window, uint32_t flags);
static struct port_library_surface *(*port_library_window_surface)(void *window);
static int (*port_library_update_surface)(void *window);
static int (*port_library_next_event)(union port_library_event *event);
static int (*port_library_relative_mouse)(int on);
static uint32_t (*port_library_window_flags)(void *window);
static uint32_t (*port_library_window_number)(void *window);
static const char *(*port_library_driver)(void);
static int (*port_library_convert)(int width, int height, uint32_t from_format, const void *from, int from_pitch,
	uint32_t to_format, void *to, int to_pitch);
static void (*port_library_version)(struct port_library_version *version);
static void (*port_library_stop_text)(void); /* optional */
static int (*port_library_usable)(int display, struct port_library_rect *rect); /* optional */
static void (*port_library_set_title)(void *window, const char *title); /* optional: the frame rate's title */
static void (*port_library_get_place)(void *window, int *x, int *y); /* optional, both: the window's place */
static void (*port_library_set_place)(void *window, int x, int y);
static void (*port_library_hide_window)(void *window); /* optional: the window off the display at the close */
static void (*port_library_show_window)(void *window); /* optional, both: the window put on a display anew */
static int (*port_library_displays)(void);
/* optional: whether the library lets the display go to its
   rest, and the calls that let it and do not; it was let since the window
   was put away */
static int (*port_library_saver_allowed)(void);
static void (*port_library_saver_on)(void);
static void (*port_library_saver_off)(void);
static int port_library_resting;

/* the 2-D renderer's calls: all of them, or no renderer */
static void *(*port_library_create_renderer)(void *window, int index, uint32_t kinds);
static void (*port_library_destroy_renderer)(void *renderer);
static int (*port_library_renderer_info)(void *renderer, struct port_library_renderer_info *info);
static int (*port_library_output_size)(void *renderer, int *width, int *height);
static void *(*port_library_create_texture)(void *renderer, uint32_t format, int access, int width, int height);
static void (*port_library_destroy_texture)(void *texture);
static int (*port_library_update_texture)(void *texture, const struct port_library_rect *rect, const void *pixels,
	int pitch);
static int (*port_library_texture_blend)(void *texture, int mode);
static int (*port_library_draw_colour)(void *renderer, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);
static int (*port_library_viewport)(void *renderer, const struct port_library_rect *rect);
static int (*port_library_clear)(void *renderer);
static int (*port_library_copy)(void *renderer, void *texture, const struct port_library_rect *from,
	const struct port_library_rect *to);
static void (*port_library_render_present)(void *renderer);
static int (*port_library_read_pixels)(void *renderer, const struct port_library_rect *rect, uint32_t format,
	void *pixels, int pitch);
static int (*port_library_texture_scale)(void *texture, int mode); /* optional (newer versions) */
static int (*port_library_render_target)(void *renderer, void *texture); /* optional: the sharp filter's pass */
/* optional (newer versions): the renderer's wait for the display's
   refresh set once it is made; the window's display's mode */
static int (*port_library_refresh_wait)(void *renderer, int on);
static int (*port_library_window_mode)(void *window, struct port_library_mode *mode);

static unsigned char *port_library_scratch;
static size_t port_library_scratch_size;

/* the way frames are drawn: the renderer (with its texture of the frame's
   size, remade when the frame's size changes or the renderer's device was
   lost), or the window's surface while there is none. The frame's texture
   is scaled linear or by the nearest texel as the filter needs it
   (port_window_smoothing); for the sharp filter the renderer first draws
   it into a second texture, its target, at the whole factors' size, each
   frame pixel repeated, and that texture is drawn linear to the picture.
   port_library_targets: the renderer draws into textures (the sharp
   filter's pass; without it the sharp filter is linear) */
static void *port_library_renderer;
static void *port_library_texture;
static unsigned port_library_texture_width, port_library_texture_height;
static int port_library_texture_lost, port_library_texture_linear;
static void *port_library_target;
static unsigned port_library_target_width, port_library_target_height;
static int port_library_targets;
/* the renderer's hand-over waits for the display's refresh
   (HALO2_PORT_WINDOW_VSYNC) */
static int port_library_waits;
static char port_library_renderer_name[24];
/* the renderer draws on the processor (the library's software
   renderer): its clear is a fill of the whole inside, which a picture
   covering the inside makes needless (port_library_render) */
static int port_library_renderer_software;
/* for tests (port_window_library_keep_drawn): each frame the renderer
   draws read back before it goes to the display */
static int port_library_keep;
static unsigned char *port_library_drawn;
static size_t port_library_drawn_size;
static unsigned port_library_drawn_width, port_library_drawn_height;

#ifndef _WIN32
/* A display that goes away on a Wayland desktop: unplugged, or a monitor
   that drops its line as it goes to sleep. Version 2.30.0 of the library
   gives the display's record back and then reads it, and gives it back once
   more, unless it was the last display of its list; the program ended there,
   with the level's progress. The library tells of the display before it does
   so, and lets a program put its own calls in the place of the one that
   gives memory back. So what is given back from that event to the next look
   at the events is kept for a while, and the second time is left out. A
   version without the fault notices nothing. Only the window's thread is
   held up so; the kept pieces are some hundred bytes a display, and the
   oldest goes when their places are used up. */
#define PORT_LIBRARY_DISPLAY_EVENT 0x150u
#define PORT_LIBRARY_DISPLAY_GONE 3
#define PORT_LIBRARY_KEPT 256
static void (*port_library_give_back)(void *piece); /* the library's own */
static void *port_library_kept[PORT_LIBRARY_KEPT];
static unsigned port_library_kept_next;
static int port_library_display_went;
static pthread_t port_library_display_thread;

static void port_library_keep_or_give_back(void *piece)
{
	unsigned i;
	void *oldest;
	if (!piece || !__atomic_load_n(&port_library_display_went, __ATOMIC_ACQUIRE) ||
		!pthread_equal(port_library_display_thread, pthread_self()))
	{
		port_library_give_back(piece);
		return;
	}
	for (i = 0; i < PORT_LIBRARY_KEPT; i++)
		if (port_library_kept[i] == piece)
			return;
	oldest = port_library_kept[port_library_kept_next];
	port_library_kept[port_library_kept_next] = piece;
	port_library_kept_next = (port_library_kept_next + 1) % PORT_LIBRARY_KEPT;
	if (oldest)
		port_library_give_back(oldest);
}

static int port_library_display_watch(void *nothing, union port_library_event *event)
{
	(void)nothing;
	if (event->kind == PORT_LIBRARY_DISPLAY_EVENT && event->window.what == PORT_LIBRARY_DISPLAY_GONE)
	{
		port_library_display_thread = pthread_self();
		__atomic_store_n(&port_library_display_went, 1, __ATOMIC_RELEASE);
	}
	return 1;
}

/* before the library's start: its pieces from then on come back this way;
   and after it, as a start begins with no watches */
static void port_library_keep_displays(void)
{
	typedef void *(*make_call)(size_t), *(*make_clear_call)(size_t, size_t), *(*make_again_call)(void *, size_t);
	typedef void (*give_back_call)(void *);
	void (*get)(make_call *, make_clear_call *, make_again_call *, give_back_call *);
	int (*set)(make_call, make_clear_call, make_again_call, give_back_call);
	make_call make = NULL;
	make_clear_call make_clear = NULL;
	make_again_call make_again = NULL;
	*(void **)&get = dlsym(port_library, "SDL_GetMemoryFunctions");
	*(void **)&set = dlsym(port_library, "SDL_SetMemoryFunctions");
	if (!get || !set)
		return;
	port_library_give_back = NULL;
	get(&make, &make_clear, &make_again, &port_library_give_back);
	if (make && make_clear && make_again && port_library_give_back)
		set(make, make_clear, make_again, port_library_keep_or_give_back);
}

static void port_library_watch_displays(void)
{
	void (*watch)(int (*call)(void *, union port_library_event *), void *);
	*(void **)&watch = dlsym(port_library, "SDL_AddEventWatch");
	if (watch)
		watch(port_library_display_watch, NULL);
}
#endif

static void port_library_let_go(void)
{
	if (port_library_window)
		port_library_window = NULL;
	if (port_library)
		dlclose(port_library);
	port_library = NULL;
}

/* HALO2_PORT_WINDOW_VSYNC=1 with a renderer: its hand-over waits for the
   display's refresh when the library's call that sets it says yes (or, in
   a version without the call, when the renderer made with the wait reports
   it); window.c is told, with the display's refresh rate when the library
   gives it. Otherwise one note says the frames go without the wait */
static void port_library_wait_for_refresh(void)
{
	struct port_library_renderer_info info;
	struct port_library_mode mode;
	static char text[200]; /* once: the renderer is made once */
	int hertz = 0;
	memset(&info, 0, sizeof(info));
	if (port_library_refresh_wait)
		port_library_waits = port_library_refresh_wait(port_library_renderer, 1) == 0;
	else
		port_library_waits = port_library_renderer_info(port_library_renderer, &info) == 0 &&
			(info.flags & PORT_LIBRARY_RENDER_REFRESH);
	if (!port_library_waits)
	{
		snprintf(text, sizeof(text), "the window library's renderer cannot wait for the display's refresh (%s); "
			"the frames are shown as they come", port_library_refresh_wait ? port_library_error() :
			"it did not take the wait");
		port_window_note(text);
		return;
	}
	memset(&mode, 0, sizeof(mode));
	if (port_library_window_mode && port_library_window_mode(port_library_window, &mode) == 0 &&
		mode.refresh_rate > 0 && mode.refresh_rate < 1000)
		hertz = mode.refresh_rate;
	port_window_on_refresh_wait(1, hertz);
}

/* HALO2_PORT_WINDOW_RENDERER: auto (unset: an accelerated renderer when
   the library makes one, else the surface, without a word), accelerated
   or software (that renderer, else the surface with a note), surface (no
   renderer). Called once the window is there */
static void port_library_choose_drawing(void)
{
	const char *how = port_window_setting("HALO2_PORT_WINDOW_RENDERER");
	struct port_library_renderer_info info;
	static char text[200]; /* kept: a note's text is kept by the notes */
	int asked;
	if (how && strcmp(how, "surface") == 0)
		return;
	if (how && strcmp(how, "auto") != 0 && strcmp(how, "accelerated") != 0 && strcmp(how, "software") != 0)
	{
		port_window_note("HALO2_PORT_WINDOW_RENDERER is not auto, accelerated, software or surface; auto");
		how = NULL;
	}
	asked = how && strcmp(how, "auto") != 0;
#define PORT_LIBRARY_CALL(pointer, name) (*(void **)&(pointer) = dlsym(port_library, name)) != NULL
	if (!(PORT_LIBRARY_CALL(port_library_create_renderer, "SDL_CreateRenderer") &&
			PORT_LIBRARY_CALL(port_library_destroy_renderer, "SDL_DestroyRenderer") &&
			PORT_LIBRARY_CALL(port_library_renderer_info, "SDL_GetRendererInfo") &&
			PORT_LIBRARY_CALL(port_library_output_size, "SDL_GetRendererOutputSize") &&
			PORT_LIBRARY_CALL(port_library_create_texture, "SDL_CreateTexture") &&
			PORT_LIBRARY_CALL(port_library_destroy_texture, "SDL_DestroyTexture") &&
			PORT_LIBRARY_CALL(port_library_update_texture, "SDL_UpdateTexture") &&
			PORT_LIBRARY_CALL(port_library_texture_blend, "SDL_SetTextureBlendMode") &&
			PORT_LIBRARY_CALL(port_library_draw_colour, "SDL_SetRenderDrawColor") &&
			PORT_LIBRARY_CALL(port_library_viewport, "SDL_RenderSetViewport") &&
			PORT_LIBRARY_CALL(port_library_clear, "SDL_RenderClear") &&
			PORT_LIBRARY_CALL(port_library_copy, "SDL_RenderCopy") &&
			PORT_LIBRARY_CALL(port_library_render_present, "SDL_RenderPresent") &&
			PORT_LIBRARY_CALL(port_library_read_pixels, "SDL_RenderReadPixels")))
	{
		if (asked)
			port_window_note("the window library has no 2-D renderer; the window's surface draws the frames");
		return;
	}
#undef PORT_LIBRARY_CALL
	*(void **)&port_library_texture_scale = dlsym(port_library, "SDL_SetTextureScaleMode");
	*(void **)&port_library_refresh_wait = dlsym(port_library, "SDL_RenderSetVSync");
	*(void **)&port_library_window_mode = dlsym(port_library, "SDL_GetWindowDisplayMode");
	/* the wait for the display's refresh: set by its own call once the
	   renderer is made (the library's software renderer takes it only so),
	   or, in a version without that call, asked for in the making */
	port_library_renderer = port_library_create_renderer(port_library_window, -1,
		(how && strcmp(how, "software") == 0 ? PORT_LIBRARY_RENDER_SOFTWARE : PORT_LIBRARY_RENDER_ACCELERATED) |
		(port_window_refresh_wanted() && !port_library_refresh_wait ? PORT_LIBRARY_RENDER_REFRESH : 0u));
	if (!port_library_renderer)
	{
		if (asked)
		{
			snprintf(text, sizeof(text), "the window library made no %s renderer (%s); the window's surface draws "
				"the frames", how, port_library_error());
			port_window_note(text);
		}
		return;
	}
	if (port_window_refresh_wanted())
		port_library_wait_for_refresh();
	memset(&info, 0, sizeof(info));
	snprintf(port_library_renderer_name, sizeof(port_library_renderer_name), "%s",
		port_library_renderer_info(port_library_renderer, &info) == 0 && info.name ? info.name : "(unnamed)");
	port_library_renderer_software = (info.flags & PORT_LIBRARY_RENDER_SOFTWARE) != 0;
	/* the sharp filter's pass: the renderer's drawing into a texture */
	*(void **)&port_library_render_target = dlsym(port_library, "SDL_SetRenderTarget");
	port_library_targets = port_library_render_target && (info.flags & PORT_LIBRARY_RENDER_TARGETS);
	if (!port_library_targets && strcmp(port_window_filter_name(), "sharp") == 0)
		port_window_note("the window library's renderer cannot draw into a texture; the sharp filter is linear there");
}

/* a texture of the renderer's for the frame (streaming) or the sharp
   filter's pass (target): 32-bit pixels, no blending, scaled linear or by
   the nearest texel (the texture's own scaling call where the library has
   it; else the library's scaling setting, which a texture takes when it is
   made) */
static void *port_library_make_texture(int access, unsigned width, unsigned height, int linear)
{
	void *texture;
	port_library_set("SDL_RENDER_SCALE_QUALITY", linear ? "linear" : "nearest");
	texture = port_library_create_texture(port_library_renderer, PORT_LIBRARY_XRGB32, access, (int)width,
		(int)height);
	if (!texture)
		return NULL;
	port_library_texture_blend(texture, PORT_LIBRARY_BLEND_NONE);
	if (port_library_texture_scale)
		port_library_texture_scale(texture, linear ? PORT_LIBRARY_SCALE_LINEAR : PORT_LIBRARY_SCALE_NEAREST);
	return texture;
}

/* A renderer that has drawn can fail for a while and then draw again: a
   graphics card's device is lost while the screen is locked or a question
   of the system's covers it, when the PC wakes, or when its driver is
   started anew. So a frame it fails is left out and the next one tried
   with textures made again, until it has failed for PORT_LIBRARY_PATIENCE
   seconds of the window's having the focus (behind a locked screen it has
   none, however long that lasts); then it is given up. */
#define PORT_LIBRARY_PATIENCE 3.0
#define PORT_LIBRARY_PATIENCE_STEP 0.1 /* the most one frame counts for: a PC's sleep is no failing */
static int port_library_drew, port_library_failing;
static double port_library_failed_at, port_library_failed_for;

static int port_library_try_later(void)
{
	double now = port_window_clock(), step = now - port_library_failed_at;
	if (!port_library_drew)
		return 0; /* it never drew: nothing to wait for */
	port_library_failed_at = now;
	port_library_texture_lost = 1;
	if (!port_library_failing)
	{
		port_library_failing = 1;
		port_library_failed_for = 0;
	}
	else if (port_library_window_flags(port_library_window) & PORT_LIBRARY_INPUT_FOCUS)
		port_library_failed_for += step < PORT_LIBRARY_PATIENCE_STEP ? step : PORT_LIBRARY_PATIENCE_STEP;
	return port_library_failed_for < PORT_LIBRARY_PATIENCE;
}

/* the renderer failed a frame: 0, the frame is left out, while it may
   draw again; else -1, it is let go, and the window's surface draws from
   now on (one note) */
static int port_library_renderer_failed(const char *what)
{
	static char text[240]; /* once: there is no renderer after it */
	/* a sharp filter's pass that failed half way leaves the renderer
	   drawing into the pass's texture, whose size it would then tell as the
	   window's at the next frame */
	if (port_library_targets)
		port_library_render_target(port_library_renderer, NULL);
	if (port_library_try_later())
		return 0;
	snprintf(text, sizeof(text), "the window library's renderer could not %s (%s); the window's surface draws the "
		"frames from now on%s", what, port_library_error(),
		port_library_waits ? ", with no wait for the display's refresh" : "");
	port_window_note(text);
	if (port_library_waits)
		port_window_on_refresh_wait(0, 0);
	port_library_waits = 0;
	if (port_library_texture)
		port_library_destroy_texture(port_library_texture);
	port_library_texture = NULL;
	if (port_library_target)
		port_library_destroy_texture(port_library_target);
	port_library_target = NULL;
	port_library_destroy_renderer(port_library_renderer);
	port_library_renderer = NULL;
	port_library_renderer_name[0] = 0;
	return -1;
}

#ifdef _WIN32
/* the system's number for the last failure on this thread, and the one of
   a file that is no library of this program's kind */
static uint32_t (__attribute__((stdcall)) *port_library_last_error)(void);
#define PORT_LIBRARY_WRONG_KIND 193u
#endif

#ifndef _WIN32
/* on a Wayland desktop the library from 2.30 on opens the
   window by Wayland itself, where its own choice is the X server inside
   the desktop. Through that one the pointer was left outside the window
   after full screen in 14 returns of 16, and the game then got no motion
   and no click; by Wayland in none. SDL_VIDEODRIVER or
   HALO2_PORT_WINDOW_DRIVER still picks another */
static int port_library_wants_wayland(void)
{
	struct port_library_version version = {0, 0, 0};
	const char *display = getenv("WAYLAND_DISPLAY"), *asked = getenv("SDL_VIDEODRIVER");
	if (!display || !*display || (asked && *asked))
		return 0;
	port_library_version(&version);
	return version.major > 2 || (version.major == 2 && version.minor >= 30);
}
#endif

static int port_library_open(char *why, size_t room)
{
	const char *driver = port_window_setting("HALO2_PORT_WINDOW_DRIVER");
	struct port_library_rect usable;
	unsigned width, height, free_width = 0, free_height = 0;
	int started = 0;
	port_library_file = port_window_setting("HALO2_PORT_WINDOW_LIBRARY");
	if (!port_library_file)
		port_library_file = PORT_WINDOW_LIBRARY_FILE;
#ifdef _WIN32
	*(void **)&port_library_last_error = dlsym(dlopen("kernel32.dll", RTLD_NOW), "GetLastError");
#endif
	port_library = dlopen(port_library_file, RTLD_NOW | RTLD_LOCAL);
	if (!port_library)
	{
#ifndef _WIN32
		/* a file that is there and cannot be loaded, most often as another
		   library it needs has no 32-bit form here: the loader's own words
		   name that one, and "not there" would send the player after the
		   wrong file */
		const char *said = dlerror();
		size_t own = strlen(port_library_file);
		if (said && strncmp(said, port_library_file, own) != 0)
		{
			snprintf(why, room, "the window library %s cannot be loaded, as a library it needs is not there or not "
				"right (%s)", port_library_file, said);
			return 0;
		}
		if (said && !strstr(said, "No such file"))
		{
			snprintf(why, room, "the window library cannot be loaded (%s)", said);
			return 0;
		}
#endif
#ifdef _WIN32
		/* a file of that name that is no library for a 32-bit program,
		   as the 64-bit one of the same name most PCs' games have: said
		   at once, since the system's own calls then open the window and
		   the reason would be lost */
		if (port_library_last_error && port_library_last_error() == PORT_LIBRARY_WRONG_KIND)
		{
			/* the line made by itself, not from the reason: the room
			   for that is short, and a long path would end the line
			   before it says what is wrong */
			static char text[1200];
			snprintf(why, room, "not a window library a 32-bit program can load: %s", port_library_file);
			snprintf(text, sizeof(text), "the window library %s is there, but not one a 32-bit program can load; the "
				"system's own window calls are used", port_library_file);
			port_window_note(text);
			return 0;
		}
#endif
		snprintf(why, room, "the window library %s is not there", port_library_file);
		return 0;
	}
#define PORT_LIBRARY_CALL(pointer, name) (*(void **)&(pointer) = dlsym(port_library, name)) != NULL
	if (!(PORT_LIBRARY_CALL(port_library_start, "SDL_Init") && PORT_LIBRARY_CALL(port_library_stop, "SDL_Quit") &&
			PORT_LIBRARY_CALL(port_library_error, "SDL_GetError") &&
			PORT_LIBRARY_CALL(port_library_set, "SDL_SetHint") &&
			PORT_LIBRARY_CALL(port_library_create_window, "SDL_CreateWindow") &&
			PORT_LIBRARY_CALL(port_library_set_size, "SDL_SetWindowSize") &&
			PORT_LIBRARY_CALL(port_library_get_size, "SDL_GetWindowSize") &&
			PORT_LIBRARY_CALL(port_library_minimum_size, "SDL_SetWindowMinimumSize") &&
			PORT_LIBRARY_CALL(port_library_set_fullscreen, "SDL_SetWindowFullscreen") &&
			PORT_LIBRARY_CALL(port_library_window_surface, "SDL_GetWindowSurface") &&
			PORT_LIBRARY_CALL(port_library_update_surface, "SDL_UpdateWindowSurface") &&
			PORT_LIBRARY_CALL(port_library_next_event, "SDL_PollEvent") &&
			PORT_LIBRARY_CALL(port_library_relative_mouse, "SDL_SetRelativeMouseMode") &&
			PORT_LIBRARY_CALL(port_library_window_flags, "SDL_GetWindowFlags") &&
			PORT_LIBRARY_CALL(port_library_window_number, "SDL_GetWindowID") &&
			PORT_LIBRARY_CALL(port_library_driver, "SDL_GetCurrentVideoDriver") &&
			PORT_LIBRARY_CALL(port_library_convert, "SDL_ConvertPixels") &&
			PORT_LIBRARY_CALL(port_library_version, "SDL_GetVersion")))
	{
		snprintf(why, room, "the window library %s lacks a call the window needs", port_library_file);
		port_library_let_go();
		return 0;
	}
#undef PORT_LIBRARY_CALL
	/* before the start: the library's handlers of the interrupt and
	   termination signals stay off, and a driver asked for is the one */
	port_library_set("SDL_NO_SIGNAL_HANDLERS", "1");
#ifndef _WIN32
	port_library_keep_displays();
#endif
#ifdef _WIN32
	/* Windows: the process aware of each display's density, as the
	   system's own backend makes it (sizes in the display's pixels, the
	   picture not enlarged by the system; the library takes what an
	   older Windows has of it); a version of the library without the
	   setting leaves it as it is */
	port_library_set("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
#endif
	if (driver)
		port_library_set("SDL_VIDEODRIVER", driver);
#ifndef _WIN32
	else if (port_library_wants_wayland())
	{
		/* tried first; where it does not start, the library's own choice */
		port_library_set("SDL_VIDEODRIVER", "wayland");
		started = port_library_start(PORT_LIBRARY_VIDEO) == 0;
		if (!started)
		{
			port_library_stop();
			port_library_set("SDL_VIDEODRIVER", "");
		}
	}
#endif
	if (!started && port_library_start(PORT_LIBRARY_VIDEO) != 0)
	{
		snprintf(why, room, "no display: the window library could not start its video (%s)", port_library_error());
		port_library_stop();
		port_library_let_go();
		return 0;
	}
#ifndef _WIN32
	port_library_watch_displays();
#endif
	/* keys only: the library's text input (on by default on a desktop,
	   where it may open the system's input method window) is turned off */
	*(void **)&port_library_stop_text = dlsym(port_library, "SDL_StopTextInput");
	if (port_library_stop_text)
		port_library_stop_text();
	/* the first display's room, less the panels the desktop keeps there
	   (the library's usable bounds) and the allowance for the frame */
	*(void **)&port_library_usable = dlsym(port_library, "SDL_GetDisplayUsableBounds");
	if (port_library_usable && port_library_usable(0, &usable) == 0 && usable.width > PORT_LIBRARY_FRAME_WIDTH &&
		usable.height > PORT_LIBRARY_FRAME_HEIGHT)
	{
		free_width = (unsigned)(usable.width - PORT_LIBRARY_FRAME_WIDTH);
		free_height = (unsigned)(usable.height - PORT_LIBRARY_FRAME_HEIGHT);
	}
	port_window_first_size(free_width, free_height, &width, &height);
	port_library_window = port_library_create_window(PORT_WINDOW_TITLE, PORT_LIBRARY_CENTRED,
		PORT_LIBRARY_CENTRED, (int)width, (int)height, PORT_LIBRARY_SHOWN | PORT_LIBRARY_RESIZABLE);
	if (!port_library_window)
	{
		snprintf(why, room, "the window library could not open a window (%s)", port_library_error());
		port_library_stop();
		port_library_let_go();
		return 0;
	}
	/* the player may make it small, not nothing */
	port_library_minimum_size(port_library_window, 64, 48);
	/* the call that sets the window's title, for the frame rate in it */
	*(void **)&port_library_set_title = dlsym(port_library, "SDL_SetWindowTitle");
	/* the call that hides the window, for the player's close */
	*(void **)&port_library_hide_window = dlsym(port_library, "SDL_HideWindow");
	*(void **)&port_library_show_window = dlsym(port_library, "SDL_ShowWindow");
	*(void **)&port_library_displays = dlsym(port_library, "SDL_GetNumVideoDisplays");
	/* the calls that tell and set its place, for the way back from full
	   screen */
	*(void **)&port_library_get_place = dlsym(port_library, "SDL_GetWindowPosition");
	*(void **)&port_library_set_place = dlsym(port_library, "SDL_SetWindowPosition");
	*(void **)&port_library_saver_allowed = dlsym(port_library, "SDL_IsScreenSaverEnabled");
	*(void **)&port_library_saver_on = dlsym(port_library, "SDL_EnableScreenSaver");
	*(void **)&port_library_saver_off = dlsym(port_library, "SDL_DisableScreenSaver");
	port_library_choose_drawing();
	if (port_window_refresh_wanted() && !port_library_renderer)
		port_window_note("the window's surface cannot wait for the display's refresh (only the window library's "
			"renderer can: HALO2_PORT_WINDOW_RENDERER); the frames are shown as they come");
	return 1;
}

static void port_library_resize(unsigned width, unsigned height)
{
	port_library_set_size(port_library_window, (int)width, (int)height);
}

static void port_library_size(unsigned *width, unsigned *height)
{
	int w = 0, h = 0;
	port_library_get_size(port_library_window, &w, &h);
	*width = w > 0 ? (unsigned)w : 0;
	*height = h > 0 ? (unsigned)h : 0;
}

/* the window's surface took a frame, or did not. One it does not take now
   and then (the window changing its size) is no matter; none for a second
   is a window that stays as it is with nothing said, so one line says it */
#define PORT_LIBRARY_SURFACE_QUIET 1.0
static int port_library_surface_took(int took)
{
	static char text[240]; /* once: a note's text is kept by the notes */
	static double failing_since;
	static int failing;
	double now;
	if (took || text[0])
		return failing = 0, took;
	now = port_window_clock();
	if (!failing)
	{
		failing = 1;
		failing_since = now;
	}
	else if (now - failing_since >= PORT_LIBRARY_SURFACE_QUIET)
	{
		snprintf(text, sizeof(text), "the window's surface has taken no frame for a second (%s); the window shows "
			"none until it does", port_library_error());
		port_window_note(text);
	}
	return 0;
}

/* the surface is asked for at each frame: after a change of the window's
   size the library gives a new one of the new size */
static int port_library_show_surface(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	struct port_library_surface *surface = port_library_window_surface(port_library_window);
	unsigned out_width, out_height;
	uint32_t format;
	unsigned char *target;
	size_t target_pitch;
	int direct, updated;
	double began, copied, drawn;
	if (!surface || !surface->pixels || !surface->format || surface->width <= 0 || surface->height <= 0)
		return 0;
	out_width = (unsigned)surface->width;
	out_height = (unsigned)surface->height;
	port_window_fit(width, height, out_width, out_height, picture);
	format = surface->format->format;
	direct = format == PORT_LIBRARY_XRGB32 || format == PORT_LIBRARY_ARGB32;
	if (direct)
	{
		target = (unsigned char *)surface->pixels;
		target_pitch = (size_t)surface->pitch;
	}
	else
	{
		/* another surface format: the frame made in the device's order,
		   then converted by the library */
		size_t bytes = (size_t)out_width * out_height * 4;
		if (bytes > port_library_scratch_size)
		{
			unsigned char *more = realloc(port_library_scratch, bytes);
			if (!more)
				return 0;
			port_library_scratch = more;
			port_library_scratch_size = bytes;
		}
		target = port_library_scratch;
		target_pitch = (size_t)out_width * 4;
	}
	began = port_window_clock();
	port_window_draw(target, target_pitch, pixels, width, height, pitch, picture);
	copied = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_COPY, copied - began);
	if (!direct && port_library_convert((int)out_width, (int)out_height, PORT_LIBRARY_XRGB32, target,
			(int)target_pitch, format, surface->pixels, surface->pitch) != 0)
		return 0;
	drawn = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_DRAW, drawn - copied);
	updated = port_library_update_surface(port_library_window) == 0;
	port_window_on_part(PORT_WINDOW_PART_HANDOVER, port_window_clock() - drawn);
	return updated;
}

/* by the renderer: the frame at its own size into the texture (made again
   at another size, or after the renderer's device was lost), the inside
   cleared black, the texture drawn at the picture's place (scaled there
   by the nearest texel, or linear by the filter; for the sharp filter
   drawn first into the target texture at the whole factors' size, which
   is then drawn linear to the picture), handed to the display. The
   inside's size is the renderer's output, in the display's pixels. 0
   while it fails for a moment (the frame left out), -1 when it gave up
   (the surface then draws) */
static int port_library_render(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	int out_width = 0, out_height = 0, smooth, linear;
	unsigned factor_x = 1, factor_y = 1;
	struct port_library_rect to;
	double began, copied, presented;
	int covered;
	if (port_library_output_size(port_library_renderer, &out_width, &out_height) != 0)
		return port_library_renderer_failed("tell the window's size");
	if (out_width <= 0 || out_height <= 0)
		return 0;
	port_window_fit(width, height, (unsigned)out_width, (unsigned)out_height, picture);
	if (port_library_texture_lost && port_library_target)
	{
		/* the device was lost: the pass's texture too is made again when
		   it is next needed */
		port_library_destroy_texture(port_library_target);
		port_library_target = NULL;
	}
	smooth = port_window_smoothing(width, height, picture->width, picture->height, &factor_x, &factor_y);
	if (smooth == PORT_WINDOW_SHARP && !port_library_targets)
		smooth = PORT_WINDOW_LINEAR;
	if (smooth == PORT_WINDOW_SHARP)
	{
		/* the pass's texture: the frame's size times the factors */
		unsigned target_width = width * factor_x, target_height = height * factor_y;
		if (port_library_target && (target_width != port_library_target_width ||
				target_height != port_library_target_height))
		{
			port_library_destroy_texture(port_library_target);
			port_library_target = NULL;
		}
		if (!port_library_target)
		{
			port_library_target = port_library_make_texture(PORT_LIBRARY_TEXTURE_TARGET, target_width, target_height, 1);
			port_library_target_width = target_width;
			port_library_target_height = target_height;
		}
		if (!port_library_target && port_library_try_later())
			return 0;
		if (!port_library_target)
		{
			static char text[200]; /* once: the pass is not tried again */
			snprintf(text, sizeof(text), "the window library's renderer could not make the sharp filter's texture "
				"of %u x %u (%s); the sharp filter is linear from now on", target_width, target_height,
				port_library_error());
			port_window_note(text);
			port_library_targets = 0;
			smooth = PORT_WINDOW_LINEAR;
		}
	}
	linear = smooth == PORT_WINDOW_LINEAR;
	if (port_library_texture &&
		(port_library_texture_lost || width != port_library_texture_width || height != port_library_texture_height ||
			(linear != port_library_texture_linear && !port_library_texture_scale)))
	{
		port_library_destroy_texture(port_library_texture);
		port_library_texture = NULL;
	}
	if (!port_library_texture)
	{
		port_library_texture = port_library_make_texture(PORT_LIBRARY_TEXTURE_STREAMING, width, height, linear);
		if (!port_library_texture)
		{
			return port_library_renderer_failed("make a texture of the frame's size");
		}
		port_library_texture_width = width;
		port_library_texture_height = height;
		port_library_texture_linear = linear;
	}
	else if (linear != port_library_texture_linear)
	{
		port_library_texture_scale(port_library_texture, linear ? PORT_LIBRARY_SCALE_LINEAR : PORT_LIBRARY_SCALE_NEAREST);
		port_library_texture_linear = linear;
	}
	port_library_texture_lost = 0;
	began = port_window_clock();
	if (port_library_update_texture(port_library_texture, NULL, pixels, (int)pitch) != 0)
	{
		return port_library_renderer_failed("take the frame");
	}
	copied = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_COPY, copied - began);
	if (smooth == PORT_WINDOW_SHARP &&
		(port_library_render_target(port_library_renderer, port_library_target) != 0 ||
			port_library_copy(port_library_renderer, port_library_texture, NULL, NULL) != 0 ||
			port_library_render_target(port_library_renderer, NULL) != 0))
	{
		return port_library_renderer_failed("draw the sharp filter's pass");
	}
	to.x = (int)picture->x;
	to.y = (int)picture->y;
	to.width = (int)picture->width;
	to.height = (int)picture->height;
	port_library_viewport(port_library_renderer, NULL);
	/* the bars: the inside cleared black first. Not by the
	   library's software renderer when the picture covers the whole
	   inside (the window at the frames' size or a whole scale of it, with
	   no bars): its clear is a fill of every pixel on the processor, and
	   the copy then writes every pixel again, with no blend, so nothing of
	   the clear would be seen and every pixel is the same without it. A
	   renderer on a graphics card keeps it: there a clear costs next to
	   nothing, and a card that draws in tiles reads the old picture back
	   in when a frame starts with none (README.md "The window's own
	   cost") */
	covered = port_library_renderer_software && to.x == 0 && to.y == 0 && to.width == out_width &&
		to.height == out_height;
	if (!covered)
		port_library_draw_colour(port_library_renderer, 0, 0, 0, 255);
	if ((!covered && port_library_clear(port_library_renderer) != 0) ||
		(to.width > 0 && to.height > 0 && port_library_copy(port_library_renderer,
			smooth == PORT_WINDOW_SHARP ? port_library_target : port_library_texture, NULL, &to) != 0))
	{
		return port_library_renderer_failed("draw the picture");
	}
	port_window_on_part(PORT_WINDOW_PART_DRAW, port_window_clock() - copied);
	if (port_library_keep)
	{
		/* a test's read-back, before the hand-over (after it the drawing's
		   buffer may hold anything) */
		size_t bytes = (size_t)out_width * (size_t)out_height * 4;
		if (bytes > port_library_drawn_size)
		{
			unsigned char *more = realloc(port_library_drawn, bytes);
			if (more)
				port_library_drawn = more, port_library_drawn_size = bytes;
		}
		port_library_drawn_width = port_library_drawn_height = 0;
		if (bytes <= port_library_drawn_size && port_library_read_pixels(port_library_renderer, NULL,
				PORT_LIBRARY_XRGB32, port_library_drawn, out_width * 4) == 0)
		{
			port_library_drawn_width = (unsigned)out_width;
			port_library_drawn_height = (unsigned)out_height;
		}
	}
	/* the hand-over (with the wait for the display's refresh, its time
	   apart as well) */
	began = port_window_clock();
	port_library_render_present(port_library_renderer);
	presented = port_window_clock() - began;
	if (port_library_waits)
		port_window_on_waited(presented);
	port_window_on_part(PORT_WINDOW_PART_HANDOVER, presented);
	port_library_drew = 1;
	port_library_failing = 0;
	return 1;
}

static int port_library_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	/* hidden or minimised: nothing of the window is seen, so nothing is
	   drawn (the frame is not in the window; the first frame after the
	   window comes back is drawn whole) */
	if (port_library_window_flags(port_library_window) & (PORT_LIBRARY_HIDDEN | PORT_LIBRARY_MINIMISED))
		return 0;
	if (port_library_renderer)
	{
		int drawn = port_library_render(pixels, width, height, pitch, picture);
		if (drawn >= 0)
			return drawn;
	}
	return port_library_surface_took(port_library_show_surface(pixels, width, height, pitch, picture));
}

void port_window_library_keep_drawn(int on)
{
	port_library_keep = on;
	port_library_drawn_width = port_library_drawn_height = 0;
}

const unsigned char *port_window_library_drawn(unsigned *width, unsigned *height)
{
	*width = port_library_drawn_width;
	*height = port_library_drawn_height;
	return port_library_drawn_width ? port_library_drawn : NULL;
}

const char *port_window_library_renderer(void)
{
	return port_library_renderer ? port_library_renderer_name : NULL;
}

/* the window's place and size before full screen, and from and
   until when the way back is looked at. The library put the window's
   inside where its frame had been, so the window came back lower by its
   title bar (36 pixels on the desktop measured) and lower again each time.
   Once the window has its old size, a shift no larger than a frame is
   undone; a larger one is another place, chosen by the window system */
static int port_library_place_x, port_library_place_y, port_library_place_width, port_library_place_height;
static int port_library_place_kept;
static double port_library_back_from, port_library_back_until;
#define PORT_LIBRARY_BACK_FROM 0.15 /* the size may still be the one before the change until then */
#define PORT_LIBRARY_BACK_UNTIL 2.0
#define PORT_LIBRARY_BACK_MOST 100

/* A Wayland desktop keeps a full-screen window's old place to itself, and
   when the display that was on is unplugged meanwhile, the way back puts the
   window there all the same: nowhere, with the game going on unseen (GNOME
   46). A Wayland window cannot be moved and is not told where it is, but one
   that is hidden and shown is a new one to the desktop, which gives it a
   place on a display that is there. The displays as full screen began; and
   the window is to be shown anew once it has its size back */
static int port_library_displays_before, port_library_show_anew;
static double port_library_show_at;

static void port_library_anew(void)
{
	if (!port_library_show_anew || port_window_clock() < port_library_show_at)
		return;
	port_library_show_anew = 0;
	port_library_hide_window(port_library_window);
	port_library_show_window(port_library_window);
	port_window_on_resize();
}

static void port_library_place_back(void)
{
	int x = 0, y = 0, width = 0, height = 0;
	double now;
	if (!port_library_back_from)
		return;
	now = port_window_clock();
	if (now < port_library_back_from)
		return;
	port_library_get_size(port_library_window, &width, &height);
	if (width != port_library_place_width || height != port_library_place_height)
	{
		if (now >= port_library_back_until)
			port_library_back_from = 0;
		return;
	}
	port_library_back_from = 0;
	port_library_get_place(port_library_window, &x, &y);
	x -= port_library_place_x;
	y -= port_library_place_y;
	if ((x || y) && abs(x) <= PORT_LIBRARY_BACK_MOST && abs(y) <= PORT_LIBRARY_BACK_MOST)
		port_library_set_place(port_library_window, port_library_place_x, port_library_place_y);
}

/* the mouse is captured (port_library_capture), and when its last motion
   came */
static int port_library_captured;
static double port_library_moved_at;
#define PORT_LIBRARY_STILL 1.0

/* a motion. The first after a second without one takes the
   captured mouse again. A Wayland desktop locks the pointer only for a
   mouse that is there at the capture, and nothing says when it could not:
   with one plugged in, or awake, only later, the view stopped turning at
   the window's edge and a click there went to another window */
static void port_library_motion_came(double now)
{
	if (port_library_captured && now - port_library_moved_at >= PORT_LIBRARY_STILL)
	{
		port_library_relative_mouse(0);
		if (port_library_relative_mouse(1) != 0)
			return; /* not this time: the next motion asks again (window.c holds the mouse as captured) */
	}
	port_library_moved_at = now;
}

/* when the window last had the focus again after it was gone, on
   the library's own clock. A press within a moment of it is the click that
   brought the player back to the window: the library's X window leaves it
   out, its Wayland one gives it on, and the game fired a shot. A loss
   counts only when the window had the focus as the last look at the events
   ended: as it opens the library may make the window a second time, with
   the focus, none and the focus again in one go */
static uint32_t port_library_return_time;
static int port_library_focus_now, port_library_focus_had, port_library_focus_gone;
#define PORT_LIBRARY_RETURN_CLICK 50 /* milliseconds */

/* The library keeps the display from its screen saver while its video is
   started; a window put away in the task bar needs none of that (the PC of
   a player who left would never rest or lock itself). Not where the
   player's own setting lets the saver come. */
static void port_library_let_rest(int on)
{
	if (!port_library_saver_allowed || !port_library_saver_on || !port_library_saver_off)
		return;
	if (on && !port_library_saver_allowed())
	{
		port_library_saver_on();
		port_library_resting = 1;
	}
	else if (!on && port_library_resting)
	{
		port_library_saver_off();
		port_library_resting = 0;
	}
}

static void port_library_pump(void)
{
	union port_library_event event;
	int taken;
	double asked, got;
#ifndef _WIN32
	/* (the library is done with a display that went) */
	__atomic_store_n(&port_library_display_went, 0, __ATOMIC_RELEASE);
#endif
	port_library_place_back();
	port_library_anew();
	/* at most this many a frame, so a flood cannot hold the game; each ask
	   of the library's queue and each event's handling timed (README.md
	   "Where the events' time goes") */
	for (taken = 0; taken < 4096; taken++)
	{
		int any;
		asked = port_window_clock();
		any = port_library_next_event(&event);
		got = port_window_clock();
		port_window_on_event_part(any ? PORT_WINDOW_EVENT_ASK : PORT_WINDOW_EVENT_EMPTY, got - asked);
		if (!any)
			break;
		port_window_on_event();
		switch (event.kind)
		{
		case PORT_LIBRARY_QUIT:
			port_window_on_message(PORT_WINDOW_MESSAGE_WINDOW);
			port_window_on_close();
			break;
		case PORT_LIBRARY_WINDOW_EVENT:
			port_window_on_message(PORT_WINDOW_MESSAGE_WINDOW);
			if (event.window.what == PORT_LIBRARY_SIZE_CHANGED || event.window.what == PORT_LIBRARY_RESIZED ||
				event.window.what == PORT_LIBRARY_EXPOSED)
				port_window_on_resize();
			else if (event.window.what == PORT_LIBRARY_FOCUS_GAINED)
			{
				if (port_library_focus_gone)
					port_library_return_time = event.window.time;
				port_library_focus_gone = 0;
				port_library_focus_now = 1;
				port_window_on_focus(1);
			}
			else if (event.window.what == PORT_LIBRARY_FOCUS_LOST)
			{
				port_library_focus_gone = port_library_focus_had;
				port_library_focus_now = 0;
				port_window_on_focus(0);
			}
			else if (event.window.what == PORT_LIBRARY_PUT_AWAY || event.window.what == PORT_LIBRARY_RESTORED)
				port_library_let_rest(event.window.what == PORT_LIBRARY_PUT_AWAY);
			else if (event.window.what == PORT_LIBRARY_CLOSE)
				port_window_on_close();
			break;
		case PORT_LIBRARY_KEY_DOWN:
		case PORT_LIBRARY_KEY_UP:
			port_window_on_message(PORT_WINDOW_MESSAGE_INPUT);
			if (!event.key.repeat && event.key.position >= 0)
				port_window_on_key((unsigned)event.key.position, event.kind == PORT_LIBRARY_KEY_DOWN);
			break;
		case PORT_LIBRARY_MOUSE_MOTION:
			port_window_on_message(PORT_WINDOW_MESSAGE_INPUT);
			port_library_motion_came(got);
			port_window_on_motion(event.motion.dx, event.motion.dy);
			break;
		case PORT_LIBRARY_BUTTON_DOWN:
		case PORT_LIBRARY_BUTTON_UP:
			port_window_on_message(PORT_WINDOW_MESSAGE_INPUT);
			if (event.kind == PORT_LIBRARY_BUTTON_DOWN && port_library_return_time &&
				event.button.time - port_library_return_time < PORT_LIBRARY_RETURN_CLICK)
				break;
			port_window_on_button(event.button.button, event.kind == PORT_LIBRARY_BUTTON_DOWN);
			break;
		case PORT_LIBRARY_WHEEL:
		{
			int steps = event.wheel.y;
			port_window_on_message(PORT_WINDOW_MESSAGE_INPUT);
			if (event.wheel.direction == PORT_LIBRARY_WHEEL_FLIPPED)
				steps = -steps;
			if (steps)
				port_window_on_wheel(steps);
			break;
		}
		case PORT_LIBRARY_DEVICE_RESET:
			port_window_on_message(PORT_WINDOW_MESSAGE_WINDOW);
			/* the renderer's textures are gone: the frame's is made again
			   at the redraw */
			port_library_texture_lost = 1;
			port_window_on_resize();
			break;
		case PORT_LIBRARY_TARGETS_RESET:
			port_window_on_message(PORT_WINDOW_MESSAGE_WINDOW);
			port_window_on_resize();
			break;
		default:
			port_window_on_message(PORT_WINDOW_MESSAGE_OTHER);
			break;
		}
		port_window_on_event_part(PORT_WINDOW_EVENT_HANDLE, port_window_clock() - got);
	}
	port_library_focus_had = port_library_focus_now;
}

static int port_library_capture(int on)
{
	int done = port_library_relative_mouse(on ? 1 : 0) == 0;
	port_library_captured = on && done;
	return done;
}

static int port_library_fullscreen(int on)
{
	int places = port_library_get_place && port_library_set_place, done;
	if (on && places && !port_library_back_from) /* else the place kept is still the one to come back to */
	{
		port_library_get_place(port_library_window, &port_library_place_x, &port_library_place_y);
		port_library_get_size(port_library_window, &port_library_place_width, &port_library_place_height);
		port_library_place_kept = !(port_library_window_flags(port_library_window) & PORT_LIBRARY_MAXIMISED);
	}
	done = port_library_set_fullscreen(port_library_window, on ? PORT_LIBRARY_FULLSCREEN_DESKTOP : 0) == 0;
	port_library_back_from = 0;
	if (!on && done && places && port_library_place_kept)
	{
		port_library_back_from = port_window_clock() + PORT_LIBRARY_BACK_FROM;
		port_library_back_until = port_window_clock() + PORT_LIBRARY_BACK_UNTIL;
	}
	if (port_library_displays && port_library_hide_window && port_library_show_window && done)
	{
		const char *driver = port_library_driver();
		if (on)
			port_library_displays_before = port_library_displays();
		port_library_show_anew = !on && driver && strcmp(driver, "wayland") == 0 &&
			port_library_displays() < port_library_displays_before;
		port_library_show_at = port_window_clock() + PORT_LIBRARY_BACK_FROM;
	}
	return done;
}

static int port_library_has_focus(void)
{
	return (port_library_window_flags(port_library_window) & PORT_LIBRARY_INPUT_FOCUS) != 0;
}

static void port_library_describe(char *text, size_t room)
{
	struct port_library_version version = {0, 0, 0};
	const char *driver = port_library_driver();
	const char *name = port_library_file, *at;
	/* the file's own name, without its folders: a long path given by
	   HALO2_PORT_WINDOW_LIBRARY would cut the version and the driver off
	   the line (the line that says the library is missing keeps the path) */
	for (at = port_library_file; *at; at++)
		if (*at == '/' || *at == '\\')
			name = at + 1;
	port_library_version(&version);
	snprintf(text, room, "window library %s %u.%u.%u, video driver %s%s%s", name, version.major,
		version.minor, version.patch, driver ? driver : "(none)", port_library_renderer ? ", renderer " : "",
		port_library_renderer ? port_library_renderer_name : "");
}

const char *port_window_library_unseen(void)
{
	const char *driver = port_library_window ? port_library_driver() : NULL;
	if (!driver || (strcmp(driver, "offscreen") != 0 && strcmp(driver, "dummy") != 0 && strcmp(driver, "evdev") != 0))
		return NULL;
	return port_window_setting("HALO2_PORT_WINDOW_DRIVER") || port_window_setting("SDL_VIDEODRIVER") ||
		port_window_setting("SDL_VIDEO_DRIVER") ? NULL : driver;
}

static unsigned port_library_window_id(void)
{
	return port_library_window ? (unsigned)port_library_window_number(port_library_window) : 0;
}

static int port_library_title(const char *text)
{
	if (!port_library_window)
		return 0;
	if (!port_library_set_title)
	{
		port_window_note("the window library has no call to set the window's title; it stays as it is");
		return 0;
	}
	port_library_set_title(port_library_window, text);
	return 1;
}

/* the player's close: the window hidden, so it leaves the display at once
   (on a desktop the window system takes it off the screen; the library's
   window and its renderer are kept until the process ends) */
static int port_library_hide(void)
{
	if (!port_library_window || !port_library_hide_window)
		return 0;
	port_library_hide_window(port_library_window);
	return (port_library_window_flags(port_library_window) & PORT_LIBRARY_HIDDEN) != 0;
}

const struct port_window_backend port_window_library_backend = {
	"window library", port_library_open, port_library_resize, port_library_size, port_library_show, port_library_pump,
	port_library_capture, port_library_has_focus, port_library_fullscreen, port_library_describe,
	port_library_window_id, port_library_title, port_library_hide,
	NULL /* the library's own pump is how it reads the window system's events: always made */};
