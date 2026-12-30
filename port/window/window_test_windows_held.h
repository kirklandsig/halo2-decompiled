/* port/window/window_test_windows_held.h tests how the game responds
   while the player holds the title bar or opens the system menu.
   It is part of window_test_windows.c. See docs/desktops.md,
   "Held by its title bar".

   Start at mode_held for the sequence of tests. See held_run for the
   game's frames and reads and held_player for the player's actions.
   The close test enters through held_close.

   Windows runs its own message loop on the thread that owns the window.
   A helper thread starts and ends the drag or menu. Meanwhile the test
   tries to present frames and read the gamepad. Check that the game
   continues when the window has its own thread and stalls when the
   presenting thread owns the window.

   The test waits for the system's loop before timing the hold.
   It also waits for the window's own thread to finish its work.
   These waits let a busy PC take longer to run the same test. */

enum { HELD_WAIT_MS = 60000, HELD_POLL_MS = 10, HELD_POLL_ATTEMPTS = HELD_WAIT_MS / HELD_POLL_MS };

/* What happens halfway through a hold. */
enum held_action
{
	HELD_INPUT = 1, HELD_FRAME_CHANGE, HELD_REPAINT, HELD_CLOSE, HELD_DISPLAY_CHANGE
};

enum held_loop { HELD_NO_LOOP, HELD_MOVE_LOOP, HELD_MENU_LOOP };

static struct
{
	int menu;                /* the system menu, else the title bar */
	unsigned milliseconds;   /* the hold */
	enum held_action action;
	/* Set by held_player for held_run. begun: the system's loop runs, or a
	   minute passed without it. half: the action halfway through is over.
	   done: the hold is let go. */
	volatile int begun, half, done;
	/* At the midpoint, in_loop is the system's report and looping is the
	   window's. clipped says whether the window confines the pointer. */
	enum held_loop in_loop;
	int looping, clipped;
	int check_errors;        /* failed repaint or display size checks */
	/* Times from system_ticks() in milliseconds. The timed hold begins
	   when the loop is detected or the wait for it expires. */
	uint32_t posted, from, to; /* command posted, timed hold begun, release posted */
	int loops_before;        /* held_pc_loops just before the command */
} held;
/* Time after the read following the last successful frame (0: none to
   count from) and the longest gap between such readings, both in
   milliseconds of system_ticks(). */
static uint32_t held_last_shown, held_longest;
static unsigned long held_frames;
static int held_reads_with_input; /* reads with something held while the loop ran */
static int held_new_frame; /* the game's frames are 160 x 120, else 320 x 240 */
/* held_run tells held_player whether the new frame appeared during the hold. */
static volatile enum { HELD_SIZE_PENDING, HELD_SIZE_MISSED, HELD_SIZE_SHOWN } held_frame_result;
static int held_pc_loops;  /* the stand-in's loops (held_pc_default) */

/* Return the loop Windows reports for the window's thread.
   HELD_NO_LOOP also covers a failed query. */
static enum held_loop held_loop_of(void *window)
{
	enum { TEST_THREAD_MOVE_SIZE = 2, TEST_THREAD_MENU = 4 };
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
		return HELD_NO_LOOP;
	if (thread.flags & TEST_THREAD_MOVE_SIZE)
		return HELD_MOVE_LOOP;
	return thread.flags & TEST_THREAD_MENU ? HELD_MENU_LOOP : HELD_NO_LOOP;
}

/* the window sees that the program runs under Wine (held_open) */
static int held_on_wine;

/* Checks whether the pointer is confined to the inside of the window.
   Under Wine the window takes one pixel less of its width. Wine can drag
   it past the top left of the display, where the system clips the
   rectangle to the display. Check both corner conversions here.
   pc_inside converts only the origin and ignores conversion failures. */
