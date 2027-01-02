/* port/window/window_test_library_display.h checks how the window responds
   to changes in the desktop and its displays. It uses the simulated SDL 2
   library of window_test_library.c.

   Start at part_place() for the return from full screen, part_unplugged()
   for a missing display and part_desktop_switches() for full screen that the
   desktop switches itself. part_display_gone() checks how the window protects
   memory that SDL reads after freeing it. The remaining tests cover the
   screen saver, window size, pixel scale, driver selection, refresh rate
   and what the player learns when no window is visible. */

/* Check that leaving full screen preserves the window's size and corrects
   a shift of one title bar. Leave the window alone if the desktop puts it
   back correctly or moves it far away, as when a display disappears. */
static void part_place(void)
{
	int i, kept = 1, sizes = 1;
	library.x = 300;
	library.y = 200;
	library.back_y = 36;
	library.back_takes = 0.4;
	present();
	for (i = 0; i < 3; i++)
	{
		int width = library.width, height = library.height;
		full_screen_and_back();
		kept &= library.x == 300 && library.y == 200;
		sizes &= library.width == width && library.height == height;
	}
	check("place", "three times full screen and back, on a desktop that puts the window 36 pixels lower each time: it "
		"stays where the player put it", kept && sizes);
	library.placed = 0;
	library.back_y = 0;
	full_screen_and_back();
	check("place", "on a desktop that puts it back right, it is not moved", library.placed == 0 && library.y == 200);
	library.back_x = 500;
	full_screen_and_back();
	check("place", "a window put 500 pixels away, as where its display is gone, is left there",
		library.placed == 0 && library.x == 800);
}

static void part_place_without(void)
{
	library.lacks = "SDL_GetWindowPosition";
	library.back_y = 36;
	present();
	full_screen_and_back();
	check("place", "a library with no call for the place: full screen and back all the same",
		library.placed == 0 && library.y == 36);
}

/* Counts how often the window is shown again on a trip into full screen
   and back, with the given display counts before and after. Returns -1
   if the counts of hides and shows differ. */
static int back_from_full(const char *driver, int before, int after)
{
	const int hidden = library.hidden, shown = library.shown;
	driver_name = driver;
	library.displays = before;
	present();
	tap(KEY_F11);
	frames(1);
	library.displays = after;
	tap(KEY_F11);
	frames(3);
	return library.hidden - hidden == library.shown - shown ? library.shown - shown : -1;
}

static void part_unplugged(void)
{
	check("unplugged", "Wayland, the window's display unplugged in full screen: on the way back the window is shown "
		"anew, once", back_from_full("wayland", 2, 1) == 1 && library.flags & FLAG_SHOWN);
	check("unplugged", "with both displays there it is left alone", back_from_full("wayland", 2, 2) == 0);
	check("unplugged", "and so on X11, which puts it back itself", back_from_full("x11", 2, 1) == 0);
}

/* The desktop's own key or menu made the window full screen, so nothing was noted as it began. */
static void part_unplugged_desktop(void)
{
	int shown;
	driver_name = "wayland";
	library.displays = 2;
	present();
	library.flags |= FLAG_FULL;
	shown = library.shown;
	queue_event(DISPLAY_EVENT)[EVENT_SUBTYPE] = DISPLAY_DISCONNECTED;
	library.displays = 1;
	frames(1);
	tap(KEY_F11);
	frames(3);
	check("unplugged", "Wayland, full screen by the desktop's own key and the display unplugged: F11 shows the window "
		"anew, once", library.shown == shown + 1 && library.hidden == library.shown);
	library.flags |= FLAG_FULL;
	tap(KEY_F11);
	frames(3);
	check("unplugged", "and the next way back leaves it alone", library.shown == shown + 1);
}

/* Check that one press of F11 is enough after the desktop's own key or menu
   switched the window to full screen or back. This is for Wayland, where SDL
   hears of such a switch. On X11 it does not. */
static void part_desktop_switches(void)
{
	int left, full;
	driver_name = "wayland";
	present();
	library.flags |= FLAG_FULL;
	tap(KEY_F11);
	frames(1);
	left = !(library.flags & FLAG_FULL);
	tap(KEY_F11);
	frames(1);
	full = library.flags & FLAG_FULL;
	library.flags &= ~FLAG_FULL;
	tap(KEY_F11);
	frames(1);
	check("desktop-switches", "the desktop made the window full screen: one F11 leaves it", left);
	check("desktop-switches", "the desktop took it out of full screen: one F11 makes it so again", full && library.flags & FLAG_FULL);
}

