/* port/window/window_test_windows_held.h: tests for window_test_windows.c
   while the player holds the title bar or opens the system menu
   (docs/desktops.md, "Held by its title bar").

   Windows runs its own message loop on the thread that owns the window.
   A helper thread starts and ends the drag or menu. Meanwhile the test
   tries to present frames and read the gamepad. Check that the game
   continues when the window has its own thread and stalls when the
   presenting thread owns the window. */
static struct
{
	int menu;                /* the system menu, else the title bar */
	unsigned milliseconds;   /* the hold */
	int work;                /* halfway through the hold, 1 sends input, 2 changes the game's frame size,
	                            3 resizes and uncovers the window, 4 closes it, 5 changes display scale and settings */
	volatile int begun, half, done;
	/* At the midpoint, in_loop is the system's report and looping is the
	   window's. clipped says whether the window confines the pointer. */
	int in_loop, looping, clipped;
	long redrawn;            /* zero passes the repaint checks (work 3) or the size check (work 5) */
	uint32_t from, to;
} held;
static uint32_t held_last_shown, held_longest;
static unsigned long held_frames;
static int held_something; /* reads with something held while the loop ran */
static int held_resized;   /* 0 uses 320 x 240, 1 uses 160 x 120, 2 also confirms the resize during the hold */

/* whether the window's thread is in the system's loop: 1 a move or a
   sizing, 2 a menu, by the system's own account of that thread */
static int held_loop_of(void *window)
{
	struct
	{
		uint32_t size, flags;
		void *windows[6];
		struct test_rect caret;
	} thread;
	static uint32_t (TEST_SYSTEM_CALL *thread_of)(void *window, uint32_t *process);
	static int (TEST_SYSTEM_CALL *thread_state)(uint32_t thread, void *state);
	if (!thread_state)
	{
		void *user = dlopen("user32.dll", RTLD_NOW);
		*(void **)&thread_of = dlsym(user, "GetWindowThreadProcessId");
		*(void **)&thread_state = dlsym(user, "GetGUIThreadInfo");
	}
	memset(&thread, 0, sizeof(thread));
	thread.size = sizeof(thread);
	if (!thread_state || !thread_state(thread_of(window, NULL), &thread))
		return 0;
	return thread.flags & 2 ? 1 : thread.flags & 4 ? 2 : 0;
}

/* Return 1 if the pointer's clipping rectangle matches the client area
   in screen coordinates. Wine can drag the window past the top left of
   the display, where the system clips the rectangle to the display. */
static int held_pointer(void)
{
	static int (TEST_SYSTEM_CALL *to_screen)(void *window, int32_t *point);
	struct test_rect clip, inside;
	if (!to_screen)
		*(void **)&to_screen = dlsym(dlopen("user32.dll", RTLD_NOW), "ClientToScreen");
	if (!system_clip_now || !system_clip_now(&clip) || !system_client(test_window, &inside) ||
		!to_screen(test_window, &inside.left) || !to_screen(test_window, &inside.right))
		return 0;
	inside.left = inside.left < 0 ? 0 : inside.left;
	inside.top = inside.top < 0 ? 0 : inside.top;
	return same_rect(&clip, &inside);
}

/* the window's inside made black, as where another window lay over it */
static void held_wipe(void)
{
	static int (TEST_SYSTEM_CALL *fill)(void *dc, int x, int y, int width, int height, uint32_t how);
	void *dc = system_get_dc(test_window);
	*(void **)&fill = dlsym(dlopen("gdi32.dll", RTLD_NOW), "PatBlt");
	fill(dc, 0, 0, 160, 120, 0x42);
	system_release_dc(test_window, dc);
}

