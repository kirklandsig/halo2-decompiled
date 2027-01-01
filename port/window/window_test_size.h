/* port/window/window_test_size.h checks window sizing and full-screen
   switching in the SDL backend. It is part of window_test.cpp.
   test.py sets HALO2_PORT_WINDOW_SCALE=2, so a window of natural size is
   twice as high as the frame. Only mode_scale_auto runs with auto.

   Start at mode_resize for changes to the frame or window size.
   mode_scale_auto checks the scale that fits the display.
   mode_fullscreen checks the keys and what happens when focus changes.
   mode_fullscreen_start checks the first frame in full screen.
   mode_fullscreen_key checks a different switch key or no key. */

enum { LIBRARY_RESIZABLE = 0x20 };

/* Check the opening size and how it follows the frame before the player resizes it. */
static void check_initial_size()
{
	struct port_window_status status;
	unsigned int width, height;
	TEST_CHECK("resize", "the first frame opens the window", present(320, 240, 1) == 1);
	natural_size(320, 240, 2, &width, &height);
	port_window_read_status(&status);
	printf("NOTE resize: the first window %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("resize", "the window opens at the frame's height times the scale, the shape's width",
		window_is(width, height));
	TEST_CHECK("resize", "the window is one the player can resize",
		(g_window_flags(test_window()) & LIBRARY_RESIZABLE) != 0);
	TEST_CHECK("resize", "the picture lies in it as the fit asks",
		compare_fitted(320, 240, 320 * 4) == 0);
	present(400, 300, 2);
	natural_size(400, 300, 2, &width, &height);
	TEST_CHECK("resize", "a frame of another size: the window follows it while the player has not resized it",
		window_is(width, height) && compare_fitted(400, 300, 400 * 4) == 0);
}

