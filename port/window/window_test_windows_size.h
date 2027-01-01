/* port/window/window_test_windows_size.h tests the size and position of
   the Windows window for window_test_windows.c.
   Start with mode_resize for the player's resizing and full-screen keys.
   mode_wide, mode_stretch and mode_scale_auto test the wide picture, the
   stretched picture and the opening scale.
   mode_fullscreen_display tests how the window follows the display.
   Meanwhile wine_test.py runs mode_display as a second program.
   The stand-ins below it let mode_display_fail, mode_display_none and
   mode_cut simulate failed readings and a window shrunk to nothing.
   mode_no_display tests a run with no display at all. */

#define TEST_WORK_AREA 0x30u
#define TEST_WINDOW_STYLE 0x00cf0000u /* resizable window with a title bar */
#define TEST_BITS_PER_PIXEL 32
#define TEST_MINIMIZE 6
#define TEST_RESTORE 9
#define TEST_MAX_SCALE 16
#define TEST_POLL_MS 40

/* Return true if the window rectangle can be read and matches the given display rectangle. */
static int over_rect(const struct test_rect *display)
{
	struct test_rect at;
	return system_window_rect(test_window, &at) && same_rect(display, &at);
}

/* Returns true if the window and display rectangles can both be read
   now and match in size and position. */
static int over_display(const struct test_rect *unused)
{
	struct test_rect display;
	return display_rect(&display) && over_rect(&display);
}

/* Present at least once, then retry at each poll until the rectangle
   matches. Return the sum of the waits in milliseconds, or -1 once they
   reach MOST milliseconds without a match. */
static int present_until_match(unsigned width, unsigned height, unsigned seed, unsigned most,
	int (*matches)(const struct test_rect *), const struct test_rect *expected)
{
	unsigned waited = 0;
	for (;;)
	{
		present_sized(width, height, seed);
		if (matches(expected))
			return (int)waited;
		if (waited >= most)
			return -1;
		test_sleep(TEST_POLL_MS);
		waited += TEST_POLL_MS;
	}
}

/* Present frames until the window covers its display exactly.
   Return the sum of the waits in milliseconds or -1 on timeout.
   Read the display at each poll because Wine can briefly report
   another program's size. */
static int present_until_over(unsigned width, unsigned height, unsigned seed, unsigned most)
{
	return present_until_match(width, height, seed, most, over_display, NULL);
}

/* After the frame that leaves full screen, presents frames until the window regains its old rectangle or time runs out.
   If Wine cuts the window short while another program starts, window_system_place.c retries the resize
   at a later event check or on the window thread's timer.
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
		test_sleep(TEST_POLL_MS);
		waited += TEST_POLL_MS;
		present_sized(width, height, seed);
	}
	if (!waited)
		return;
	snprintf(text, sizeof(text), "%s: full screen off, the window %s after %u ms of frames", what,
		status.fullscreen == 0 && same_rect(&at, before) ? "back as before" : "still not back", waited);
	if (status.fullscreen || !same_rect(&at, before))
		test_check("display", text, 0);
	else
		test_line("NOTE", "display", text);
}

/* The display's size (across, down) and the size of a frame that fills its width when enlarged 4 times. The frame has
   only a sixth of the display's height, which leaves bars above and below. At a whole factor the system's stretch is
   exact. */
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

enum opening_result { FRAME_NOT_SHOWN, WINDOW_NOT_FOUND, WINDOW_FOUND };

/* Present the first frame and return how far the opening got: whether the
   frame was shown, and whether the system then has the window. */
static enum opening_result show_and_find_window(unsigned width, unsigned height)
{
	if (!present_sized(width, height, 1))
		return FRAME_NOT_SHOWN;
	test_window = find_test_window();
	return test_window ? WINDOW_FOUND : WINDOW_NOT_FOUND;
}

/* Report the step that failed and return true only if the window was found. */
static int check_opening(const char *part, enum opening_result result)
{
	if (result == FRAME_NOT_SHOWN)
		test_check(part, "the window opens", 0);
	else if (result == WINDOW_NOT_FOUND)
		test_check(part, "the system has a window of the backend's class", 0);
	return result == WINDOW_FOUND;
}

/* Open the window and return true if the first frame appears and the
   test finds the window. Report which step fails otherwise. */
static int open_sized_window(const char *part, unsigned width, unsigned height)
{
	return check_opening(part, show_and_find_window(width, height));
}