static void *held_player(void *unused)
{
	struct port_window_status status;
	(void)unused;
	held.from = system_ticks();
	system_post(test_window, 0x112, held.menu ? 0xf093 : 0xf012, 0x00200020);
	held.begun = 1;
	test_sleep(held.milliseconds / 2);
	port_window_read_status(&status);
	held.looping = status.looping;
	held.in_loop = held_loop_of(test_window);
	held.clipped = held_pointer();
	if (held.work == 1)
	{
		/* Post W up and D down through the loop. Wine's move loop passes
		   on the release, while the PC stand-in consumes both messages.
		   Send F down and mouse motion directly to exercise input that
		   reaches the window during the hold. */
		post_key(SCAN_W, 0, 0);
		post_key(SCAN_D, 1, 0);
		system_send(test_window, MESSAGE_KEY_DOWN, 0, 1 | SCAN_F << 16);
		system_send(test_window, 0xff, 0, 1);
	}
	else if (held.work == 5)
	{
		/* the system's message of a display of another scale, with the
		   place it suggests, sent within the drag; then the display's
		   settings change */
		struct test_rect to = {0, 0, 640, 480};
		system_adjust(&to, (uint32_t)system_get_long(test_window, -16), 0, 0);
		to.right -= to.left, to.bottom -= to.top, to.left = to.top = 0;
		system_send(test_window, 0x2e0, 144u << 16 | 144u, (intptr_t)&to);
		system_send(test_window, 0x7e, 32, 768 << 16 | 1024);
		test_sleep(300);
		held.redrawn = client_is(640, 480) ? 0 : 1;
	}
	else if (held.work == 3)
	{
		/* smaller (nothing of the window is uncovered), its inside
		   wiped, then larger: the last frame drawn again each time */
		filter_inside(160, 120);
		test_sleep(300);
		held.redrawn = compare_window(160, 120, 160 * 4, 1);
		held_wipe();
		held.redrawn += compare_window(160, 120, 160 * 4, 1) > 0 ? 0 : 1;
		system_invalidate(test_window, NULL, 1);
		test_sleep(300);
		held.redrawn += compare_window(160, 120, 160 * 4, 1);
		filter_inside(480, 360);
		test_sleep(300);
		held.redrawn += compare_window(160, 120, 160 * 4, 3);
	}
	else if (held.work == 4)
		system_post(test_window, MESSAGE_CLOSE, 0, 0);
	held.half = 1;
	test_sleep(held.milliseconds - held.milliseconds / 2);
	if (held.menu)
	{
		system_post(test_window, 0x1f, 0, 0); /* the menu called off, then escape */
		system_post(test_window, MESSAGE_KEY_DOWN, 0x1b, (intptr_t)(1 | SCAN_ESCAPE << 16));
		system_post(test_window, MESSAGE_KEY_UP, 0x1b, (intptr_t)(0xc0000001u | SCAN_ESCAPE << 16));
	}
	else
		system_post(test_window, MESSAGE_LEFT_UP, 0, 0x00200020);
	held.to = system_ticks();
	held.done = 1;
	return NULL;
}

/* the raw input's data: the mouse moved 40 to the right */
static uint32_t TEST_SYSTEM_CALL held_raw(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	struct
	{
		uint32_t type, size;
		void *device;
		uintptr_t wparam;
		uint16_t flags, room;
		uint32_t buttons, raw_buttons;
		int32_t dx, dy;
		uint32_t extra;
	} mouse = {0, sizeof(mouse), NULL, 0, 0, 0, 0, 0, 40, 0, 0};
	(void)input, (void)command, (void)header;
	if (*size < sizeof(mouse))
		return (uint32_t)-1;
	memcpy(data, &mouse, sizeof(mouse));
	return sizeof(mouse);
}

/* a frame and a read, as the game's turn; the longest time between two
   frames kept */
