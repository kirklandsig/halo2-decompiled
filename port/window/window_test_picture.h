/* port/window/window_test_picture.h tests the pixels that window_test.cpp
   reads from the window and checks recovery from renderer failures.

   Start at mode_frames for the window's surface or mode_renderer for
   the choice of renderer and the pictures it draws. mode_filter checks
   each filter. expected_fit gives the picture's size and position.
   filtered_byte gives the expected blend for one color byte.

   mode_lost tests recovery and the switch to the surface after repeated
   failures. mode_frame_file shows a frame from the graphics device.
   mode_identical prints picture checksums for comparing two builds. */

#include <string.h>

extern "C" {
#include "window_library.h" /* PORT_LIBRARY_INPUT_FOCUS and the filters in window_backend.h */
}

/* ---- the picture in a window of another size (docs/picture.md, "The
   picture"), worked out here again from its rule ---- */

struct fit { unsigned int x, y, width, height; };

/* Give the picture's shape as a ratio of width to height, across to down.
   It is the frame's own, or a third wider with HALO2_PORT_WIDESCREEN=1. */
static void shape_of(unsigned int frame_width, unsigned int frame_height, unsigned int *across, unsigned int *down)
{
	const char *wide = host_getenv("HALO2_PORT_WIDESCREEN");
	const bool third = wide && test_same(wide, "1");
	*across = third ? frame_width * 4 : frame_width;
	*down = third ? frame_height * 3 : frame_height;
}

/* x rounded to the nearest whole number, halves up */
static unsigned int nearest(double x)
{
	return (unsigned int)(x + 0.5);
}

/* Where the picture has to be in the area: the largest one of its shape (shape_of) that fits, in the middle. With
   HALO2_PORT_WINDOW_FIT=whole its height is the largest whole multiple of the frame's that fits, if one does. With
   HALO2_PORT_WINDOW_FIT=stretch it is the whole area. */
static fit expected_fit(unsigned int frame_width, unsigned int frame_height, unsigned int area_width,
	unsigned int area_height)
{
	unsigned int across, down, width = 0, height = 0;
	shape_of(frame_width, frame_height, &across, &down);
	const char *how = host_getenv("HALO2_PORT_WINDOW_FIT");
	if (how && test_same(how, "stretch"))
		return { 0, 0, area_width, area_height };
	if (how && test_same(how, "whole"))
		for (unsigned int k = area_height / frame_height; k >= 1 && !height; k--)
			if (nearest((double)frame_height * k * across / down) <= area_width)
				height = frame_height * k, width = nearest((double)frame_height * k * across / down);
	if (!height)
	{
		if ((double)area_width / area_height <= (double)across / down)
			width = area_width, height = nearest((double)area_width * down / across);
		else
			height = area_height, width = nearest((double)area_height * across / down);
	}
	fit f = { (area_width - width) / 2, (area_height - height) / 2, width, height };
	return f;
}

/* the window's natural size for a frame: its height times the scale, the
   width of the shape */
static void natural_size(unsigned int frame_width, unsigned int frame_height, unsigned int scale, unsigned int *width,
	unsigned int *height)
{
	unsigned int across, down;
	shape_of(frame_width, frame_height, &across, &down);
	*height = frame_height * scale;
	*width = nearest((double)*height * across / down);
}

/* A view of the last drawing. A null pixel pointer means the read failed. */
struct drawing
{
	const unsigned char *pixels;
	unsigned int width, height, pitch;
};

/* Read a surface only if its pixels have the expected blue, green and red bytes. */
static drawing read_surface(unsigned int window_id)
{
	void *window = g_window_from_id(window_id);
	library_surface *surface = window ? g_window_surface(window) : 0;
	if (!surface || !surface->pixels || !surface->format ||
		(surface->format->format != LIBRARY_XRGB32 && surface->format->format != LIBRARY_ARGB32))
		return {};
	return { (const unsigned char *)surface->pixels, (unsigned int)surface->width,
		(unsigned int)surface->height, (unsigned int)surface->pitch };
}

/* the window's surface against the frame, each frame pixel scale x scale;
   the pixels that differ, or -1 when the surface cannot be read or is the wrong size */
static long compare_window(unsigned int width, unsigned int height, unsigned int pitch, unsigned int scale)
{
	struct port_window_status status;
	port_window_read_status(&status);
	const drawing area = read_surface(status.window_id);
	if (!area.pixels || area.width != width * scale || area.height != height * scale)
		return -1;
	long wrong = 0;
	for (unsigned int y = 0; y < height * scale; y++)
		for (unsigned int x = 0; x < width * scale; x++)
		{
			const unsigned char *s = area.pixels + y * area.pitch + x * 4;
			const unsigned char *f = g_frame + (y / scale) * pitch + (x / scale) * 4;
			if (s[0] != f[0] || s[1] != f[1] || s[2] != f[2])
				wrong++;
		}
	return wrong;
}

/* Read the pixels of the renderer's last drawing. The window saves them
   only after port_window_library_keep_drawn(1). Rows have no padding. */
static drawing read_renderer()
{
	drawing area = {};
	area.pixels = port_window_library_drawn(&area.width, &area.height);
	area.pitch = area.width * 4;
	return area;
}

/* Read from the backend that drew the frame. */
static drawing read_drawing(const char *renderer, unsigned int window_id)
{
	return renderer ? read_renderer() : read_surface(window_id);
}

