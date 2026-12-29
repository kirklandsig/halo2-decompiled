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

/* Store the packed color in *pixel and return true if GetPixel succeeds.
   On failure GetPixel stores all ones in the result and this function
   returns false. Keep the color packed until we know whether the pixel
   lies in a black bar. */
static inline __attribute__((always_inline)) int read_window_pixel(void *dc, unsigned x, unsigned y, uint32_t *pixel)
{
	*pixel = system_get_pixel(dc, (int)x, (int)y);
	return *pixel != 0xffffffffu;
}

/* Unpack the pixel into blue, green and red bytes in frame order.
   GetPixel puts red in the low byte. */
static inline __attribute__((always_inline)) void unpack_pixel(uint32_t pixel, unsigned char colour[3])
{
	colour[0] = (unsigned char)(pixel >> 16);
	colour[1] = (unsigned char)(pixel >> 8);
	colour[2] = (unsigned char)pixel;
}

/* Compare the three visible bytes, ignoring the frame's fourth byte. */
static inline __attribute__((always_inline)) int pixel_differs(uint32_t pixel, const unsigned char *frame)
{
	unsigned char got[3];
	unpack_pixel(pixel, got);
	return got[2] != frame[2] || got[1] != frame[1] || got[0] != frame[0];
}

/* Return true for a pixel in the black bars around the fitted picture. */
static inline __attribute__((always_inline)) int in_black_bar(const struct port_window_picture *fit,
	unsigned x, unsigned y)
{
	return x < fit->x || x >= fit->x + fit->width || y < fit->y || y >= fit->y + fit->height;
}

static int client_is(int width, int height)
{
	struct test_rect rect = {0, 0, 0, 0};
	return system_client(test_window, &rect) && rect.right - rect.left == width && rect.bottom - rect.top == height;
}

static int test_wide;      /* frames are shown a third wider (mode_wide) */
static int test_stretched; /* and over the whole window (mode_stretch) */

enum fit_result { FIT_UNREADABLE, FIT_MISMATCH, FIT_MATCH };

/* Check the reported size and picture against the largest centered frame
   that fits the window. In wide mode the picture is a third wider for
   the same height, and a stretched one fills the window. Keep both readings
   for the mismatch diagnostic. */
static enum fit_result check_fit(unsigned width, unsigned height, struct port_window_picture *fit,
	struct port_window_status *status)
{
	struct test_rect rect = {0, 0, 0, 0};
	unsigned area_width, area_height;
	port_window_read_status(status);
	if (!system_client(test_window, &rect))
		return FIT_UNREADABLE;
	fit->area_width = area_width = (unsigned)(rect.right - rect.left);
	fit->area_height = area_height = (unsigned)(rect.bottom - rect.top);
	const unsigned long long across = test_wide ? 4 * width : width, down = test_wide ? 3 * height : height;
	if (test_stretched)
	{
		fit->width = area_width;
		fit->height = area_height;
	}
	else if (area_width * down <= area_height * across)
	{
		fit->width = area_width;
		fit->height = (unsigned)((area_width * down * 2 + across) / (2 * across));
	}
	else
	{
		fit->height = area_height;
		fit->width = (unsigned)((area_height * across * 2 + down) / (2 * down));
	}
	fit->x = (area_width - fit->width) / 2;
	fit->y = (area_height - fit->height) / 2;
	if (status->width != area_width || status->height != area_height || status->picture_x != fit->x ||
		status->picture_y != fit->y || status->picture_width != fit->width || status->picture_height != fit->height)
		return FIT_MISMATCH;
	return FIT_MATCH;
}

#include "window_test_filter.h"

/* Return 1 if the pixel at this position in the fitted picture is not the frame's nearest one there, else 0. */
static inline __attribute__((always_inline)) int fitted_pixel_differs(const struct filter_frame *frame,
	unsigned x, unsigned y, uint32_t pixel, double *unused)
{
	const unsigned char *source = frame->pixels + (y * frame->height / frame->down) * frame->pitch +
		(x * frame->width / frame->across) * 4;
	return pixel_differs(pixel, source);
}