static void held_turn(void)
{
	uint32_t now;
	struct port_window_status status;
	int shown = show_frame(held_resized ? 160 : 320, held_resized ? 120 : 240,
		held_resized ? 160 * 4 : 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	read_pad();
	now = system_ticks();
	if (shown)
	{
		if (held_last_shown && now - held_last_shown > held_longest)
			held_longest = now - held_last_shown;
		held_last_shown = now;
		held_frames++;
	}
	port_window_read_status(&status);
	if (status.looping && held.begun && !held.done && !nothing_held())
		held_something++;
	test_sleep(8);
}

/* Run the frame and read loop while held_player simulates the hold.
   menu selects the system menu or title bar. work selects the action
   listed in held above. A nonzero pause simulates loading by stopping
   frames and reads for that many milliseconds, 500 ms into the hold. */
static void held_run(int menu, unsigned milliseconds, int work, unsigned pause)
{
	pthread_t thread;
	int i;
	memset(&held, 0, sizeof(held));
	held.menu = menu;
	held.milliseconds = milliseconds;
	held.work = work;
	held_last_shown = held_longest = 0;
	held_frames = 0;
	held_something = 0;
	held_turn();
	pthread_create(&thread, NULL, held_player, NULL);
	while (!held.done)
	{
		if (pause && held.begun && system_ticks() - held.from > 500)
		{
			test_sleep(pause);
			held_last_shown = 0; /* the game's own pause, not the window's */
			pause = 0;
		}
		if (work == 2 && held.half && !held_resized)
		{
			struct port_window_status status;
			uint32_t from = system_ticks(), took;
			make_frame(160, 120, 160 * 4, 31);
			held_resized = 1;
			held_turn();
			took = system_ticks() - from;
			port_window_read_status(&status);
			held_resized = status.looping && !held.done && took < 1000 && client_is(320, 240) &&
				compare_window(160, 120, 160 * 4, 2) == 0 ? 2 : 1;
			held_last_shown = 0;
		}
		held_turn();
	}
	for (i = 0; i < 12; i++)
		held_turn();
	pthread_join(thread, NULL);
}

/* Simulate a PC's move loop. A stationary press on the title bar blocks
   the window thread for 500 ms. Then the loop consumes queued key and
   mouse messages, including releases, until the left button comes up.
   Other commands go to the system's default procedure. */
static intptr_t (TEST_SYSTEM_CALL *held_own_default)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static int held_pc_loops;
static intptr_t TEST_SYSTEM_CALL held_pc_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	static int (TEST_SYSTEM_CALL *wait)(void *message, void *window, uint32_t first, uint32_t last);
	static intptr_t (TEST_SYSTEM_CALL *dispatch)(const void *message);
	struct
	{
		void *window;
		uint32_t message;
		uintptr_t wparam;
		intptr_t lparam;
		uint32_t time;
		int32_t x, y, room;
	} next;
	if (message != 0x112 || (wparam & 0xfff0) != 0xf010)
		return held_own_default(window, message, wparam, lparam);
	*(void **)&wait = dlsym(dlopen("user32.dll", RTLD_NOW), "GetMessageA");
	*(void **)&dispatch = dlsym(dlopen("user32.dll", RTLD_NOW), "DispatchMessageA");
	test_sleep(500);
	held_pc_loops++;
	system_send(window, 0x231, 0, 0);
	while (wait(&next, NULL, 0, 0) > 0 && next.message != MESSAGE_LEFT_UP)
		if (!(next.message >= 0x100 && next.message <= 0x109) && !(next.message >= 0x200 && next.message <= 0x20e))
			dispatch(&next);
	system_send(window, 0x232, 0, 0);
	return 0;
}

/* Wine's move loop checks the thread's keyboard state for the left mouse
   button. Mark it down for the duration of the call because this desktop
   refuses the input calls that would press it. */
static intptr_t TEST_SYSTEM_CALL held_wine_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	static int (TEST_SYSTEM_CALL *set_keys)(const unsigned char *keys);
	unsigned char keys[256];
	intptr_t answer;
	if (message != 0x112 || (wparam & 0xfff0) != 0xf010)
		return held_own_default(window, message, wparam, lparam);
	*(void **)&set_keys = dlsym(dlopen("user32.dll", RTLD_NOW), "SetKeyboardState");
	memset(keys, 0, sizeof(keys));
	keys[1] = 0x80;
	set_keys(keys);
	answer = held_own_default(window, message, wparam, lparam);
	keys[1] = 0;
	set_keys(keys);
	return answer;
}

/* the pointer held again: the window looks after it a few times a second */
static int held_waits_for_pointer(void)
{
	int i;
	for (i = 0; i < 60 && !held_pointer(); i++)
		held_turn();
	return held_pointer();
}

static void held_note(const char *what)
{
	struct port_window_status status;
	char text[300];
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "%s, held %.1f s: %lu frames, the longest time between two %.3f s; the system's loop "
		"%s; the window's count %lu loops, %.3f s, %lu frames shown meanwhile; %lu messages on the window's own thread, "
		"%.3f ms", what, (held.to - held.from) / 1000.0, held_frames, held_longest / 1000.0,
		held.in_loop == 1 ? "a move" : held.in_loop == 2 ? "a menu" : "not seen", status.loops,
		status.loop_microseconds / 1e6, status.loop_frames,
		status.thread_messages[0] + status.thread_messages[1] + status.thread_messages[2],
		status.thread_microseconds / 1e3);
	test_line("NOTE", "held", text);
}

