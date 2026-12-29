/* port/window/window_test_windows_close.h, part of window_test_windows.c.
   Test closing the window normally, while the player holds the title bar
   and while an overlay blocks the window thread indefinitely. */

#define TEST_STYLE_VISIBLE 0x10000000u
#define TEST_WINDOW_PROCEDURE_INDEX (-4)

enum
{
	CLOSE_POLL_MS = 10, CLOSE_MAX_POLLS = 6000,
	NORMAL_EXIT_WAIT_MS = 60000,
	STUCK_EXIT_LIMIT_SECONDS = 10, STUCK_EXIT_FALLBACK_MS = 20000
};

/* ---- The checks at the exit that a close starts ----

   close_exit_checks runs at that exit. By then the window must be hidden, the
   mouse released and the gamepad clear, even with W and the left button pressed
   before the close. The Windows runtime starts a separate thread for exit while
   the main thread continues. If that thread cannot start, the caller runs exit.

   The pointer's room is its clipping rectangle, the part of the desktop it may
   move in. test_clip_free is the room before the window opens. test_clip_held
   is the room while the window holds the pointer.

   When another program starts in the same Wine prefix, the display can
   briefly report zero size. The cursor's clipping rectangle can then stay
   empty even after a successful release. Record each ClipCursor call and
   read the rectangle immediately afterward. If the hold took effect and
   the exit read succeeds, an empty rectangle counts as a release and
   the test reports a MOMENT. */
static int (TEST_SYSTEM_CALL *system_clip_now)(struct test_rect *rect);
static int (TEST_SYSTEM_CALL *system_clip)(const struct test_rect *rect);
static struct test_rect test_clip_held, test_clip_free;
static int test_hold_took_effect;
static struct
{
	int calls, released, result, read; /* the last one: a release, its result, the read after it */
	struct test_rect room;
} test_clip_last;

/* the pointer's room: the system's answer, 0 for a read that failed */
static int read_room(struct test_rect *room)
{
	memset(room, 0, sizeof(*room));
	return system_clip_now && system_clip_now(room);
}

static int empty_room(const struct test_rect *room)
{
	return room->right <= room->left || room->bottom <= room->top;
}

static int TEST_SYSTEM_CALL counted_clip(const struct test_rect *rect)
{
	int result = system_clip(rect);
	test_clip_last.calls++;
	test_clip_last.released = rect == NULL;
	test_clip_last.result = result;
	test_clip_last.read = read_room(&test_clip_last.room);
	return result;
}

static void close_exit_checks(void)
{
	struct port_window_status status;
	struct test_rect clip;
	int32_t style = system_get_long(test_window, TEST_STYLE_INDEX);
	int read, clip_expanded;
	char text[400];
	port_window_read_status(&status);
	test_check("close", "at the exit after the close: the window closed and hidden at the close (its style; the "
		"status says so)", status.state == PORT_WINDOW_CLOSED && !(style & TEST_STYLE_VISIBLE) && status.hidden_at_close == 1);
	read = read_room(&clip);
	/* The new rectangle must contain the old one and extend beyond it
	   on at least one side. Wine's display size can change during the test.
	   An empty one is no hold of the window's either: a release cut while the
	   display read no size leaves it so. */
	clip_expanded = !same_rect(&clip, &test_clip_held) && clip.left <= test_clip_held.left &&
		clip.top <= test_clip_held.top && clip.right >= test_clip_held.right && clip.bottom >= test_clip_held.bottom;
	test_check("close", "at the exit after the close: the mouse let go (the window's last call for the pointer a "
		"release that worked, and the pointer no longer held in the window)",
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0 &&
		test_clip_last.released && test_clip_last.result &&
		(!test_hold_took_effect || (read && (clip_expanded || empty_room(&clip)))));
	if (!test_hold_took_effect)
		test_line("NOTE", "close", "the pointer's hold took no effect on this desktop; the capture's state is checked");
	else if (!read)
		test_line("NOTE", "close", "the read of the pointer's room at the exit failed: it says nothing of the hold");
	else if (empty_room(&clip))
		test_line("MOMENT", "display", "at the exit after the close: the pointer's room reads empty, cut while the "
			"display read no size");
	read_pad();
	test_check("close", "at the exit after the close: the game's read gives nothing held (W and the left button "
		"were down at the close)", nothing_held());
	snprintf(text, sizeof(text), "the pointer held in %ld,%ld-%ld,%ld before the close, in %ld,%ld-%ld,%ld at the "
		"exit (the read gave %d); free %ld,%ld-%ld,%ld before the window opened; the window's last of %d calls %s, gave "
		"%d, the room then %ld,%ld-%ld,%ld (the read gave %d)", (long)test_clip_held.left, (long)test_clip_held.top,
		(long)test_clip_held.right, (long)test_clip_held.bottom, (long)clip.left, (long)clip.top, (long)clip.right,
		(long)clip.bottom, read, (long)test_clip_free.left, (long)test_clip_free.top, (long)test_clip_free.right,
		(long)test_clip_free.bottom, test_clip_last.calls, test_clip_last.released ? "a release" : "a hold",
		test_clip_last.result, (long)test_clip_last.room.left, (long)test_clip_last.room.top,
		(long)test_clip_last.room.right, (long)test_clip_last.room.bottom, test_clip_last.read);
	test_line("NOTE", "close", text);
}