/* Return 1 if any channel of the pixel at this position misses the blend by more than half a rounding step, else 0. *MOST is
   the largest miss of all pixels so far, which this one may raise. */
static inline __attribute__((always_inline)) int filtered_pixel_differs(const struct filter_frame *frame,
	unsigned x, unsigned y, uint32_t pixel, double *most)
{
	unsigned char got[3];
	int c, out = 0;
	unpack_pixel(pixel, got);
	for (c = 0; c < 3; c++)
	{
		double want = filtered_byte(frame, x, y, c);
		double off = got[c] > want ? got[c] - want : want - got[c];
		if (off > *most)
			*most = off;
		if (off > 0.5 + 1e-6)
			out = 1;
	}
	return out;
}

/* Count nonblack bar pixels and picture mismatches, or return -1 on a failed read.
   Release the drawing context even if a pixel cannot be read. */
static inline __attribute__((always_inline)) long scan_picture(void *dc, const struct port_window_picture *fit,
	const struct filter_frame *frame, int (*differs)(const struct filter_frame *, unsigned, unsigned, uint32_t, double *),
	double *most)
{
	unsigned x, y;
	long wrong = 0;
	for (y = 0; y < fit->area_height && wrong >= 0; y++)
		for (x = 0; x < fit->area_width; x++)
		{
			uint32_t pixel;
			if (!read_window_pixel(dc, x, y, &pixel))
			{
				wrong = -1;
				break;
			}
			if (in_black_bar(fit, x, y))
				wrong += (pixel & 0xffffff) != 0;
			else
				wrong += differs(frame, x - fit->x, y - fit->y, pixel, most);
		}
	system_release_dc(test_window, dc);
	return wrong;
}

/* Count the window's pixels that differ from the test frame drawn at the place FIT, or from the black bars around it.
   Return -1 when the window cannot be read. */
static long scan_fitted_frame(unsigned width, unsigned height, unsigned pitch, const struct port_window_picture *fit)
{
	const struct filter_frame frame = {.pixels = test_frame, .width = width, .height = height, .pitch = pitch,
		.across = fit->width, .down = fit->height};
	void *dc = system_get_dc(test_window);
	return dc ? scan_picture(dc, fit, &frame, fitted_pixel_differs, NULL) : -1;
}

/* Count pixels that differ from the frame scaled equally in both directions.
   Return -1 when the window cannot be read. */
static long compare_window(unsigned width, unsigned height, unsigned pitch, unsigned scale)
{
	const unsigned across = width * scale, down = height * scale;
	const struct port_window_picture whole = {.area_width = across, .area_height = down, .width = across, .height = down};
	return scan_fitted_frame(width, height, pitch, &whole);
}

/* Count pixels that differ from the fitted frame or its black bars.
   The tests use whole scale factors so the expected colours are exact.
   A mismatch in the reported window size or picture rectangle counts
   as every pixel wrong. Return -1 if the window cannot be read. */
static long compare_fitted(unsigned width, unsigned height, unsigned pitch)
{
	struct port_window_status status;
	struct port_window_picture fit;
	enum fit_result result;
	long wrong;
	result = check_fit(width, height, &fit, &status);
	if (result == FIT_UNREADABLE)
		return -1;
	if (result == FIT_MISMATCH)
	{
		char text[240];
		snprintf(text, sizeof(text), "the picture: the window's inside %u x %u, the status's %u x %u with the picture "
			"%u x %u at %u, %u; the rule's %u x %u at %u, %u", fit.area_width, fit.area_height, status.width, status.height,
			status.picture_width, status.picture_height, status.picture_x, status.picture_y, fit.width, fit.height,
			fit.x, fit.y);
		test_line("NOTE", "picture", text);
		return (long)fit.area_width * fit.area_height;
	}
	wrong = scan_fitted_frame(width, height, pitch, &fit);
	if (wrong > 0)
	{
		char text[160];
		snprintf(text, sizeof(text), "the picture: %ld of the %u x %u inside's pixels differ from the rule's", wrong,
			fit.area_width, fit.area_height);
		test_line("NOTE", "picture", text);
	}
	return wrong;
}