static int held_pointer(void)
{
	static int (TEST_SYSTEM_CALL *to_screen)(void *window, int32_t *point);
	struct test_rect clip, inside;
	if (!to_screen)
		*(void **)&to_screen = dlsym(dlopen("user32.dll", RTLD_NOW), "ClientToScreen");
	if (!read_room(&clip) || !system_client(test_window, &inside) ||
		!to_screen(test_window, &inside.left) || !to_screen(test_window, &inside.right))
		return 0;
	inside.left = inside.left < 0 ? 0 : inside.left;
	inside.top = inside.top < 0 ? 0 : inside.top;
	inside.right -= held_on_wine;
	return same_rect(&clip, &inside);
}

/* the window's inside made black, as where another window lay over it */
static void held_wipe(void)
{
	enum { TEST_BLACKNESS = 0x42 };
	static int (TEST_SYSTEM_CALL *fill)(void *dc, int x, int y, int width, int height, uint32_t how);
	void *dc = system_get_dc(test_window);
	*(void **)&fill = dlsym(dlopen("gdi32.dll", RTLD_NOW), "PatBlt");
	fill(dc, 0, 0, 160, 120, TEST_BLACKNESS);
	system_release_dc(test_window, dc);
}

/* Return true while the window counts a move or menu loop in progress. */
static int held_window_reports_loop(void)
{
	struct port_window_status status;
	port_window_read_status(&status);
	return status.looping;
}

/* Return true if the window or Windows reports a loop in progress,
   or if the stand-in has started a loop since the hold began.
   The stand-in's count still shows the loop after it ends. */
static int held_loop_runs(void)
{
	return held_window_reports_loop() || held_loop_of(test_window) || held_pc_loops != held.loops_before;
}

/* Return the number of pixels that differ from the scaled frame,
   or -1 if the window cannot be read. If the window has its own
   thread, retry up to 600 times with 100 ms between comparisons
   to give it time to draw. Otherwise it draws nothing during the
   hold, so check once. The test ignores that result. */
static long held_wrong_pixels(int width, int height, int scale)
{
	enum { REPAINT_POLL_MS = 100 };
	struct port_window_status status;
	int waited;
	long wrong;
	port_window_read_status(&status);
	for (waited = 0; ; waited += REPAINT_POLL_MS)
	{
		wrong = compare_window(width, height, width * 4, scale);
		if (!wrong || !status.own_thread || waited >= HELD_WAIT_MS)
			return wrong;
		test_sleep(REPAINT_POLL_MS);
	}
}

/* The system commands that begin a hold. TEST_MOVE_BY_TITLE and
   TEST_OPEN_SYSTEM_MENU include the click location in their low four bits.
   TEST_COMMAND_MOVE is the move command without it, for held_is_move.
   TEST_CLICK_POSITION is the pointer's position, sent with the command. */
enum
{
	TEST_COMMAND_MOVE = 0xf010,
	TEST_MOVE_BY_TITLE = 0xf012, TEST_OPEN_SYSTEM_MENU = 0xf093,
	TEST_CLICK_POSITION = 0x00200020 /* x = 32, y = 32 */
};

/* Record the loop and pointer at the midpoint, then perform the selected
   action. For a frame change, signal held_run and wait for its result. */
