/* port/window/window_test_picture.h: a part of window_test.cpp, the pixels of a
   frame in the window: as large as it is, fitted with bars, by the renderer,
   and blended by each filter (README.md, "Sharp or smooth pixels"); a renderer
   that fails; and frames whose checksums two builds of the window can be held
   against each other by. */

/* ---- the picture in a window of another size (README.md, "The
   picture"), worked out here again from its rule ---- */

struct fit { unsigned int x, y, width, height; };

static unsigned int setting_number(const char *text, const char **end)
{
	unsigned int value = 0;
	while (*text >= '0' && *text <= '9')
		value = value * 10 + (unsigned int)(*text++ - '0');
	*end = text;
	return value;
}

/* the shape: the frame's own, or a third wider with HALO2_PORT_WIDESCREEN=1 */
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

/* the largest picture of the shape that fits the area (with
   HALO2_PORT_WINDOW_FIT=whole: the frame's height times the largest whole
   factor that fits, when one does), centred */
static fit expected_fit(unsigned int frame_width, unsigned int frame_height, unsigned int area_width,
	unsigned int area_height)
{
	unsigned int across, down, width = 0, height = 0;
	shape_of(frame_width, frame_height, &across, &down);
	const char *how = host_getenv("HALO2_PORT_WINDOW_FIT");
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

/* an area of pixels (rows area_pitch bytes apart) against the frame
   fitted into it: the status's picture must be the rule's, each picture
   pixel the frame's pixel nearest its centre, each other pixel black. The
   pixels that differ (a wrong place counts as all of them). With near
   given, a picture pixel whose centre lies on the edge between two frame
   pixels (within a sixteenth of a frame pixel of it, across or down) and
   that is the frame's pixel on the edge's other side is counted there and
   not as wrong: another scaler (the renderer's) rounds such a tie its own
   way. Any other pixel is wrong, so a picture one pixel out of place
   still fails */
static long compare_fitted_area(const unsigned char *area, unsigned int area_width, unsigned int area_height,
	unsigned int area_pitch, unsigned int width, unsigned int height, unsigned int pitch, long *near)
{
	struct port_window_status status;
	port_window_read_status(&status);
	fit f = expected_fit(width, height, area_width, area_height);
	if (status.width != area_width || status.height != area_height || status.picture_x != f.x ||
		status.picture_y != f.y || status.picture_width != f.width || status.picture_height != f.height)
		return (long)area_width * area_height;
	long wrong = 0;
	if (near)
		*near = 0;
	for (unsigned int y = 0; y < area_height; y++)
		for (unsigned int x = 0; x < area_width; x++)
		{
			const unsigned char *s = area + y * area_pitch + x * 4;
			if (x < f.x || x >= f.x + f.width || y < f.y || y >= f.y + f.height)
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
				   one over an edge the centre lies on */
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

/* the window's surface against the frame fitted into it (above), or -1
   when the surface cannot be read */
static long compare_fitted(unsigned int width, unsigned int height, unsigned int pitch)
{
	struct port_window_status status;
	port_window_read_status(&status);
	void *window = g_window_from_id(status.window_id);
	library_surface *surface = window ? g_window_surface(window) : 0;
	if (!surface || !surface->pixels || !surface->format ||
		(surface->format->format != LIBRARY_XRGB32 && surface->format->format != LIBRARY_ARGB32))
		return -1;
	return compare_fitted_area((const unsigned char *)surface->pixels, (unsigned int)surface->width,
		(unsigned int)surface->height, (unsigned int)surface->pitch, width, height, pitch, 0);
}

static void mode_frames()
{
	struct port_window_status status;
	TEST_CHECK("port_window_wanted", "HALO2_PORT_WINDOW=1 asks for a window", port_window_wanted() == 1);
	/* the device's back buffer as the frame file has it: 640 x 480, rows
	   with room after them, format 0x12 */
	unsigned int pitch = 640 * 4 + 64;
	make_frame(640, 480, pitch, 0);
	int shown = port_window_present(g_frame, 640, 480, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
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
	shown = port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_B);
	TEST_CHECK("port_window_present", "a frame of the other linear format (0x1e), rows end to end, replaces it",
		shown == 1 && compare_window(640, 480, 640 * 4, 2) == 0);
	make_frame(320, 240, 320 * 4, 31);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "a frame of another size resizes the window (320 x 240 -> 640 x 480)",
		shown == 1 && status.width == 640 && status.height == 480 && compare_window(320, 240, 320 * 4, 2) == 0);
	TEST_CHECK("port_window_present", "a format the window does not show is left out (0)",
		port_window_present(g_frame, 320, 240, 320 * 4, 0x05) == 0);
	TEST_CHECK("port_window_present", "a pitch shorter than the row is refused (0)",
		port_window_present(g_frame, 320, 240, 100, PORT_WINDOW_FORMAT_LINEAR_A) == 0);
	port_window_read_status(&status);
	TEST_CHECK("port_window_read_status", "three frames shown", status.frames == 3);
	/* 300 frames in a row: the window keeps up */
	for (int i = 0; i < 300; i++)
		port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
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
	push_key(4, true);
	make_frame(320, 240, 320 * 4, 45);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "a hidden window draws nothing: 0, the frame counted as not drawn and not as "
		"shown, the window's own surface left as it was", shown == 0 && status.frames == 303 &&
		status.undrawn == 1 && compare_window(320, 240, 320 * 4, 2) > 0);
	TEST_CHECK("port_window_present", "and answers its events still (a key's press taken)", status.events > events);
	for (int i = 0; i < 9; i++)
		port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "10 frames while hidden, none drawn", status.frames == 303 &&
		status.undrawn == 10);
	g_show(test_window());
	make_frame(320, 240, 320 * 4, 46);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "shown again: the next frame drawn whole and counted", shown == 1 &&
		status.frames == 304 && status.undrawn == 10 && compare_window(320, 240, 320 * 4, 2) == 0);
	push_key(4, false);
	port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static int present(unsigned int width, unsigned int height, unsigned int seed)
{
	make_frame(width, height, width * 4, seed);
	return port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static bool window_is(unsigned int width, unsigned int height)
{
	struct port_window_status status;
	port_window_read_status(&status);
	return status.width == width && status.height == height;
}

/* the last frame the renderer drew, read back before its hand-over,
   against the frame fitted into it (compare_fitted_area, near pixels
   counted apart); -1 when none was read */
static long compare_drawn(unsigned int width, unsigned int height, unsigned int pitch, long *near)
{
	unsigned int area_width = 0, area_height = 0;
	const unsigned char *drawn = port_window_library_drawn(&area_width, &area_height);
	if (!drawn)
		return -1;
	return compare_fitted_area(drawn, area_width, area_height, area_width * 4, width, height, pitch, near);
}

/* the picture as the window shows it, by the way it draws: the renderer's
   read-back, or the window's surface. A renderer's ties on the edges of
   frame pixels rounded the other way are allowed (none can come at a
   whole scale up to 8) and added to g_near */
static long g_near;
static bool shown_right(unsigned int width, unsigned int height, unsigned int pitch, bool whole)
{
	if (!port_window_library_renderer())
		return compare_fitted(width, height, pitch) == 0;
	long near = 0;
	long wrong = compare_drawn(width, height, pitch, &near);
	struct port_window_status status;
	port_window_read_status(&status);
	g_near += near;
	if (wrong != 0 || (whole && near != 0))
	{
		printf("NOTE renderer: %ld pixels wrong, %ld ties the other way, in %u x %u (picture %u x %u at %u, %u)\n", wrong,
			near, status.width, status.height, status.picture_width, status.picture_height, status.picture_x,
			status.picture_y);
		return false;
	}
	return true;
}

static bool text_has(const char *text, const char *part)
{
	for (; *text; text++)
	{
		unsigned int k = 0;
		while (part[k] && text[k] == part[k])
			k++;
		if (!part[k])
			return true;
	}
	return false;
}

/* the frames drawn by the library's 2-D renderer or the window's surface,
   as HALO2_PORT_WINDOW_RENDERER and the driver give (test.py runs it with
   each setting on both drivers and names what it expects in
   WINDOW_TEST_RENDERER: a renderer's name, "none" for the window's
   surface, "accelerated" for any but the software one), at scale 4. Each picture is read back as the window draws
   it: the renderer's frames before their hand-over to the display, the
   surface's from the surface. Every later size is within the first
   window's 1280 x 960: the off-screen driver's drawing buffer for the
   accelerated renderer keeps the size the window had when the renderer
   was made (a window on a display has one that follows the window) */
static void mode_renderer()
{
	struct port_window_status status;
	library_mode mode;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	port_window_library_keep_drawn(1);
	start_input();
	/* the device's form: rows with room after them, the fourth byte set */
	unsigned int pitch = 320 * 4 + 64;
	make_frame(320, 240, pitch, 5);
	int shown = port_window_present(g_frame, 320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE renderer: %s; the window: %s\n", name ? name : "none (the window's surface draws)", status.backend);
	TEST_CHECK("renderer", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	bool as_expected = expect && (test_same(expect, "none") ? name == 0 :
		test_same(expect, "accelerated") ? (name != 0 && !test_same(name, "software")) :
		(name != 0 && test_same(name, expect)));
	TEST_CHECK("renderer", "the way to draw is the one the setting and the driver give", as_expected);
	TEST_CHECK("renderer", "the window's line names the renderer while one draws, and none while the surface does",
		name ? text_has(status.backend, ", renderer ") && text_has(status.backend, name) :
		!text_has(status.backend, "renderer"));
	TEST_CHECK("renderer", "the frame at scale 4 (the rows' room and the fourth byte left out)",
		window_is(1280, 960) && shown_right(320, 240, pitch, true));
	if (name)
	{
		TEST_CHECK("renderer", "the renderer's drawing is read back before its hand-over, the window's size",
			compare_drawn(320, 240, pitch, 0) >= 0);
	}
	make_frame(320, 240, 320 * 4, 6);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_B);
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
	/* the player's sizes: the picture fitted with bars */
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
	/* a change of size in a frame's events: the frame again at once */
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
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_DEVICE_RESET;
	push(&event);
	present(320, 240, 16);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "the renderer's device lost: the frame shown again at once, right",
		status.redraws == redraws + 2 && shown_right(320, 240, 320 * 4, false));
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_TARGETS_RESET;
	push(&event);
	present(320, 240, 17);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "its drawing targets lost: the same", status.redraws == redraws + 3 &&
		shown_right(320, 240, 320 * 4, false));
	/* full screen, and back */
	test_fill(&mode, 0, sizeof(mode));
	g_desktop_mode(0, &mode);
	g_set_size(test_window(), 640, 480);
	present(320, 240, 18);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 240, 19);
	port_window_read_status(&status);
	printf("NOTE renderer: full screen %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("renderer", "F11: full screen, the display's size, the picture fitted with bars",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		shown_right(320, 240, 320 * 4, false));
	present(640, 480, 20);
	TEST_CHECK("renderer", "a frame of another size in full screen", shown_right(640, 480, 640 * 4, false));
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 240, 21);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "F11 again: the window as before", status.fullscreen == 0 && window_is(640, 480) &&
		shown_right(320, 240, 320 * 4, true));
	/* many frames: the window keeps up, the drawing unchanged */
	port_window_library_keep_drawn(0);
	port_window_read_status(&status);
	frames = status.frames;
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
	TEST_CHECK("renderer", "the renderer, if any, drew to the end (no fall back to the surface on the way)",
		(port_window_library_renderer() != 0) == (name != 0));
	printf("NOTE renderer: %ld picture pixels whose centre lies on an edge between two frame pixels came from the "
		"other side of it\n", g_near);
}