/* Check the reported window area and the picture's size and position within it. */
static bool reported_fit_matches(const drawing &area, const fit &f)
{
	struct port_window_status status;
	port_window_read_status(&status);
	return status.width == area.width && status.height == area.height && status.picture_x == f.x &&
		status.picture_y == f.y && status.picture_width == f.width && status.picture_height == f.height;
}

/* Return true if the window pixel lies outside the fitted picture. */
static inline __attribute__((always_inline)) bool in_black_bar(const fit &f, unsigned int x, unsigned int y)
{
	return x < f.x || x >= f.x + f.width || y < f.y || y >= f.y + f.height;
}

/* Returns the number of pixels in area that differ from g_frame fitted by nearest neighbor with black bars.
   Rows in area start area.pitch bytes apart. A wrong reported size or position counts every pixel as wrong.

   A renderer may round a pixel center across a frame pixel boundary. With near supplied, a match across
   a boundary less than 1/16 of a frame pixel away on either axis counts in *near instead of as wrong. */
static long compare_fitted_area(const drawing &area, unsigned int width, unsigned int height, unsigned int pitch,
	long *near)
{
	fit f = expected_fit(width, height, area.width, area.height);
	if (!reported_fit_matches(area, f))
		return (long)area.width * area.height;
	long wrong = 0;
	if (near)
		*near = 0;
	for (unsigned int y = 0; y < area.height; y++)
		for (unsigned int x = 0; x < area.width; x++)
		{
			const unsigned char *s = area.pixels + y * area.pitch + x * 4;
			if (in_black_bar(f, x, y))
			{
				if (s[0] || s[1] || s[2])
					wrong++;
				continue;
			}
			double ux = ((2.0 * (x - f.x) + 1) * width) / (2.0 * f.width);
			double uy = ((2.0 * (y - f.y) + 1) * height) / (2.0 * f.height);
			unsigned int fx = (unsigned int)ux, fy = (unsigned int)uy;
			const unsigned char *p = g_frame + fy * pitch + fx * 4;
			if (s[0] == p[0] && s[1] == p[1] && s[2] == p[2])
				continue;
			bool over = false;
			if (near)
			{
				/* the places allowed across and down: the rule's, and the
				   one over an edge the center lies on or near */
				const double edge = 1.0 / 16;
				int across[2] = { 0, 0 }, down[2] = { 0, 0 };
				across[1] = ux - fx < edge ? -1 : ux - fx > 1 - edge ? 1 : 0;
				down[1] = uy - fy < edge ? -1 : uy - fy > 1 - edge ? 1 : 0;
				for (int i = 0; i < 2 && !over; i++)
					for (int k = 0; k < 2 && !over; k++)
					{
						int nx = (int)fx + across[i], ny = (int)fy + down[k];
						if ((i == 0 && k == 0) || nx < 0 || ny < 0 || nx >= (int)width || ny >= (int)height)
							continue;
						const unsigned char *q = g_frame + (unsigned int)ny * pitch + (unsigned int)nx * 4;
						over = s[0] == q[0] && s[1] == q[1] && s[2] == q[2];
					}
			}
			if (over)
				(*near)++;
			else
				wrong++;
		}
	return wrong;
}

/* Return the number of pixels that differ from the frame fitted to the
   window's surface. Return -1 if the surface cannot be read. */
static long compare_fitted(unsigned int width, unsigned int height, unsigned int pitch)
{
	struct port_window_status status;
	port_window_read_status(&status);
	const drawing area = read_surface(status.window_id);
	return area.pixels ? compare_fitted_area(area, width, height, pitch, 0) : -1;
}

static void mode_frames()
{
	struct port_window_status status;
	TEST_CHECK("port_window_wanted", "HALO2_PORT_WINDOW=1 asks for a window", port_window_wanted() == 1);
	/* the device's back buffer size and format, 640 x 480 and 0x12,
	   with extra room after each row for the test */
	unsigned int pitch = 640 * 4 + 64;
	make_frame(640, 480, pitch, 0);
	int shown = port_window_present(g_frame, 640, 480, pitch, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	TEST_CHECK("port_window_present", "the window is the frame's size times HALO2_PORT_WINDOW_SCALE (2)",
		status.width == 1280 && status.height == 960 && status.scale == 2);
	TEST_CHECK("port_window_present", "the library's surface holds the frame, each pixel 2 x 2 (the rows' room "
		"and the fourth byte left out)", compare_window(640, 480, pitch, 2) == 0);
	TEST_CHECK("port_window_present", "the display's screen saver is held off while the window is open (the "
		"library's own default, not turned round)", g_screen_saver_on && g_screen_saver_on() == 0);
	printf("NOTE backend: %s\n", status.backend);
	make_frame(640, 480, 640 * 4, 77);
	shown = port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_XRGB8888);
	TEST_CHECK("port_window_present", "a frame of the other linear format (0x1e), rows end to end, replaces it",
		shown == 1 && compare_window(640, 480, 640 * 4, 2) == 0);
	make_frame(320, 240, 320 * 4, 31);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "a frame of another size resizes the window (320 x 240 -> 640 x 480)",
		shown == 1 && status.width == 640 && status.height == 480 && compare_window(320, 240, 320 * 4, 2) == 0);
	TEST_CHECK("port_window_present", "a format the window does not show is left out (0)",
		port_window_present(g_frame, 320, 240, 320 * 4, 0x05) == 0);
	TEST_CHECK("port_window_present", "a pitch shorter than the row is refused (0)",
		port_window_present(g_frame, 320, 240, 100, PORT_WINDOW_FORMAT_LINEAR_ARGB8888) == 0);
	port_window_read_status(&status);
	TEST_CHECK("port_window_read_status", "three frames shown", status.frames == 3);
	/* 300 frames in a row: the window keeps up */
	for (int i = 0; i < 300; i++)
		port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "300 more frames shown", status.frames == 303 && status.undrawn == 0);
	/* hidden (or minimised): nothing drawn, and the window's events still
	   answered; shown again: the next frame drawn whole */
	if (!g_hide || !g_show)
	{
		TEST_CHECK("port_window_present", "the library's calls to hide and show a window are there", false);
		return;
	}
	unsigned long events = status.events;
	g_hide(test_window());
	push_key(KEY_A, true);
	make_frame(320, 240, 320 * 4, 45);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "a hidden window draws nothing: 0, the frame counted as not drawn and not as "
		"shown, the window's own surface left as it was", shown == 0 && status.frames == 303 &&
		status.undrawn == 1 && compare_window(320, 240, 320 * 4, 2) > 0);
	TEST_CHECK("port_window_present", "and answers its events still (a key's press taken)", status.events > events);
	for (int i = 0; i < 9; i++)
		port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "10 frames while hidden, none drawn", status.frames == 303 &&
		status.undrawn == 10);
	g_show(test_window());
	make_frame(320, 240, 320 * 4, 46);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "shown again: the next frame drawn whole and counted", shown == 1 &&
		status.frames == 304 && status.undrawn == 10 && compare_window(320, 240, 320 * 4, 2) == 0);
	push_key(KEY_A, false);
	port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