static void held_act_halfway(void)
{
	int i;
	held.looping = held_window_reports_loop();
	held.in_loop = held_loop_of(test_window);
	held.clipped = held_pointer();
	if (held.action == HELD_INPUT)
	{
		/* Post W up and D down through the loop. Wine's move loop passes
		   on the release, while the PC stand-in consumes both messages.
		   Send F down and mouse motion directly to exercise input that
		   reaches the window during the hold. */
		post_key(SCAN_W, 0, 0);
		post_key(SCAN_D, 1, 0);
		system_send(test_window, PORT_SYSTEM_KEY_DOWN, 0, key_message_bits(SCAN_F, 1, 0, 0));
		system_send(test_window, PORT_SYSTEM_INPUT, 0, 1);
	}
	else if (held.action == HELD_DISPLAY_CHANGE)
	{
		/* the system's message of a display of another scale, with the
		   place it suggests, sent within the drag; then the display's
		   settings change */
		struct test_rect to = {0, 0, 640, 480};
		system_adjust(&to, (uint32_t)system_get_long(test_window, TEST_STYLE_INDEX), 0, 0);
		to.right -= to.left, to.bottom -= to.top, to.left = to.top = 0;
		system_send(test_window, PORT_SYSTEM_DENSITY_CHANGE, 144u << 16 | 144u, (intptr_t)&to);
		system_send(test_window, PORT_SYSTEM_DISPLAY_CHANGE, TEST_BITS_PER_PIXEL, 768 << 16 | 1024);
		for (i = 0; i < HELD_POLL_ATTEMPTS && !client_is(640, 480); i++)
			test_sleep(HELD_POLL_MS);
		held.check_errors = !client_is(640, 480);
	}
	else if (held.action == HELD_REPAINT)
	{
		/* smaller (nothing of the window is uncovered), its inside
		   wiped, then larger. With its own thread the window draws
		   the last frame again each time. */
		drag_inside(160, 120);
		held.check_errors = held_wrong_pixels(160, 120, 1) != 0;
		held_wipe();
		held.check_errors += compare_window(160, 120, 160 * 4, 1) <= 0;
		system_invalidate(test_window, NULL, 1);
		held.check_errors += held_wrong_pixels(160, 120, 1) != 0;
		drag_inside(480, 360);
		held.check_errors += held_wrong_pixels(160, 120, 3) != 0;
	}
	else if (held.action == HELD_CLOSE)
	{
		/* Report a missed hold before the close ends the program.
		   Close even on failure so the exit checks can still run. */
		test_check("close", "the title-bar move loop is running when the player posts the close",
			held.in_loop == HELD_MOVE_LOOP && held.looping);
		system_post(test_window, PORT_SYSTEM_CLOSE, 0, 0);
	}
	held.half = 1;
	if (held.action == HELD_FRAME_CHANGE)
		for (i = 0; i < 2 * HELD_POLL_ATTEMPTS && held_frame_result == HELD_SIZE_PENDING; i++)
			test_sleep(HELD_POLL_MS);
}

/* Act as the player, on a thread of its own. Begin the drag or open the
   menu, wait for the system's loop, act halfway through and let go. */
static void *held_player(void *unused)
{
	int i;
	(void)unused;
	held.loops_before = held_pc_loops;
	held.posted = system_ticks();
	system_post(test_window, PORT_SYSTEM_COMMAND, held.menu ? TEST_OPEN_SYSTEM_MENU : TEST_MOVE_BY_TITLE,
		TEST_CLICK_POSITION);
	/* the hold lasts from when the system's loop has the thread */
	for (i = 0; i < HELD_POLL_ATTEMPTS && !held_loop_runs(); i++)
		test_sleep(HELD_POLL_MS);
	held.from = system_ticks();
	held.begun = 1;
	test_sleep(held.milliseconds / 2);
	held_act_halfway();
	test_sleep(held.milliseconds - held.milliseconds / 2);
	if (held.menu)
	{
		system_post(test_window, MESSAGE_CANCEL_MODE, 0, 0); /* the menu called off, then escape */
		pc_post(TEST_VIRTUAL_ESCAPE, SCAN_ESCAPE, 1);
		pc_post(TEST_VIRTUAL_ESCAPE, SCAN_ESCAPE, 0);
	}
	else
		system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, TEST_CLICK_POSITION);
	held.to = system_ticks();
	held.done = 1;
	return NULL;
}

/* the raw input's data: the mouse moved 40 to the right */
static uint32_t TEST_SYSTEM_CALL held_raw(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	return copy_mouse_report(data, *size, 0, 40, 0);
}

/* a frame and a read, as the game's turn; the longest time between two
   frames kept */
