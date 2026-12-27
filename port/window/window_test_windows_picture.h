/* port/window/window_test_windows_picture.h reads pixels back from the
   Windows window to check frame scaling, black bars and the linear and
   sharp filters. It is part of window_test_windows.c.

   Start at mode_frames for frame formats and scaling. The size tests in
   window_test_windows_size.h use compare_fitted to check the picture's
   position, size and black bars. Start at mode_filter for the filter
   tests. See docs/picture.md, "Sharp or smooth pixels". */

/* ---- frames ---- */

#define FRAME_PITCH_MAX (640 * 4 + 64)
static unsigned char test_frame[FRAME_PITCH_MAX * 480];

/* Fill test_frame with a colour pattern that depends on position and seed.
   Rows start pitch bytes apart. The window must ignore the fourth byte
   of each pixel and any padding between rows. */
static void make_frame(unsigned width, unsigned height, unsigned pitch, unsigned seed)
{
	unsigned x, y;
	for (y = 0; y < height; y++)
		for (x = 0; x < width; x++)
		{
			unsigned char *p = test_frame + y * pitch + x * 4;
			p[0] = (unsigned char)(x + seed);
			p[1] = (unsigned char)(y * 3 + seed);
			p[2] = (unsigned char)(x * 5 + y * 7);
			p[3] = 0x5a;
		}
}

/* Presents test_frame and returns whether it was shown. In the +own modes,
   once the window's handle is known, waits for its thread to drain its queue
   before and after the call. */
static int show_frame(unsigned width, unsigned height, unsigned pitch, unsigned format)
{
	int shown;
	settle();
	shown = port_window_present(test_frame, width, height, pitch, format);
	settle();
	return shown;
}

/* the window's own pixels against the frame, each frame pixel scale x
   scale: the pixels that differ, or -1 when the window cannot be read */
static long compare_window(unsigned width, unsigned height, unsigned pitch, unsigned scale)
{
	void *dc = system_get_dc(test_window);
	long wrong = 0;
	unsigned x, y;
	if (!dc)
		return -1;
	for (y = 0; y < height * scale && wrong >= 0; y++)
		for (x = 0; x < width * scale; x++)
		{
			const unsigned char *f = test_frame + (y / scale) * pitch + (x / scale) * 4;
			uint32_t pixel = system_get_pixel(dc, (int)x, (int)y); /* red in the low byte */
			if (pixel == 0xffffffffu)
			{
				wrong = -1;
				break;
			}
			if ((pixel & 0xff) != f[2] || ((pixel >> 8) & 0xff) != f[1] || ((pixel >> 16) & 0xff) != f[0])
				wrong++;
		}
	system_release_dc(test_window, dc);
	return wrong;
}

static int client_is(int width, int height)
{
	struct test_rect rect = {0, 0, 0, 0};
	return system_client(test_window, &rect) && rect.right - rect.left == width && rect.bottom - rect.top == height;
}

static int test_wide; /* frames are shown a third wider (mode_wide) */

/* Independently calculates the position and size of the largest centered
   picture that fits the area at the frame's aspect ratio. In wide mode
   the picture is a third wider for the same height. */
static void rule_fit(unsigned width, unsigned height, unsigned area_width, unsigned area_height,
	unsigned *fit_x, unsigned *fit_y, unsigned *fit_width, unsigned *fit_height)
{
	const unsigned long long across = test_wide ? 4 * width : width, down = test_wide ? 3 * height : height;
	if (area_width * down <= area_height * across)
	{
		*fit_width = area_width;
		*fit_height = (unsigned)((area_width * down * 2 + across) / (2 * across));
	}
	else
	{
		*fit_height = area_height;
		*fit_width = (unsigned)((area_height * across * 2 + down) / (2 * down));
	}
	*fit_x = (area_width - *fit_width) / 2;
	*fit_y = (area_height - *fit_height) / 2;
}

/* Count pixels that differ from the fitted frame or its black bars.
   The tests use whole scale factors so the expected colours are exact.
   A mismatch in the reported window size or picture rectangle counts
   as every pixel wrong. Return -1 if the window cannot be read. */
