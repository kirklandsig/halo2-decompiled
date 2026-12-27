/* port/window/window_test_windows_size.h tests the size and position of
   the Windows window for window_test_windows.c.
   Start with mode_resize for the player's resizing and full-screen keys.
   mode_wide and mode_scale_auto test the wide picture and the opening scale.
   mode_fullscreen_display tests how the window follows the display.
   The stand-ins below it let mode_display_fail, mode_display_none and
   mode_cut simulate failed readings and a window shrunk to nothing.
   mode_no_display tests a run with no display at all. */

/* Returns true if the window and display rectangles can both be read
   now and match in size and position. */
static int over_display(void)
{
	struct test_rect display, at;
	return display_rect(&display) && system_window_rect(test_window, &at) && same_rect(&display, &at);
}

/* Presents frames until the window matches the display or the wait times out.
   Under Wine the display can briefly report another program's size.
   Returns the sum of the waits in milliseconds, or -1 on timeout. */
static int present_until_over(unsigned width, unsigned height, unsigned seed, unsigned most)
{
	unsigned waited = 0;
	present_sized(width, height, seed);
	while (!over_display())
	{
		if (waited >= most)
			return -1;
		test_sleep(40);
		waited += 40;
		present_sized(width, height, seed);
	}
	return (int)waited;
}

/* After the frame that leaves full screen, presents frames until the window regains its old rectangle or time runs out.
   If Wine cuts the window short while another program starts, window_system_place.c retries the resize on a later frame.
   Logs the result if the window needed time to return. */
static void wait_back(unsigned width, unsigned height, unsigned seed, const struct test_rect *before,
	unsigned most, const char *what)
{
	struct port_window_status status;
	struct test_rect at;
	unsigned waited = 0;
	char text[240];
	for (;;)
	{
		port_window_read_status(&status);
		system_window_rect(test_window, &at);
		if ((status.fullscreen == 0 && same_rect(&at, before)) || waited >= most)
			break;
		test_sleep(40);
		waited += 40;
		present_sized(width, height, seed);
	}
	if (!waited)
		return;
	snprintf(text, sizeof(text), "%s: full screen off, the window %s after %u ms of frames", what,
		status.fullscreen == 0 && same_rect(&at, before) ? "back as before" : "still not back", waited);
	test_line("NOTE", "display", text);
}

/* the player's resizing, full screen by F11 and Alt+Enter, and Alt alone */
/* the display's size, and a frame that fits it 4 times enlarged, with bars above and below: at a whole factor the system's
   stretch is exact */
struct full_frame
{
	int across, down;
	unsigned width, height;
};
static struct full_frame full_frame(void)
{
	struct test_rect display;
	struct full_frame full;
	display_rect(&display);
	full.across = display.right - display.left;
	full.down = display.bottom - display.top;
	full.width = (unsigned)full.across / 4;
	full.height = (unsigned)full.down / 6;
	return full;
}