/* Check that the player's wide window keeps its size and that what the picture leaves free is black again. */
static void check_wide_window()
{
	struct port_window_status status;
	g_set_size(test_window(), 1000, 500);
	present(400, 300, 3);
	port_window_read_status(&status);
	printf("NOTE resize: the player's 1000 x 500, picture %u x %u at %u, %u\n", status.picture_width,
		status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("resize", "the player's size (1000 x 500): the picture lies in it as the fit asks, all else black",
		window_is(1000, 500) && compare_fitted(400, 300, 400 * 4) == 0);
	present(640, 400, 4);
	TEST_CHECK("resize", "a frame of another shape (640 x 400) in the player's window: the window keeps its size, the "
		"picture is fitted again", window_is(1000, 500) && compare_fitted(640, 400, 640 * 4) == 0);
	/* Unless it is stretched, the 400 x 200 picture extends farther to each side
	   than the 400 x 300 one. The next frame must clear those pixels to black. */
	present(400, 200, 13);
	present(400, 300, 14);
	TEST_CHECK("resize", "nothing of the frame before stays beside the picture",
		window_is(1000, 500) && compare_fitted(400, 300, 400 * 4) == 0);
}

/* Give the 640 x 400 frame its natural window size at scale two. */
static void restore_natural_size(unsigned int seed)
{
	unsigned int width, height;
	natural_size(640, 400, 2, &width, &height);
	g_set_size(test_window(), (int)width, (int)height);
	present(640, 400, seed);
}

/* Check that a resize just before the frame changes takes precedence. */
static void check_resize_before_frame()
{
	restore_natural_size(4);
	g_set_size(test_window(), 900, 600);
	present(320, 200, 4);
	TEST_CHECK("resize", "the player resizes the window just before a frame of another size: the player's size stays",
		window_is(900, 600) && compare_fitted(320, 200, 320 * 4) == 0);
}

/* Check the fit in tall, undersized and odd-sized windows. */
static void check_player_sizes()
{
	present(640, 400, 4);
	g_set_size(test_window(), 400, 700);
	present(640, 400, 5);
	TEST_CHECK("resize", "a tall narrow window (400 x 700): the picture lies in it as the fit asks, all else black",
		window_is(400, 700) && compare_fitted(640, 400, 640 * 4) == 0);
	g_set_size(test_window(), 200, 150);
	present(640, 400, 6);
	TEST_CHECK("resize", "a window smaller than the frame (200 x 150): the frame made smaller, by the nearest pixel",
		window_is(200, 150) && compare_fitted(640, 400, 640 * 4) == 0);
	g_set_size(test_window(), 1001, 777);
	present(640, 400, 7);
	TEST_CHECK("resize", "an odd size (1001 x 777)", window_is(1001, 777) && compare_fitted(640, 400, 640 * 4) == 0);
}

/* Check which window events cause the current frame to be drawn again. */
static void check_resize_redraws()
{
	struct port_window_status status;
	port_window_read_status(&status);
	const unsigned long frames = status.frames, redraws = status.redraws;
	push_window(LIBRARY_SIZE_CHANGED);
	present(640, 400, 8);
	port_window_read_status(&status);
	TEST_CHECK("resize", "a change of size in the frame's events: the same frame is shown again at once",
		status.frames == frames + 1 && status.redraws == redraws + 1 && compare_fitted(640, 400, 640 * 4) == 0);
	push_window(LIBRARY_EXPOSED);
	present(640, 400, 9);
	port_window_read_status(&status);
	TEST_CHECK("resize", "a part of the window uncovered: the same", status.redraws == redraws + 2);
	present(640, 400, 10);
	port_window_read_status(&status);
	TEST_CHECK("resize", "and no redraw without such an event", status.redraws == redraws + 2);
}

/* Check that the window follows the next frame once it has its natural size again. */
static void check_automatic_resize()
{
	unsigned int width, height;
	restore_natural_size(11);
	present(320, 240, 12);
	natural_size(320, 240, 2, &width, &height);
	TEST_CHECK("resize", "the player gives the window the frames' size back: it follows the next frame of another size",
		window_is(width, height) && compare_fitted(320, 240, 320 * 4) == 0);
}

/* Check the window's size and the picture's place in it as the frame and
   the window change size. The window follows changes in frame size while
   it has the previous frame's natural size. The library's size call
   simulates a player resizing the window.

   test.py runs these checks with the default fit,
   HALO2_PORT_WINDOW_FIT=whole, HALO2_PORT_WIDESCREEN=1 and
   HALO2_PORT_WINDOW_FIT=stretch separately. compare_fitted takes the
   picture's place from expected_fit, which reads these settings. */
static void mode_resize()
{
	start_input();
	check_initial_size();
	check_wide_window();
	check_resize_before_frame();
	check_player_sizes();
	check_resize_redraws();
	check_automatic_resize();
}

/* Check F11, a change of frame size in full screen and the return to a window. */
static void check_fullscreen_f11()
{
	struct port_window_status status;
	const library_mode mode = desktop_mode();
	printf("NOTE fullscreen: the driver's display is %d x %d\n", mode.width, mode.height);
	present(320, 200, 1);
	TEST_CHECK("fullscreen", "a window of the frame's size times the scale (640 x 400), not full screen",
		window_is(640, 400) && compare_fitted(320, 200, 320 * 4) == 0);
	push_key(KEY_F11, true);
	TEST_CHECK("fullscreen", "F11 is the window's: it does not reach the game", read_pad(g_pad) && nothing_held());
	present(320, 200, 2);
	port_window_read_status(&status);
	printf("NOTE fullscreen: picture %u x %u at %u, %u\n", status.picture_width, status.picture_height,
		status.picture_x, status.picture_y);
	TEST_CHECK("fullscreen", "F11: full screen, the window the display's size",
		status.fullscreen == 1 && status.switches == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height));
	TEST_CHECK("fullscreen", "the picture keeps its shape there, centered, with black bars",
		compare_fitted(320, 200, 320 * 4) == 0);
	push_key(KEY_F11, false);
	TEST_CHECK("fullscreen", "nor does its release", read_pad(g_pad) && nothing_held());
	present(640, 480, 3);
	TEST_CHECK("fullscreen", "a frame of another size in full screen: the window stays, the picture is fitted again",
		window_is((unsigned int)mode.width, (unsigned int)mode.height) && compare_fitted(640, 480, 640 * 4) == 0);
	push_key_tap(KEY_F11);
	present(320, 200, 4);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "F11 again: a window as before, the frame's size times the scale",
		status.fullscreen == 0 && status.switches == 2 && window_is(640, 400) && compare_fitted(320, 200, 320 * 4) == 0);
}