static long compare_fitted(unsigned width, unsigned height, unsigned pitch)
{
	struct port_window_status status;
	struct test_rect rect = {0, 0, 0, 0};
	unsigned area_width, area_height, fit_width, fit_height, fit_x, fit_y, x, y;
	void *dc;
	long wrong = 0;
	port_window_read_status(&status);
	if (!system_client(test_window, &rect))
		return -1;
	area_width = (unsigned)(rect.right - rect.left);
	area_height = (unsigned)(rect.bottom - rect.top);
	rule_fit(width, height, area_width, area_height, &fit_x, &fit_y, &fit_width, &fit_height);
	if (status.width != area_width || status.height != area_height || status.picture_x != fit_x ||
		status.picture_y != fit_y || status.picture_width != fit_width || status.picture_height != fit_height)
	{
		char text[240];
		snprintf(text, sizeof(text), "the picture: the window's inside %u x %u, the status's %u x %u with the picture "
			"%u x %u at %u, %u; the rule's %u x %u at %u, %u", area_width, area_height, status.width, status.height,
			status.picture_width, status.picture_height, status.picture_x, status.picture_y, fit_width, fit_height,
			fit_x, fit_y);
		test_line("NOTE", "picture", text);
		return (long)area_width * area_height;
	}
	dc = system_get_dc(test_window);
	if (!dc)
		return -1;
	for (y = 0; y < area_height && wrong >= 0; y++)
		for (x = 0; x < area_width; x++)
		{
			uint32_t pixel = system_get_pixel(dc, (int)x, (int)y);
			if (pixel == 0xffffffffu)
			{
				wrong = -1;
				break;
			}
			if (x < fit_x || x >= fit_x + fit_width || y < fit_y || y >= fit_y + fit_height)
				wrong += (pixel & 0xffffff) != 0;
			else
			{
				const unsigned char *f = test_frame + ((y - fit_y) * height / fit_height) * pitch +
					((x - fit_x) * width / fit_width) * 4;
				if ((pixel & 0xff) != f[2] || ((pixel >> 8) & 0xff) != f[1] || ((pixel >> 16) & 0xff) != f[0])
					wrong++;
			}
		}
	system_release_dc(test_window, dc);
	if (wrong)
	{
		char text[160];
		snprintf(text, sizeof(text), "the picture: %ld of the %u x %u inside's pixels differ from the rule's", wrong,
			area_width, area_height);
		test_line("NOTE", "picture", text);
	}
	return wrong;
}

/* after a failed check of the frames or display-none mode's window: what
   the system then says of the window (its inside, its outer rectangle,
   whether it is minimised) and of the desktop, as a note under the mode's
   area, so that a miss under a busy Wine says what the window was given
   (docs/desktops.md, "Full screen and the display's size") */
static void note_window_shape(const char *area, const char *when)
{
	struct test_rect inside = {0, 0, 0, 0}, outer = {0, 0, 0, 0}, desk = {0, 0, 0, 0};
	char text[320];
	int got_inside = test_window && system_client(test_window, &inside);
	int got_outer = test_window && system_window_rect(test_window, &outer);
	int got_desk = system_window_rect(system_desktop(), &desk);
	snprintf(text, sizeof(text), "%s: the window's inside %s%ld x %ld, its outer rectangle %s(%ld, %ld) to "
		"(%ld, %ld), minimised %s; the desktop %s%ld x %ld", when, got_inside ? "" : "(not read) ",
		(long)(inside.right - inside.left), (long)(inside.bottom - inside.top), got_outer ? "" : "(not read) ",
		(long)outer.left, (long)outer.top, (long)outer.right, (long)outer.bottom,
		test_window && system_iconic(test_window) ? "yes" : "no", got_desk ? "" : "(not read) ",
		(long)(desk.right - desk.left), (long)(desk.bottom - desk.top));
	test_line("NOTE", area, text);
}