static int present(unsigned int width, unsigned int height, unsigned int seed)
{
	make_frame(width, height, width * 4, seed);
	return port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

static bool window_is(unsigned int width, unsigned int height)
{
	struct port_window_status status;
	port_window_read_status(&status);
	return status.width == width && status.height == height;
}

/* Return the number of pixels that differ from the fitted frame in the
   renderer's last drawing. The test reads the drawing before display.
   If near is supplied, count the rounding differences allowed by
   compare_fitted_area separately in *near. Return -1 if no drawing was read. */
static long compare_drawn(unsigned int width, unsigned int height, unsigned int pitch, long *near)
{
	const drawing area = read_renderer();
	return area.pixels ? compare_fitted_area(area, width, height, pitch, near) : -1;
}

static long g_near;

/* Check the surface or the renderer's last drawing against g_frame.
   Count the renderer's rounding differences in g_near. If exact is true,
   require an exact match even from the renderer. */
static bool shown_right(unsigned int width, unsigned int height, unsigned int pitch, bool exact)
{
	if (!port_window_library_renderer())
		return compare_fitted(width, height, pitch) == 0;
	long near = 0;
	long wrong = compare_drawn(width, height, pitch, &near);
	struct port_window_status status;
	port_window_read_status(&status);
	g_near += near;
	if (wrong != 0 || (exact && near != 0))
	{
		printf("NOTE renderer: %ld pixels wrong, %ld ties the other way, in %u x %u (picture %u x %u at %u, %u)\n", wrong,
			near, status.width, status.height, status.picture_width, status.picture_height, status.picture_x,
			status.picture_y);
		return false;
	}
	return true;
}

/* Check that the setting and driver selected the expected renderer or surface. */
static void renderer_matches_setting(const char *group, const char *expect, const char *name)
{
	bool as_expected = expect && (test_same(expect, "none") ? name == 0 :
		test_same(expect, "accelerated") ? (name != 0 && !test_same(name, "software")) :
		(name != 0 && test_same(name, expect)));
	TEST_CHECK(group, "the way to draw is the one the setting and the driver give", as_expected);
}

/* Check that a renderer used for the first frame still draws the last one. The software renderer of a library
   made on version 3 gives way to the surface at the first change of the window's size. */
static void renderer_at_the_end(const char *group, const char *name)
{
	if (name && test_same(name, "software") && library_is_layer_over_sdl3())
		TEST_CHECK(group, "the software renderer gave way to the surface", port_window_library_renderer() == 0);
	else
		TEST_CHECK(group, "the renderer, if any, drew to the end (no fall back to the surface on the way)",
			(port_window_library_renderer() != 0) == (name != 0));
}

/* Check the first frames and changes of format and size. Return the
   renderer's name from the first frame, or null if the surface draws it. */
static const char *renderer_frames()
{
	struct port_window_status status;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	/* the device's format with extra room after each row for the test, the fourth byte set */
	unsigned int pitch = 320 * 4 + 64;
	make_frame(320, 240, pitch, 5);
	int shown = port_window_present(g_frame, 320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE renderer: %s; the window: %s\n", name ? name : "none (the window's surface draws)", status.backend);
	TEST_CHECK("renderer", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	renderer_matches_setting("renderer", expect, name);
	TEST_CHECK("renderer", "the window's line names the renderer while one draws, and none while the surface does",
		name ? strstr(status.backend, ", renderer ") && strstr(status.backend, name) :
		!strstr(status.backend, "renderer"));
	TEST_CHECK("renderer", "the frame at scale 4 (the rows' room and the fourth byte left out)",
		window_is(1280, 960) && shown_right(320, 240, pitch, true));
	if (name)
	{
		TEST_CHECK("renderer", "the renderer's drawing is read back before its hand-over, the window's size",
			compare_drawn(320, 240, pitch, 0) >= 0);
	}
	make_frame(320, 240, 320 * 4, 6);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_XRGB8888);
	TEST_CHECK("renderer", "a frame of the other format, rows end to end, replaces it",
		shown == 1 && shown_right(320, 240, 320 * 4, true));
	/* a frame of another size: the window follows it (the texture of the
	   frame's size made again), and back */
	present(160, 120, 7);
	TEST_CHECK("renderer", "a frame of another size (160 x 120): the window follows it (640 x 480)",
		window_is(640, 480) && shown_right(160, 120, 160 * 4, true));
	present(320, 240, 8);
	TEST_CHECK("renderer", "and the first size again (1280 x 960)", window_is(1280, 960) &&
		shown_right(320, 240, 320 * 4, true));
	return name;
}

/* the player's sizes: the picture fitted with bars */
static void renderer_player_sizes()
{
	g_set_size(test_window(), 1000, 500);
	present(320, 240, 9);
	TEST_CHECK("renderer", "the player's 1000 x 500: the picture keeps its shape, black bars at the sides",
		window_is(1000, 500) && shown_right(320, 240, 320 * 4, false));
	present(400, 200, 10);
	present(320, 240, 11);
	TEST_CHECK("renderer", "bars where the frame before had its picture are black again",
		window_is(1000, 500) && shown_right(320, 240, 320 * 4, false));
	g_set_size(test_window(), 400, 700);
	present(320, 240, 12);
	TEST_CHECK("renderer", "a tall narrow window (400 x 700): the bars above and below",
		window_is(400, 700) && shown_right(320, 240, 320 * 4, false));
	g_set_size(test_window(), 200, 150);
	present(320, 240, 13);
	TEST_CHECK("renderer", "a window smaller than the frame (200 x 150): the frame made smaller",
		window_is(200, 150) && shown_right(320, 240, 320 * 4, false));
	g_set_size(test_window(), 1001, 777);
	present(320, 240, 14);
	TEST_CHECK("renderer", "an odd size (1001 x 777)", window_is(1001, 777) && shown_right(320, 240, 320 * 4, false));
}

/* Queue a reset of the renderer's device or drawing targets. */
static void push_reset(unsigned int kind)
{
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = kind;
	push(&event);
}

/* Check that the window redraws the current frame immediately after a
   size change, a renderer device reset or a reset of its drawing targets. */
static void renderer_drawn_again()
{
	struct port_window_status status;
	port_window_read_status(&status);
	unsigned long frames = status.frames, redraws = status.redraws;
	push_window(LIBRARY_SIZE_CHANGED);
	present(320, 240, 15);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "a change of size in the frame's events: the same frame shown again at once",
		status.frames == frames + 1 && status.redraws == redraws + 1 && shown_right(320, 240, 320 * 4, false));
	/* the renderer's device lost (its event, as a graphics card's reset
	   sends it): the frame's texture is made again and the frame shown
	   again at once; the targets' event shows it again too */
	push_reset(LIBRARY_RENDER_DEVICE_RESET);
	present(320, 240, 16);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "the renderer's device lost: the frame shown again at once, right",
		status.redraws == redraws + 2 && shown_right(320, 240, 320 * 4, false));
	push_reset(LIBRARY_RENDER_TARGETS_RESET);
	present(320, 240, 17);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "its drawing targets lost: the same", status.redraws == redraws + 3 &&
		shown_right(320, 240, 320 * 4, false));
}