/* The close mode installs Wine's move-loop stand-in before opening the
   window. After opening it, held_close starts a drag and requests a
   close halfway through it. */
static void held_stand_in(void)
{
	*(void **)&held_own_default = dlsym(dlopen("user32.dll", RTLD_NOW), "DefWindowProcA");
	port_window_system_stand_in("DefWindowProcA", (void *)held_wine_default);
}

static void held_close(void)
{
	make_frame(320, 240, 320 * 4, 5);
	held_run(0, 3000, 4, 0);
	test_sleep(5000);
	test_check("close", "the program ended at the close", 0);
}

/* the window opened, with the default answers and the raw input that a PC gives (PC) or Wine: 1, or 0 when there is none.
   OWN: it has a thread of its own */
static int held_open(int pc, int own)
{
	struct port_window_status status;
	void *user = dlopen("user32.dll", RTLD_NOW);
	*(void **)&system_clip_now = dlsym(user, "GetClipCursor");
	*(void **)&system_send = dlsym(user, "SendMessageA");
	*(void **)&held_own_default = dlsym(user, "DefWindowProcA");
	if (system_clip_now)
		system_clip_now(&test_clip_free);
	port_window_system_stand_in("DefWindowProcA", pc ? (void *)held_pc_default : (void *)held_wine_default);
	port_window_system_stand_in("GetRawInputData", (void *)held_raw);
	make_frame(320, 240, 320 * 4, 5);
	held_turn();
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("held", own ? "the window opens with a thread of its own" :
		"with HALO2_PORT_WINDOW_THREAD=0 the window opens on the presenting thread",
		test_window != NULL && status.state == PORT_WINDOW_OPEN && status.own_thread == own);
	if (!test_window)
		return 0;
	if (system_get_focus() != test_window)
		system_set_focus(test_window);
	held_turn();
	test_sleep(200);
	test_clip_took = system_clip_now && system_clip_now(&test_clip_held) &&
		!same_rect(&test_clip_held, &test_clip_free);
	return 1;
}

/* held by its title bar, W and the left button down as it begins */
static void held_by_title(int pc, int own)
{
	struct port_window_status status;
	int i;
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	test_sleep(100);
	held_turn();
	test_check("held", "before the hold: W and the left button held", test_pad.left_y == 32767 &&
		test_pad.analog[7] == 255);
	held_run(0, 3000, 1, 0);
	held_note("the title bar");
	port_window_read_status(&status);
	test_check("held", "the title bar held: the system's loop ran (its own account of the thread, or the stand-in's), "
		"and the window counts one", (pc ? held_pc_loops == 1 : held.in_loop == 1) && status.loops == 1 &&
		!status.looping && status.loop_microseconds > 2000000 && status.loop_microseconds < 6000000);
	if (own)
	{
		test_check("held", "the title bar held 3 s: the frames go on (less than a second between any two)",
			held_longest < 1000 && status.loop_frames > 10);
		test_check("held", "and every read while the loop runs has nothing held", held.looping && !held_something);
	}
	else
		test_check("held", "the title bar held 3 s: the game stands still that long, as before",
			held_longest > 2700 && status.loop_frames == 0);
	test_check("held", "let go: no key and no button stays held, though the loop kept their releases", nothing_held());
	system_send(test_window, 0xff, 0, 1);
	test_sleep(20);
	held_turn();
	test_check("held", "and the mouse turns the view again, which it did not while it dragged the window",
		test_pad.right_x > 0);
	for (i = 0; i < 40 && !nothing_held(); i++)
		held_turn();
	if (test_clip_took)
		test_check("held", "the pointer is the player's during the hold, and the window's again after it",
			!held.clipped && held_waits_for_pointer() && status.captured == 1);
	else
		test_line("NOTE", "held", "the pointer's hold took no effect on this desktop");
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_Q, 1, 0);
	test_sleep(100);
	held_turn();
	test_check("held", "and the next key pressed counts (Q: B)", test_pad.analog[1] == 255);
	post_key(SCAN_Q, 0, 0);
	test_sleep(100);
	held_turn();
}