static void held_turn(void)
{
	uint32_t now;
	int shown = show_frame(held_new_frame ? 160 : 320, held_new_frame ? 120 : 240,
		held_new_frame ? 160 * 4 : 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	read_pad();
	now = system_ticks();
	if (shown)
	{
		if (held_last_shown && now - held_last_shown > held_longest)
			held_longest = now - held_last_shown;
		held_last_shown = now;
		held_frames++;
	}
	if (held_window_reports_loop() && held.begun && !held.done && !nothing_held())
		held_reads_with_input++;
	test_sleep(8);
}

/* the game's turns until something is so, for a minute at most */
#define HELD_TURNS_UNTIL(what) \
	do \
	{ \
		uint32_t since = system_ticks(); \
		while (!(what) && system_ticks() - since < HELD_WAIT_MS) \
			held_turn(); \
	} while (0)

/* Change the game's frame size and look for the scaled picture before the player lets go. */
static void held_resize_frame(void)
{
	enum { MAX_TURNS = 3000 };
	int turn, shown = 0;
	make_frame(160, 120, 160 * 4, 31);
	held_new_frame = 1;
	for (turn = 0; turn < MAX_TURNS && !shown; turn++)
	{
		held_turn();
		shown = held_window_reports_loop() && client_is(320, 240) && compare_window(160, 120, 160 * 4, 2) == 0;
	}
	held_frame_result = shown ? HELD_SIZE_SHOWN : HELD_SIZE_MISSED;
	held_last_shown = 0;
}

/* Runs the game's frames and reads while held_player holds the title bar or system menu.
   A nonzero pause simulates loading. If the presenting thread gets another turn more than
   half a second into the hold, it stops frames and reads for at least that many milliseconds.
   It then waits up to another minute for the repaint checks to finish. */
static void held_run(int menu, unsigned milliseconds, enum held_action action, unsigned pause)
{
	/* Give held_loading more than five chances to show a frame even if
	   the presenting thread was blocked for the entire hold. */
	enum { TURNS_AFTER_RELEASE = 12, PAUSE_AFTER_MS = 500 };
	pthread_t thread;
	int i;
	memset(&held, 0, sizeof(held));
	held.menu = menu;
	held.milliseconds = milliseconds;
	held.action = action;
	held_last_shown = held_longest = 0;
	held_frames = 0;
	held_reads_with_input = 0;
	held_turn();
	pthread_create(&thread, NULL, held_player, NULL);
	while (!held.done)
	{
		if (pause && held.begun && system_ticks() - held.from > PAUSE_AFTER_MS)
		{
			test_sleep(pause);
			/* Wait for held_player to finish the repaint checks. */
			for (i = 0; i < HELD_POLL_ATTEMPTS && !held.half; i++)
				test_sleep(HELD_POLL_MS);
			held_last_shown = 0; /* the game's own pause, not the window's */
			pause = 0;
		}
		if (action == HELD_FRAME_CHANGE && held.half && held_frame_result == HELD_SIZE_PENDING)
			held_resize_frame();
		held_turn();
	}
	pthread_join(thread, NULL);
	for (i = 0; i < TURNS_AFTER_RELEASE; i++)
		held_turn();
	HELD_TURNS_UNTIL(!held_loop_of(test_window) && !held_window_reports_loop());
}

/* Return true for any move command, regardless of the click location. */
static int held_is_move(uint32_t message, uintptr_t wparam)
{
	return message == PORT_SYSTEM_COMMAND && (wparam & TEST_COMMAND_MASK) == TEST_COMMAND_MOVE;
}

/* Simulate a PC's move loop. A stationary press on the title bar blocks
   the window thread for 500 ms. Then the loop consumes queued key and
   mouse messages, including releases, until the left button comes up.
   Other commands go to the system's default procedure. */
static intptr_t (TEST_SYSTEM_CALL *held_own_default)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static intptr_t TEST_SYSTEM_CALL held_pc_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	static intptr_t (TEST_SYSTEM_CALL *dispatch)(const struct test_message *message);
	enum { FIRST_MOUSE_MESSAGE = 0x200, LAST_MOUSE_MESSAGE = 0x20e };
	struct test_message next;
	if (!held_is_move(message, wparam))
		return held_own_default(window, message, wparam, lparam);
	*(void **)&dispatch = dlsym(dlopen("user32.dll", RTLD_NOW), "DispatchMessageA");
	test_sleep(500);
	held_pc_loops++;
	system_send(window, PORT_SYSTEM_MOVE_BEGINS, 0, 0);
	while (system_wait(&next, NULL, 0, 0) > 0 && next.message != PORT_SYSTEM_LEFT_UP)
		if (!(next.message >= PORT_SYSTEM_KEYS_FIRST && next.message <= PORT_SYSTEM_KEYS_LAST) &&
			!(next.message >= FIRST_MOUSE_MESSAGE && next.message <= LAST_MOUSE_MESSAGE))
			dispatch(&next);
	system_send(window, PORT_SYSTEM_MOVE_ENDS, 0, 0);
	return 0;
}