/* Read the number of full-screen switches before trying a sequence of keys. */
static unsigned long switch_count()
{
	struct port_window_status status;
	port_window_read_status(&status);
	return status.switches;
}

/* Check two Alt+Enter combinations and Enter alone, which maps to A. */
static void check_alt_enter()
{
	const unsigned long before = switch_count();
	struct port_window_status status;
	push_key(KEY_LALT, true);
	push_key(KEY_ENTER, true);
	TEST_CHECK("fullscreen", "Alt+Enter: Enter does not reach the game as A", read_pad(g_pad) && nothing_held());
	present(320, 200, 5);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "Alt+Enter: full screen", status.fullscreen == 1 && status.switches == before + 1 &&
		compare_fitted(320, 200, 320 * 4) == 0);
	push_key(KEY_ENTER, false);
	push_key(KEY_LALT, false);
	TEST_CHECK("fullscreen", "nor its release", read_pad(g_pad) && nothing_held());
	push_key(KEY_RALT, true);
	push_key_tap(KEY_KEYPAD_ENTER);
	push_key(KEY_RALT, false);
	present(320, 200, 6);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "the right Alt with the keypad's Enter: a window again", status.fullscreen == 0 &&
		status.switches == before + 2 && window_is(640, 400));
	push_key(KEY_ENTER, true);
	TEST_CHECK("fullscreen", "Enter without Alt is A again", read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_ENTER, false);
}

/* Check that two F11 taps before one frame cancel each other. */
static void check_double_f11()
{
	const unsigned long before = switch_count();
	struct port_window_status status;
	push_key_tap(KEY_F11);
	push_key_tap(KEY_F11);
	present(320, 200, 7);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "F11 twice between two frames: the window as it was", status.fullscreen == 0 &&
		status.switches == before);
}

/* Check that F11 and Enter work again after their releases went to another window. */
static void check_fullscreen_focus()
{
	const unsigned long before = switch_count();
	struct port_window_status status;
	push_key(KEY_F11, true);
	push_window(LIBRARY_FOCUS_LOST);
	push_window(LIBRARY_FOCUS_GAINED);
	present(320, 200, 8);
	push_key(KEY_F11, true);
	present(320, 200, 9);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "after the focus was lost with F11 down, F11 switches again", status.switches == before + 2 &&
		status.fullscreen == 0);
	push_key(KEY_F11, false);
	/* Alt+Enter, and the focus lost before Enter comes up (its release
	   then goes to another window): Enter alone must be A again */
	push_key(KEY_LALT, true);
	push_key(KEY_ENTER, true);
	push_window(LIBRARY_FOCUS_LOST);
	push_window(LIBRARY_FOCUS_GAINED);
	present(320, 200, 10);
	/* Losing focus must clear Alt and the window's claim on Enter. */
	TEST_CHECK("fullscreen", "with the focus lost nothing is held", read_pad(g_pad) && nothing_held());
	push_key(KEY_ENTER, true);
	TEST_CHECK("fullscreen", "after the focus was lost during Alt+Enter, Enter alone is A again", read_pad(g_pad) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_ENTER, false);
}

/* Check the full-screen keys and what happens when the focus changes. */
static void mode_fullscreen()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	check_fullscreen_f11();
	check_alt_enter();
	check_double_f11();
	check_fullscreen_focus();
}

/* Read the leading decimal digits of a size, key count, walk or zoom argument from test.py. */
static unsigned long decimal_argument(const char *text)
{
	unsigned long value = 0;
	while (*text >= '0' && *text <= '9')
		value = value * 10 + (unsigned int)(*text++ - '0');
	return value;
}

/* With HALO2_PORT_WINDOW_SCALE=auto, allow 16 pixels in width and 64
   in height for the window frame, as window_library_place.c does. Expect the
   largest whole scale up to 16 that fits the remaining space, or 1 if
   none fits or the usable size is unknown. The next frame, half the size,
   keeps that scale. */