/* its system menu open, a key down as it opens and let go in it */
static void held_by_menu(int own)
{
	struct port_window_status status;
	post_key(SCAN_W, 1, 0);
	test_sleep(100);
	held_turn();
	held_run(1, 2000, 1, 0);
	held_note("the system menu");
	port_window_read_status(&status);
	test_check("held", "the system menu open: the system's loop ran, and the window counts it", held.in_loop == 2 &&
		status.loops == 2 && !status.looping);
	test_check("held", own ? "the menu open 2 s: the frames go on (less than a second between any two)" :
		"the menu open 2 s: the game stands still that long, as before", own ? held_longest < 1000 :
		held_longest > 1800);
	test_check("held", "the menu closed: no key stays held", nothing_held());
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_F, 0, 0);
}

/* the game's picture changes its size meanwhile: the window's thread, in the system's loop, is asked for the new size */
static void held_new_size(int own)
{
	if (own)
	{
		held_run(0, 2000, 2, 0);
		held_note("the title bar, the game's picture changing size");
		test_check("held", "a frame of another size while the title bar is held: the window has its size, and the "
			"picture, at once", held_resized == 2 && held_longest < 1000);
	}
	else
	{
		make_frame(160, 120, 160 * 4, 31);
		held_resized = 1;
		held_turn();
	}
}

/* a level's loading meanwhile (no frame, no read), and the window made larger in it */
static void held_loading(int own)
{
	struct port_window_status status;
	held.redrawn = -2;
	held_run(0, 3000, 3, 2500);
	held_note("the title bar, with the game loading for 2.5 s of it");
	port_window_read_status(&status);
	if (own)
	{
		test_check("held", "the game loading, and the window made smaller, uncovered and made larger while it is held: "
			"the last frame drawn again each time, by the window's own thread", held.redrawn == 0);
		test_check("held", "and in the whole run no stretch in which the window did not answer",
			status.unanswered_half_seconds == 0);
	}
	test_check("held", "after it: the frames go on, nothing held", nothing_held() && held_frames > 5 &&
		compare_window(160, 120, 160 * 4, 3) == 0);
}

/* dragged to a display of another scale; the full-screen key after it */
static void held_other_display(int own)
{
	held_run(0, 2000, 5, 0);
	held_note("the title bar, dragged to a display of another scale");
	test_check("held", own ? "dragged to a display of another scale, whose settings change: the size the system "
		"suggests taken within the drag, and the frames go on" : "dragged to a display of another scale, whose "
		"settings change: the size the system suggests taken within the drag", held.redrawn == 0 &&
		(!own || held_longest < 1000) && compare_window(160, 120, 160 * 4, 4) == 0 && nothing_held());
}

static void held_switches(int own)
{
	struct port_window_status status;
	int i;
	for (i = 0; i < 2; i++)
	{
		int turn;
		post_key(SCAN_F11, 1, 0);
		post_key(SCAN_F11, 0, 0);
		/* with the window's own thread while the game loads: no frame, no
		   read; else at the frames after it */
		if (own)
		{
			test_sleep(700);
			port_window_read_status(&status);
		}
		for (turn = 0; turn < 100 && !own; turn++)
		{
			held_turn();
			port_window_read_status(&status);
			if (status.fullscreen == !i && turn > 5)
				break;
		}
		test_check("held", i ? "and again leaves it, the window as it was" : own ? "after it the full-screen key fills "
			"the display, the game loading meanwhile" : "after it the full-screen key fills the display",
			status.fullscreen == !i && !(system_get_long(test_window, -16) & 0x00c00000) == !i &&
			(!i || client_is(640, 480)));
	}
}

static void mode_held(int pc)
{
	const char *setting = getenv("HALO2_PORT_WINDOW_THREAD");
	const int own = !(setting && strcmp(setting, "0") == 0);
	if (!held_open(pc, own))
		return;
	held_by_title(pc, own);
	held_by_menu(own);
	held_new_size(own);
	held_loading(own);
	held_other_display(own);
	held_switches(own);
}