/* These two are in window_test_windows_held.h: the stand-in for the move loop,
   and a close halfway through a hold of the title bar. */
static void held_stand_in(void);
static void held_close(void);
/* Open the window, press W and the left button, then close the window.
   close_exit_checks runs at the exit that follows. With in_hold set, the close
   comes while the title bar is held. If the program is still there after the
   wait at the end, that is a failed check. */
static void mode_close(int in_hold)
{
	struct port_window_status status;
	int i, ready;
	void *user = dlopen("user32.dll", RTLD_NOW);
	/* the pointer's room with no hold: before the window opens (a new
	   shown window takes the focus, and with it the mouse) */
	*(void **)&system_clip_now = dlsym(user, "GetClipCursor");
	*(void **)&system_clip = dlsym(user, "ClipCursor");
	read_room(&test_clip_free);
	port_window_system_stand_in("ClipCursor", (void *)counted_clip);
	if (in_hold)
		held_stand_in();
	present_test_frame();
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("close", "the window is open", status.state == PORT_WINDOW_OPEN && test_window != NULL);
	if (!test_window)
		return;
	focus_test_window(NULL);
	post_key(SCAN_W, 1, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	/* (the window's own thread takes the input when it comes to it) */
	i = 0;
	do
	{
		read_pad();
		port_window_read_status(&status);
		ready = status.focused == 1 && status.captured == 1 && w_and_left_held();
		test_sleep(CLOSE_POLL_MS);
	} while (!ready && ++i < CLOSE_MAX_POLLS);
	test_check("close", "before the close: focused, the mouse captured, W and the left button held",
		ready && (system_get_long(test_window, TEST_STYLE_INDEX) & TEST_STYLE_VISIBLE) != 0);
	test_hold_took_effect = read_room(&test_clip_held) && !empty_room(&test_clip_held) &&
		!same_rect(&test_clip_held, &test_clip_free);
	atexit(close_exit_checks);
	if (in_hold)
	{
		/* held_close checks that the title-bar move loop is running
		   just before posting PORT_SYSTEM_CLOSE. */
		held_close();
		return;
	}
	system_post(test_window, PORT_SYSTEM_CLOSE, 0, 0);
	present_test_frame();
	/* the run must be over before this ends */
	test_sleep(NORMAL_EXIT_WAIT_MS);
	test_check("close", "the program ended at the close", 0);
}

/* ---- Exit while an overlay blocks the window thread ----

   The overlay forwards every message except MESSAGE_STUCK, which it
   never returns from. Check that the main thread can still call
   port_window_end() and reach the exit handler within ten seconds. */
#define MESSAGE_STUCK 0x7ffe
typedef intptr_t (TEST_SYSTEM_CALL *window_procedure)(void *window, uint32_t message, uintptr_t wparam,
	intptr_t lparam);
static window_procedure own_procedure;
static intptr_t (TEST_SYSTEM_CALL *call_procedure)(window_procedure procedure, void *window, uint32_t message,
	uintptr_t wparam,
	intptr_t lparam);
static volatile int thread_stuck;
static double stuck_from;

static intptr_t TEST_SYSTEM_CALL overlay_procedure(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	while (message == MESSAGE_STUCK)
	{
		thread_stuck = 1;
		test_sleep(1000);
	}
	return call_procedure(own_procedure, window, message, wparam, lparam);
}

static void stuck_exit_checks(void)
{
	const double seconds = test_now() - stuck_from;
	char text[200];
	snprintf(text, sizeof(text),
		"at the exit after the close: the window's thread stands in another program's hook for good, "
		"and the program came to its end all the same (after %.1f s)", seconds);
	test_check("close", text, seconds < STUCK_EXIT_LIMIT_SECONDS);
}

static void mode_close_stuck(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW);
	int32_t (TEST_SYSTEM_CALL *set_long)(void *window, int index, int32_t value);
	*(void **)&call_procedure = dlsym(user, "CallWindowProcA");
	*(void **)&set_long = dlsym(user, "SetWindowLongA");
	present_test_frame();
	test_window = find_test_window();
	test_check("close", "the window is open", test_window != NULL);
	if (!test_window)
		return;
	own_procedure = (window_procedure)system_get_long(test_window, TEST_WINDOW_PROCEDURE_INDEX);
	set_long(test_window, TEST_WINDOW_PROCEDURE_INDEX, (int32_t)overlay_procedure);
	system_post(test_window, MESSAGE_STUCK, 0, 0);
	while (!thread_stuck)
		test_sleep(CLOSE_POLL_MS);
	atexit(stuck_exit_checks);
	stuck_from = test_now();
	port_window_end();
	test_sleep(STUCK_EXIT_FALLBACK_MS);
	test_check("close", "the program ended at the close", 0);
}