static void mode_scale_auto(const char *width_text, const char *height_text)
{
	enum { FRAME_WIDTH_ALLOWANCE = 16, FRAME_HEIGHT_ALLOWANCE = 64, MAX_AUTO_SCALE = 16 };
	struct port_window_status status;
	library_rect usable = { 0, 0, 0, 0 };
	unsigned int frame_width = (unsigned int)decimal_argument(width_text);
	unsigned int frame_height = (unsigned int)decimal_argument(height_text);
	unsigned int expect = 1, width = 0, height = 0, room_width = 0, room_height = 0;
	start_input();
	TEST_CHECK("scale", "HALO2_PORT_WINDOW_SCALE=auto: the first frame is shown",
		present(frame_width, frame_height, 1) == 1);
	if (g_usable && g_usable(0, &usable) == 0 &&
		usable.width > FRAME_WIDTH_ALLOWANCE && usable.height > FRAME_HEIGHT_ALLOWANCE)
	{
		room_width = (unsigned int)usable.width - FRAME_WIDTH_ALLOWANCE;
		room_height = (unsigned int)usable.height - FRAME_HEIGHT_ALLOWANCE;
		for (unsigned int scale = MAX_AUTO_SCALE; scale > 1; scale--)
		{
			natural_size(frame_width, frame_height, scale, &width, &height);
			if (width <= room_width && height <= room_height)
			{
				expect = scale;
				break;
			}
		}
	}
	natural_size(frame_width, frame_height, expect, &width, &height);
	port_window_read_status(&status);
	printf("NOTE scale auto: a %u x %u frame, the display's free room %u x %u: scale %u, window %u x %u\n",
		frame_width, frame_height, room_width, room_height, status.scale, status.width, status.height);
	TEST_CHECK("scale", "auto: the largest whole scale whose window fits the display's free room",
		status.scale == expect && window_is(width, height) &&
		compare_fitted(frame_width, frame_height, frame_width * 4) == 0);
	present(frame_width / 2, frame_height / 2, 2);
	natural_size(frame_width / 2, frame_height / 2, expect, &width, &height);
	TEST_CHECK("scale", "auto: a frame of half the size later: the window follows it at the same scale",
		window_is(width, height) && compare_fitted(frame_width / 2, frame_height / 2, frame_width / 2 * 4) == 0);
}

/* HALO2_PORT_WINDOW_FULLSCREEN=1: full screen from the first frame */
static void mode_fullscreen_start()
{
	struct port_window_status status;
	start_input();
	TEST_CHECK("fullscreen", "HALO2_PORT_WINDOW_FULLSCREEN=1: the first frame is shown", present(320, 200, 1) == 1);
	const library_mode mode = desktop_mode();
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "HALO2_PORT_WINDOW_FULLSCREEN=1: full screen from the first frame, the picture fitted",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		compare_fitted(320, 200, 320 * 4) == 0);
	push_key_tap(KEY_F11);
	present(320, 200, 2);
	TEST_CHECK("fullscreen", "F11 there: a window of the frame's size times the scale", window_is(640, 400) &&
		compare_fitted(320, 200, 320 * 4) == 0);
}

/* HALO2_PORT_WINDOW_FULLSCREEN_KEY: another key (f10), or none */
static void mode_fullscreen_key()
{
	struct port_window_status status;
	const char *key = host_getenv("HALO2_PORT_WINDOW_FULLSCREEN_KEY");
	bool none = key && test_same(key, "none");
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key_tap(KEY_F11);
	present(320, 200, 1);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "with another full-screen key (or none), F11 does nothing", status.switches == 0);
	push_key(KEY_F10, true);
	TEST_CHECK("fullscreen", none ? "with none, F10 is not the window's either (it binds nothing: nothing held)" :
		"the key named (F10) is the window's: it does not reach the game", read_pad(g_pad) && nothing_held());
	push_key(KEY_F10, false);
	present(320, 200, 2);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", none ? "with none, F10 does not switch" : "the key named (F10) switches",
		status.switches == (none ? 0u : 1u) && status.fullscreen == (none ? 0 : 1));
	push_key(KEY_LALT, true);
	push_key_tap(KEY_ENTER);
	push_key(KEY_LALT, false);
	present(320, 200, 3);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "Alt+Enter switches whatever the key", status.switches == (none ? 1u : 2u));
}
