/* port/window/window_library_draw.c: a frame in the window on Linux and macOS, through
   SDL 2 ("the library" from here on; window_library.h), one of two ways
   (HALO2_PORT_WINDOW_RENDERER, docs/picture.md, "Two ways to draw"):

   - by the library's 2-D renderer. It takes the frame at its own size into a
     texture, and the graphics card or processor scales that to the picture's place;
   - into the library's surface of the window's pixels, each of them by
     window_draw.c.

   Start with port_library_choose_drawing for the choice of drawing method
   and port_library_show for one frame. If the renderer gives up,
   port_library_show draws that frame and later frames on the window's surface.

   The renderer scales a texture with the nearest or linear filter. For the
   sharp filter it first repeats each pixel of the frame in a second texture.
   It then scales that texture with the linear filter. */

#ifndef _WIN32

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_library.h"

/* pixels of 32 bits whose bytes in memory are blue, green, red and an unused byte
   (the first), as the graphics device has them, or alpha (the second) */
#define PORT_LIBRARY_XRGB32 0x16161804u /* SDL_PIXELFORMAT_XRGB8888 */
#define PORT_LIBRARY_ARGB32 0x16362004u /* SDL_PIXELFORMAT_ARGB8888 */

/* the start of the library's record of a pixel format (SDL_PixelFormat), and of a
   surface (SDL_Surface) */
struct port_library_format
{
	uint32_t format;
	void *palette;
	uint8_t bits_per_pixel;
	uint8_t bytes_per_pixel;
};

struct port_library_surface
{
	uint32_t flags;
	struct port_library_format *format;
	int width, height;
	int pitch;
	void *pixels;
};

/* a display's mode (SDL_DisplayMode); the refresh rate is 0 when it is not known */
struct port_library_mode
{
	uint32_t format;
	int width, height;
	int refresh_rate;
	void *driver_data;
};

/* the kinds of renderer: on the processor, on the graphics card, waiting for the
   display's refresh at the hand-over, and able to draw into a texture */
#define PORT_LIBRARY_RENDER_SOFTWARE 0x1u    /* SDL_RENDERER_SOFTWARE */
#define PORT_LIBRARY_RENDER_ACCELERATED 0x2u /* SDL_RENDERER_ACCELERATED */
#define PORT_LIBRARY_RENDER_REFRESH 0x4u     /* SDL_RENDERER_PRESENTVSYNC */
#define PORT_LIBRARY_RENDER_TARGETS 0x8u     /* SDL_RENDERER_TARGETTEXTURE */

/* SDL_RendererInfo */
struct port_library_renderer_info
{
	const char *name;
	uint32_t kinds;
	uint32_t format_count;
	uint32_t formats[16];
	int largest_width, largest_height;
};

/* a texture: written often by the program, or drawn into by the renderer; not
   blended with what is under it; scaled by the nearest texel or linear */
#define PORT_LIBRARY_TEXTURE_STREAMING 1 /* SDL_TEXTUREACCESS_STREAMING */
#define PORT_LIBRARY_TEXTURE_TARGET 2    /* SDL_TEXTUREACCESS_TARGET */
#define PORT_LIBRARY_BLEND_NONE 0        /* SDL_BLENDMODE_NONE */
#define PORT_LIBRARY_SCALE_NEAREST 0     /* SDL_ScaleModeNearest */
#define PORT_LIBRARY_SCALE_LINEAR 1      /* SDL_ScaleModeLinear */

struct port_library_texture
{
	void *texture;
	unsigned width, height;
};

/* the renderer, and what it draws with */
static struct
{
	void *renderer; /* NULL: the window's surface draws */
	char name[24];
	int software; /* it draws on the processor */
	int targets;  /* it draws into textures, as the sharp filter needs it */
	int waits;    /* the renderer accepts the refresh wait, even if it is temporarily off */
	struct port_library_texture frame, sharp;
	int frame_linear; /* how the frame's texture is scaled */
	int lost;         /* the textures are to be made again */
} port_library_drawing;

/* ---- the renderer chosen ---- */