static void part_unplugged_without(void)
{
	library.lacks = "SDL_ShowWindow";
	check("unplugged", "a library that cannot show a window: it is not hidden either",
		back_from_full("wayland", 2, 1) == 0 && library.hidden == 0);
}

/* Simulate SDL 2.30.0 removing a display other than the last in its list.
   Return 1 if both ends of every block still hold their values when SDL
   reads them, or 0 otherwise. SDL asks to free each block, reads it and
   asks to free it again. The display watch and memory hook keep the
   blocks available for the read. */
static int display_goes(int pieces)
{
	uint32_t event[EVENT_WORDS] = {[EVENT_KIND] = DISPLAY_EVENT, [EVENT_SUBTYPE] = DISPLAY_DISCONNECTED};
	int i, whole = 1;
	if (event_watch)
		event_watch(NULL, event);
	for (i = 0; i < pieces; i++)
	{
		unsigned char *piece = malloc(64);
		memset(piece, 0x5A, 64);
		give_back(piece);
		whole &= piece[0] == 0x5A && piece[63] == 0x5A; /* read after it was given back */
		give_back(piece);
	}
	return whole;
}

static void *give_one_back(void *piece)
{
	give_back(piece);
	return NULL;
}

static void part_display_gone(void)
{
	unsigned long before;
	pthread_t other;
	int whole;
	present();
	before = library.given_back;
	whole = give_back != my_give_back && display_goes(5);
	check("display-gone", "the record of a display that went is still whole when the library reads it again, and is "
		"given back once at most", whole && library.given_back == before);
	pthread_create(&other, NULL, give_one_back, malloc(8));
	pthread_join(other, NULL);
	check("display-gone", "another thread's memory is free at once meanwhile", library.given_back == before + 1);
	present();
	give_back(malloc(8));
	check("display-gone", "from the next frame on all memory is", library.given_back == before + 2);
	/* The five blocks from the first removal still count toward the limit.
	   Of 305 blocks, 256 stay and 49 are freed. */
	whole = display_goes(300);
	check("display-gone", "of many pieces the last 256 are kept", whole && library.given_back == before + 2 + 49);
	present();
	check("display-gone", "the game draws on", present() == 1);
}

static void part_display_gone_without(void)
{
	library.lacks = "SDL_SetMemoryFunctions";
	present();
	check("display-gone", "a library that lets nobody have a say in its memory is left as it is",
		give_back == my_give_back);
}

/* Check that losing focus keeps the screen saver off while the window
   is visible. Minimizing the window allows the screen saver to run.
   Restoring the window turns it off again. */
static void part_minimized_rest(void)
{
	present();
	frames(1);
	check("rest", "the window open: the display is kept from its screen saver", !library.saver);
	push_focus(0);
	present();
	check("rest", "another program's window in front, the game's still seen: kept from it all the same", !library.saver);
	push_window(MINIMIZED);
	present();
	check("rest", "minimized: the display may go to its rest", library.saver);
	push_window(RESTORED);
	push_focus(1);
	present();
	check("rest", "shown again: kept from it again", !library.saver);
}
/* a Wayland desktop tells of a minimized window only that it has lost the focus */
static void part_minimized_rest_wayland(void)
{
	driver_name = "wayland";
	present();
	frames(1);
	push_focus(0);
	present();
	check("rest", "a Wayland window without the focus: the display may go to its rest", library.saver);
	push_focus(1);
	present();
	check("rest", "the focus back: kept from it again", !library.saver);
}
static void part_minimized_rest_asked(void)
{
	library.saver = 1; /* SDL_VIDEO_ALLOW_SCREENSAVER=1 */
	present();
	push_window(MINIMIZED);
	present();
	push_window(RESTORED);
	present();
	check("rest", "a player who lets the screen saver come keeps it", library.saver);
}

/* Simulate a minimized window by giving it zero size. Check that it follows
   the smaller frame size, restoring the old window size first if still zero. */