/* Run Wine's default window procedure with the left mouse button marked
   down during a move. Pass other messages through unchanged.
   Wine's move loop checks the thread's keyboard state for the button.
   This desktop refuses the input calls that would press it. */
static intptr_t TEST_SYSTEM_CALL held_wine_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	static int (TEST_SYSTEM_CALL *set_keys)(const unsigned char *keys);
	unsigned char keys[256];
	intptr_t answer;
	if (!held_is_move(message, wparam))
		return held_own_default(window, message, wparam, lparam);
	*(void **)&set_keys = dlsym(dlopen("user32.dll", RTLD_NOW), "SetKeyboardState");
	memset(keys, 0, sizeof(keys));
	keys[TEST_VIRTUAL_MOUSE_LEFT] = 0x80;
	set_keys(keys);
	answer = held_own_default(window, message, wparam, lparam);
	keys[TEST_VIRTUAL_MOUSE_LEFT] = 0;
	set_keys(keys);
	return answer;
}

/* Keep presenting frames and reading the gamepad until the system
   confines the pointer to the window again or a minute passes.
   Return true if the pointer is confined at the final check.
   The window checks the pointer a few times a second. */
static int held_waits_for_pointer(void)
{
	HELD_TURNS_UNTIL(held_pointer());
	return held_pointer();
}

/* Keep presenting frames and reading the gamepad until the window
   reports mouse capture again or a minute passes. Return true if
   the last report shows capture. The window's own thread can take
   the mouse after the game resumes. */
static int held_captures(void)
{
	struct port_window_status status;
	HELD_TURNS_UNTIL((port_window_read_status(&status), status.captured == 1));
	return status.captured == 1;
}

static void held_note(const char *what)
{
	struct port_window_status status;
	char text[300];
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "%s, held %.1f s: %lu frames, the longest time between two %.3f s; the system's loop "
		"%s; the window's count %lu loops, %.3f s, %lu frames shown meanwhile; %lu messages on the window's own thread, "
		"%.3f ms", what, (held.to - held.from) / 1000.0, held_frames, held_longest / 1000.0,
		held.in_loop == HELD_MOVE_LOOP ? "a move" : held.in_loop == HELD_MENU_LOOP ? "a menu" : "not seen", status.loops,
		status.loop_microseconds / 1e6, status.loop_frames,
		status.thread_messages[PORT_WINDOW_MESSAGE_INPUT] + status.thread_messages[PORT_WINDOW_MESSAGE_WINDOW] +
			status.thread_messages[PORT_WINDOW_MESSAGE_OTHER],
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
	held_run(0, 3000, HELD_CLOSE, 0);
	test_sleep(5000);
	test_check("close", "the program ended at the close", 0);
}

/* Open the window and return 1 if the test finds it, or 0 otherwise.
   If pc is set, simulate the PC's move loop. Otherwise use Wine's loop.
   Both use the same simulated raw mouse input. Check that the window
   has its own thread if own is set and uses the presenting thread otherwise. */