/* what the renderer is; all 0 where it does not tell */
static struct port_library_renderer_info port_library_renderer_tells(void)
{
	struct port_library_renderer_info info;
	memset(&info, 0, sizeof(info));
	if (port_library.renderer_info(port_library_drawing.renderer, &info) != 0)
		memset(&info, 0, sizeof(info));
	return info;
}

/* For the status and log, treat a reported refresh interval of 1 ms or less
   as suspect. The rate never controls whether the renderer waits. */
#define PORT_LIBRARY_REFRESH_LIMIT 1000

/* Turns on the wait for the display's refresh after the renderer is made. Keeps
   in port_library_drawing.waits whether the renderer accepts it. If it does,
   port_window_on_refresh_wait is told the display's rate.
   If the renderer cannot wait, a note says so.
   On Wayland, if the window opens without focus and SDL can change the wait,
   port_library_switch_refresh_wait turns it off until the window gains focus. */
static void port_library_set_up_refresh_wait(void)
{
	struct port_library_mode mode;
	char text[200];
	int hertz = 0;
	if (port_library.refresh_wait)
		port_library_drawing.waits = port_library.refresh_wait(port_library_drawing.renderer, 1) == 0;
	else
		port_library_drawing.waits = (port_library_renderer_tells().kinds & PORT_LIBRARY_RENDER_REFRESH) != 0;
	if (!port_library_drawing.waits)
	{
		snprintf(text, sizeof(text), "the window library's renderer cannot wait for the display's refresh (%s); "
			"the frames are shown as they come", port_library.refresh_wait ? port_library.error() :
			"it did not take the wait");
		port_window_note(text);
		return;
	}
	memset(&mode, 0, sizeof(mode));
	if (port_library.window_display && port_library.display_mode &&
		port_library.display_mode(port_library.window_display(port_library_window), &mode) == 0 &&
		mode.refresh_rate > 0 && mode.refresh_rate < PORT_LIBRARY_REFRESH_LIMIT)
		hertz = mode.refresh_rate;
	port_window_on_refresh_wait(1, hertz);
	if (port_library_on_wayland() && !(port_library.window_flags(port_library_window) & PORT_LIBRARY_INPUT_FOCUS))
		port_library_switch_refresh_wait(0);
}

/* Turns the refresh wait on or off if the renderer accepts it and the
   library can change it. Wayland sends no refresh signal to a window
   that nobody sees. The library then waits a twentieth of a second per
   frame. Behind another window the game would run at 18 frames a second,
   too slowly for the other players in a shared game. */
void port_library_switch_refresh_wait(int on)
{
	if (port_library_drawing.waits && port_library.refresh_wait)
		port_library.refresh_wait(port_library_drawing.renderer, on);
}

/* what HALO2_PORT_WINDOW_RENDERER asks for; NULL for auto */
static const char *port_library_renderer_asked(void)
{
	const char *how = port_window_setting("HALO2_PORT_WINDOW_RENDERER");
	if (!how || strcmp(how, "auto") == 0)
		return NULL;
	if (strcmp(how, "accelerated") == 0 || strcmp(how, "software") == 0 || strcmp(how, "surface") == 0)
		return how;
	port_window_note("HALO2_PORT_WINDOW_RENDERER is not auto, accelerated, software or surface; auto");
	return NULL;
}

/* the renderer made: with auto one the library calls accelerated, else the one HOW names. Where there is none the
   window's surface draws; a note says so only to a player who asked for a renderer */