static void part_size_while_minimized(void)
{
	static unsigned char large[2 * WIDTH * 2 * HEIGHT * 4];
	int width, height, i;
	port_window_present(large, 2 * WIDTH, 2 * HEIGHT, 2 * WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	width = library.width;
	height = library.height;
	library.width = library.height = 0;
	for (i = 0; i < 3; i++)
		present();
	if (!library.width)
	{
		library.width = width;
		library.height = height;
	}
	for (i = 0; i < 3; i++)
		present();
	check("size", "the game's frames changed their size while the window was minimized: shown again, the window follows "
		"them", library.width == width / 2 && library.height == height / 2);
}

/* Check the picture's pixels per window unit and the number of windows
   created on a display with twice the usual pixel density. Check that a
   trip through full screen preserves the size in desktop units.
   Set surface to use the window's surface. Otherwise opengl_driver names
   the OpenGL driver, or is NULL for a renderer that uses no OpenGL. */
static void scaled(int surface, const char *opengl_driver, unsigned pixels, int made, const char *what)
{
	struct port_window_status status;
	int width, height;
	library.no_renderer = surface;
	library.opengl_driver = opengl_driver;
	library.density = 2;
	present();
	width = library.width;
	height = library.height;
	port_window_read_status(&status);
	check("scaled", what, status.picture_width == pixels * (unsigned)width && status.width == status.picture_width &&
		status.picture_height == pixels * (unsigned)height && library.made == made);
	full_screen_and_back();
	check("scaled", "and the window's size stays in the desktop's units", library.width == width && library.height == height);
}
static void part_scaled(void)
{
	scaled(0, NULL, 2, 1, "a display of twice the scale: the picture is drawn in the display's own pixels");
}
static void part_scaled_card(void)
{
	scaled(0, "a card", 2, 1, "and so by OpenGL, where a graphics card draws");
}
static void part_scaled_processor(void)
{
	scaled(0, "llvmpipe (LLVM 20.1.2, 256 bits)", 1, 2, "where the processor draws, the desktop enlarges the picture");
}
static void part_scaled_surface(void)
{
	scaled(1, NULL, 1, 2, "and so on the window's surface");
}

/* Check that the window draws on its surface when the library supplies
   only a software renderer, as SDL 2 running over SDL 3 can do.
   setting is the player's renderer choice, or NULL for the default.
   lines is the expected number of warnings about the missing accelerated renderer. */
static void software_only(const char *setting, int lines, const char *what)
{
	struct port_window_status status;
	int shown;
	if (setting)
		setenv("HALO2_PORT_WINDOW_RENDERER", setting, 1);
	library.software = 1;
	shown = present();
	port_window_read_status(&status);
	check("renderer", what, shown && !strstr(status.backend, ", renderer ") &&
		said("made no accelerated renderer (it has only its software one here)") == lines);
}
static void part_software_only(void)
{
	software_only(NULL, 0, "the library has a software renderer alone: the window's surface draws");
}
static void part_software_only_asked(void)
{
	software_only("accelerated", 1, "and a player who asked for an accelerated one is told");
}
static void part_missed_size(void)
{
	struct port_window_status status;
	setenv("HALO2_PORT_WINDOW_RENDERER", "software", 1);
	library.software = library.misses_size = 1;
	present();
	port_window_read_status(&status);
	check("renderer", "the software renderer the player asked for draws", strstr(status.backend, ", renderer software") != NULL);
	tap(KEY_F11);
	frames(1);
	port_window_read_status(&status);
	check("renderer", "full screen, and the renderer misses the new size: the window's surface draws the picture for it, "
		"and one line says so", library.width != library.kept_width && status.width == (unsigned)library.width &&
		status.height == (unsigned)library.height && said("missed that the window has another size") == 1);
}

static void part_renderer_long_reason(void)
{
	setenv("HALO2_PORT_WINDOW_VSYNC", "1", 1);
	library.fails = "SDL_RenderCopy";
	library.error = "a reason of the library's that goes on for longer than most of them do, as the words of a graphics "
		"driver may, which name a file and a call";
	present();
	check("renderer", "a renderer gives way for a long reason: the line has its end all the same",
		said("; the window's surface draws the frames from now on, with no wait for the display's refresh") == 1);
}

/* Start with a Wayland desktop and no video driver selected by the player. */
static void wayland_desktop(void)
{
	setenv("WAYLAND_DISPLAY", "wayland-0", 1);
	unsetenv("SDL_VIDEODRIVER");
	unsetenv("HALO2_PORT_WINDOW_DRIVER");
}

/* Checks which video drivers the window tries on a Wayland desktop, optionally
   with an environment setting. Each pair of brackets holds the driver hint for
   one attempt. Empty brackets mean no hint, even if SDL_VIDEODRIVER is set. */
static void wayland(const char *name, const char *value, const char *failing_driver,
	const char *expected_attempts, const char *what)
{
	wayland_desktop();
	if (name)
		setenv(name, value, 1);
	library.failing_driver = failing_driver;
	check("wayland", what, present() && strcmp(library.drivers, expected_attempts) == 0);
}
static void part_wayland(void)
{
	wayland(NULL, NULL, NULL, "[wayland]", "on a Wayland desktop the library opens the window by Wayland");
	check("wayland", "OpenGL, loaded to see whether it is there, is let go again", library.opengl == 0);
}
static void part_wayland_not_there(void)
{
	wayland(NULL, NULL, "wayland", "[wayland][]", "where that does not start, by the library's own choice");
	check("wayland", "and its own handlers of the signals stay off at that start too: with them Ctrl+C and the close "
		"would not end the program", !library.handlers);
	check("wayland", "and it has the game's name at that start too, for a desktop that shows what keeps the display awake",
		library.named);
}
static void part_wayland_no_opengl(void)
{
	library.no_opengl = 1;
	wayland(NULL, NULL, NULL, "[wayland][x11]", "without OpenGL the window is the X server's");
	check("wayland", "and one line says why", said("OpenGL is not here in its 32-bit form") == 1);
}
static void part_wayland_no_opengl_no_x(void)
{
	library.no_opengl = 1;
	wayland_desktop();
	library.failing_driver = "x11";
	check("wayland", "without OpenGL and without an X server there is no window, and the game goes on", !present() &&
		said("no window (no display") == 1 && no_promise_to_continue());
	check("wayland", "one line names both, and none a window of the X server's", said("OpenGL is not here") == 1 &&
		said("no window of an X server opens (the made-up library's reason)") == 1 && said("X server's instead") == 0);
}
static void part_wayland_no_opengl_asked(void)
{
	library.no_opengl = 1;
	wayland_desktop();
	setenv("SDL_VIDEODRIVER", "wayland", 1);
	check("wayland", "without OpenGL, and with a player's own SDL_VIDEODRIVER for Wayland: no window, and the line names both",
		!present() && said("OpenGL is not here") == 1 && said("SDL_VIDEODRIVER asks for Wayland") == 1 &&
		said("X server's instead") == 0 && no_promise_to_continue());
}
static void part_wayland_other(void)
{
	wayland("SDL_VIDEODRIVER", "x11", NULL, "[]", "the player's own SDL_VIDEODRIVER is left to the library");
}
static void part_wayland_driver(void)
{
	wayland("HALO2_PORT_WINDOW_DRIVER", "x11", NULL, "[x11]", "and so is HALO2_PORT_WINDOW_DRIVER");
}
static void part_no_wayland(void)
{
	unsetenv("WAYLAND_DISPLAY");
	unsetenv("SDL_VIDEODRIVER");
	check("wayland", "on another desktop nothing is asked for", present() && strcmp(library.drivers, "[]") == 0);
}

/* Check that the refresh wait is on and the window reports the expected rate
   in its status and opening line. An unknown rate has no number in the log. */
static void refresh(int rate, int expected_rate, const char *words, const char *what)
{
	struct port_window_status status;
	setenv("HALO2_PORT_WINDOW_VSYNC", "1", 1);
	library.rate = rate;
	present();
	port_window_read_status(&status);
	check("refresh", what, library.waits && status.refresh_wait && status.refresh_hertz == expected_rate &&
		said(words) == 1);
}
static void part_refresh(void)
{
	refresh(144, 144, "waiting for the display's refresh (144 Hz)",
		"with the wait for the refresh the rate is the one the window's display has now");
}
static void part_refresh_highest(void)
{
	refresh(999, 999, "waiting for the display's refresh (999 Hz)", "999 Hz is the highest rate reported");
}
static void part_refresh_limit(void)
{
	refresh(1000, 0, "waiting for the display's refresh;", "at 1000 Hz the rate is unknown and the renderer still waits");
}
static void part_refresh_unknown(void)
{
	refresh(0, 0, "waiting for the display's refresh;", "and none is named where the library knows none");
}

/* Give the window the focus (1) or take it away (0) under this driver, and
   present a frame. Return the renderer's refresh wait setting. */
static int waits_with_focus(const char *driver, int focus)
{
	driver_name = driver;
	push_focus(focus);
	present();
	return library.waits;
}
static void part_refresh_unseen(void)
{
	struct port_window_status status;
	setenv("HALO2_PORT_WINDOW_VSYNC", "1", 1);
	setenv("HALO2_PORT_WINDOW_COUNTS", "1", 1);
	driver_name = "wayland";
	present();
	library.show_takes = 0.005;
	check("refresh", "a Wayland window without the focus, which may be hidden: no wait for a refresh nobody tells it",
		!waits_with_focus("wayland", 0));
	port_window_read_status(&status);
	check("refresh", "the hand-over still counts while the refresh wait is suspended",
		status.refresh_wait && status.wait_microseconds >= 5000 &&
		said("hand-over while the renderer accepts the refresh wait 5.") == 1);
	check("refresh", "the focus back: the renderer waits for the refresh", waits_with_focus("wayland", 1));
	check("refresh", "on X11 it goes on waiting", waits_with_focus("x11", 0));
}
static void part_refresh_opened_unseen(void)
{
	setenv("HALO2_PORT_WINDOW_VSYNC", "1", 1);
	driver_name = "wayland";
	library.no_focus = 1;
	present();
	check("refresh", "a Wayland window that opens without the focus: no wait either", !library.waits);
	check("refresh", "and from its first focus on it waits", waits_with_focus("wayland", 1));
}
static void part_refresh_not_asked(void)
{
	unsetenv("HALO2_PORT_WINDOW_VSYNC");
	driver_name = "wayland";
	present();
	push_focus(0);
	present();
	push_focus(1);
	present();
	check("refresh", "a player who asked for no wait gets none with the focus", !library.waits);
}

/* Record how often the window tells the runtime that no window is visible,
   and keep the last reason. The real runtime may end the game here. */
static char told[300];
static int times_told;
void PORT_HOST_CALL port_host_player_no_window(const char *why)
{
	snprintf(told, sizeof(told), "%s", why);
	times_told++;
}

/* Check how often the window reports a missing display to the runtime
   and whether the state file reports an open window or no display.
   If setting is present, the player explicitly requests this driver. */
static void unseen(const char *driver, const char *setting, int expected_reports, const char *what)
{
	unsetenv("WAYLAND_DISPLAY");
	unsetenv("SDL_VIDEODRIVER");
	unsetenv("SDL_VIDEO_DRIVER");
	unsetenv("HALO2_PORT_WINDOW_DRIVER");
	if (setting)
		setenv(setting, driver, 1);
	driver_name = driver;
	/* The state file tells a script whether the window opened. For a window
   that nobody can see it must say "none" and the reason unless the player
   explicitly requests the driver. */
	{
		char name[] = "/tmp/port-window-state-XXXXXX", state[400] = "";
		int shown, file = mkstemp(name);
		ssize_t got;
		setenv("HALO2_PORT_WINDOW_STATE_FILE", name, 1);
		shown = present();
		got = read(file, state, sizeof(state) - 1);
		close(file);
		unlink(name);
		unsetenv("HALO2_PORT_WINDOW_STATE_FILE");
		check("unseen", what, shown && times_told == expected_reports &&
			(!expected_reports || (strstr(told, "no display: ") == told && strstr(told, driver) &&
				no_promise_to_continue())) &&
			got > 0 && strstr(state, expected_reports ? "none: no display: " : "open: ") == state);
	}
}
static void part_unseen(void)
{
	unseen("offscreen", NULL, 1, "with no display the library takes a driver that shows nothing: the player is told");
}
static void part_unseen_asked(void)
{
	unseen("offscreen", "SDL_VIDEODRIVER", 0, "one that a setting asks for is a window like any other");
}
static void part_unseen_asked_here(void)
{
	unseen("dummy", "HALO2_PORT_WINDOW_DRIVER", 0, "by the port's own setting too");
}
static void part_unseen_not(void)
{
	unseen("x11", NULL, 0, "and so is one on a display");
}
static void part_unseen_none(void)
{
	library.loader_says = "libSDL2-2.0.so.0: cannot open shared object file: No such file or directory";
	present();
	check("unseen", "no window at all: the player is told the reason", times_told == 1 &&
		strcmp(told, "the window library libSDL2-2.0.so.0 is not there") == 0 && no_promise_to_continue());
}