/* ---- the picture's filter (README.md, "Sharp or smooth pixels"), worked
   out here again from its rule ---- */

/* a frame for the filter: every colour byte of every pixel from a hash of
   its place, so that neighbours differ by much and a blend of the wrong
   pixels, or at the wrong place, is far from the rule's */
static void make_noise_frame(unsigned int width, unsigned int height, unsigned int pitch, unsigned int seed)
{
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width; x++)
		{
			unsigned char *p = g_frame + y * pitch + x * 4;
			for (unsigned int c = 0; c < 3; c++)
			{
				unsigned int h = (x * 73856093u) ^ (y * 19349663u) ^ ((c + 1) * 83492791u) ^ (seed * 2654435761u);
				h ^= h >> 13;
				h *= 0x5bd1e995u;
				h ^= h >> 15;
				p[c] = (unsigned char)h;
			}
			p[3] = 0x5a;
		}
}

/* the filter the test expects: HALO2_PORT_WINDOW_FILTER's word, nearest
   for any other */
static int filter_asked()
{
	const char *how = host_getenv("HALO2_PORT_WINDOW_FILTER");
	return how && test_same(how, "linear") ? 1 : how && test_same(how, "sharp") ? 2 : 0;
}

/* one colour byte of the magnified frame (each frame pixel factor_x
   across and factor_y down), its place held to the frame's edges */