static int present_test_frame(void)
{
	make_frame(320, 240, 320 * 4, 9);
	return show_frame(320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static void mode_frames(void)
{
	struct port_window_status status;
	unsigned pitch = 320 * 4 + 64;
	char text[300];
	int shown, i, opened, fits, resized, aware_before = system_density_aware();
	uint32_t kept_state;
	test_check("port_window_wanted", "HALO2_PORT_WINDOW=1 asks for a window", port_window_wanted() == 1);
	make_frame(320, 240, pitch, 0);
	shown = show_frame(320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	opened = shown == 1 && status.state == PORT_WINDOW_OPEN && status.frames == 1 &&
		strstr(status.backend, "system's own window calls") != NULL;
	test_check("port_window_present", "the first frame opens the window on the system's own calls and is shown",
		opened);
	snprintf(text, sizeof(text), "backend: %s; window %u x %u, scale %u", status.backend, status.width, status.height,
		status.scale);
	test_line("NOTE", "frames", text);
	test_window = find_test_window();
	test_check("port_window_present", "the system has a window of the backend's class", test_window != NULL);
	if (!test_window)
		return;
	fits = status.width == 640 && status.height == 480 && status.scale == 2 && client_is(640, 480);
	test_check("port_window_present", "the window's inside is the frame's size times HALO2_PORT_WINDOW_SCALE (2)", fits);
	if (!opened || !fits)
		note_window_shape("frames", "after the first frame");

	/* Opening the window should make the process DPI-aware.
	   Asking again to keep the display on returns the presenting thread's
	   previous execution state. */
	test_check("port_window_present", "the process is marked aware of the display's density when the window opens "
		"(not before)", aware_before == 0 && system_density_aware() != 0);
	kept_state = system_execution_state(0x80000002u);
	snprintf(text, sizeof(text), "the execution state the window left: 0x%08x", (unsigned)kept_state);
	test_line("NOTE", "frames", text);
	test_check("port_window_present", "the display is kept on while the window is open (the execution state: "
		"continuous, display required)", kept_state == 0x80000002u);
	test_check("port_window_present", "the window holds the frame, each pixel 2 x 2 (the rows' room and the fourth "
		"byte left out)", compare_window(320, 240, pitch, 2) == 0);
	make_frame(320, 240, 320 * 4, 77);
	shown = show_frame(320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_B);
	test_check("port_window_present", "a frame of the other linear format (0x1e), rows end to end, replaces it",
		shown == 1 && compare_window(320, 240, 320 * 4, 2) == 0);
	make_frame(160, 120, 160 * 4, 31);
	shown = show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	resized = shown == 1 && status.width == 320 && status.height == 240 && client_is(320, 240) &&
		compare_window(160, 120, 160 * 4, 2) == 0;
	test_check("port_window_present", "a frame of another size resizes the window (160 x 120 -> 320 x 240)", resized);
	if (!resized)
		note_window_shape("frames", "after the frame of another size");
	test_check("port_window_present", "a format the window does not show is left out (0)",
		show_frame(160, 120, 160 * 4, 0x05) == 0);
	test_check("port_window_present", "a pitch shorter than the row is refused (0)",
		show_frame(160, 120, 100, PORT_WINDOW_FORMAT_LINEAR_A) == 0);
	port_window_read_status(&status);
	test_check("port_window_read_status", "three frames shown", status.frames == 3);
	for (i = 0; i < 100; i++)
		show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	test_check("port_window_present", "100 more frames shown", status.frames == 103);
	snprintf(text, sizeof(text), "the window's own account: opening %lu us, showing %lu us and events %lu us over %lu "
		"frames", status.open_microseconds, status.show_microseconds, status.events_microseconds, status.frames);
	test_line("NOTE", "frames", text);
}

static int present_sized(unsigned width, unsigned height, unsigned seed)
{
	make_frame(width, height, width * 4, seed);
	return show_frame(width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

#define TEST_STYLE_INDEX (-16)
#define TEST_STYLE_CAPTION 0x00c00000u
#define TEST_STYLE_SIZING 0x00040000u

/* ---- the picture's filter (docs/picture.md, "Sharp or smooth pixels"), worked
   out here again from its rule ---- */

/* a frame of noise: every colour byte of every pixel from a hash of its
   place, so a blend of the wrong pixels or at the wrong place is far from
   the rule's */
static void make_noise_frame(unsigned width, unsigned height, unsigned pitch, unsigned seed)
{
	unsigned x, y, c;
	for (y = 0; y < height; y++)
		for (x = 0; x < width; x++)
		{
			unsigned char *p = test_frame + y * pitch + x * 4;
			for (c = 0; c < 3; c++)
			{
				unsigned h = (x * 73856093u) ^ (y * 19349663u) ^ ((c + 1) * 83492791u) ^ (seed * 2654435761u);
				h ^= h >> 13;
				h *= 0x5bd1e995u;
				h ^= h >> 15;
				p[c] = (unsigned char)h;
			}
			p[3] = 0x5a;
		}
}

/* the filter asked for: 1 linear, 2 sharp, 0 nearest (any other word) */
static int filter_asked(void)
{
	const char *how = getenv("HALO2_PORT_WINDOW_FILTER");
	return how && strcmp(how, "linear") == 0 ? 1 : how && strcmp(how, "sharp") == 0 ? 2 : 0;
}

/* one colour byte of the frame magnified by whole factors (each pixel
   factor_x across, factor_y down), the place held to its edges */
static double magnified_byte(unsigned width, unsigned height, unsigned pitch, unsigned factor_x, unsigned factor_y,
	int i, int j, int c)
{
	int last_i = (int)(width * factor_x) - 1, last_j = (int)(height * factor_y) - 1;
	i = i < 0 ? 0 : i > last_i ? last_i : i;
	j = j < 0 ? 0 : j > last_j ? last_j : j;
	return test_frame[(unsigned)j / factor_y * pitch + (unsigned)i / factor_x * 4 + (unsigned)c];
}

/* the place of a picture pixel's centre in the magnified frame, less a
   half (whole numbers are the magnified pixels' centres), rounded to a
   256th of a magnified pixel, halves up, as the window's own drawing
   places it (docs/picture.md) */
static double filter_place(unsigned at, unsigned magnified, unsigned count)
{
	double place = (at + 0.5) * magnified / count;
	return (double)(unsigned long long)(place * 256 + 0.5) / 256 - 0.5;
}

/* Calculate the expected colour channel c at (x, y) in an across by down
   picture. Sharp first repeats each frame pixel by the largest whole
   factor that fits on each axis, at least once. Linear uses a factor
   of one. Both blend the four pixels around the mapped centre. */
static double filtered_byte(unsigned width, unsigned height, unsigned pitch, unsigned across, unsigned down,
	int filter, unsigned x, unsigned y, int c)
{
	unsigned factor_x = 1, factor_y = 1;
	double u, v, fu, fv, top, bottom;
	int i, j;
	if (filter == 2)
	{
		factor_x = across / width ? across / width : 1;
		factor_y = down / height ? down / height : 1;
	}
	u = filter_place(x, width * factor_x, across);
	v = filter_place(y, height * factor_y, down);
	/* Shift before truncating to round down even when u or v is
	   between -0.5 and 0 at the top or left edge. */
	i = (int)(u + 1.0) - 1;
	j = (int)(v + 1.0) - 1;
	fu = u - i;
	fv = v - j;
	top = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j, c);
	bottom = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j + 1, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j + 1, c);
	return (1 - fv) * top + fv * bottom;
}

/* Counts window pixels that differ from the filtered frame or its black bars, allowing half a step for rounding.
   Stores the largest picture channel difference in *most. A wrong size or position counts as every pixel wrong.
   Returns -1 if the window cannot be read. */
static long compare_filtered(unsigned width, unsigned height, unsigned pitch, double *most)
{
	struct port_window_status status;
	struct test_rect rect = {0, 0, 0, 0};
	unsigned area_width, area_height, fit_width, fit_height, fit_x, fit_y, x, y;
	int filter = filter_asked(), c;
	void *dc;
	long wrong = 0;
	*most = 0;
	port_window_read_status(&status);
	if (!system_client(test_window, &rect))
		return -1;
	area_width = (unsigned)(rect.right - rect.left);
	area_height = (unsigned)(rect.bottom - rect.top);
	rule_fit(width, height, area_width, area_height, &fit_x, &fit_y, &fit_width, &fit_height);
	if (status.width != area_width || status.height != area_height || status.picture_x != fit_x ||
		status.picture_y != fit_y || status.picture_width != fit_width || status.picture_height != fit_height)
		return (long)area_width * area_height;
	dc = system_get_dc(test_window);
	if (!dc)
		return -1;
	for (y = 0; y < area_height && wrong >= 0; y++)
		for (x = 0; x < area_width; x++)
		{
			uint32_t pixel = system_get_pixel(dc, (int)x, (int)y); /* red in the low byte */
			unsigned char got[3];
			int out = 0;
			if (pixel == 0xffffffffu)
			{
				wrong = -1;
				break;
			}
			if (x < fit_x || x >= fit_x + fit_width || y < fit_y || y >= fit_y + fit_height)
			{
				wrong += (pixel & 0xffffff) != 0;
				continue;
			}
			got[0] = (unsigned char)(pixel >> 16);
			got[1] = (unsigned char)(pixel >> 8);
			got[2] = (unsigned char)pixel;
			for (c = 0; c < 3; c++)
			{
				double want = filtered_byte(width, height, pitch, fit_width, fit_height, filter, x - fit_x, y - fit_y, c);
				double off = got[c] > want ? got[c] - want : want - got[c];
				if (off > *most)
					*most = off;
				if (off > 0.5 + 1e-6)
					out = 1;
			}
			wrong += out;
		}
	system_release_dc(test_window, dc);
	if (wrong)
	{
		char text[200];
		snprintf(text, sizeof(text), "the picture: %ld of the %u x %u inside's pixels out of the rule's blend (the "
			"largest difference %.2f)", wrong, area_width, area_height, *most);
		test_line("NOTE", "filter", text);
	}
	return wrong;
}

/* the window's inside made width x height by the system's own size call,
   as the player's drag ends */
static void filter_inside(int width, int height)
{
	struct test_rect outer;
	uint32_t style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	outer.left = outer.top = 0;
	outer.right = width;
	outer.bottom = height;
	system_adjust(&outer, style, 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
}

/* Check the filtered pixels of a 160 x 120 noise frame at twice its
   size and after each resize. wine_test.py runs this mode with linear
   and sharp. At whole multiples sharp reproduces the nearest pixel
   while linear still blends neighbors. */
static void mode_filter(void)
{
	static const struct { int width, height; const char *what; } sizes[] = {
		{ 360, 270, "the player's 360 x 270: 2.25 times the frame (sharp's factor 2)" },
		{ 500, 360, "500 x 360: a picture of 480 x 360, 3 times (sharp is the nearest pixel)" },
		{ 333, 250, "333 x 250: 2.08 times across (sharp's factor 2)" },
		{ 130, 100, "130 x 100: a picture of 130 x 98, smaller than the frame" },
	};
	struct port_window_status status;
	double most = 0, largest = 0;
	char text[200];
	unsigned k;
	make_noise_frame(160, 120, 160 * 4, 1);
	show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	test_window = find_test_window();
	test_check("filter", "the first frame opens the window on the system's own calls", status.state == PORT_WINDOW_OPEN &&
		test_window != NULL && strstr(status.backend, "system's own window calls") != NULL);
	if (!test_window)
		return;
	test_check("filter", "the frame at scale 2 (320 x 240): filtered by the rule, the bars none",
		client_is(320, 240) && compare_filtered(160, 120, 160 * 4, &most) == 0);
	largest = most;
	for (k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++)
	{
		filter_inside(sizes[k].width, sizes[k].height);
		make_noise_frame(160, 120, 160 * 4, 2 + k);
		show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		test_check("filter", sizes[k].what, client_is(sizes[k].width, sizes[k].height) &&
			compare_filtered(160, 120, 160 * 4, &most) == 0);
		if (most > largest)
			largest = most;
	}
	snprintf(text, sizeof(text), "the largest difference from the rule's blend: %.2f", largest);
	test_line("NOTE", "filter", text);
}
