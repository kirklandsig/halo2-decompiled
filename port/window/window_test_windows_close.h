/* port/window/window_test_windows_close.h: a part of window_test_windows.c, the
   player's close, and one while the window's thread is held for good by another
   program. */

/* the close: the start-up's exit, on a thread of its own, runs the
   exit-time functions while this program's main thread goes on (as the
   game's would), so the window is done with first. Checked in an exit-time
   function of the test's, registered before the close: the window hidden
   (its style), the pointer no longer held in the window (where the hold
   took effect on this desktop), the mouse let go, and the gamepad's state
   at a read nothing held (a key and a button were down at the close).

   The pointer's room under Wine. While another program of the prefix
   starts, the display reads no size for a moment, and Wine then cuts the
   pointer's room to nothing (0,0-0,0) and leaves it so when the display
   has its size again: also a room the window let go of before (README.md,
   "Full screen and the display's size"). So the window's own calls are
   counted here as it makes them, with the room read right after each; and
   an empty room at the exit is no answer to whether the pointer is let go:
   the check fails and says that it met such a moment, and test.py runs the
   mode again */
static int (TEST_SYSTEM_CALL *system_clip_now)(struct test_rect *rect);
static int (TEST_SYSTEM_CALL *system_clip)(const struct test_rect *rect);
static struct test_rect test_clip_held, test_clip_free;
static int test_clip_took;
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
	int32_t style = system_get_long(test_window, -16);
	int read, wider;
	char text[400];
	port_window_read_status(&status);
	test_check("close", "at the exit after the close: the window closed and hidden at the close (its style; the "
		"status says so)", status.state == PORT_WINDOW_CLOSED && !(style & 0x10000000) && status.hidden_at_close == 1);
	read = read_room(&clip);
	/* the pointer's room after: not the window's any more, and larger
	   (the whole display; its size is not compared, since another
	   program of Wine's in the same prefix can change the display's
	   size the desktop reads) */
	wider = !same_rect(&clip, &test_clip_held) && clip.left <= test_clip_held.left &&
		clip.top <= test_clip_held.top && clip.right >= test_clip_held.right && clip.bottom >= test_clip_held.bottom;
	test_check("close", "at the exit after the close: the mouse let go (the window's last call for the pointer a "
		"release that worked, and the pointer no longer held in the window)",
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0 &&
		test_clip_last.released && test_clip_last.result && (!test_clip_took || (read && wider)));
	if (!test_clip_took)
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

static void held_stand_in(void);
static void held_close(void);
static void mode_close(int in_hold)
{
	struct port_window_status status;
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
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	if (in_hold)
		test_sleep(200); /* the window's own thread takes them as they come */
	read_pad();
	port_window_read_status(&status);
	test_check("close", "before the close: focused, the mouse captured, W and the left button held",
		status.focused == 1 && status.captured == 1 && test_pad.left_y == 32767 && test_pad.analog[7] == 255 &&
		(system_get_long(test_window, -16) & 0x10000000) != 0);
	test_clip_took = read_room(&test_clip_held) && !empty_room(&test_clip_held) &&
		!same_rect(&test_clip_held, &test_clip_free);
	atexit(close_exit_checks);
	if (in_hold)
	{
		/* closed (from the task bar, by Alt+F4 in another way) while the
		   title bar is held: inside the system's own loop */
		held_close();
		return;
	}
	system_post(test_window, MESSAGE_CLOSE, 0, 0);
	present_test_frame();
	/* the run must be over before this ends */
	test_sleep(5000);
	test_check("close", "the program ended at the close", 0);
}

/* ---- the window's thread held for good ----

   An overlay puts a procedure of its own before the window's, which runs on the window's
   thread and may never return. The game's thread ends the window then as at any other time,
   and the program must still come to its end. */
#define MESSAGE_STUCK 0x7ffe
typedef intptr_t (TEST_SYSTEM_CALL *window_procedure)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static window_procedure own_procedure;
static intptr_t (TEST_SYSTEM_CALL *call_procedure)(window_procedure procedure, void *window, uint32_t message, uintptr_t wparam,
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
	snprintf(text, sizeof(text), "at the exit after the close: the window's thread stands in another program's hook for good, "
		"and the program came to its end all the same (after %.1f s)", seconds);
	test_check("close", text, seconds < 10);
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
	own_procedure = (window_procedure)system_get_long(test_window, -4);
	set_long(test_window, -4, (int32_t)overlay_procedure);
	system_post(test_window, MESSAGE_STUCK, 0, 0);
	while (!thread_stuck)
		test_sleep(10);
	atexit(stuck_exit_checks);
	stuck_from = test_now();
	port_window_end();
	test_sleep(20000);
	test_check("close", "the program ended at the close", 0);
}