static double magnified_byte(unsigned int width, unsigned int height, unsigned int pitch, unsigned int factor_x,
	unsigned int factor_y, int i, int j, int c)
{
	int last_i = (int)(width * factor_x) - 1, last_j = (int)(height * factor_y) - 1;
	i = i < 0 ? 0 : i > last_i ? last_i : i;
	j = j < 0 ? 0 : j > last_j ? last_j : j;
	return g_frame[(unsigned int)j / factor_y * pitch + (unsigned int)i / factor_x * 4 + (unsigned int)c];
}

/* the largest whole number not above x, for x above -1 */
static int whole_below(double x)
{
	return (int)(x + 1.0) - 1;
}

/* the place of a picture pixel's centre in the magnified frame, less a
   half (so that whole numbers are the magnified pixels' centres); rounded
   to a 256th of a magnified pixel, halves up, as the window's own drawing
   places it (README.md), or exact */
static double filter_place(unsigned int at, unsigned int magnified, unsigned int count, bool rounded)
{
	double place = (at + 0.5) * magnified / count;
	if (rounded)
		place = (double)(unsigned long long)(place * 256 + 0.5) / 256;
	return place - 0.5;
}

/* the rule's colour byte c of the picture pixel (x, y) of a picture of
   across x down from the frame, by the filter: the pixel's centre placed
   in the frame magnified by the sharp filter's whole factors (1 for
   linear), whose pixels' centres are at whole numbers plus a half; the
   four magnified pixels round it blended by its distance from each. With
   rounded, the place rounded to a 256th first (filter_place) */