/* Opens the window and checks that it follows the frame size until the player resizes it.
   Returns 1 if the first frame appears and the test finds the window, or 0 otherwise.
   The style and resize checks report their results separately. */
static int resize_opens(void)
{
	uint32_t style;
	if (!open_sized_window("resize", 160, 120))
		return 0;
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	test_check("resize", "the window has a frame the player can drag to resize it", (style & TEST_STYLE_SIZING) != 0 &&
		(style & TEST_STYLE_CAPTION) == TEST_STYLE_CAPTION);
	present_sized(200, 150, 2);
	test_check("resize", "a frame of another size: the window follows it (200 x 150 at scale 2: 400 x 300)",
		client_is(400, 300) && compare_fitted(200, 150, 200 * 4) == 0);
	return 1;
}

/* Check that the window keeps the size the player gives it, with the picture fitted in it and shown again at once.
   The system's own size call stands for the player's drag. Shrinking the window need not uncover any of it.
   The size change must trigger a redraw even without a paint request. */
static void resize_by_player(void)
{
	struct port_window_status status;
	unsigned long redraws;
	drag_inside(500, 360);
	present_sized(160, 120, 3);
	port_window_read_status(&status);
	test_check("resize", "the player's size (500 x 360 inside): the picture keeps its shape (480 x 360), centered, "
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
	test_check("fullscreen", "in full screen it is still a window that a desktop can minimize", (style & TEST_STYLE_MINIMIZES) != 0);
	test_check("fullscreen", "the picture keeps its shape there, centered, with black bars",
		full.across % 4 == 0 && full.down % 6 == 0 && compare_fitted(full.width, full.height, full.width * 4) == 0);
	post_key_tap(SCAN_F11);
	present_sized(100, 90, 6);
	port_window_read_status(&status);
	style = (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX);
	test_check("fullscreen", "F11 again: the window's frame and size back (500 x 360 inside)",
		status.fullscreen == 0 && status.switches == 2 && client_is(500, 360) && (style & TEST_STYLE_SIZING) != 0 &&
		compare_fitted(100, 90, 100 * 4) == 0);
}

/* Check that Alt+Enter switches to full screen without sending Enter
   to the game as A. A second press restores the window's size.
   Send the system's key messages for keys pressed with Alt held. */
static void resize_alt_enter(void)
{
	struct port_window_status status;
	const struct full_frame full = full_frame();
	int waited, inside, entered_fullscreen;
	char text[200];
	post_alt_key(SCAN_ALT, TEST_VIRTUAL_ALT, 1);
	post_alt_key(SCAN_ENTER, TEST_VIRTUAL_ENTER, 1);
	read_pad();
	test_check("fullscreen", "Alt+Enter: Enter does not reach the game as A", nothing_held());
	post_alt_key(SCAN_ENTER, TEST_VIRTUAL_ENTER, 0);
	post_alt_key(SCAN_ALT, TEST_VIRTUAL_ALT, 0);
	waited = present_until_over(full.width, full.height, 7, 1000);
	inside = client_is(full.across, full.down);
	port_window_read_status(&status);
	entered_fullscreen = status.fullscreen == 1 && status.switches == 3 && inside;
	test_check("fullscreen", "Alt+Enter: full screen", entered_fullscreen);
	if (!entered_fullscreen)
	{
		snprintf(text, sizeof(text), "Alt+Enter: full screen %d, switches %lu, waited %d ms, inside %u x %u",
			status.fullscreen, status.switches, waited, status.width, status.height);
		test_line("NOTE", "fullscreen", text);
	}
	post_alt_key(SCAN_ALT, TEST_VIRTUAL_ALT, 1);
	post_alt_key(SCAN_ENTER, TEST_VIRTUAL_ENTER, 1);
	post_alt_key(SCAN_ENTER, TEST_VIRTUAL_ENTER, 0);
	post_alt_key(SCAN_ALT, TEST_VIRTUAL_ALT, 0);
	present_sized(100, 90, 8);
	port_window_read_status(&status);
	test_check("fullscreen", "Alt+Enter again: the window as before", status.fullscreen == 0 && status.switches == 4 &&
		client_is(500, 360));
}

/* Check that the next key reaches the game after the player presses
   and releases Alt alone. By default the system enters a menu loop
   that can consume the next key and block the window's normal
   message pump until the player leaves the menu. */
static void resize_alt_alone(void)
{
	struct port_window_status status;
	char text[200];
	post_alt_key(SCAN_ALT, TEST_VIRTUAL_ALT, 1);
	post_alt_key(SCAN_ALT, TEST_VIRTUAL_ALT, 0);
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

/* Test the player's resizing, full screen by F11 and Alt+Enter, and Alt alone. */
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
	struct test_rect display;
	unsigned full_width, full_height;
	test_wide = 1;
	if (!open_sized_window("wide", 100, 90))
		return;
	test_check("wide", "a frame of 100 x 90 at scale 3: 400 x 270",
		client_is(400, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	drag_inside(480, 270);
	present_sized(100, 90, 2);
	test_check("wide", "the player's size (480 x 270 inside): the same picture, black bars at the sides",
		client_is(480, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	/* a frame whose picture is as wide as the display */
	display_rect(&display);
	full_width = (unsigned)(display.right - display.left) / 4;
	full_height = (unsigned)(display.bottom - display.top) / 4;
	post_key_tap(SCAN_F11);
	present_until_over(full_width, full_height, 3, 1000);
	test_check("wide", "full screen: the picture as wide as the display, black bars above and below",
		over_display(NULL) && compare_fitted(full_width, full_height, full_width * 4) == 0);
}

/* HALO2_PORT_WINDOW_FIT=stretch: the window opens at the frame's shape, and at each size that the player
   gives it the picture fills it. Each size is a whole multiple of the frame's width and another of its height, such as
   5 times across and 3 times down: at those the system's stretch is exact, so every pixel can be compared */
static void mode_stretch(void)
{
	test_stretched = 1;
	if (!open_sized_window("stretch", 100, 90))
		return;
	test_check("stretch", "a frame of 100 x 90 at scale 3: 300 x 270",
		client_is(300, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	drag_inside(500, 270);
	present_sized(100, 90, 2);
	test_check("stretch", "a wider window (500 x 270 inside): the picture over all of it, no bars",
		client_is(500, 270) && compare_fitted(100, 90, 100 * 4) == 0);
	drag_inside(300, 450);
	present_sized(100, 90, 3);
	test_check("stretch", "a taller one (300 x 450 inside): the same",
		client_is(300, 450) && compare_fitted(100, 90, 100 * 4) == 0);
}

/* Find the largest whole scale up to TEST_MAX_SCALE that fits with the window frame.
   Return 1 even if that is too large.
   *FRAME gets the edges of the window's own frame around an empty inside,
   for the opening diagnostic. It is not a frame of the game's. */
static unsigned expected_scale(int room_width, int room_height, unsigned width, unsigned height,
	struct test_rect *frame)
{
	unsigned scale;
	frame->left = frame->top = frame->right = frame->bottom = 0;
	system_adjust(frame, TEST_WINDOW_STYLE, 0, 0);
	room_width -= frame->right - frame->left;
	room_height -= frame->bottom - frame->top;
	for (scale = TEST_MAX_SCALE; scale > 1; scale--)
		if ((int)(width * scale) <= room_width && (int)(height * scale) <= room_height)
			return scale;
	return 1;
}

/* Check that HALO2_PORT_WINDOW_SCALE=auto centers the window at the
   largest whole scale that fits the work area. Use the main display
   if the work area is unknown.
   The 320 x 248 picture takes 744 rows at scale 3. For example, if
   768 rows are available, the window frame must fit in the remaining
   24 rows for that scale to work. */
static void mode_scale_auto(void)
{
	struct port_window_status status;
	struct test_rect work, frame, outer;
	unsigned expect;
	int side_gap, top_gap;
	char text[240];
	if (!system_parameter(TEST_WORK_AREA, 0, &work, 0) || work.right <= work.left || work.bottom <= work.top)
		display_rect(&work); /* no window yet: the desktop window's rectangle, or the metrics */
	expect = expected_scale(work.right - work.left, work.bottom - work.top, 320, 248, &frame);
	if (!open_sized_window("scale", 320, 248))
		return;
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
	test_check("scale", "auto: the window lies inside the work area, centered in it",
		outer.left >= work.left && outer.top >= work.top && outer.right <= work.right && outer.bottom <= work.bottom &&
		side_gap >= -1 && side_gap <= 1 && top_gap >= -1 && top_gap <= 1);
}

/* ---- full screen over its display (mode_fullscreen_display) ----

   Check three trips into full screen and back. An oversized window
   should fit the display again after TEST_SETTLE_MS of stable readings,
   or at the next check after a display change message. Leave it alone
   while minimized.
   Then hold full screen for TEST_HOLD_MS while wine_test.py starts
   another program on a different desktop. Wine can briefly report that
   desktop's size. Check the window again at the end of the hold and
   after leaving full screen. */
#define TEST_HOLD_MS 6000
#define TEST_SETTLE_MS 250 /* PORT_SYSTEM_SETTLE_MS in window_system_place.c */
#define TEST_EXTRA_WAIT_MS 80 /* allowed on top of two settle times at a switch */
#define TEST_TIMING_TOLERANCE_MS 20

/* Places the window at the display's corner, 100 pixels wider and
   60 pixels taller. This simulates a switch while Wine reports another
   display's size. The test avoids the 1920 x 826 size seen under Wine
   so a brief return of that reading cannot make the window appear to fit. */
static void place_off_display(const struct test_rect *display)
{
	system_place(test_window, NULL, display->left, display->top, display->right - display->left + 100,
		display->bottom - display->top + 60, TEST_KEEP_ORDER | TEST_NO_ACTIVATE);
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
		post_key_tap(SCAN_F11);
		waited = present_until_over(full.width, full.height, 2, 1000);
		port_window_read_status(&status);
		display_rect(&full.display);
		if (waited >= 0 && status.fullscreen == 1 &&
			client_is(full.display.right - full.display.left, full.display.bottom - full.display.top))
			on_ok++;
		if (waited > most_waited)
			most_waited = waited;
		post_key_tap(SCAN_F11);
		present_sized(full.width, full.height, 3);
		wait_back(full.width, full.height, 3, &full.before, 1000, "a switch of six");
		port_window_read_status(&status);
		system_window_rect(test_window, &at);
		if (status.fullscreen == 0 && same_rect(&at, &full.before))
			off_ok++;
	}
	snprintf(text, sizeof(text), "six switches: on %d of 3 over the display's own size, off %d of 3 as before; "
		"the longest wait for the display's size %d ms", on_ok, off_ok, most_waited);
	test_check("display", text, on_ok == 3 && off_ok == 3 && most_waited <= 2 * TEST_SETTLE_MS + TEST_EXTRA_WAIT_MS);
}

/* Enlarge the full-screen window beyond its display. Check that it stays too large for two early frames,
   then fits again with one refit. full.refits keeps the count from before that. */
static void full_left_off(void)
{
	struct port_window_status status;
	char text[300];
	post_key_tap(SCAN_F11);
	{
		/* the frame right after, and one 100 ms later. They tell only while less than the settle time has
		   passed: after a hold-up by a busy PC the window is put back, and left off once more */
		uint32_t began;
		unsigned first, second;
		int first_ok, second_ok, attempts = 0;
		do
		{
			attempts++;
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
		} while (second + TEST_TIMING_TOLERANCE_MS >= TEST_SETTLE_MS && attempts < 20);
		test_check("display", "full screen left off the display (100 x 60 larger): not put back at once (the next "
			"frame, and one 100 ms later)", first_ok && second_ok && second + TEST_TIMING_TOLERANCE_MS < TEST_SETTLE_MS);
		if (!first_ok || !second_ok || attempts > 1)
		{
			snprintf(text, sizeof(text), "not at once: the next frame %u ms after (%s), the later one %u ms after (%s), "
				"looked at %d times", first, first_ok ? "still off" : "put back", second, second_ok ? "still off" : "put back",
				attempts);
			test_line("NOTE", "display", text);
		}
	}
	present_until_over(full.width, full.height, 5, 10000);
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

/* Check that a message about changed display settings puts the window over its display at the next frame.
   full.refits is still the count from full_left_off, where the window was put back once. This is the second time. */
static void full_settings_change(void)
{
	struct port_window_status status;
	place_off_display(&full.display);
	system_post(test_window, PORT_SYSTEM_DISPLAY_CHANGE, TEST_BITS_PER_PIXEL,
		(intptr_t)((full.display.right - full.display.left) & 0xffff) |
		(intptr_t)((full.display.bottom - full.display.top) & 0xffff) << 16);
	present_sized(full.width, full.height, 6);
	port_window_read_status(&status);
	test_check("display", "a change of the display's settings told by the system: over the display at the next frame",
		over_rect(&full.display) && status.refits == full.refits + 2);
}

/* Check that a minimized full-screen window is left alone and draws nothing, and covers its display again once
   restored. While it is minimized, the count stays at the two times since full_left_off. */
static void full_minimized(void)
{
	struct port_window_status status;
	unsigned long frames, undrawn, presented;
	unsigned elapsed;
	port_window_read_status(&status);
	frames = status.frames;
	undrawn = status.undrawn;
	presented = 0;
	system_show_window(test_window, TEST_MINIMIZE);
	for (elapsed = 0; elapsed < 2 * TEST_SETTLE_MS; elapsed += TEST_POLL_MS)
	{
		present_sized(full.width, full.height, 7);
		presented++;
		test_sleep(TEST_POLL_MS);
	}
	port_window_read_status(&status);
	test_check("display", "a minimized full-screen window is left minimized (not put back over the display)",
		system_iconic(test_window) && status.refits == full.refits + 2);
	test_check("display", "and draws nothing: each frame counted as not drawn, none as shown",
		status.undrawn - undrawn == presented && status.frames == frames);
	system_show_window(test_window, TEST_RESTORE);
	test_check("display", "restored: over the display again", present_until_over(full.width, full.height, 8, 1000) >= 0);
}

/* Hold full screen for TEST_HOLD_MS while wine_test.py starts another program of Wine's, then check that the window
   covers its display. wine_test.py waits for the words "hold begins" (beside_another), so they must stay as they are. */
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
	for (elapsed = 0; elapsed < TEST_HOLD_MS; elapsed += TEST_POLL_MS)
	{
		struct test_rect now;
		present_sized(full.width, full.height, 9);
		readings++;
		zero_width += system_metric(PORT_SYSTEM_DISPLAY_WIDTH) == 0;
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
		test_sleep(TEST_POLL_MS);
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
	if (!open_sized_window("display", 160, 120))
		return;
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
	full_minimized();
	full_hold();

	post_key_tap(SCAN_F11);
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
	int monitor, desktop, metrics, work;
	_Bool monitor_info_fails;
	struct test_rect monitor_rect, metrics_rect;
	unsigned long asked_desktop, asked_metrics, asked_work;
} fake;

#define FAKE_MONITOR ((void *)(uintptr_t)0x5a5a0u)

static void *TEST_SYSTEM_CALL fake_monitor_of(void *window, uint32_t flags)
{
	if (fake.monitor == READ_SYSTEM)
		return system_monitor_of(window, flags);
	return fake.monitor == READ_GIVE ? FAKE_MONITOR : NULL;
}

static int TEST_SYSTEM_CALL fake_monitor_info(void *monitor, void *info)
{
	struct test_monitor *record = info;
	if (monitor != FAKE_MONITOR)
		return system_monitor_info(monitor, info);
	if (fake.monitor_info_fails)
		return 0;
	record->whole = fake.monitor_rect;
	record->work = fake.monitor_rect;
	record->flags = 1;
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
	if (index == PORT_SYSTEM_DISPLAY_WIDTH || index == PORT_SYSTEM_DISPLAY_HEIGHT)
	{
		fake.asked_metrics++;
		if (fake.metrics == READ_FAIL)
			return 0;
		if (fake.metrics == READ_GIVE)
			return index == PORT_SYSTEM_DISPLAY_WIDTH ? fake.metrics_rect.right : fake.metrics_rect.bottom;
	}
	return system_metric(index);
}

static int TEST_SYSTEM_CALL fake_parameter(uint32_t what, uint32_t number, void *value, uint32_t update)
{
	if (what == TEST_WORK_AREA)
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

/* Press F11 and return true if the window reaches the expected rectangle in time. */
static int switch_until_over(const struct test_rect *expect, unsigned most)
{
	post_key_tap(SCAN_F11);
	return present_until_match(320, 240, 2, most, over_expected, expect) >= 0;
}

static void switch_off(void)
{
	post_key_tap(SCAN_F11);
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

/* Checks that the opening scale uses the screen metrics when both the work
   area and the desktop rectangle are unavailable. Returns 1 if the test
   installs all five stand-ins, shows the first frame and finds the window.
   Otherwise returns 0. The scale check reports its result separately. */
static int display_opens(void)
{
	struct test_rect frame;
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
	if (!open_sized_window("display", 320, 240))
		return 0;
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the opening, the work area and the desktop's rectangle failing: scale %u (%lu "
		"readings of the work area, %lu of the desktop's rectangle, %lu of the metrics)", status.scale,
		fake.asked_work, fake.asked_desktop, fake.asked_metrics);
	test_line("NOTE", "display", text);
	test_check("display", "the work area and the desktop window's rectangle failing at the opening: the free room is "
		"the metrics' 900 x 700 less the window's frame", status.scale == expected_scale(900, 700, 320, 240, &frame) &&
		status.scale != expected_scale(1024, 768, 320, 240, &frame) && fake.asked_work > 0 && fake.asked_desktop > 0 &&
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

/* Check that full screen uses the desktop window's rectangle when the system
   names a display for the window but does not give that display's place. */
static void display_named_without_place(void)
{
	int ok;
	fake.monitor_info_fails = 1;
	ok = switch_until_over(NULL, 1000);
	test_check("display", "the named display's place failing: full screen over the desktop window's rectangle, not "
		"the metrics' 900 x 700", ok && !same_rect(&display_desktop, &display_metrics));
	if (!ok)
		note_place("the place failing");
	switch_off();
}

/* Check that full screen uses the desktop window's rectangle when the system
   names no display for the window. */
static void display_not_named(void)
{
	int ok;
	fake.monitor = READ_FAIL;
	fake.monitor_info_fails = 0;
	ok = switch_until_over(NULL, 1000);
	test_check("display", "no display named for the window: full screen over the desktop window's rectangle, not "
		"the metrics' 900 x 700", ok);
	if (!ok)
		note_place("no display named");
	switch_off();
}

/* Check that full screen uses the screen metrics when the monitor
   lookup still fails and the desktop rectangle also becomes unavailable. */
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

/* Check that full screen uses the last reading that gave a size when every
   reading fails, and that the window then stays where it is. */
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
	for (elapsed = 0; elapsed < 3 * TEST_SETTLE_MS; elapsed += TEST_POLL_MS)
	{
		present_sized(320, 240, 4);
		test_sleep(TEST_POLL_MS);
	}
	port_window_read_status(&status);
	test_check("display", "every reading failing for three times the settle time in full screen: the window stays "
		"where it is, not put anywhere else", over_rect(&display_metrics) && status.refits == refits &&
		status.fullscreen == 1);
}

/* Check that the window fits the display exactly once after the readings
   return and stay stable. Start the system clock measurement just before
   the first frame that sees the restored readings. Then leave full screen
   and check that the window returns to its original size and position. */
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
	while (!over_display(NULL) && elapsed < 2000)
	{
		test_sleep(TEST_POLL_MS);
		present_sized(320, 240, 5);
		elapsed = system_ticks() - began;
	}
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "the readings back: over the display's own size after %u ms", elapsed);
	test_line("NOTE", "display", text);
	test_check("display", "the readings back: full screen put over the display's own size after the settle time, "
		"counted once", over_display(NULL) && elapsed + TEST_TIMING_TOLERANCE_MS >= TEST_SETTLE_MS &&
		status.refits == refits + 1);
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
	enum opening_result result;
	int restored;
	if (!give_stand_ins())
		return;
	set_rect(&metrics, 0, 0, 900, 700);
	fake.metrics_rect = metrics;
	fake.monitor = fake.work = fake.desktop = fake.metrics = READ_FAIL;
	result = show_and_find_window(320, 240);
	if (!check_opening("display", result))
	{
		if (result == FRAME_NOT_SHOWN)
		{
			test_window = find_test_window();
			note_window_shape("display", "the first frame not shown");
		}
		return;
	}
	port_window_read_status(&status);
	test_check("display", "no reading of the display at the opening: scale 1, the free room not known",
		status.scale == 1 && client_is(320, 240));
	system_window_rect(test_window, &before);
	post_key_tap(SCAN_F11);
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
	restored = same_rect(&at, &before);
	test_check("display", "full screen off: the window back as before", restored);
	if (!restored)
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
   before restoring the window. After the player resizes it, the test checks that the backend restores
   the player's size. */
static void cut_window(void)
{
	fake.desktop = fake.metrics = READ_FAIL;
	system_place(test_window, NULL, 0, 0, 1, 1, TEST_KEEP_POSITION | TEST_KEEP_ORDER | TEST_NO_ACTIVATE);
}

static void mode_cut(void)
{
	struct port_window_status status;
	unsigned long frames;
	int shown;
	if (!give_stand_ins())
		return;
	if (!open_sized_window("cut", 320, 240))
		return;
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
	/* The player's own size, given while the display reads one, with the ordinary window frame. */
	resize_inside(500, 360, TEST_WINDOW_STYLE);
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
	test_sleep(60); /* longer than the 50 ms delay before an open window can answer again */
	test_check("fallback", "with no window port_window_answer does nothing (0)", port_window_answer() == 0);
}