static int port_library_make_renderer(const char *how)
{
	const int software = how && strcmp(how, "software") == 0;
	const char *why;
	char text[200];
	if (!port_library_take_renderer())
	{
		if (how)
			port_window_note("the window library has no 2-D renderer; the window's surface draws the frames");
		return 0;
	}
	/* The wait for the display's refresh is set once the renderer is made, since the library's software renderer takes it
	   only so; a version without that call takes it here */
	port_library_drawing.renderer = port_library.create_renderer(port_library_window, -1,
		(software ? PORT_LIBRARY_RENDER_SOFTWARE : PORT_LIBRARY_RENDER_ACCELERATED) |
		(port_window_refresh_wanted() && !port_library.refresh_wait ? PORT_LIBRARY_RENDER_REFRESH : 0u));
	why = port_library_drawing.renderer ? "it has only its software one here" : port_library.error();
	/* a library made on version 3 gives its software renderer where it has no accelerated one */
	if (port_library_drawing.renderer && !software &&
		(port_library_renderer_tells().kinds & PORT_LIBRARY_RENDER_SOFTWARE))
	{
		port_library.destroy_renderer(port_library_drawing.renderer);
		port_library_drawing.renderer = NULL;
	}
	if (!port_library_drawing.renderer && how)
	{
		snprintf(text, sizeof(text), "the window library made no %s renderer (%s); the window's surface draws "
			"the frames", how, why);
		port_window_note(text);
	}
	return port_library_drawing.renderer != NULL;
}

/* Sets up the requested renderer or uses the window's surface if requested or if the renderer cannot be made. */
void port_library_choose_drawing(void)
{
	const char *how = port_library_renderer_asked();
	struct port_library_renderer_info info;
	if ((how && strcmp(how, "surface") == 0) || !port_library_make_renderer(how))
	{
		if (port_window_refresh_wanted())
			port_window_note("the window's surface cannot wait for the display's refresh (only the window library's "
				"renderer can: HALO2_PORT_WINDOW_RENDERER); the frames are shown as they come");
		return;
	}
	if (port_window_refresh_wanted())
		port_library_set_up_refresh_wait();
	info = port_library_renderer_tells();
	snprintf(port_library_drawing.name, sizeof(port_library_drawing.name), "%s", info.name ? info.name : "(unnamed)");
	port_library_drawing.software = (info.kinds & PORT_LIBRARY_RENDER_SOFTWARE) != 0;
	port_library_drawing.targets = port_library.render_target && (info.kinds & PORT_LIBRARY_RENDER_TARGETS);
	if (!port_library_drawing.targets && strcmp(port_window_filter_name(), "sharp") == 0)
		port_window_note("the window library's renderer cannot draw into a texture; the sharp filter is linear there");
}

/* Returns 1 if the renderer appears to draw on the graphics card.
   The library can call a driver accelerated even when it draws on the
   processor. For OpenGL, check the driver's name for three known Mesa
   software renderers. If the name is unavailable, trust the library. */
#define PORT_LIBRARY_DRIVER_NAME 0x1f01u /* OpenGL's GL_RENDERER */
int port_library_card_draws(void)
{
	static const char *const processors[] = {"llvmpipe", "softpipe", "Software Rasterizer"};
	const unsigned char *(*text)(unsigned what) = NULL;
	const char *driver;
	size_t i;
	if (!port_library_drawing.renderer || port_library_drawing.software)
		return 0;
	if (strncmp(port_library_drawing.name, "opengl", 6) == 0 && port_library.driver_call)
		*(void **)&text = port_library.driver_call("glGetString");
	driver = text ? (const char *)text(PORT_LIBRARY_DRIVER_NAME) : NULL;
	for (i = 0; driver && i < sizeof(processors) / sizeof(processors[0]); i++)
		if (strstr(driver, processors[i]))
			return 0;
	return 1;
}

const char *port_window_library_renderer(void)
{
	return port_library_drawing.renderer ? port_library_drawing.name : NULL;
}

/* ---- the renderer's textures ---- */

static void port_library_drop(struct port_library_texture *texture)
{
	if (texture->texture)
		port_library.destroy_texture(texture->texture);
	texture->texture = NULL;
}

/* a texture of 32-bit pixels made: 1, or 0. A version without the call that sets a texture's scaling gives it the
   library's setting for that, as it is when the texture is made */
static int port_library_make_texture(struct port_library_texture *made, int access, unsigned width, unsigned height,
	int linear)
{
	port_library.set("SDL_RENDER_SCALE_QUALITY", linear ? "linear" : "nearest");
	made->texture = port_library.create_texture(port_library_drawing.renderer, PORT_LIBRARY_XRGB32, access, (int)width,
		(int)height);
	made->width = width;
	made->height = height;
	if (!made->texture)
		return 0;
	port_library.texture_blend(made->texture, PORT_LIBRARY_BLEND_NONE);
	if (port_library.texture_scale)
		port_library.texture_scale(made->texture, linear ? PORT_LIBRARY_SCALE_LINEAR : PORT_LIBRARY_SCALE_NEAREST);
	return 1;
}