static int held_open(int pc, int own)
{
	struct port_window_status status;
	void *user = dlopen("user32.dll", RTLD_NOW);
	*(void **)&system_clip_now = dlsym(user, "GetClipCursor");
	*(void **)&system_send = dlsym(user, "SendMessageA");
	*(void **)&held_own_default = dlsym(user, "DefWindowProcA");
	read_room(&test_clip_free);
	port_window_system_stand_in("DefWindowProcA", pc ? (void *)held_pc_default : (void *)held_wine_default);
	port_window_system_stand_in("GetRawInputData", (void *)held_raw);
	if (pc)
		port_window_system_stand_in("wine_get_version", PORT_WINDOW_SYSTEM_LACKS);
	held_on_wine = !pc && dlsym(dlopen("ntdll.dll", RTLD_NOW), "wine_get_version") != NULL;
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
	for (unsigned waited = 0; waited < 10000; waited += HELD_POLL_MS)
	{
		test_hold_took_effect = read_room(&test_clip_held) && !same_rect(&test_clip_held, &test_clip_free);
		if (test_hold_took_effect)
			break;
		test_sleep(HELD_POLL_MS);
	}
	return 1;
}

/* held by its title bar, W and the left button down as it begins */
static void held_by_title(int pc, int own)
{
	struct port_window_status status;
	int i;
	post_key(SCAN_W, 1, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	HELD_TURNS_UNTIL(w_and_left_held());
	test_check("held", "before the hold: W and the left button held", w_and_left_held());
	held_run(0, 3000, HELD_INPUT, 0);
	held_note("the title bar");
	port_window_read_status(&status);
	test_check("held", "the title bar held: the system's loop ran (its own account of the thread, or the stand-in's), "
		"and the window counts one", (pc ? held_pc_loops == 1 : held.in_loop == HELD_MOVE_LOOP) && status.loops == 1 &&
		!status.looping && status.loop_microseconds > 2000000 &&
		status.loop_microseconds < 1000.0 * (system_ticks() - held.posted + 50));
	if (own)
	{
		test_check("held", "the title bar held 3 s: the frames go on (no two of them so far apart as the hold is long)",
			held_longest < 2000 && status.loop_frames > 10);
		test_check("held", "and every read while the loop runs has nothing held", held.looping && !held_reads_with_input);
	}
	else
		test_check("held", "the title bar held 3 s: the game stands still that long, as before",
			held_longest > 2700 && status.loop_frames == 0);
	test_check("held", "let go: no key and no button stays held, though the loop kept their releases", nothing_held());
	/* (again until a read falls into the time of a motion) */
	for (i = 0; i < 3000 && test_pad.right_x <= 0; i++)
	{
		system_send(test_window, PORT_SYSTEM_INPUT, 0, 1);
		held_turn();
	}
	test_check("held", "and the mouse turns the view again, which it did not while it dragged the window",
		test_pad.right_x > 0);
	for (i = 0; i < 40 && !nothing_held(); i++)
		held_turn();
	if (test_hold_took_effect)
		test_check("held", "the pointer is the player's during the hold, and the window's again after it",
			!held.clipped && held_waits_for_pointer() && held_captures());
	else
		test_line("NOTE", "held", "the pointer's hold took no effect on this desktop");
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_Q, 1, 0);
	HELD_TURNS_UNTIL(test_pad.analog[PAD_B] == 255);
	test_check("held", "and the next key pressed counts (Q: B)", test_pad.analog[PAD_B] == 255);
	post_key(SCAN_Q, 0, 0);
	HELD_TURNS_UNTIL(test_pad.analog[PAD_B] == 0);
}