/* the player drags the window's edges, by the system's own size call, until its inside has this size */
static void drag_inside(int width, int height)
{
	struct test_rect outer = {0, 0, width, height};
	system_adjust(&outer, (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX), 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
}

/* the window, which follows the frames while the player has given it no size: 1, or 0 when there is none */
static int resize_opens(void)
{
	uint32_t style;
	if (!present_sized(160, 120, 1))
	{
		test_check("resize", "the window opens", 0);
		return 0;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("resize", "the system has a window of the backend's class", 0);
		return 0;
	}
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	test_check("resize", "the window has a frame the player can drag to resize it", (style & TEST_STYLE_SIZING) != 0 &&
		(style & TEST_STYLE_CAPTION) == TEST_STYLE_CAPTION);
	present_sized(200, 150, 2);
	test_check("resize", "a frame of another size: the window follows it (200 x 150 at scale 2: 400 x 300)",
		client_is(400, 300) && compare_fitted(200, 150, 200 * 4) == 0);
	return 1;
}

/* the player's drag: the system's own size call. Smaller, no part of the window is uncovered and the system asks for no
   painting, so only the change of size itself can show the frame again at once */
static void resize_by_player(void)
{
	struct port_window_status status;
	unsigned long redraws;
	drag_inside(500, 360);
	present_sized(160, 120, 3);
	port_window_read_status(&status);
	test_check("resize", "the player's size (500 x 360 inside): the picture keeps its shape (480 x 360), centred, "
		"black bars at the sides", client_is(500, 360) && compare_fitted(160, 120, 160 * 4) == 0);
	test_check("resize", "the change of size was seen in the frame's events and the frame shown again at once",
		status.redraws >= 1);
	present_sized(100, 90, 4);
	test_check("resize", "a frame of another size in the player's window: the window keeps its size (100 x 90: "
		"400 x 360 at 50, 0)", client_is(500, 360) && compare_fitted(100, 90, 100 * 4) == 0);
	port_window_read_status(&status);
	redraws = status.redraws;
	drag_inside(450, 270);
	present_sized(100, 90, 4);
	port_window_read_status(&status);
	test_check("resize", "the player makes the window smaller (450 x 270 inside): the frame is shown again at once, "
		"fitted (300 x 270 at 75, 0)", client_is(450, 270) && status.redraws == redraws + 1 &&
		compare_fitted(100, 90, 100 * 4) == 0);
	drag_inside(500, 360);
	present_sized(100, 90, 4);
}

/* Checks that F11 stays out of the game, switches to full screen with
   the picture fitted, then restores the window's frame and size. */
static void resize_f11(void)
{
	struct port_window_status status;
	const struct full_frame full = full_frame();
	uint32_t style;
	char text[200];
	post_key(SCAN_F11, 1, 0);
	read_pad();
	test_check("fullscreen", "F11 is the window's: it does not reach the game", nothing_held());
	post_key(SCAN_F11, 0, 0);
	present_until_over(full.width, full.height, 5, 1000);
	port_window_read_status(&status);
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	snprintf(text, sizeof(text), "full screen: inside %u x %u, picture %u x %u at %u, %u", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	test_line("NOTE", "fullscreen", text);
	test_check("fullscreen", "F11: full screen, the window without its frame over the whole display",
		status.fullscreen == 1 && status.switches == 1 && client_is(full.across, full.down) &&
		(style & TEST_STYLE_CAPTION) == 0);
	test_check("fullscreen", "the picture keeps its shape there, centred, with black bars",
		full.across % 4 == 0 && full.down % 6 == 0 && compare_fitted(full.width, full.height, full.width * 4) == 0);
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(100, 90, 6);
	port_window_read_status(&status);
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	test_check("fullscreen", "F11 again: the window's frame and size back (500 x 360 inside)",
		status.fullscreen == 0 && status.switches == 2 && client_is(500, 360) && (style & TEST_STYLE_SIZING) != 0 &&
		compare_fitted(100, 90, 100 * 4) == 0);
}

/* Alt+Enter, by the system's messages for keys with Alt held */
static void resize_alt_enter(void)
{
	struct port_window_status status;
	const struct full_frame full = full_frame();
	int waited, inside;
	char text[200];
	post_alt_key(SCAN_ALT, 0x12, 1);
	post_alt_key(SCAN_ENTER, 0x0d, 1);
	read_pad();
	test_check("fullscreen", "Alt+Enter: Enter does not reach the game as A", nothing_held());
	post_alt_key(SCAN_ENTER, 0x0d, 0);
	post_alt_key(SCAN_ALT, 0x12, 0);
	waited = present_until_over(full.width, full.height, 7, 1000);
	inside = client_is(full.across, full.down);
	port_window_read_status(&status);
	test_check("fullscreen", "Alt+Enter: full screen", status.fullscreen == 1 && status.switches == 3 && inside);
	if (!(status.fullscreen == 1 && status.switches == 3 && inside))
	{
		snprintf(text, sizeof(text), "Alt+Enter: full screen %d, switches %lu, waited %d ms, inside %u x %u",
			status.fullscreen, status.switches, waited, status.width, status.height);
		test_line("NOTE", "fullscreen", text);
	}
	post_alt_key(SCAN_ALT, 0x12, 1);
	post_alt_key(SCAN_ENTER, 0x0d, 1);
	post_alt_key(SCAN_ENTER, 0x0d, 0);
	post_alt_key(SCAN_ALT, 0x12, 0);
	present_sized(100, 90, 8);
	port_window_read_status(&status);
	test_check("fullscreen", "Alt+Enter again: the window as before", status.fullscreen == 0 && status.switches == 4 &&
		client_is(500, 360));
}

/* Alt pressed and let go alone: the system's default would enter its
   menu's own loop, which holds every message until the menu is left */
static void resize_alt_alone(void)
{
	struct port_window_status status;
	char text[200];
	post_alt_key(SCAN_ALT, 0x12, 1);
	post_alt_key(SCAN_ALT, 0x12, 0);
	read_pad();
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("keyboard", "after Alt alone the next key still reaches the game (no menu loop)",
		sticks_are(0, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	read_pad();
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "frames %lu, shown again at once %lu, full-screen switches %lu", status.frames,
		status.redraws, status.switches);
	test_line("NOTE", "resize", text);
}

static void mode_resize(void)
{
	if (!resize_opens())
		return;
	resize_by_player();
	resize_f11();
	resize_alt_enter();
	resize_alt_alone();
}

/* HALO2_PORT_WIDESCREEN=1: every picture a third wider than its frame. At scale
   3 a frame's pixel is 4 x 3 of the window's, where the system's stretch is exact */
static void mode_wide(void)
{
	struct test_rect outer = {0, 0, 480, 270}, display;
	unsigned full_width, full_height;
	test_wide = 1;
	if (!present_sized(100, 90, 1) || !(test_window = find_test_window()))
	{
		test_check("wide", "the window opens", 0);
		return;
	}
	test_check("wide", "a frame of 100 x 90 at scale 3: 400 x 270",
		client_is(400, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	system_adjust(&outer, (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX), 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
	present_sized(100, 90, 2);
	test_check("wide", "the player's size (480 x 270 inside): the same picture, black bars at the sides",
		client_is(480, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	/* a frame whose picture is as wide as the display */
	display_rect(&display);
	full_width = (unsigned)(display.right - display.left) / 4;
	full_height = (unsigned)(display.bottom - display.top) / 4;
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_until_over(full_width, full_height, 3, 1000);
	test_check("wide", "full screen: the picture as wide as the display, black bars above and below",
		over_display() && compare_fitted(full_width, full_height, full_width * 4) == 0);
}

/* HALO2_PORT_WINDOW_SCALE=auto centres the window at the largest whole
   scale that fits the work area, or the main display if that is unknown.
   The 320 x 248 picture makes the window border matter. At scale 3 the
   picture alone takes 744 of a 768-pixel work area's 768 pixels in height. */
static void mode_scale_auto(void)
{
	struct port_window_status status;
	struct test_rect work, frame, outer;
	unsigned expect = 1, scale;
	int room_width, room_height, side_gap, top_gap;
	char text[240];
	if (!system_parameter(0x30u, 0, &work, 0) || work.right <= work.left || work.bottom <= work.top)
		display_rect(&work); /* no window yet: the desktop window's rectangle, or the metrics */
	frame.left = frame.top = frame.right = frame.bottom = 0;
	system_adjust(&frame, 0x00cf0000u, 0, 0);
	room_width = (work.right - work.left) - (frame.right - frame.left);
	room_height = (work.bottom - work.top) - (frame.bottom - frame.top);
	for (scale = 16; scale > 1; scale--)
		if ((int)(320 * scale) <= room_width && (int)(248 * scale) <= room_height)
		{
			expect = scale;
			break;
		}
	if (!present_sized(320, 248, 1))
	{
		test_check("scale", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("scale", "the system has a window of the backend's class", 0);
		return;
	}
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the work area %d x %d at %d, %d, the window's frame %d x %d: a 320 x 248 frame at "
		"scale %u", work.right - work.left, work.bottom - work.top, work.left, work.top, frame.right - frame.left,
		frame.bottom - frame.top, status.scale);
	test_line("NOTE", "scale", text);
	test_check("scale", "auto: the largest whole scale whose window and its frame fit the work area",
		status.scale == expect && client_is((int)(320 * expect), (int)(248 * expect)) &&
		compare_fitted(320, 248, 320 * 4) == 0);
	outer.left = outer.top = outer.right = outer.bottom = 0;
	system_window_rect(test_window, &outer);
	side_gap = (outer.left - work.left) - (work.right - outer.right);
	top_gap = (outer.top - work.top) - (work.bottom - outer.bottom);
	test_check("scale", "auto: the window lies inside the work area, centred in it",
		outer.left >= work.left && outer.top >= work.top && outer.right <= work.right && outer.bottom <= work.bottom &&
		side_gap >= -1 && side_gap <= 1 && top_gap >= -1 && top_gap <= 1);
}

/* Check three trips into full screen and back. An oversized window
   should fit the display again after TEST_SETTLE_MS of stable readings,
   or immediately on a display settings change. Leave it alone while
   minimised.
   Then hold full screen for TEST_HOLD_MS while wine_test.py starts
   another program on a different desktop. Wine can briefly report that
   desktop's size. Check the window again at the end of the hold and
   after leaving full screen. */
#define TEST_HOLD_MS 6000
#define TEST_SETTLE_MS 250

/* Places the window at the display's corner, 100 pixels wider and
   60 pixels taller. This simulates a switch while Wine reports another
   display's size. The test avoids the 1920 x 826 size seen under Wine
   so a brief return of that reading cannot make the window appear to fit. */
static void place_off_display(const struct test_rect *display)
{
	system_place(test_window, NULL, display->left, display->top, display->right - display->left + 100,
		display->bottom - display->top + 60, 0x0004u | 0x0010u);
}

/* the window against the display as the test read it at the step's start */
static int over_rect(const struct test_rect *display)
{
	struct test_rect at;
	return system_window_rect(test_window, &at) && same_rect(display, &at);
}

/* what the steps of the mode share: the display and the window's place before full screen, the size of the frames, a
   quarter of the display each way, and how often the window was put over its display when that was last asked */
static struct
{
	struct test_rect display, before;
	unsigned width, height;
	unsigned long refits;
} full;

/* six switches: F11 three times on and three times off */
static void full_six_switches(void)
{
	struct port_window_status status;
	struct test_rect at;
	int pair, on_ok = 0, off_ok = 0, waited, most_waited = 0;
	char text[300];
	for (pair = 0; pair < 3; pair++)
	{
		post_key(SCAN_F11, 1, 0);
		post_key(SCAN_F11, 0, 0);
		waited = present_until_over(full.width, full.height, 2, 1000);
		port_window_read_status(&status);
		display_rect(&full.display);
		if (waited >= 0 && status.fullscreen == 1 &&
			client_is(full.display.right - full.display.left, full.display.bottom - full.display.top))
			on_ok++;
		if (waited > most_waited)
			most_waited = waited;
		post_key(SCAN_F11, 1, 0);
		post_key(SCAN_F11, 0, 0);
		present_sized(full.width, full.height, 3);
		wait_back(full.width, full.height, 3, &full.before, 1000, "a switch of six");
		port_window_read_status(&status);
		system_window_rect(test_window, &at);
		if (status.fullscreen == 0 && same_rect(&at, &full.before))
			off_ok++;
	}
	snprintf(text, sizeof(text), "six switches: on %d of 3 over the display's own size, off %d of 3 as before; "
		"the longest wait for the display's size %d ms", on_ok, off_ok, most_waited);
	test_check("display", text, on_ok == 3 && off_ok == 3 && most_waited <= 2 * TEST_SETTLE_MS + 80);
}

/* left off the display: back after the settle time, not at once */
static void full_left_off(void)
{
	struct port_window_status status;
	char text[300];
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	{
		/* the frame right after, and one 100 ms later. They tell only while less than the settle time has
		   passed: after a hold-up by a busy PC the window is put back, and left off once more */
		uint32_t began;
		unsigned first, second;
		int first_ok, second_ok, again;
		for (again = 0; again < 20; again++)
		{
			present_until_over(full.width, full.height, 4, 1000);
			display_rect(&full.display);
			port_window_read_status(&status);
			full.refits = status.refits;
			place_off_display(&full.display);
			began = system_ticks();
			present_sized(full.width, full.height, 5);
			port_window_read_status(&status);
			first_ok = !over_rect(&full.display) && status.refits == full.refits && status.fullscreen == 1;
			first = system_ticks() - began;
			test_sleep(100);
			present_sized(full.width, full.height, 5);
			port_window_read_status(&status);
			second_ok = !over_rect(&full.display) && status.refits == full.refits;
			second = system_ticks() - began;
			if (second + 20 < TEST_SETTLE_MS)
				break;
		}
		test_check("display", "full screen left off the display (100 x 60 larger): not put back at once (the next "
			"frame, and one 100 ms later)", first_ok && second_ok && second + 20 < TEST_SETTLE_MS);
		if (!first_ok || !second_ok || again)
		{
			snprintf(text, sizeof(text), "not at once: the next frame %u ms after (%s), the later one %u ms after (%s), "
				"looked at %d times", first, first_ok ? "still off" : "put back", second, second_ok ? "still off" : "put back",
				again + 1);
			test_line("NOTE", "display", text);
		}
	}
	test_sleep(TEST_SETTLE_MS + 50);
	present_sized(full.width, full.height, 5);
	port_window_read_status(&status);
	{
		int over = over_rect(&full.display);
		long wrong = compare_fitted(full.width, full.height, full.width * 4);
		test_check("display", "once that has held for the settle time: over the display again, counted once, the "
			"frame shown fitted to it", over && status.refits == full.refits + 1 && status.redraws > 0 && wrong == 0);
		if (!over || status.refits != full.refits + 1 || wrong)
		{
			snprintf(text, sizeof(text), "over the display %d, put back %lu times, frames shown again %lu, pixels "
				"apart %ld", over, status.refits - full.refits, status.redraws, wrong);
			test_line("NOTE", "display", text);
		}
	}
}

/* the system tells of a change of the display's settings: over it at once */
static void full_settings_change(void)
{
	struct port_window_status status;
	place_off_display(&full.display);
	system_post(test_window, 0x7e, 32, (intptr_t)((full.display.right - full.display.left) & 0xffff) |
		(intptr_t)((full.display.bottom - full.display.top) & 0xffff) << 16);
	present_sized(full.width, full.height, 6);
	port_window_read_status(&status);
	test_check("display", "a change of the display's settings told by the system: over the display at the next frame",
		over_rect(&full.display) && status.refits == full.refits + 2);
}

/* minimised: left alone, and nothing drawn */
static void full_minimised(void)
{
	struct port_window_status status;
	unsigned long frames, undrawn, presented;
	unsigned elapsed;
	port_window_read_status(&status);
	frames = status.frames;
	undrawn = status.undrawn;
	presented = 0;
	system_show_window(test_window, 6);
	for (elapsed = 0; elapsed < 2 * TEST_SETTLE_MS; elapsed += 40)
	{
		present_sized(full.width, full.height, 7);
		presented++;
		test_sleep(40);
	}
	port_window_read_status(&status);
	test_check("display", "a minimised full-screen window is left minimised (not put back over the display)",
		system_iconic(test_window) && status.refits == full.refits + 2);
	test_check("display", "and draws nothing: each frame counted as not drawn, none as shown",
		status.undrawn - undrawn == presented && status.frames == frames);
	system_show_window(test_window, 9);
	test_check("display", "restored: over the display again", present_until_over(full.width, full.height, 8, 1000) >= 0);
}

/* the hold, while wine_test.py starts another program of Wine's */
static void full_hold(void)
{
	struct port_window_status status;
	struct test_rect at;
	int odd_readings = 0, readings = 0, zero_width = 0, waited;
	unsigned elapsed;
	char text[300];
	port_window_read_status(&status);
	full.refits = status.refits;
	test_line("NOTE", "display", "hold begins");
	for (elapsed = 0; elapsed < TEST_HOLD_MS; elapsed += 40)
	{
		struct test_rect now;
		present_sized(full.width, full.height, 9);
		readings++;
		zero_width += system_metric(0) == 0;
		if (!display_rect(&now) || !same_rect(&now, &full.display))
		{
			if (!odd_readings)
			{
				snprintf(text, sizeof(text), "during the hold the display read %ld x %ld at %ld ms",
					(long)(now.right - now.left), (long)(now.bottom - now.top), (long)elapsed);
				test_line("NOTE", "display", text);
			}
			odd_readings++;
		}
		test_sleep(40);
	}
	waited = present_until_over(full.width, full.height, 9, 1000);
	port_window_read_status(&status);
	display_rect(&at);
	snprintf(text, sizeof(text), "hold of %d ms: %d of %d readings of the display were not %ld x %ld (the screen's "
		"width metric alone read 0 at %d); full screen put over the display again %lu times", TEST_HOLD_MS, odd_readings,
		readings, (long)(full.display.right - full.display.left), (long)(full.display.bottom - full.display.top), zero_width,
		status.refits - full.refits);
	test_line("NOTE", "display", text);
	test_check("display", "after the hold: over the display's own size", waited >= 0 && same_rect(&at, &full.display) &&
		client_is(full.display.right - full.display.left, full.display.bottom - full.display.top));
}

static void mode_fullscreen_display(void)
{
	struct port_window_status status;
	struct test_rect at;
	unsigned w, h;
	char text[300];
	if (!present_sized(160, 120, 1))
	{
		test_check("display", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("display", "the system has a window of the backend's class", 0);
		return;
	}
	/* frames a quarter of the display each way: full screen at a whole
	   factor, where the system's stretch is exact */
	display_rect(&full.display);
	w = (unsigned)(full.display.right - full.display.left) / 4;
	h = (unsigned)(full.display.bottom - full.display.top) / 4;
	if (w > 640 || h > 480 || w * 4 != (unsigned)(full.display.right - full.display.left) ||
		h * 4 != (unsigned)(full.display.bottom - full.display.top))
	{
		test_check("display", "the display is four times a frame the test can make", 0);
		return;
	}
	full.width = w;
	full.height = h;
	present_sized(w, h, 1);
	system_window_rect(test_window, &full.before);
	snprintf(text, sizeof(text), "the display %ld x %ld at %ld, %ld", (long)(full.display.right - full.display.left),
		(long)(full.display.bottom - full.display.top), (long)full.display.left, (long)full.display.top);
	test_line("NOTE", "display", text);

	full_six_switches();
	full_left_off();
	full_settings_change();
	full_minimised();
	full_hold();

	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(full.width, full.height, 10);
	wait_back(full.width, full.height, 10, &full.before, 1000, "after the hold");
	system_window_rect(test_window, &at);
	port_window_read_status(&status);
	test_check("display", "full screen off: the window's frame, size and place as before", status.fullscreen == 0 &&
		same_rect(&at, &full.before));
}

/* another program of Wine's, started by wine_test.py during the hold above:
   the display as it reads here, on another desktop */
static void mode_display(void)
{
	struct test_rect display;
	char text[200];
	int got = display_rect(&display);
	snprintf(text, sizeof(text), "the display read here: %ld x %ld", got ? (long)(display.right - display.left) : 0L,
		got ? (long)(display.bottom - display.top) : 0L);
	test_line("NOTE", "display", text);
	test_check("display", "the second program reads a display", got);
}

/* ---- stand-ins for the five display calls in window_system_calls.c ----

   Each stand-in can call the system or simulate failure. The monitor
   and screen metrics can also supply sizes chosen by the test.

   Full screen tries the window's monitor, the desktop rectangle, the
   screen metrics and the last known size, in that order.
   Auto scale uses the work area or, failing that, the main display.
   In either case it subtracts the window frame. */
enum
{
	READ_SYSTEM = 0, READ_FAIL = 1, READ_GIVE = 2
};

struct test_monitor
{
	uint32_t size;
	struct test_rect whole, work;
	uint32_t flags;
};

static struct
{
	int monitor, monitor_info, desktop, metrics, work;
	struct test_rect monitor_rect, metrics_rect;
	unsigned long asked_monitor, asked_desktop, asked_metrics, asked_work;
} fake;

#define FAKE_MONITOR ((void *)(uintptr_t)0x5a5a0u)

static void *TEST_SYSTEM_CALL fake_monitor_of(void *window, uint32_t flags)
{
	fake.asked_monitor++;
	if (fake.monitor == READ_SYSTEM)
		return system_monitor_of(window, flags);
	return fake.monitor == READ_GIVE ? FAKE_MONITOR : NULL;
}

static int TEST_SYSTEM_CALL fake_monitor_info(void *monitor, void *info)
{
	if (monitor != FAKE_MONITOR)
		return system_monitor_info(monitor, info);
	if (fake.monitor_info == READ_FAIL)
		return 0;
	((struct test_monitor *)info)->whole = fake.monitor_rect;
	((struct test_monitor *)info)->work = fake.monitor_rect;
	((struct test_monitor *)info)->flags = 1;
	return 1;
}

static int TEST_SYSTEM_CALL fake_window_rect(void *window, struct test_rect *rect)
{
	if (window == system_desktop())
	{
		fake.asked_desktop++;
		if (fake.desktop == READ_FAIL)
			return 0;
	}
	return system_window_rect(window, rect);
}

static int TEST_SYSTEM_CALL fake_metric(int index)
{
	if (index == 0 || index == 1)
	{
		fake.asked_metrics++;
		if (fake.metrics == READ_FAIL)
			return 0;
		if (fake.metrics == READ_GIVE)
			return index == 0 ? fake.metrics_rect.right : fake.metrics_rect.bottom;
	}
	return system_metric(index);
}

static int TEST_SYSTEM_CALL fake_parameter(uint32_t what, uint32_t number, void *value, uint32_t update)
{
	if (what == 0x30u)
	{
		fake.asked_work++;
		if (fake.work == READ_FAIL)
			return 0;
	}
	return system_parameter(what, number, value, update);
}

static int give_stand_ins(void)
{
	int given = port_window_system_stand_in("MonitorFromWindow", (void *)fake_monitor_of) +
		port_window_system_stand_in("GetMonitorInfoA", (void *)fake_monitor_info) +
		port_window_system_stand_in("GetWindowRect", (void *)fake_window_rect) +
		port_window_system_stand_in("GetSystemMetrics", (void *)fake_metric) +
		port_window_system_stand_in("SystemParametersInfoA", (void *)fake_parameter);
	int refused = port_window_system_stand_in("CreateWindowExA", (void *)fake_metric) == 0 &&
		port_window_system_stand_in(NULL, (void *)fake_metric) == 0;
	test_check("stand-ins", "the backend takes a stand-in for each of its five display calls, and refuses another "
		"name", given == 5 && refused);
	return given == 5;
}

static void set_rect(struct test_rect *rect, int left, int top, int right, int bottom)
{
	rect->left = left;
	rect->top = top;
	rect->right = right;
	rect->bottom = bottom;
}

/* the expected scale of a 320 x 240 frame with HALO2_PORT_WINDOW_SCALE=
   auto in a free room of the main display's size less the window's frame */
static unsigned expected_scale(int display_width, int display_height)
{
	struct test_rect frame;
	unsigned scale;
	set_rect(&frame, 0, 0, 0, 0);
	system_adjust(&frame, 0x00cf0000u, 0, 0);
	for (scale = 16; scale > 1; scale--)
		if ((int)(320 * scale) <= display_width - (frame.right - frame.left) &&
			(int)(240 * scale) <= display_height - (frame.bottom - frame.top))
			return scale;
	return 1;
}

/* Returns true if the window matches the expected rectangle exactly.
   With NULL, use the desktop window's current rectangle. It can change
   briefly while another program starts in the same Wine prefix.
   See docs/desktops.md. */
static int over_expected(const struct test_rect *expect)
{
	struct test_rect desktop;
	if (expect)
		return over_rect(expect);
	set_rect(&desktop, 0, 0, 0, 0);
	return system_window_rect(system_desktop(), &desktop) && desktop.right > desktop.left &&
		desktop.bottom > desktop.top && over_rect(&desktop);
}

/* F11; frames (every 40 ms) until the window lies over the rectangle, at
   most for the time given: 1 when it does */
static int switch_until_over(const struct test_rect *expect, unsigned most)
{
	unsigned waited = 0;
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(320, 240, 2);
	while (!over_expected(expect))
	{
		if (waited >= most)
			return 0;
		test_sleep(40);
		waited += 40;
		present_sized(320, 240, 2);
	}
	return 1;
}

static void switch_off(void)
{
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(320, 240, 3);
}

static void note_place(const char *what)
{
	struct test_rect at;
	char text[200];
	set_rect(&at, 0, 0, 0, 0);
	system_window_rect(test_window, &at);
	snprintf(text, sizeof(text), "%s: the window at %ld, %ld, %ld x %ld", what, (long)at.left, (long)at.top,
		(long)(at.right - at.left), (long)(at.bottom - at.top));
	test_line("NOTE", "display", text);
}

/* the places the readings give, the desktop window's own rectangle, and the window's as it opened */
static struct test_rect display_metrics, display_named, display_desktop, display_before;

/* the window opened with the work area and the desktop window's rectangle failing: 1, or 0 when there is none */
static int display_opens(void)
{
	struct port_window_status status;
	char text[200];
	if (!give_stand_ins())
		return 0;
	set_rect(&display_metrics, 0, 0, 900, 700);
	set_rect(&display_named, 40, 20, 840, 620);
	fake.metrics_rect = display_metrics;
	fake.monitor_rect = display_named;
	fake.work = fake.desktop = READ_FAIL;
	fake.metrics = READ_GIVE;
	if (!present_sized(320, 240, 1))
	{
		test_check("display", "the window opens", 0);
		return 0;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("display", "the system has a window of the backend's class", 0);
		return 0;
	}
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the opening, the work area and the desktop's rectangle failing: scale %u (%lu "
		"readings of the work area, %lu of the desktop's rectangle, %lu of the metrics)", status.scale,
		fake.asked_work, fake.asked_desktop, fake.asked_metrics);
	test_line("NOTE", "display", text);
	test_check("display", "the work area and the desktop window's rectangle failing at the opening: the free room is "
		"the metrics' 900 x 700 less the window's frame", status.scale == expected_scale(900, 700) &&
		status.scale != expected_scale(1024, 768) && fake.asked_work > 0 && fake.asked_desktop > 0 &&
		fake.asked_metrics > 0);
	fake.work = fake.desktop = READ_SYSTEM;
	system_window_rect(test_window, &display_before);
	set_rect(&display_desktop, 0, 0, 0, 0);
	system_window_rect(system_desktop(), &display_desktop);
	snprintf(text, sizeof(text), "the desktop window's rectangle %ld x %ld at %ld, %ld", (long)(display_desktop.right -
		display_desktop.left), (long)(display_desktop.bottom - display_desktop.top), (long)display_desktop.left, (long)display_desktop.top);
	test_line("NOTE", "display", text);
	return 1;
}

/* Checks that full screen uses the monitor returned for this window
   and that leaving full screen restores the original rectangle. */
static void display_by_name(void)
{
	struct port_window_status status;
	struct test_rect at;
	int ok;
	fake.monitor = READ_GIVE;
	ok = switch_until_over(&display_named, 1000);
	port_window_read_status(&status);
	test_check("display", "a display named for the window: full screen over its place (800 x 600 at 40, 20)",
		ok && status.fullscreen == 1);
	if (!ok)
		note_place("named display");
	switch_off();
	wait_back(320, 240, 3, &display_before, 1000, "a display named");
	system_window_rect(test_window, &at);
	test_check("display", "full screen off: the window back as before", same_rect(&at, &display_before));
}

/* a display named, its place failing: the desktop window's rectangle */
static void display_named_without_place(void)
{
	int ok;
	fake.monitor_info = READ_FAIL;
	ok = switch_until_over(NULL, 1000);
	test_check("display", "the named display's place failing: full screen over the desktop window's rectangle, not "
		"the metrics' 900 x 700", ok && !same_rect(&display_desktop, &display_metrics));
	if (!ok)
		note_place("the place failing");
	switch_off();
}

/* no display named: the desktop window's rectangle */
static void display_not_named(void)
{
	int ok;
	fake.monitor = READ_FAIL;
	fake.monitor_info = READ_SYSTEM;
	ok = switch_until_over(NULL, 1000);
	test_check("display", "no display named for the window: full screen over the desktop window's rectangle, not "
		"the metrics' 900 x 700", ok);
	if (!ok)
		note_place("no display named");
	switch_off();
}

/* and the desktop window's rectangle failing: the metrics */
static void display_without_desktop(void)
{
	int ok;
	fake.desktop = READ_FAIL;
	ok = switch_until_over(&display_metrics, 1000);
	test_check("display", "no display named and the desktop window's rectangle failing: full screen over the "
		"metrics' 900 x 700", ok);
	if (!ok)
		note_place("the desktop failing");
	switch_off();
}

/* every reading failing: the last one that gave a size */
static void display_all_failing(void)
{
	struct port_window_status status;
	unsigned long refits;
	unsigned elapsed;
	int ok;
	fake.metrics = READ_FAIL;
	ok = switch_until_over(&display_metrics, 1000);
	port_window_read_status(&status);
	test_check("display", "every reading failing: full screen all the same, over the last reading that gave a size "
		"(900 x 700)", ok && status.fullscreen == 1);
	refits = status.refits;
	for (elapsed = 0; elapsed < 3 * TEST_SETTLE_MS; elapsed += 40)
	{
		present_sized(320, 240, 4);
		test_sleep(40);
	}
	port_window_read_status(&status);
	test_check("display", "every reading failing for three times the settle time in full screen: the window stays "
		"where it is, not put anywhere else", over_rect(&display_metrics) && status.refits == refits &&
		status.fullscreen == 1);
}

/* the readings back: the display's own size, once it has held (timed
   by the system's clock from just before the first frame that sees it) */
static void display_readings_back(void)
{
	struct port_window_status status;
	struct test_rect at;
	unsigned long refits;
	uint32_t began;
	unsigned elapsed = 0;
	char text[200];
	fake.monitor = fake.desktop = fake.metrics = READ_SYSTEM;
	port_window_read_status(&status);
	refits = status.refits;
	began = system_ticks();
	present_sized(320, 240, 5);
	while (!over_display() && elapsed < 2000)
	{
		test_sleep(40);
		present_sized(320, 240, 5);
		elapsed = system_ticks() - began;
	}
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the readings back: over the display's own size after %u ms", elapsed);
	test_line("NOTE", "display", text);
	test_check("display", "the readings back: full screen put over the display's own size after the settle time, "
		"counted once", over_display() && elapsed + 20 >= TEST_SETTLE_MS && status.refits == refits + 1);
	switch_off();
	wait_back(320, 240, 3, &display_before, 1000, "at the end");
	system_window_rect(test_window, &at);
	port_window_read_status(&status);
	test_check("display", "full screen off at the end: the window back as before", status.fullscreen == 0 &&
		same_rect(&at, &display_before));
}

/* Tests how the window chooses its opening scale and full-screen rectangle as display readings fail.
   The monitor and the metrics give different sizes so the test can tell which one the window used.
   Times the return to the real display size when the system calls work again. */
static void mode_display_fail(void)
{
	if (!display_opens())
		return;
	display_by_name();
	display_named_without_place();
	display_not_named();
	display_without_desktop();
	display_all_failing();
	display_readings_back();
}

/* With no display size at opening, auto scale chooses 1 and the first
   full-screen request fails. Once the metrics give 900 x 700, the next
   request succeeds. */
static void mode_display_none(void)
{
	struct port_window_status status;
	struct test_rect before, at, metrics;
	if (!give_stand_ins())
		return;
	set_rect(&metrics, 0, 0, 900, 700);
	fake.metrics_rect = metrics;
	fake.monitor = fake.work = fake.desktop = fake.metrics = READ_FAIL;
	if (!present_sized(320, 240, 1))
	{
		test_check("display", "the window opens", 0);
		test_window = find_test_window();
		note_window_shape("display", "the first frame not shown");
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("display", "the system has a window of the backend's class", 0);
		return;
	}
	port_window_read_status(&status);
	test_check("display", "no reading of the display at the opening: scale 1, the free room not known",
		status.scale == 1 && client_is(320, 240));
	system_window_rect(test_window, &before);
	post_key(SCAN_F11, 1, 0);
	post_key(SCAN_F11, 0, 0);
	present_sized(320, 240, 2);
	present_sized(320, 240, 2);
	port_window_read_status(&status);
	system_window_rect(test_window, &at);
	test_check("display", "no reading of the display ever: full screen refused, the window stays as it is",
		status.fullscreen == 0 && status.switches == 0 && same_rect(&at, &before));
	fake.metrics = READ_GIVE;
	test_check("display", "the metrics giving 900 x 700: full screen over it", switch_until_over(&metrics, 1000));
	switch_off();
	wait_back(320, 240, 3, &before, 1000, "display-none");
	system_window_rect(test_window, &at);
	test_check("display", "full screen off: the window back as before", same_rect(&at, &before));
	if (!same_rect(&at, &before))
	{
		char text[200];
		snprintf(text, sizeof(text), "before full screen the window was at (%ld, %ld) to (%ld, %ld)",
			(long)before.left, (long)before.top, (long)before.right, (long)before.bottom);
		test_line("NOTE", "display", text);
		note_window_shape("display", "after full screen off");
	}
}

/* Simulates Wine shrinking a window to an empty client area while another program starts.
   Makes the desktop and metrics calls fail so the test can check that the backend waits for a display size
   before restoring the window, including after the player has resized it. */
static void cut_window(void)
{
	fake.desktop = fake.metrics = READ_FAIL;
	system_place(test_window, NULL, 0, 0, 1, 1, 0x0002u | 0x0004u | 0x0010u);
}

static void mode_cut(void)
{
	struct port_window_status status;
	struct test_rect outer;
	unsigned long frames;
	int shown;
	if (!give_stand_ins())
		return;
	if (!present_sized(320, 240, 1))
	{
		test_check("cut", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window)
	{
		test_check("cut", "the system has a window of the backend's class", 0);
		return;
	}
	test_check("cut", "the window opens at the frame's size times 2 (640 x 480 inside)", client_is(640, 480));
	cut_window();
	port_window_read_status(&status);
	frames = status.frames;
	shown = present_sized(320, 240, 2);
	shown += present_sized(320, 240, 2);
	port_window_read_status(&status);
	test_check("cut", "cut while the display reads no size: the window is left as the system cut it (nothing "
		"shown, its size not asked for again)", shown == 0 && status.frames == frames && !client_is(640, 480) &&
		port_window_system_asked_again() == 0);
	fake.desktop = fake.metrics = READ_SYSTEM;
	present_sized(320, 240, 3);
	shown = present_sized(320, 240, 3);
	test_check("cut", "once the display reads a size the window asks for its size again at the frame's events, "
		"once, and the next frame is shown whole", shown == 1 && client_is(640, 480) &&
		port_window_system_asked_again() == 1 && compare_window(320, 240, 320 * 4, 2) == 0);
	/* the player's own size, given while the display reads one */
	outer.left = outer.top = 0;
	outer.right = 500;
	outer.bottom = 360;
	system_adjust(&outer, 0x00cf0000u, 0, 0);
	system_place(test_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top, 0x0002u | 0x0004u);
	present_sized(320, 240, 4);
	shown = present_sized(320, 240, 4);
	test_check("cut", "the player's size (500 x 360 inside) is kept: the window does not ask for its own again",
		shown == 1 && client_is(500, 360) && port_window_system_asked_again() == 1);
	cut_window();
	present_sized(320, 240, 5);
	fake.desktop = fake.metrics = READ_SYSTEM;
	present_sized(320, 240, 5);
	shown = present_sized(320, 240, 5);
	test_check("cut", "a later cut is put back to the player's size, not the window's first",
		shown == 1 && client_is(500, 360) && port_window_system_asked_again() == 2);
}

/* Wine's ordinary desktop here has no display: the system refuses the
   window, the window says so once and the run goes on without it */
static void mode_no_display(void)
{
	struct port_window_status status;
	int first = present_test_frame(), second = present_test_frame();
	port_window_read_status(&status);
	test_check("fallback", "without a display the frame is not shown, and the run goes on", first == 0 &&
		second == 0 && status.state == PORT_WINDOW_FAILED && port_window_wanted() == 0);
	test_check("fallback", "no keyboard gamepad is plugged in", test_pad.claims == 0 && status.port == -1);
	test_sleep(60);
	test_check("fallback", "with no window port_window_answer does nothing (0)", port_window_answer() == 0);
}