/* the texture the sharp filter draws into, made where there is none of that size: 1; 0 when it could not be made */
static int port_library_ready_sharp(unsigned width, unsigned height)
{
	struct port_library_texture *const sharp = &port_library_drawing.sharp;
	if (width != sharp->width || height != sharp->height)
		port_library_drop(sharp);
	return sharp->texture || port_library_make_texture(sharp, PORT_LIBRARY_TEXTURE_TARGET, width, height, 1);
}

/* the frame's texture, scaled linear or by the nearest texel: 1; 0 when it could not be made */
static int port_library_ready_frame(unsigned width, unsigned height, int linear)
{
	struct port_library_texture *const frame = &port_library_drawing.frame;
	const int rescaled = linear != port_library_drawing.frame_linear;
	if (port_library_drawing.lost || width != frame->width || height != frame->height ||
		(rescaled && !port_library.texture_scale))
		port_library_drop(frame);
	if (!frame->texture)
	{
		if (!port_library_make_texture(frame, PORT_LIBRARY_TEXTURE_STREAMING, width, height, linear))
			return 0;
	}
	else if (rescaled)
		port_library.texture_scale(frame->texture, linear ? PORT_LIBRARY_SCALE_LINEAR : PORT_LIBRARY_SCALE_NEAREST);
	port_library_drawing.frame_linear = linear;
	port_library_drawing.lost = 0;
	return 1;
}

void port_library_stop_drawing(void)
{
	if (port_library_drawing.waits)
		port_window_on_refresh_wait(0, 0);
	port_library_drawing.waits = 0;
	port_library_drop(&port_library_drawing.frame);
	port_library_drop(&port_library_drawing.sharp);
	if (port_library_drawing.renderer)
		port_library.destroy_renderer(port_library_drawing.renderer);
	port_library_drawing.renderer = NULL;
}

void port_library_device_lost(void)
{
	port_library_drawing.lost = 1;
}

/* ---- a renderer that fails ---- */

/* A renderer that has drawn can fail for a while and then draw again: a graphics
   card's device is lost while the screen is locked or a question of the system's
   covers it, when the PC wakes, or when its driver is started again. So a frame it
   fails is left out and the next one tried with textures made again, until it has
   accumulated PORT_LIBRARY_PATIENCE seconds of failures. Each failure after the
   first counts at most PORT_LIBRARY_PATIENCE_STEP seconds, and only if the window
   has focus. Then the renderer gives up. If only the sharp texture cannot be made,
   it gives up that pass and
   uses linear filtering. A software renderer that misses a resize gives up at once. */
#define PORT_LIBRARY_PATIENCE 3.0
#define PORT_LIBRARY_PATIENCE_STEP 0.1 /* the most one frame counts for: a PC's sleep is no failing */
static struct
{
	int drew;    /* it has drawn a frame */
	int failing; /* it has failed every frame since the last one it drew */
	/* the time of the last frame it failed, and the seconds of failing counted so far */
	double failed_at, failed_seconds;
} port_library_trouble;

/* whether a renderer that failed a frame may yet draw the next; marks its textures for making again */
static int port_library_try_later(void)
{
	const double now = port_window_clock(), step = now - port_library_trouble.failed_at;
	if (!port_library_trouble.drew)
		return 0;
	port_library_trouble.failed_at = now;
	port_library_drawing.lost = 1;
	if (!port_library_trouble.failing)
	{
		port_library_trouble.failing = 1;
		port_library_trouble.failed_seconds = 0;
	}
	else if (port_library.window_flags(port_library_window) & PORT_LIBRARY_INPUT_FOCUS)
		port_library_trouble.failed_seconds += step < PORT_LIBRARY_PATIENCE_STEP ? step : PORT_LIBRARY_PATIENCE_STEP;
	return port_library_trouble.failed_seconds < PORT_LIBRARY_PATIENCE;
}