/* full screen, and back */
static void renderer_fullscreen()
{
	struct port_window_status status;
	const library_mode mode = desktop_mode();
	g_set_size(test_window(), 640, 480);
	present(320, 240, 18);
	push_key_tap(KEY_F11);
	present(320, 240, 19);
	port_window_read_status(&status);
	printf("NOTE renderer: full screen %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("renderer", "F11: full screen, the display's size, the picture fitted with bars",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		shown_right(320, 240, 320 * 4, false));
	present(640, 480, 20);
	TEST_CHECK("renderer", "a frame of another size in full screen", shown_right(640, 480, 640 * 4, false));
	push_key_tap(KEY_F11);
	present(320, 240, 21);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "F11 again: the window as before", status.fullscreen == 0 && window_is(640, 480) &&
		shown_right(320, 240, 320 * 4, true));
}

/* Check that the drawing is still right after 200 more frames, which are
   shown without saving their pixels. Then check that a hidden window draws
   nothing and that the first frame after it is shown again is right. */
static void renderer_keeps_up()
{
	struct port_window_status status;
	port_window_library_keep_drawn(0);
	port_window_read_status(&status);
	unsigned long frames = status.frames;
	for (int i = 0; i < 200; i++)
		present_test_frame();
	port_window_library_keep_drawn(1);
	present(320, 240, 22);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "200 frames more, then the drawing still right", status.frames == frames + 201 &&
		shown_right(320, 240, 320 * 4, true));
	/* hidden: nothing drawn; shown again: the next frame drawn */
	if (g_hide && g_show)
	{
		g_hide(test_window());
		int hidden_shown = present(320, 240, 23);
		port_window_read_status(&status);
		TEST_CHECK("renderer", "hidden: nothing drawn (0, the frame counted as not drawn)", hidden_shown == 0 &&
			status.frames == frames + 201 && status.undrawn == 1);
		g_show(test_window());
		hidden_shown = present(320, 240, 24);
		port_window_read_status(&status);
		TEST_CHECK("renderer", "shown again: the next frame drawn, right", hidden_shown == 1 &&
			status.frames == frames + 202 && status.undrawn == 1 && shown_right(320, 240, 320 * 4, true));
	}
	else
		TEST_CHECK("renderer", "the library's calls to hide and show a window are there", false);
}