/* its system menu open, a key down as it opens and let go in it */
static void held_by_menu(int own)
{
	struct port_window_status status;
	post_key(SCAN_W, 1, 0);
	HELD_TURNS_UNTIL(test_pad.left_y == 32767);
	held_run(1, 2000, HELD_INPUT, 0);
	held_note("the system menu");
	port_window_read_status(&status);
	test_check("held", "the system menu open: the system's loop ran, and the window counts it",
		held.in_loop == HELD_MENU_LOOP && status.loops == 2 && !status.looping);
	test_check("held", own ? "the menu open 2 s: the frames go on (no two of them so far apart as it is open)" :
		"the menu open 2 s: the game stands still that long, as before", own ? held_longest < 1400 :
		held_longest > 1800);
	test_check("held", "the menu closed: no key stays held", nothing_held());
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_F, 0, 0);
}

/* With a thread of its own the window gets the new picture size during the hold, otherwise without a hold. */
static void held_new_size(int own)
{
	if (own)
	{
		held_run(0, 2000, HELD_FRAME_CHANGE, 0);
		held_note("the title bar, the game's picture changing size");
		test_check("held", "a frame of another size while the title bar is held: the window takes its size, and "
			"has the picture, before it is let go", held_frame_result == HELD_SIZE_SHOWN && held_longest < 1400);
	}
	else
	{
		make_frame(160, 120, 160 * 4, 31);
		held_new_frame = 1;
		held_turn();
	}
}

/* a level's loading meanwhile (no frame, no read), and the window made larger in it */
static void held_loading(int own)
{
	struct port_window_status status;
	held_run(0, 3000, HELD_REPAINT, 2500);
	held_note("the title bar, with the game loading for 2.5 s of it");
	port_window_read_status(&status);
	if (own)
	{
		test_check("held", "the game loading, and the window made smaller, uncovered and made larger while it is held: "
			"the last frame drawn again each time, by the window's own thread", held.check_errors == 0);
		test_check("held", "and in the whole run no stretch in which the window did not answer (none of two seconds, "
			"and the game loads for more)", status.unanswered_longest_microseconds < 2000000);
	}
	test_check("held", "after it: the frames go on, nothing held", nothing_held() && held_frames > 5 &&
		compare_window(160, 120, 160 * 4, 3) == 0);
}

/* Drag the window to a display of another scale whose settings change
   during the drag. Check that the window takes the size the system suggests. */
static void held_other_display(int own)
{
	held_run(0, 2000, HELD_DISPLAY_CHANGE, 0);
	held_note("the title bar, dragged to a display of another scale");
	test_check("held", own ? "dragged to a display of another scale, whose settings change: the size the system "
		"suggests taken within the drag, and the frames go on" : "dragged to a display of another scale, whose "
		"settings change: the size the system suggests taken within the drag", held.check_errors == 0 &&
		(!own || held_longest < 1400) && compare_window(160, 120, 160 * 4, 4) == 0 && nothing_held());
}

/* Press F11 twice after the holds. Check that the first press fills the
   display and the second brings the window back. With a thread of its own
   the window must switch while the game sends no frame and makes no read. */
static void held_switches(int own)
{
	struct port_window_status status;
	int i;
	for (i = 0; i < 2; i++)
	{
		int turn;
		post_key_tap(SCAN_F11);
		if (own)
		{
			for (turn = 0, status.fullscreen = i; turn < HELD_POLL_ATTEMPTS && status.fullscreen == i; turn++)
			{
				test_sleep(HELD_POLL_MS);
				port_window_read_status(&status);
			}
		}
		else
		{
			for (turn = 0; turn < 100; turn++)
			{
				held_turn();
				port_window_read_status(&status);
				if (status.fullscreen == !i && turn > 5)
					break;
			}
		}
		test_check("held", i ? "and again leaves it, the window as it was" : own ? "after it the full-screen key fills "
			"the display, the game loading meanwhile" : "after it the full-screen key fills the display",
			status.fullscreen == !i && !(system_get_long(test_window, TEST_STYLE_INDEX) & TEST_STYLE_CAPTION) == !i &&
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