enum port_library_render_result
{
	PORT_LIBRARY_USE_SURFACE = -1, /* draw this frame and later frames on the surface */
	PORT_LIBRARY_LEFT_OUT = 0, /* keep the renderer for the next frame */
	PORT_LIBRARY_DRAWN = 1
};

/* Releases the renderer and logs why the surface takes over. */
static enum port_library_render_result port_library_give_way(const char *did)
{
	char text[320];
	snprintf(text, sizeof(text), "the window library's renderer %s; the window's surface draws the frames from now on%s",
		did, port_library_drawing.waits ? ", with no wait for the display's refresh" : "");
	port_window_note(text);
	port_library_stop_drawing();
	return PORT_LIBRARY_USE_SURFACE;
}

/* Skips the failed frame while the renderer can retry, otherwise gives up the renderer. */
static enum port_library_render_result port_library_renderer_failed(const char *what)
{
	char did[160];
	/* a sharp filter's pass that failed half way leaves the renderer drawing into that texture, whose size it would then
	   tell as the window's at the next frame */
	if (port_library_drawing.targets)
		port_library.render_target(port_library_drawing.renderer, NULL);
	if (port_library_try_later())
		return PORT_LIBRARY_LEFT_OUT;
	snprintf(did, sizeof(did), "could not %s (%s)", what, port_library.error());
	return port_library_give_way(did);
}

/* Returns 1 if the software renderer's output size differs from the
   window's size in pixels. Returns 0 if the library cannot report that size.
   The software renderer of a library built on SDL 3 misses the first resize.
   In full screen the picture would keep its old size in a corner. */
static int port_library_missed_size(int width, int height)
{
	int now_width = 0, now_height = 0;
	if (!port_library_drawing.software || !port_library.size_in_pixels)
		return 0;
	port_library.size_in_pixels(port_library_window, &now_width, &now_height);
	return width != now_width || height != now_height;
}

/* ---- a frame by the renderer ---- */

/* for a test (port_window_library_keep_drawn): each frame the renderer draws, read back */
static struct
{
	int wanted;
	unsigned char *pixels;
	size_t room;
	unsigned width, height;
} port_library_kept;

/* Reads back the frame the renderer drew for a test. After the hand-over the renderer's buffer may hold anything. */
static void port_library_read_back(unsigned width, unsigned height)
{
	const size_t bytes = (size_t)width * height * 4;
	port_library_kept.width = port_library_kept.height = 0;
	if (port_window_reserve_pixels(&port_library_kept.pixels, &port_library_kept.room, bytes) &&
		port_library.read_pixels(port_library_drawing.renderer, NULL,
			PORT_LIBRARY_XRGB32, port_library_kept.pixels, (int)width * 4) == 0)
	{
		port_library_kept.width = width;
		port_library_kept.height = height;
	}
}

void port_window_library_keep_drawn(int on)
{
	port_library_kept.wanted = on;
	port_library_kept.width = port_library_kept.height = 0;
}

const unsigned char *port_window_library_drawn(unsigned *width, unsigned *height)
{
	*width = port_library_kept.width;
	*height = port_library_kept.height;
	return port_library_kept.width ? port_library_kept.pixels : NULL;
}

/* Returns the filter for this frame, or a negative value to skip the frame
   and retry the sharp texture next time. A sharp result means the texture
   is ready. If the renderer gives up on that texture, it uses linear
   filtering whenever port_window_smoothing asks for the sharp pass. */
#define PORT_LIBRARY_FILTER_PENDING (-1)
static int port_library_smoothing(unsigned width, unsigned height, const struct port_window_picture *picture)
{
	unsigned factor_x = 1, factor_y = 1;
	char text[200];
	const int smooth = port_window_smoothing(width, height, picture->width, picture->height, &factor_x, &factor_y);
	if (smooth != PORT_WINDOW_SHARP)
		return smooth;
	if (!port_library_drawing.targets)
		return PORT_WINDOW_LINEAR;
	if (port_library_ready_sharp(width * factor_x, height * factor_y))
		return smooth;
	if (port_library_try_later())
		return PORT_LIBRARY_FILTER_PENDING;
	snprintf(text, sizeof(text), "the window library's renderer could not make the sharp filter's texture "
		"of %u x %u (%s); the sharp filter is linear from now on", width * factor_x, height * factor_y, port_library.error());
	port_window_note(text);
	port_library_drawing.targets = 0;
	return PORT_WINDOW_LINEAR;
}