static double filtered_byte(unsigned int width, unsigned int height, unsigned int pitch, unsigned int across,
	unsigned int down, int filter, unsigned int x, unsigned int y, int c, bool rounded)
{
	unsigned int factor_x = 1, factor_y = 1;
	if (filter == 2)
	{
		factor_x = across / width ? across / width : 1;
		factor_y = down / height ? down / height : 1;
	}
	double u = filter_place(x, width * factor_x, across, rounded);
	double v = filter_place(y, height * factor_y, down, rounded);
	int i = whole_below(u), j = whole_below(v);
	double fu = u - i, fv = v - j;
	double top = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j, c);
	double bottom = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j + 1, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j + 1, c);
	return (1 - fv) * top + fv * bottom;
}

/* an area against the frame filtered into it: the status's picture must be
   the fit's, each picture pixel's bytes within tolerance of the rule's
   (with rounded, the place rounded to a 256th), each bar pixel black. The
   pixels out of tolerance (a wrong place counts as all of them); the
   largest difference in *most */
static long compare_filtered_area(const unsigned char *area, unsigned int area_width, unsigned int area_height,
	unsigned int area_pitch, unsigned int width, unsigned int height, unsigned int pitch, int filter, double tolerance,
	bool rounded, double *most)
{
	struct port_window_status status;
	port_window_read_status(&status);
	fit f = expected_fit(width, height, area_width, area_height);
	*most = 0;
	if (status.width != area_width || status.height != area_height || status.picture_x != f.x ||
		status.picture_y != f.y || status.picture_width != f.width || status.picture_height != f.height)
		return (long)area_width * area_height;
	long wrong = 0;
	for (unsigned int y = 0; y < area_height; y++)
		for (unsigned int x = 0; x < area_width; x++)
		{
			const unsigned char *s = area + y * area_pitch + x * 4;
			if (x < f.x || x >= f.x + f.width || y < f.y || y >= f.y + f.height)
			{
				if (s[0] || s[1] || s[2])
					wrong++;
				continue;
			}
			bool out = false;
			for (int c = 0; c < 3; c++)
			{
				double want = filtered_byte(width, height, pitch, f.width, f.height, filter, x - f.x, y - f.y, c,
					rounded);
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

/* the picture as the window shows it (the renderer's read-back, or the
   window's surface) against the filter's rule: the window's own drawing
   within half a step of the blend at the place rounded to a 256th (its
   rule: only its last rounding to a byte is left), an accelerated
   renderer's within 4 of the exact blend (its own fixed-point place and
   weights; 1.6 with Mesa's llvmpipe here), the library's software
   renderer's within 10 (its weights in 128ths and its sums of a
   fixed-point step drift: up to 8 here, in about one pixel of a hundred).
   A blend of the wrong pixels or at a place half a pixel out is tens of
   steps off on these frames of noise. The largest difference seen is kept
   in g_filter_most, by way */
static double g_filter_most[2];
static bool filtered_right(unsigned int width, unsigned int height, unsigned int pitch)
{
	struct port_window_status status;
	port_window_read_status(&status);
	const unsigned char *area;
	unsigned int area_width = 0, area_height = 0, area_pitch;
	int by_renderer = port_window_library_renderer() != 0;
	if (by_renderer)
	{
		area = port_window_library_drawn(&area_width, &area_height);
		area_pitch = area_width * 4;
	}
	else
	{
		void *window = g_window_from_id(status.window_id);
		library_surface *surface = window ? g_window_surface(window) : 0;
		if (!surface || !surface->pixels || !surface->format ||
			(surface->format->format != LIBRARY_XRGB32 && surface->format->format != LIBRARY_ARGB32))
			return false;
		area = (const unsigned char *)surface->pixels;
		area_width = (unsigned int)surface->width;
		area_height = (unsigned int)surface->height;
		area_pitch = (unsigned int)surface->pitch;
	}
	if (!area)
		return false;
	double most = 0;
	const char *renderer = port_window_library_renderer();
	long wrong = compare_filtered_area(area, area_width, area_height, area_pitch, width, height, pitch,
		filter_asked(), !by_renderer ? 0.5 + 1e-6 : test_same(renderer, "software") ? 10.0 : 4.0, !by_renderer, &most);
	if (most > g_filter_most[by_renderer])
		g_filter_most[by_renderer] = most;
	if (wrong)
		printf("NOTE filter: %ld pixels out of the rule's tolerance (the largest difference %.2f) in %u x %u (picture "
			"%u x %u at %u, %u)\n", wrong, most, status.width, status.height, status.picture_width,
			status.picture_height, status.picture_x, status.picture_y);
	return wrong == 0;
}

/* the picture's filter (HALO2_PORT_WINDOW_FILTER, as test.py sets it with
   each way to draw): frames of noise shown at whole and other scales, in
   the player's sizes, after the renderer's lost device and in full screen,
   each read back as the window draws it and checked against the filter's
   rule, worked out above (for nearest: the renderer mode's rule). Every
   size within the first window's 1280 x 960, as in the renderer mode */
static void present_noise(unsigned int width, unsigned int height, unsigned int seed)
{
	make_noise_frame(width, height, width * 4, seed);
	port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

/* the renderer's device lost for a while
   (the library behind window_test_lost.c, which makes it fail): the frames
   it fails are left out, and it draws again; only one that fails for
   seconds while the window has the focus is given up */
extern "C" int __cdecl host_usleep(unsigned int microseconds) __asm__("usleep");
static void mode_lost()
{
	struct port_window_status status;
	int *lost, *failed;
	unsigned int *without, *with;
	const unsigned int focus = 0x200u;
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
	*with = focus;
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
	*without = focus;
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
	*with = focus;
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

static void mode_filter()
{
	struct port_window_status status;
	library_mode mode;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	int filter = filter_asked();
	port_window_library_keep_drawn(1);
	start_input();
	/* nearest: the renderer mode's own rule (with its ties at frame-pixel
	   edges allowed); linear and sharp: the blend */
#define FILTER_RIGHT(w, h, p, whole) (filter ? filtered_right(w, h, p) : shown_right(w, h, p, whole))
	unsigned int pitch = 320 * 4 + 64;
	make_noise_frame(320, 240, pitch, 1);
	int shown = port_window_present(g_frame, 320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE filter: %s; the window: %s\n", name ? name : "none (the window's surface draws)", status.backend);
	TEST_CHECK("filter", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	bool as_expected = expect && (test_same(expect, "none") ? name == 0 :
		test_same(expect, "accelerated") ? (name != 0 && !test_same(name, "software")) :
		(name != 0 && test_same(name, expect)));
	TEST_CHECK("filter", "the way to draw is the one the setting and the driver give", as_expected);
	unsigned int first_width, first_height;
	natural_size(320, 240, 4, &first_width, &first_height);
	TEST_CHECK("filter", "the frame at scale 4 (a whole scale: sharp is the nearest pixel, linear blends; with "
		"HALO2_PORT_WIDESCREEN=1 a third wider)", window_is(first_width, first_height) &&
		FILTER_RIGHT(320, 240, pitch, true));
	/* the player's sizes */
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
			FILTER_RIGHT(320, 240, 320 * 4, false));
	}
	/* a frame of another size in the player's window, and back */
	g_set_size(test_window(), 1000, 750);
	present_noise(640, 480, 30);
	TEST_CHECK("filter", "a frame of another size (640 x 480) in the player's 1000 x 750",
		window_is(1000, 750) && FILTER_RIGHT(640, 480, 640 * 4, false));
	present_noise(160, 120, 31);
	TEST_CHECK("filter", "and of 160 x 120 (6.25 times: sharp's factor 6)",
		window_is(1000, 750) && FILTER_RIGHT(160, 120, 160 * 4, false));
	/* the renderer's device lost, its targets lost: the frame again at
	   once, filtered right (the sharp filter's texture made again) */
	port_window_read_status(&status);
	unsigned long redraws = status.redraws;
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_DEVICE_RESET;
	push(&event);
	present_noise(320, 240, 32);
	port_window_read_status(&status);
	TEST_CHECK("filter", "the renderer's device lost: the frame shown again at once, filtered right",
		status.redraws == redraws + 1 && FILTER_RIGHT(320, 240, 320 * 4, false));
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_TARGETS_RESET;
	push(&event);
	present_noise(320, 240, 33);
	port_window_read_status(&status);
	TEST_CHECK("filter", "its drawing targets lost: the same", status.redraws == redraws + 2 &&
		FILTER_RIGHT(320, 240, 320 * 4, false));
	/* full screen and back */
	test_fill(&mode, 0, sizeof(mode));
	g_desktop_mode(0, &mode);
	g_set_size(test_window(), 640, 480);
	present_noise(320, 240, 34);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present_noise(320, 240, 35);
	port_window_read_status(&status);
	printf("NOTE filter: full screen %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("filter", "F11: full screen, the picture filtered to the display's size",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		FILTER_RIGHT(320, 240, 320 * 4, false));
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present_noise(320, 240, 36);
	TEST_CHECK("filter", "F11 again: the window as before, filtered right", window_is(640, 480) &&
		FILTER_RIGHT(320, 240, 320 * 4, true));
	TEST_CHECK("filter", "the renderer, if any, drew to the end (no fall back to the surface on the way)",
		(port_window_library_renderer() != 0) == (name != 0));
#undef FILTER_RIGHT
	printf("NOTE filter: the largest difference from the rule's blend: %.2f (the window's own drawing), %.2f (a "
		"renderer's)\n", g_filter_most[0], g_filter_most[1]);
}

/* the frame file the graphics device writes (HALO2_PORT_FRAME_FILE: a
   54-byte header, then the rows from the bottom one up, four bytes a
   pixel), shown as the device would hand it over */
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
	int shown = port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("frame-file", "the game's frame is shown in a window of its size times the scale", shown == 1 &&
		status.width == width * status.scale && status.height == height * status.scale);
	TEST_CHECK("frame-file", "the library's surface holds the game's frame pixel for pixel",
		compare_window(width, height, width * 4, status.scale) == 0);
	printf("NOTE frame file: %u x %u, checksum %08lx, colour bytes not zero %lu\n", width, height, sum & 0xffffffffu, lit);
}

/* every presented picture byte for byte (README.md "The
   window's own cost"). Frames of noise, their fourth bytes noise too,
   rows with room after them or none, both formats, presented at the
   window's first size (HALO2_PORT_WINDOW_SCALE, test.py runs 1, 2 and 3),
   at two of the player's sizes with bars, at the first size again, and a
   frame of another size the window follows. After each one the whole
   picture as the window drew it is read: the window's surface (every
   byte: the picture's pixels the frame's nearest with the fourth byte
   opaque, the bars black and opaque) or the renderer's read-back
   (HALO2_PORT_WINDOW_RENDERER; its colours, a tie on an edge between two
   frame pixels allowed off whole scales, as the renderer mode does). A
   checksum of all of its bytes goes out as a NOTE line, so two builds of
   the window can be held against each other on the same frames: the
   conversion a word at a time, and the clear left out under a picture that
   covers the inside, must change no byte */
static void make_identical_frame(unsigned int width, unsigned int height, unsigned int pitch, unsigned int seed)
{
	for (unsigned int y = 0; y < height; y++)
	{
		unsigned char *row = g_frame + y * pitch;
		for (unsigned int x = 0; x < pitch; x++)
		{
			unsigned int h = (x * 73856093u) ^ (y * 19349663u) ^ (seed * 2654435761u);
			h ^= h >> 13;
			h *= 0x5bd1e995u;
			h ^= h >> 15;
			row[x] = (unsigned char)h; /* the rows' room as well: never shown */
		}
	}
}

static unsigned long identical_checksum(const unsigned char *area, unsigned int width, unsigned int height,
	unsigned int area_pitch)
{
	unsigned long sum = 2166136261ul;
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width * 4; x++)
			sum = ((sum ^ area[y * area_pitch + x]) * 16777619ul) & 0xfffffffful;
	return sum;
}

static void identical_step(const char *what, unsigned int width, unsigned int height, unsigned int pitch,
	unsigned int format, unsigned int seed, bool whole)
{
	struct port_window_status status;
	make_identical_frame(width, height, pitch, seed);
	int shown = port_window_present(g_frame, width, height, pitch, format);
	port_window_read_status(&status);
	const unsigned char *area = 0;
	unsigned int area_width = 0, area_height = 0, area_pitch = 0;
	const char *renderer = port_window_library_renderer();
	if (renderer)
	{
		area = port_window_library_drawn(&area_width, &area_height);
		area_pitch = area_width * 4;
	}
	else
	{
		library_surface *surface = test_window() ? g_window_surface(test_window()) : 0;
		if (surface && surface->pixels && surface->format &&
			(surface->format->format == LIBRARY_XRGB32 || surface->format->format == LIBRARY_ARGB32))
		{
			area = (const unsigned char *)surface->pixels;
			area_width = (unsigned int)surface->width;
			area_height = (unsigned int)surface->height;
			area_pitch = (unsigned int)surface->pitch;
		}
	}
	bool read = shown == 1 && area && area_width == status.width && area_height == status.height;
	long near = 0, wrong = read ? compare_fitted_area(area, area_width, area_height, area_pitch, width, height, pitch,
		renderer ? &near : 0) : -1;
	long fourth = 0;
	if (read && !renderer)
		for (unsigned int y = 0; y < area_height; y++)
			for (unsigned int x = 0; x < area_width; x++)
				fourth += area[y * area_pitch + x * 4 + 3] != 0xff;
	/* the check's text: the step, then what is checked of it */
	printf("NOTE identical: %s: every %s\n", what, renderer ? "colour of the renderer's read-back as the rule gives it" :
		"byte of the window's surface as the rule gives it (the fourth opaque)");
	TEST_CHECK("identical", what, read && wrong == 0 && fourth == 0 && (!whole || near == 0));
	printf("NOTE identical: %s: %u x %u, rows %u bytes apart, format %s, in %u x %u, picture %u x %u at %u, %u, by %s: "
		"checksum %08lx (%ld wrong, %ld fourth bytes not opaque, %ld ties the other way)\n", what, width, height, pitch,
		format == PORT_WINDOW_FORMAT_LINEAR_A ? "A" : "B", status.width, status.height, status.picture_width,
		status.picture_height, status.picture_x, status.picture_y, renderer ? renderer : "the surface",
		read ? identical_checksum(area, area_width, area_height, area_pitch) : 0ul, wrong, fourth, near);
}

static void mode_identical()
{
	struct port_window_status status;
	port_window_library_keep_drawn(1);
	start_input();
	identical_step("the first frame, at the window's first size", 320, 240, 320 * 4 + 64, PORT_WINDOW_FORMAT_LINEAR_A, 1,
		true);
	port_window_read_status(&status);
	unsigned int width = status.width, height = status.height;
	identical_step("the next, the other format, rows end to end", 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_B, 2, true);
	g_set_size(test_window(), (int)(width * 7 / 8), (int)height);
	identical_step("the player's narrower size: bars above and below", 320, 240, 320 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_A, 3, false);
	g_set_size(test_window(), (int)width, (int)(height * 3 / 4));
	identical_step("the player's lower size: bars at the sides", 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A, 4,
		false);
	g_set_size(test_window(), (int)width, (int)height);
	identical_step("the first size again: no bars, where bars were drawn", 320, 240, 320 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_B, 5, true);
	identical_step("a frame of another size: the window follows it", 256, 192, 256 * 4 + 64, PORT_WINDOW_FORMAT_LINEAR_A,
		6, true);
	identical_step("the first frame size again", 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A, 7, true);
}