/* Checks which renderer the driver and HALO2_PORT_WINDOW_RENDERER select and the pixels it draws.
   Reads the renderer's pixels before display or the window's surface directly. Later sizes stay within
   the first window because the off-screen driver's accelerated drawing buffer keeps its initial size. */
static void mode_renderer()
{
	port_window_library_keep_drawn(1);
	start_input();
	const char *name = renderer_frames();
	renderer_player_sizes();
	renderer_drawn_again();
	renderer_fullscreen();
	renderer_keeps_up();
	renderer_at_the_end("renderer", name);
	printf("NOTE renderer: %ld picture pixels whose centre lies on an edge between two frame pixels came from the "
		"other side of it\n", g_near);
}

/* ---- the picture's filter (docs/picture.md, "Sharp or smooth pixels"), worked
   out here again from its rule ---- */

#include "window_test_filter.h"

/* the filter the test expects: HALO2_PORT_WINDOW_FILTER's word, nearest
   for any other */
static int filter_asked()
{
	const char *how = host_getenv("HALO2_PORT_WINDOW_FILTER");
	if (how && test_same(how, "linear"))
		return PORT_WINDOW_LINEAR;
	return how && test_same(how, "sharp") ? PORT_WINDOW_SHARP : PORT_WINDOW_NEAREST;
}

/* Return the number of pixels that fail the filter or black bar check.
   Count every pixel as wrong if the reported window size or picture
   placement differs from the expected fit. Each bar pixel must be black.
   Each picture color byte must be within tolerance of the expected blend.
   With rounded set, round the sample coordinates to 1/256 of a magnified
   pixel. Store the largest picture color byte difference in *most, or
   zero if the reported fit is wrong. */
static long compare_filtered_area(const drawing &area, unsigned int width, unsigned int height, unsigned int pitch,
	int filter, double tolerance, bool rounded, double *most)
{
	fit f = expected_fit(width, height, area.width, area.height);
	*most = 0;
	if (!reported_fit_matches(area, f))
		return (long)area.width * area.height;
	filter_frame frame = {g_frame, width, height, pitch};
	prepare_filter_frame(&frame, f.width, f.height, filter, rounded);
	long wrong = 0;
	for (unsigned int y = 0; y < area.height; y++)
		for (unsigned int x = 0; x < area.width; x++)
		{
			const unsigned char *s = area.pixels + y * area.pitch + x * 4;
			if (in_black_bar(f, x, y))
			{
				if (s[0] || s[1] || s[2])
					wrong++;
				continue;
			}
			bool out = false;
			for (int c = 0; c < 3; c++)
			{
				double want = filtered_byte(&frame, x - f.x, y - f.y, c);
				double off = s[c] > want ? s[c] - want : want - s[c];
				if (off > *most)
					*most = off;
				if (off > tolerance)
					out = true;
			}
			if (out)
				wrong++;
		}
	return wrong;
}

/* Check each colour byte against the expected blend. For the surface,
   round the coordinates to 1/256 pixel and allow half a step for rounding
   to a byte. Renderers use their own fixed-point coordinates and weights.
   Allow 4 steps from the exact blend for an accelerated renderer and 10
   for the software renderer, whose coordinate errors accumulate.
   On these noise frames the largest observed error is 1.6 steps with
   Mesa's llvmpipe and 8 with the software renderer, which uses weights
   in units of 1/128. A half-pixel offset produces errors of tens of steps.

   g_filter_most keeps the largest error for the surface and for renderers
   separately. */
static double g_filter_most[2];
static bool filtered_right(unsigned int width, unsigned int height, unsigned int pitch, int filter)
{
	struct port_window_status status;
	port_window_read_status(&status);
	const char *renderer = port_window_library_renderer();
	const drawing area = read_drawing(renderer, status.window_id);
	if (!area.pixels)
		return false;
	const bool by_renderer = renderer != 0;
	const double tolerance = !by_renderer ? 0.5 + 1e-6 : test_same(renderer, "software") ? 10.0 : 4.0;
	double most = 0;
	long wrong = compare_filtered_area(area, width, height, pitch, filter, tolerance, !by_renderer, &most);
	if (most > g_filter_most[by_renderer])
		g_filter_most[by_renderer] = most;
	if (wrong)
		printf("NOTE filter: %ld pixels out of the rule's tolerance (the largest difference %.2f) in %u x %u (picture "
			"%u x %u at %u, %u)\n", wrong, most, status.width, status.height, status.picture_width,
			status.picture_height, status.picture_x, status.picture_y);
	return wrong == 0;
}