/* the frame's texture drawn into the sharp filter's, each pixel repeated: 1, or 0. On failure the target may stay set */
static int port_library_draw_sharp(void)
{
	void *const renderer = port_library_drawing.renderer;
	return port_library.render_target(renderer, port_library_drawing.sharp.texture) == 0 &&
		port_library.copy(renderer, port_library_drawing.frame.texture, NULL, NULL) == 0 &&
		port_library.render_target(renderer, NULL) == 0;
}

/* a texture drawn at the picture's place, and the rest of the inside black: 1, or 0 */
static int port_library_draw_picture(void *texture, const struct port_window_picture *picture)
{
	void *const renderer = port_library_drawing.renderer;
	const struct port_library_rect to = {(int)picture->x, (int)picture->y, (int)picture->width, (int)picture->height};
	/* A picture without bars covers the whole inside. On the processor the clear before it would then only cost time; a
	   graphics card that draws in tiles reads the old picture back in where a frame starts without one (docs/scripts_and_counts.md,
	   "The window's own cost") */
	const int covered = to.x == 0 && to.y == 0 && picture->width == picture->area_width &&
		picture->height == picture->area_height;
	port_library.viewport(renderer, NULL);
	if (!covered || !port_library_drawing.software)
	{
		port_library.draw_colour(renderer, 0, 0, 0, 255);
		if (port_library.clear(renderer) != 0)
			return 0;
	}
	return to.width <= 0 || to.height <= 0 || port_library.copy(renderer, texture, NULL, &to) == 0;
}

/* the hand-over to the display. With the wait for its refresh its time is counted apart as well */
static void port_library_hand_over(void)
{
	const double began = port_window_clock();
	double seconds;
	port_library.present(port_library_drawing.renderer);
	seconds = port_window_clock() - began;
	if (port_library_drawing.waits)
		port_window_on_waited(seconds);
	port_window_on_part(PORT_WINDOW_PART_HANDOVER, seconds);
	port_library_trouble.drew = 1;
	port_library_trouble.failing = 0;
}

/* Returns the backend's result for this frame, or a negative value if the
   renderer gave up and the surface must draw the frame. */
static enum port_library_render_result port_library_render(const unsigned char *pixels, unsigned width,
	unsigned height, unsigned pitch, struct port_window_picture *picture)
{
	int out_width = 0, out_height = 0, smooth;
	double began, copied;
	/* the inside's size in the display's pixels, which need not be the window's units */
	if (port_library.output_size(port_library_drawing.renderer, &out_width, &out_height) != 0)
		return port_library_renderer_failed("tell the window's size");
	if (out_width <= 0 || out_height <= 0)
		return PORT_LIBRARY_LEFT_OUT;
	if (port_library_missed_size(out_width, out_height))
		return port_library_give_way("missed that the window has another size");
	port_window_fit(width, height, (unsigned)out_width, (unsigned)out_height, picture);
	if (port_library_drawing.lost)
		port_library_drop(&port_library_drawing.sharp);
	smooth = port_library_smoothing(width, height, picture);
	if (smooth < 0)
		return PORT_LIBRARY_LEFT_OUT;
	if (!port_library_ready_frame(width, height, smooth == PORT_WINDOW_LINEAR))
		return port_library_renderer_failed("make a texture of the frame's size");
	began = port_window_clock();
	if (port_library.update_texture(port_library_drawing.frame.texture, NULL, pixels, (int)pitch) != 0)
		return port_library_renderer_failed("take the frame");
	copied = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_COPY, copied - began);
	if (smooth == PORT_WINDOW_SHARP && !port_library_draw_sharp())
		return port_library_renderer_failed("draw the sharp filter's pass");
	if (!port_library_draw_picture(smooth == PORT_WINDOW_SHARP ? port_library_drawing.sharp.texture :
			port_library_drawing.frame.texture, picture))
		return port_library_renderer_failed("draw the picture");
	port_window_on_part(PORT_WINDOW_PART_DRAW, port_window_clock() - copied);
	if (port_library_kept.wanted)
		port_library_read_back((unsigned)out_width, (unsigned)out_height);
	port_library_hand_over();
	return PORT_LIBRARY_DRAWN;
}