/* Log the window's inside size, outer rectangle and minimized state
   along with the desktop size. AREA is the part of the test that the
   NOTE line names (test_line), WHEN the moment it describes.
   The frames and display-none modes call this after a failed window
   check so the log shows what size a busy Wine actually gave the window.
   See docs/desktops.md, "Full screen and the display's size". */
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

/* Build a tightly packed frame and return whether it was shown. */
static int present_sized(unsigned width, unsigned height, unsigned seed)
{
	make_frame(width, height, width * 4, seed);
	return show_frame(width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

static int present_test_frame(void)
{
	return present_sized(320, 240, 9);
}

#define TEST_KEEP_DISPLAY_ON 0x80000002u /* continuous, display required */
#define MESSAGE_EXECUTION_STATE 0x7ffc

/* Asking again returns the calling thread's previous execution state.
   Send the question to the window so the thread that opened it answers,
   including in the +own modes. */
static intptr_t (TEST_SYSTEM_CALL *frames_default)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static intptr_t TEST_SYSTEM_CALL frames_answer(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	if (message == MESSAGE_EXECUTION_STATE)
		return system_execution_state(TEST_KEEP_DISPLAY_ON);
	return frames_default(window, message, wparam, lparam);
}

static void mode_frames(void)
{
	struct port_window_status status;
	unsigned pitch = 320 * 4 + 64;
	char text[300];
	int shown, i, opened, fits, resized, aware_before = system_density_aware();
	uintptr_t kept_state;
	*(void **)&frames_default = dlsym(dlopen("user32.dll", RTLD_NOW), "DefWindowProcA");
	if (!frames_default || !port_window_system_stand_in("DefWindowProcA", (void *)frames_answer))
	{
		test_check("frames", "the test can ask the window for its execution state", 0);
		return;
	}
	test_check("port_window_wanted", "HALO2_PORT_WINDOW=1 asks for a window", port_window_wanted() == 1);
	make_frame(320, 240, pitch, 0);
	shown = show_frame(320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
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

	test_check("port_window_present", "the process is marked aware of the display's density when the window opens "
		"(not before)", aware_before == 0 && system_density_aware() != 0);
	if (!port_system.send(test_window, MESSAGE_EXECUTION_STATE, 0, 0, 0, 60000, &kept_state))
		test_check("frames", "the window's thread answered the request for its execution state", 0);
	else
	{
		snprintf(text, sizeof(text), "the execution state the window left: 0x%08x", (unsigned)kept_state);
		test_line("NOTE", "frames", text);
		test_check("port_window_present", "the display is kept on while the window is open (the execution state: "
			"continuous, display required)", kept_state == TEST_KEEP_DISPLAY_ON);
	}
	test_check("port_window_present", "the window holds the frame, each pixel 2 x 2 (the rows' room and the fourth "
		"byte left out)", compare_window(320, 240, pitch, 2) == 0);
	make_frame(320, 240, 320 * 4, 77);
	shown = show_frame(320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_XRGB8888);
	test_check("port_window_present", "a frame of the other linear format (0x1e), rows end to end, replaces it",
		shown == 1 && compare_window(320, 240, 320 * 4, 2) == 0);
	shown = present_sized(160, 120, 31);
	port_window_read_status(&status);
	resized = shown == 1 && status.width == 320 && status.height == 240 && client_is(320, 240) &&
		compare_window(160, 120, 160 * 4, 2) == 0;
	test_check("port_window_present", "a frame of another size resizes the window (160 x 120 -> 320 x 240)", resized);
	if (!resized)
		note_window_shape("frames", "after the frame of another size");
	test_check("port_window_present", "a format the window does not show is left out (0)",
		show_frame(160, 120, 160 * 4, 0x05) == 0);
	test_check("port_window_present", "a pitch shorter than the row is refused (0)",
		show_frame(160, 120, 100, PORT_WINDOW_FORMAT_LINEAR_ARGB8888) == 0);
	port_window_read_status(&status);
	test_check("port_window_read_status", "three frames shown", status.frames == 3);
	for (i = 0; i < 100; i++)
		show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&status);
	test_check("port_window_present", "100 more frames shown", status.frames == 103);
	snprintf(text, sizeof(text), "the window's own account: opening %lu us, showing %lu us and events %lu us over %lu "
		"frames", status.open_microseconds, status.show_microseconds, status.events_microseconds, status.frames);
	test_line("NOTE", "frames", text);
}

/* Flags for SetWindowPos (system_place), then the style index for
   GetWindowLongA (system_get_long) and the style flags for the title bar,
   resizing and minimizing. The size, pc and held tests use them too. */
#define TEST_KEEP_POSITION 0x0002u
#define TEST_KEEP_ORDER 0x0004u
#define TEST_NO_ACTIVATE 0x0010u
#define TEST_STYLE_INDEX (-16)
#define TEST_STYLE_CAPTION 0x00c00000u
#define TEST_STYLE_SIZING 0x00040000u
#define TEST_STYLE_MINIMISES 0x00020000u

/* ---- the picture's filter (docs/picture.md, "Sharp or smooth pixels"),
   compared with the rule in window_test_filter.h ---- */

/* Read the filter setting, defaulting to nearest for any other word. */
static int filter_asked(void)
{
	const char *how = getenv("HALO2_PORT_WINDOW_FILTER");
	if (how && strcmp(how, "linear") == 0)
		return PORT_WINDOW_LINEAR;
	return how && strcmp(how, "sharp") == 0 ? PORT_WINDOW_SHARP : PORT_WINDOW_NEAREST;
}

/* Counts window pixels that differ from the filtered frame or its black bars, allowing half a step for rounding.
   Stores the largest picture channel difference in *most. A wrong size or position counts as every pixel wrong.
   Returns -1 if the window cannot be read. */
static long compare_filtered(unsigned width, unsigned height, unsigned pitch, double *most)
{
	struct port_window_status status;
	struct port_window_picture fit;
	enum fit_result result;
	int filter = filter_asked();
	void *dc;
	long wrong;
	*most = 0;
	result = check_fit(width, height, &fit, &status);
	if (result == FIT_UNREADABLE)
		return -1;
	if (result == FIT_MISMATCH)
		return (long)fit.area_width * fit.area_height;
	struct filter_frame frame = {.pixels = test_frame, .width = width, .height = height, .pitch = pitch};
	prepare_filter_frame(&frame, fit.width, fit.height, filter, 1);
	dc = system_get_dc(test_window);
	if (!dc)
		return -1;
	wrong = scan_picture(dc, &fit, &frame, filtered_pixel_differs, most);
	if (wrong)
	{
		char text[200];
		snprintf(text, sizeof(text), "the picture: %ld of the %u x %u inside's pixels out of the rule's blend (the "
			"largest difference %.2f)", wrong, fit.area_width, fit.area_height, *most);
		test_line("NOTE", "filter", text);
	}
	return wrong;
}

/* Resize the inside of the window to width by height without moving it.
   Allow for the window frame that the given style adds. */
static void resize_inside(int width, int height, uint32_t style)
{
	struct test_rect outer = {0, 0, width, height};
	system_adjust(&outer, style, 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
		TEST_KEEP_POSITION | TEST_KEEP_ORDER);
}

/* Simulate the player dragging the edges of the current window. */
static void drag_inside(int width, int height)
{
	resize_inside(width, height, (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX));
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
	make_noise_frame(test_frame, 160, 120, 160 * 4, 1);
	show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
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
		drag_inside(sizes[k].width, sizes[k].height);
		make_noise_frame(test_frame, 160, 120, 160 * 4, 2 + k);
		show_frame(160, 120, 160 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
		test_check("filter", sizes[k].what, client_is(sizes[k].width, sizes[k].height) &&
			compare_filtered(160, 120, 160 * 4, &most) == 0);
		if (most > largest)
			largest = most;
	}
	snprintf(text, sizeof(text), "the largest difference from the rule's blend: %.2f", largest);
	test_line("NOTE", "filter", text);
}