/* Makes and presents a frame of noise with no padding between rows. */
static void present_noise(unsigned int width, unsigned int height, unsigned int seed)
{
	make_noise_frame(g_frame, width, height, width * 4, seed);
	port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

/* Check that the renderer recovers after a brief failure and that once it
   has drawn, only failures while focused count toward fallback to the surface.
   window_test_lost.c makes texture updates fail for *lost frames, or
   indefinitely for -1. It adds *with to the window flags and clears *without.

   The window gives the renderer up after three seconds of failures with the
   focus. Each frame counts for at most 0.1 seconds, so this takes at least
   30 frames. At 50 ms between attempts expect about 60 frames. The
   check allows 20 to 399 to catch an early fallback or a renderer that
   never gives up without depending on exact scheduling. */
static void mode_lost()
{
	struct port_window_status status;
	int *lost, *failed;
	unsigned int *without, *with;
	port_window_library_keep_drawn(1);
	start_input();
	*(void **)&lost = host_dlsym(g_library, "window_test_lost_frames");
	*(void **)&failed = host_dlsym(g_library, "window_test_lost_failed");
	*(void **)&without = host_dlsym(g_library, "window_test_lost_flags");
	*(void **)&with = host_dlsym(g_library, "window_test_lost_more_flags");
	int shown = present(320, 240, 1);
	TEST_CHECK("lost", "the renderer draws the first frame", lost && failed && without && with && shown == 1 &&
		port_window_library_renderer() != 0 && shown_right(320, 240, 320 * 4, false));
	if (!lost || !failed || !without || !with)
		return;
	*with = PORT_LIBRARY_INPUT_FOCUS;
	*lost = 5;
	int left_out = 0;
	for (int i = 0; i < 5; i++)
		left_out += present(320, 240, 2 + i) == 0;
	port_window_read_status(&status);
	TEST_CHECK("lost", "its device lost for five frames: they are left out, and it is kept", left_out == 5 &&
		status.undrawn == 5 && *failed == 5 && port_window_library_renderer() != 0);
	shown = present(320, 240, 8);
	TEST_CHECK("lost", "and the next is drawn by it, right", shown == 1 && port_window_library_renderer() != 0 &&
		shown_right(320, 240, 320 * 4, false));
	/* behind a locked screen: no focus, however long */
	*with = 0;
	*without = PORT_LIBRARY_INPUT_FOCUS;
	*lost = -1;
	for (int i = 0; i < 80; i++)
	{
		present(320, 240, 9);
		host_usleep(50000);
	}
	TEST_CHECK("lost", "lost for four seconds behind a locked screen: it is kept", port_window_library_renderer() != 0);
	*lost = 0;
	shown = present(320, 240, 10);
	TEST_CHECK("lost", "and draws when the screen is back", shown == 1 && port_window_library_renderer() != 0 &&
		shown_right(320, 240, 320 * 4, false));
	*without = 0;
	*with = PORT_LIBRARY_INPUT_FOCUS;
	*lost = -1;
	int frames = 0;
	for (shown = 0; !shown && frames < 400; frames++)
	{
		shown = present(320, 240, 11);
		host_usleep(50000);
	}
	printf("NOTE lost: given up after %d frames 50 ms apart\n", frames);
	TEST_CHECK("lost", "one that fails for three seconds in front of the player is given up, and the surface draws",
		shown == 1 && frames >= 20 && frames < 400 && port_window_library_renderer() == 0 &&
		shown_right(320, 240, 320 * 4, false));
}

/* Return true if the picture matches the selected filter.
   Linear and sharp use the expected blend. For nearest, the surface must
   match exactly. A renderer may use the neighboring pixel if the center
   lies less than 1/16 of a frame pixel from the edge, unless exact is true. */
static bool matches_filter(int filter, unsigned int width, unsigned int height, unsigned int pitch, bool exact)
{
	if (filter == PORT_WINDOW_NEAREST)
		return shown_right(width, height, pitch, exact);
	return filtered_right(width, height, pitch, filter);
}

/* Check that the first noise frame opens the window and return the renderer's name, if any. */
static const char *first_noise_frame_opens_window(unsigned int pitch)
{
	struct port_window_status status;
	make_noise_frame(g_frame, 320, 240, pitch, 1);
	int shown = port_window_present(g_frame, 320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE filter: %s; the window: %s\n", name ? name : "none (the window's surface draws)", status.backend);
	TEST_CHECK("filter", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	return name;
}

/* Check the first picture at scale four with the requested aspect ratio. */
static void filter_matches_at_scale_four(int filter, unsigned int pitch)
{
	unsigned int first_width, first_height;
	natural_size(320, 240, 4, &first_width, &first_height);
	TEST_CHECK("filter", "the frame at scale 4 (a whole scale: sharp is the nearest pixel, linear blends; with "
		"HALO2_PORT_WIDESCREEN=1 a third wider)", window_is(first_width, first_height) &&
		matches_filter(filter, 320, 240, pitch, true));
}

/* Check the picture and bars at each window size the player chooses. */
static void filter_matches_at_player_sizes(int filter)
{
	static const struct { unsigned int width, height; const char *what; } sizes[] = {
		{ 1000, 500, "the player's 1000 x 500: a picture of 667 x 500, sharp's factor 2 both ways" },
		{ 720, 540, "720 x 540: 2.25 times the frame" },
		{ 960, 720, "960 x 720: 3 times, where sharp is the nearest pixel again" },
		{ 400, 700, "400 x 700: a picture of 400 x 300, 1.25 times (sharp's factor 1, as linear)" },
		{ 200, 150, "200 x 150: smaller than the frame" },
		{ 1001, 777, "1001 x 777: a picture of 1001 x 751, sharp's factor 3 both ways" },
		{ 1280, 400, "1280 x 400: a picture of 533 x 400" },
		{ 641, 960, "641 x 960: a picture of 641 x 481, a pixel over twice the frame" },
	};
	for (unsigned int k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++)
	{
		g_set_size(test_window(), (int)sizes[k].width, (int)sizes[k].height);
		present_noise(320, 240, 10 + k);
		TEST_CHECK("filter", sizes[k].what, window_is(sizes[k].width, sizes[k].height) &&
			matches_filter(filter, 320, 240, 320 * 4, false));
	}
}

/* Check a 640 x 480 frame after the player resizes the window. */
static void filter_fits_larger_frame(int filter)
{
	g_set_size(test_window(), 1000, 750);
	present_noise(640, 480, 30);
	TEST_CHECK("filter", "a frame of another size (640 x 480) in the player's 1000 x 750",
		window_is(1000, 750) && matches_filter(filter, 640, 480, 640 * 4, false));
}

/* Check that the same window fits a 160 x 120 frame. */
static void filter_fits_smaller_frame(int filter)
{
	present_noise(160, 120, 31);
	TEST_CHECK("filter", "and of 160 x 120 (6.25 times: sharp's factor 6)",
		window_is(1000, 750) && matches_filter(filter, 160, 120, 160 * 4, false));
}

/* Queue a renderer reset and present the next noise frame. */
static void present_after_reset(unsigned int kind, unsigned int seed)
{
	push_reset(kind);
	present_noise(320, 240, seed);
}

/* Check the immediate redraw after device loss. A renderer that uses the sharp pass recreates its texture. */
static void device_reset_redraws_filtered_frame(int filter, unsigned long redraws)
{
	struct port_window_status status;
	present_after_reset(LIBRARY_RENDER_DEVICE_RESET, 32);
	port_window_read_status(&status);
	TEST_CHECK("filter", "the renderer's device lost: the frame shown again at once, filtered right",
		status.redraws == redraws + 1 && matches_filter(filter, 320, 240, 320 * 4, false));
}

/* Check that losing the drawing targets also triggers an immediate filtered redraw. */
static void target_reset_redraws_filtered_frame(int filter, unsigned long redraws)
{
	struct port_window_status status;
	present_after_reset(LIBRARY_RENDER_TARGETS_RESET, 33);
	port_window_read_status(&status);
	TEST_CHECK("filter", "its drawing targets lost: the same", status.redraws == redraws + 2 &&
		matches_filter(filter, 320, 240, 320 * 4, false));
}

/* Check that F11 fits the filtered picture to the display. */
static void filter_fits_fullscreen(int filter)
{
	struct port_window_status status;
	const library_mode mode = desktop_mode();
	g_set_size(test_window(), 640, 480);
	present_noise(320, 240, 34);
	push_key_tap(KEY_F11);
	present_noise(320, 240, 35);
	port_window_read_status(&status);
	printf("NOTE filter: full screen %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("filter", "F11: full screen, the picture filtered to the display's size",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		matches_filter(filter, 320, 240, 320 * 4, false));
}

/* Check the filtered picture after F11 restores the previous window size. */
static void filter_fits_restored_window(int filter)
{
	push_key_tap(KEY_F11);
	present_noise(320, 240, 36);
	TEST_CHECK("filter", "F11 again: the window as before, filtered right", window_is(640, 480) &&
		matches_filter(filter, 320, 240, 320 * 4, true));
}

/* Check the selected filter on frames of noise at different scales,
   after renderer resets and in full screen. The sizes in the check
   descriptions assume the frame's usual shape. The pixel checks also
   cover HALO2_PORT_WIDESCREEN=1. */
static void mode_filter()
{
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	int filter = filter_asked();
	port_window_library_keep_drawn(1);
	start_input();
	unsigned int pitch = 320 * 4 + 64;
	const char *name = first_noise_frame_opens_window(pitch);
	renderer_matches_setting("filter", expect, name);
	filter_matches_at_scale_four(filter, pitch);
	filter_matches_at_player_sizes(filter);
	filter_fits_larger_frame(filter);
	filter_fits_smaller_frame(filter);

	struct port_window_status status;
	port_window_read_status(&status);
	unsigned long redraws = status.redraws;
	device_reset_redraws_filtered_frame(filter, redraws);
	target_reset_redraws_filtered_frame(filter, redraws);
	filter_fits_fullscreen(filter);
	filter_fits_restored_window(filter);
	renderer_at_the_end("filter", name);
	printf("NOTE filter: the largest difference from the rule's blend: %.2f (the window's own drawing), %.2f (a "
		"renderer's)\n", g_filter_most[0], g_filter_most[1]);
}

/* Show a frame file as the graphics device would hand its frame over, and
   check the window's pixels. The device writes the file as a BMP
   (HALO2_PORT_FRAME_FILE). Its 54-byte header has the width at byte 18,
   the height at byte 22 and the bits of a pixel at byte 28. The rows
   follow from the bottom one up, four bytes a pixel. */
static void mode_frame_file(const char *path)
{
	static unsigned char file_bytes[54 + 2048 * 1536 * 4];
	void *file = host_fopen(path, "rb");
	unsigned int length = file ? host_fread(file_bytes, 1, sizeof(file_bytes), file) : 0;
	if (file)
		host_fclose(file);
	unsigned int width = file_bytes[18] | file_bytes[19] << 8 | file_bytes[20] << 16 | (unsigned int)file_bytes[21] << 24;
	unsigned int height = file_bytes[22] | file_bytes[23] << 8 | file_bytes[24] << 16 | (unsigned int)file_bytes[25] << 24;
	bool ok = length >= 54 && file_bytes[0] == 'B' && file_bytes[1] == 'M' && file_bytes[28] == 32 && width && height &&
		width <= 2048 && height <= 1536 && length >= 54 + width * height * 4;
	TEST_CHECK("frame-file", "the frame file reads (a 32-bit picture)", ok);
	if (!ok)
		return;
	unsigned long sum = 0, lit = 0;
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width * 4; x++)
		{
			unsigned char b = file_bytes[54 + (height - 1 - y) * width * 4 + x];
			g_frame[y * width * 4 + x] = b;
			sum = sum * 31 + b;
			if ((x & 3) != 3 && b)
				lit++;
		}
	int shown = port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("frame-file", "the game's frame is shown in a window of its size times the scale", shown == 1 &&
		status.width == width * status.scale && status.height == height * status.scale);
	TEST_CHECK("frame-file", "the library's surface holds the game's frame pixel for pixel",
		compare_window(width, height, width * 4, status.scale) == 0);
	printf("NOTE frame file: %u x %u, checksum %08lx, colour bytes not zero %lu\n", width, height, sum & 0xffffffffu, lit);
}

/* Fill every input byte with repeatable noise, including each pixel's
   fourth byte and any row padding. Unlike make_noise_frame, hash the
   byte offset across the row without a separate colour channel. */
static void make_identical_frame(unsigned int height, unsigned int pitch, unsigned int seed)
{
	for (unsigned int y = 0; y < height; y++)
	{
		unsigned char *row = g_frame + y * pitch;
		for (unsigned int x = 0; x < pitch; x++)
		{
			unsigned int h = (x * 73856093u) ^ (y * 19349663u) ^ (seed * 2654435761u);
			row[x] = noise_byte(h);
		}
	}
}

static unsigned long identical_checksum(const drawing &area)
{
	unsigned long sum = 2166136261ul;
	for (unsigned int y = 0; y < area.height; y++)
		for (unsigned int x = 0; x < area.width * 4; x++)
			sum = ((sum ^ area.pixels[y * area.pitch + x]) * 16777619ul) & 0xfffffffful;
	return sum;
}

static void identical_step(const char *what, unsigned int width, unsigned int height, unsigned int pitch,
	unsigned int format, unsigned int seed, bool exact)
{
	struct port_window_status status;
	make_identical_frame(height, pitch, seed);
	int shown = port_window_present(g_frame, width, height, pitch, format);
	port_window_read_status(&status);
	const char *renderer = port_window_library_renderer();
	const drawing area = read_drawing(renderer, status.window_id);
	bool read = shown == 1 && area.pixels && area.width == status.width && area.height == status.height;
	long near = 0;
	long wrong = read ? compare_fitted_area(area, width, height, pitch, renderer ? &near : 0) : -1;
	long fourth = 0;
	if (read && !renderer)
		for (unsigned int y = 0; y < area.height; y++)
			for (unsigned int x = 0; x < area.width; x++)
				fourth += area.pixels[y * area.pitch + x * 4 + 3] != 0xff;
	/* the check's text: the step, then what is checked of it */
	printf("NOTE identical: %s: every %s\n", what, renderer ? "colour of the renderer's read-back as the rule gives it" :
		"byte of the window's surface as the rule gives it (the fourth opaque)");
	TEST_CHECK("identical", what, read && wrong == 0 && fourth == 0 && (!exact || near == 0));
	printf("NOTE identical: %s: %u x %u, rows %u bytes apart, format %s, in %u x %u, picture %u x %u at %u, %u, by %s: "
		"checksum %08lx (%ld wrong, %ld fourth bytes not opaque, %ld ties the other way)\n", what, width, height, pitch,
		format == PORT_WINDOW_FORMAT_LINEAR_ARGB8888 ? "A" : "B", status.width, status.height, status.picture_width,
		status.picture_height, status.picture_x, status.picture_y, renderer ? renderer : "the surface",
		read ? identical_checksum(area) : 0ul, wrong, fourth, near);
}

/* Print checksums for comparing two builds on seven pictures using both
   frame formats. Resize the window to add and remove bars, then change
   the frame size. IDENTICAL_RUNS in test.py lists the scales.

   As in mode_renderer, check the colors and black bars. On the surface,
   also check that every pixel is opaque. Each checksum covers all four
   bytes of every output pixel, including the bars. */
static void mode_identical()
{
	struct port_window_status status;
	port_window_library_keep_drawn(1);
	start_input();
	identical_step("the first frame, at the window's first size", 320, 240, 320 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_ARGB8888, 1, true);
	port_window_read_status(&status);
	unsigned int width = status.width, height = status.height;
	identical_step("the next, the other format, rows end to end", 320, 240, 320 * 4,
		PORT_WINDOW_FORMAT_LINEAR_XRGB8888, 2, true);
	g_set_size(test_window(), (int)(width * 7 / 8), (int)height);
	identical_step("the player's narrower size: bars above and below", 320, 240, 320 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_ARGB8888, 3, false);
	g_set_size(test_window(), (int)width, (int)(height * 3 / 4));
	identical_step("the player's lower size: bars at the sides", 320, 240, 320 * 4,
		PORT_WINDOW_FORMAT_LINEAR_ARGB8888, 4, false);
	g_set_size(test_window(), (int)width, (int)height);
	identical_step("the first size again: no bars, where bars were drawn", 320, 240, 320 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_XRGB8888, 5, true);
	identical_step("a frame of another size: the window follows it", 256, 192, 256 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_ARGB8888, 6, true);
	identical_step("the first frame size again", 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888, 7, true);
}