/* ---- a frame by the window's surface ---- */

/* room for the inside's pixels where the surface has another format than the frame's; NULL when it cannot be had */
static unsigned char *port_library_scratch(size_t bytes)
{
	static unsigned char *scratch;
	static size_t room;
	return port_window_reserve_pixels(&scratch, &room, bytes) ? scratch : NULL;
}

/* a frame drawn into the window's surface: 1, or 0. The surface is asked for at each frame, since the library makes
   a new one when the window changes its size */
static int port_library_draw_surface(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	struct port_library_surface *const surface = port_library.window_surface(port_library_window);
	uint32_t format;
	unsigned char *target;
	size_t target_pitch;
	int direct, updated;
	double began, copied, drawn;
	if (!surface || !surface->pixels || !surface->format || surface->width <= 0 || surface->height <= 0)
		return 0;
	port_window_fit(width, height, (unsigned)surface->width, (unsigned)surface->height, picture);
	format = surface->format->format;
	direct = format == PORT_LIBRARY_XRGB32 || format == PORT_LIBRARY_ARGB32;
	target_pitch = direct ? (size_t)surface->pitch : (size_t)surface->width * 4;
	target = direct ? surface->pixels : port_library_scratch(target_pitch * (size_t)surface->height);
	if (!target)
		return 0;
	began = port_window_clock();
	port_window_draw(target, target_pitch, pixels, width, height, pitch, picture);
	copied = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_COPY, copied - began);
	if (!direct && port_library.convert(surface->width, surface->height, PORT_LIBRARY_XRGB32, target, (int)target_pitch,
			format, surface->pixels, surface->pitch) != 0)
		return 0;
	drawn = port_window_clock();
	port_window_on_part(PORT_WINDOW_PART_DRAW, drawn - copied);
	updated = port_library.update_surface(port_library_window) == 0;
	port_window_on_part(PORT_WINDOW_PART_HANDOVER, port_window_clock() - drawn);
	return updated;
}

/* Reports the first time the surface fails to show any frame for
   PORT_LIBRARY_SURFACE_QUIET seconds. An occasional failure during a resize
   does no harm. A lasting failure leaves the picture still, so the log
   gives the library's error once. */
#define PORT_LIBRARY_SURFACE_QUIET 1.0
static void port_library_surface_took(int took)
{
	static double failing_since;
	static int failing, said;
	char text[240];
	double now;
	if (took || said)
	{
		failing = 0;
		return;
	}
	now = port_window_clock();
	if (!failing)
	{
		failing = 1;
		failing_since = now;
	}
	else if (now - failing_since >= PORT_LIBRARY_SURFACE_QUIET)
	{
		said = 1;
		snprintf(text, sizeof(text), "the window's surface has taken no frame for a second (%s); the window shows "
			"none until it does", port_library.error());
		port_window_note(text);
	}
}

/* ---- a frame ---- */

int port_library_show(const unsigned char *pixels, unsigned width, unsigned height, unsigned pitch,
	struct port_window_picture *picture)
{
	int drawn = PORT_LIBRARY_USE_SURFACE;
	/* nobody sees a hidden or minimised window; the first frame after it comes back is drawn whole */
	if (port_library.window_flags(port_library_window) & (PORT_LIBRARY_HIDDEN | PORT_LIBRARY_MINIMISED))
		return 0;
	if (port_library_drawing.renderer)
		drawn = port_library_render(pixels, width, height, pitch, picture);
	if (drawn < 0)
	{
		drawn = port_library_draw_surface(pixels, width, height, pitch, picture);
		port_library_surface_took(drawn);
	}
	return drawn;
}

#endif
