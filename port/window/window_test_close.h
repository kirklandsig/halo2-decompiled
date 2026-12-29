/* port/window/window_test_close.h tests how the window closes, handles
   signals and processes events during a long frame in window_test.cpp.

   Start with mode_close for a close or quit that ends the program.
   mode_close_handler checks the window after the interrupt handler returns.
   mode_signal sends an interrupt or termination signal directly.
   mode_answer runs the tests for events during a long frame.
   mode_without and mode_off cover a window that fails to open or is disabled. */

/* Queue either a request to quit the program or a close for this window. */
static void push_close(bool quit)
{
	if (quit)
	{
		library_event event;
		test_fill(&event, 0, sizeof(event));
		event.kind = LIBRARY_QUIT;
		push(&event);
	}
	else
		push_window(LIBRARY_CLOSE);
}

static void mode_close(bool quit)
{
	start_input();
	present_test_frame();
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("close", "the window is open", status.state == PORT_WINDOW_OPEN);
	push_close(quit);
	host_fflush(0);
	present_test_frame();
	/* the run must be over by now */
	Sleep(3000);
	TEST_CHECK("close", "the program ended at the close", false);
}

/* How often count_interrupt, the test's own interrupt handler, has run. */
static int volatile g_interrupts;

static void __cdecl count_interrupt(int number)
{
	(void)number;
	g_interrupts++;
}

/* Wait up to two seconds for the interrupt, which any thread in the process can take. */
static void wait_for_interrupt()
{
	for (int i = 0; i < 200 && g_interrupts == 0; i++)
		host_usleep(10000);
}

/* Check what a close or quit event leaves behind. The program's interrupt
   handler returns here, so the test can inspect the window afterwards.
   The library must preserve the handler and the close must invoke it once.

   The window hides immediately, releases the mouse and leaves its gamepad
   connected with nothing held. Input queued behind the close has no effect.
   Later frames process no events and draw nothing. */
static void mode_close_handler(bool quit)
{
	struct port_window_status status;
	host_handler before = host_signal(HOST_SIGINT, count_interrupt);
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	TEST_CHECK("close", "the window library left the program's own interrupt handler in place",
		host_signal(HOST_SIGINT, count_interrupt) == count_interrupt);
	void *window = test_window();
	unsigned int flags = window ? g_window_flags(window) : 0;
	port_window_read_status(&status);
	TEST_CHECK("close", "before the close: the window open and shown, focused, the mouse's capture asked for",
		status.state == PORT_WINDOW_OPEN && (flags & LIBRARY_SHOWN) && !(flags & LIBRARY_HIDDEN) && status.focused == 1 &&
		status.capture_wanted == 1 && status.hidden_at_close == 0);
	host_usleep(30000);
	push_key(KEY_W, true);
	push_button(1, true);
	push_motion(30, 0);
	present_test_frame();
	push_wheel(1);
	TEST_CHECK("close", "before the close: W, the left button, a wheel notch and the mouse's motion at the game's "
		"read (the left stick up, the right trigger, Y, the right stick right)", read_pad(g_pad) &&
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[7] == 255 &&
		g_state.Gamepad.bAnalogButtons[3] == 255 && g_state.Gamepad.sThumbRX > STICK_DEAD_ZONE);
	push_close(quit);
	/* in the same turn of the queue after the close: a key, a button, the
	   full-screen key and the focus back */
	unsigned long switches = status.switches;
	push_key(KEY_D, true);
	push_button(3, true);
	push_key(KEY_F11, true);
	push_window(LIBRARY_FOCUS_GAINED);
	host_fflush(0);
	present_test_frame();
	wait_for_interrupt();
	TEST_CHECK("close", "the program's own handler ran once at the close, and the close's call came back to the "
		"program", g_interrupts == 1);
	port_window_read_status(&status);
	flags = window ? g_window_flags(window) : 0;
	TEST_CHECK("close", "the window closed and hidden at once (the library's flags; the status says so)",
		status.state == PORT_WINDOW_CLOSED && (flags & LIBRARY_HIDDEN) && !(flags & LIBRARY_SHOWN) &&
		status.hidden_at_close == 1);
	TEST_CHECK("close", "the mouse let go, and not asked for again by the focus after the close",
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0);
	TEST_CHECK("close", "the full-screen key after the close switches nothing", status.switches == switches &&
		status.fullscreen == 0 && !(flags & LIBRARY_FULLSCREEN));
	TEST_CHECK("close", "the game's read: nothing held (W and the left button were still down; D and the right "
		"button, pressed after the close, never reach it)", read_pad(g_pad) && nothing_held());
	unsigned long frames = status.frames, undrawn = status.undrawn, events = status.events;
	push_key(KEY_S, true);
	push_window(LIBRARY_CLOSE);
	int later = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("close", "a frame after the close is not shown (0), nor counted as not drawn, and no event is taken",
		later == 0 && status.frames == frames && status.undrawn == undrawn && status.events == events);
	TEST_CHECK("close", "port_window_wanted is 0 after the close", port_window_wanted() == 0);
	host_usleep(50000);
	TEST_CHECK("close", "nothing held at later reads either, and no second interrupt (a second close is not taken)",
		read_pad(g_pad) && nothing_held() && read_pad(g_pad) && nothing_held() && g_interrupts == 1);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("close", "the keyboard gamepad stays plugged in (no removal for the game to see)", removals == 0);
	host_signal(HOST_SIGINT, before);
}

/* Ctrl+C and the termination signal after the library has started: the
   library's own handlers are off, so each keeps its default (the process
   ends by it, with no frame and no event read) */
static void mode_signal(int number)
{
	start_input();
	present_test_frame();
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("signals", "the window is open", status.state == PORT_WINDOW_OPEN);
	host_fflush(0);
	host_kill(host_getpid(), number);
	Sleep(3000);
	TEST_CHECK("signals", "the signal ended the program", false);
}

/* With no window open, every answer must return 0 without reading the clock
   or taking a lock. Compare this thread's call counts in window_test_calls.c. */
static bool answers_free(int count)
{
	unsigned long clocks, locks, clocks_after, locks_after;
	int taken = 0;
	window_test_calls(&clocks, &locks);
	for (int i = 0; i < count; i++)
		taken += port_window_answer();
	window_test_calls(&clocks_after, &locks_after);
	printf("NOTE answer: %d answers with no window open: %d took the events, %lu clock reads, %lu lock takings\n",
		count, taken, clocks_after - clocks, locks_after - locks);
	return taken == 0 && clocks_after == clocks && locks_after == locks;
}

/* Checks that the lock and clock counters work. Reading the window's status
   takes a lock and host_seconds reads the clock. */
static bool calls_counted()
{
	struct port_window_status status;
	unsigned long clocks, locks, clocks_after, locks_after;
	window_test_calls(&clocks, &locks);
	port_window_read_status(&status);
	host_seconds(HOST_CLOCK_STEADY);
	window_test_calls(&clocks_after, &locks_after);
	return locks_after > locks && clocks_after > clocks;
}

/* port_window_answer processes events between frames on the presenting
   thread, at least 50 ms after the last event poll. The checks and window.h
   call such a poll a taking of the events. The tests below check
   input, title updates, gaps between polls and closing during a long frame.
   test.py enables the frame rate in the title for these tests. */
static int volatile g_answered_elsewhere = -1;

static DWORD WINAPI answer_elsewhere(LPVOID unused)
{
	(void)unused;
	g_answered_elsewhere = port_window_answer();
	return 0;
}

/* Call port_window_answer immediately after a poll and return its result:
   1 if it took the events again, 0 if it left them. The poll is a gamepad
   read if after_pad_read is true, otherwise a frame. */
static int answer_immediately_after_poll(bool after_pad_read)
{
	/* Try up to 200 times if the host delays the calls long enough
	   for the next poll to be due. */
	double from;
	int took = 0, tries = 0;
	do
	{
		host_usleep(60000);
		from = host_seconds(HOST_CLOCK_STEADY);
		if (after_pad_read)
			read_pad(g_pad);
		else
			present_test_frame();
		took = port_window_answer();
	}
	while (host_seconds(HOST_CLOCK_STEADY) - from >= 0.05 && ++tries < 200);
	return took;
}

/* Check that an answer takes waiting events on the presenting thread.
   It must leave them alone on another thread or within 50 ms of a poll
   by a frame, a gamepad read or another answer. */
static void answer_events()
{
	struct port_window_status status;
	port_window_read_status(&status);
	unsigned long events = status.events, reads = status.reads;
	push_key(KEY_W, true);
	push_button(1, true);
	host_usleep(60000);
	int first = port_window_answer();
	port_window_read_status(&status);
	TEST_CHECK("answer", "within a frame, with no read, 50 ms after the last events: the answer takes the waiting "
		"ones (a key and a button)", first == 1 && status.events == events + 2 && status.reads == reads &&
		status.answers == 1);
	double since = host_seconds(HOST_CLOCK_STEADY); /* just after the first answer takes the events */
	TEST_CHECK("answer", "the game's next read: W and the left button held", read_pad(g_pad) &&
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[7] == 255);
	int quick = 0;
	for (int i = 0; i < 100; i++)
	{
		double from = host_seconds(HOST_CLOCK_STEADY);
		if (!port_window_answer())
			continue;
		quick += host_seconds(HOST_CLOCK_STEADY) - since < 0.05;
		since = from;
	}
	printf("NOTE answer: of 100 calls back to back, %d took the events too early\n", quick);
	TEST_CHECK("answer", "called again at once (100 calls back to back): within 50 ms of the last events nothing "
		"is taken", !quick);
	host_usleep(60000);
	void *thread = CreateThread(NULL, 0, answer_elsewhere, NULL, 0, NULL);
	if (thread)
	{
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
	}
	TEST_CHECK("answer", "on a thread other than the presenting one: nothing (0)", thread &&
		g_answered_elsewhere == 0);
	/* the 50 ms run from the last taking of the events, the frames' and
	   the reads' own as well as the answers' */
	int after_frame = answer_immediately_after_poll(false);
	int after_read = answer_immediately_after_poll(true);
	TEST_CHECK("answer", "an answer at once after a frame, or after a read, takes nothing: they took the events "
		"themselves", after_frame == 0 && after_read == 0);
}

/* Check that answers process events when due during a 2.5 s frame.
   Call port_window_answer every 20 ms. Check that the title reports the
   frame count without counting answers as frames, then shows the loading
   message. The next gamepad read must see the key and mouse button released. */
static void answer_long_frame()
{
	struct port_window_status status;
	push_key(KEY_W, false);
	push_button(1, false);
	port_window_read_status(&status);
	unsigned long updates = status.title_updates;
	/* Count frames handed over since opening or the one previous rate update.
	   After two or more updates the status lacks the earlier counts, so skip the comparison. */
	unsigned long handed = status.frames + status.undrawn - (updates == 1 ? status.title_frames : 0);
	long first_update_frames = -1;
	unsigned long answers = status.answers;
	/* how long the window went unanswered, as the window counts
	   it (the stretches between two takings of its events), beside this
	   test's own longest turn of the loop */
	unsigned long halves = status.unanswered_half_seconds;
	double longest_turn = 0;
	double began = host_seconds(HOST_CLOCK_STEADY), turn = began;
	/* Count polls that come too early and calls that miss a poll.
	   The last poll happened between last_from and last_to.
	   A new poll is early if its call ends less than 50 ms after last_from.
	   A call misses a poll if it starts at least 50 ms after last_to
	   and takes no events. */
	double last_from = 0, last_to = 0;
	int early = 0, missed = 0;
	while (host_seconds(HOST_CLOCK_STEADY) - began < 2.5)
	{
		unsigned long taken = status.answers;
		double from = host_seconds(HOST_CLOCK_STEADY);
		port_window_answer();
		double to = host_seconds(HOST_CLOCK_STEADY);
		port_window_read_status(&status);
		if (status.answers != taken)
		{
			early += last_from && to - last_from < 0.05;
			last_from = from;
			last_to = to;
		}
		else
			missed += last_to && from - last_to >= 0.05;
		if (first_update_frames < 0 && status.title_updates > updates)
			first_update_frames = (long)status.title_frames;
		host_usleep(20000);
		double now = host_seconds(HOST_CLOCK_STEADY);
		if (now - turn > longest_turn)
			longest_turn = now - turn;
		turn = now;
	}
	port_window_read_status(&status);
	printf("NOTE answer: unanswered: the longest stretch between two takings so far %lu us, %lu of half a second or "
		"more; the test's longest turn in the answered frame %.0f us\n", status.unanswered_longest_microseconds,
		status.unanswered_half_seconds, longest_turn * 1e6);
	/* A turn of this loop asks for 20 ms of sleep and does little else. Where one took more than 400 ms, a busy host has
	   most likely held up the test itself, so a stretch of half a second is let pass then. */
	const double longest_fair_turn = 0.4; /* seconds */
	TEST_CHECK("answer", "a frame of 2.5 s answered every 20 ms: the window counts no stretch of half a second "
		"unanswered in it (unless this host held the test itself up that long)",
		status.unanswered_half_seconds == halves || longest_turn > longest_fair_turn);
	printf("NOTE answer: the first rate within the frame counted %ld frames, of %lu handed before it%s\n",
		first_update_frames,
		handed, updates > 1 ? " (two rates given before it: not checked)" : "");
	TEST_CHECK("answer", "the first rate given within it counts the frames handed before it, no more (an answer "
		"hands no frame)", updates > 1 || first_update_frames == (long)handed);
	port_window_read_status(&status);
	printf("NOTE answer: a frame of 2.5 s: %lu answers, %lu us in them; the title \"%s\"\n", status.answers - answers,
		status.answer_microseconds, status.title);
	TEST_CHECK("answer", "a frame of 2.5 s, the answer called every 20 ms: the answers keep taking the events, "
		"every 50 ms at most (none comes earlier, and none is left out)", last_from && !early && !missed);
	TEST_CHECK("answer", "and the title's rate given again within it; after two seconds it says that the game loads",
		status.title_updates > updates && test_same(status.title, "Halo 2 (native port): loading, please wait"));
	TEST_CHECK("answer", "the keys let go within it read as let go", read_pad(g_pad) && nothing_held());
}

static void answer_taps()
{
	/* Queue complete taps, two wheel notches and mouse motion before a
	   1.2 s pause in gamepad reads. After half a second, repeated answers
	   update the gamepad state. The next read must still see the taps. */
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	read_pad(g_pad);
	push_key_tap(KEY_W);
	push_key_tap(KEY_Q);
	push_left_click();
	push_wheel(1);
	push_wheel(1);
	push_motion(300, 0);
	double began = host_seconds(HOST_CLOCK_STEADY);
	while (host_seconds(HOST_CLOCK_STEADY) - began < 1.2)
	{
		port_window_answer();
		host_usleep(20000);
	}
	bool wheel[6];
	bool tapped = read_pad(g_pad) && g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[1] == 255 &&
		g_state.Gamepad.bAnalogButtons[7] == 255;
	bool turned = g_state.Gamepad.sThumbRX > STICK_DEAD_ZONE;
	wheel[0] = g_state.Gamepad.bAnalogButtons[3] == 255;
	TEST_CHECK("answer", "a key of a stick, a key of a button and a mouse button tapped early in a frame of 1.2 s: all "
		"three at the game's next read", tapped);
	TEST_CHECK("answer", "and the mouse's motion of the whole frame", turned);
	bool gone = read_pad(g_pad) && g_state.Gamepad.sThumbLY == 0 && g_state.Gamepad.bAnalogButtons[1] == 0 &&
		g_state.Gamepad.bAnalogButtons[7] == 0;
	wheel[1] = g_state.Gamepad.bAnalogButtons[3] == 255;
	TEST_CHECK("answer", "the read after that has the three let go", gone);
	for (int i = 2; i < 6; i++)
		wheel[i] = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 255;
	TEST_CHECK("answer", "two notches of the wheel in the frame are two presses of two reads each",
		wheel[0] && wheel[1] && !wheel[2] && wheel[3] && wheel[4] && !wheel[5]);
}

static void answer_late()
{
	struct port_window_status status;
	const unsigned long minute_us = 60 * 1000000;
	/* 0.7 s with no frame, read or answer: one stretch of half
	   a second or more, counted at the next taking */
	port_window_read_status(&status);
	unsigned long halves = status.unanswered_half_seconds;
	host_usleep(700000);
	int late = port_window_answer();
	port_window_read_status(&status);
	TEST_CHECK("answer", "0.7 s with no frame, read or answer: the next taking counts one stretch of half a second "
		"or more, and the longest stretch is that long", late == 1 && status.unanswered_half_seconds == halves + 1 &&
		status.unanswered_longest_microseconds >= 700000 && status.unanswered_longest_microseconds < minute_us);
}

/* the close, taken by an answer */
static void answer_close()
{
	struct port_window_status status;
	push_window(LIBRARY_CLOSE);
	host_usleep(60000);
	int closing = port_window_answer();
	wait_for_interrupt();
	port_window_read_status(&status);
	TEST_CHECK("answer", "the close taken by an answer: the program's handler ran once, the window closed and "
		"hidden", closing == 1 && g_interrupts == 1 && status.state == PORT_WINDOW_CLOSED && status.hidden_at_close == 1);
	host_usleep(60000);
	TEST_CHECK("answer", "after the close an answer does nothing (0)", port_window_answer() == 0);
	TEST_CHECK("answer", "after the close 1000 answers read no clock and take no lock",
		answers_free(1000));
}

static void mode_answer()
{
	struct port_window_status status;
	host_handler before = host_signal(HOST_SIGINT, count_interrupt);
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	read_pad(g_pad);
	port_window_read_status(&status);
	TEST_CHECK("answer", "no answer counted before any call", status.answers == 0);
	answer_events();
	answer_long_frame();
	answer_taps();
	answer_late();
	answer_close();
	host_signal(HOST_SIGINT, before);
}

static void mode_without(const char *why)
{
	struct port_window_status status;
	start_input();
	int first = present_test_frame();
	int second = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("fallback", why, first == 0 && second == 0 && status.state == PORT_WINDOW_FAILED &&
		port_window_wanted() == 0);
	host_usleep(20000);
	TEST_CHECK("fallback", "with no window port_window_answer does nothing (0)", port_window_answer() == 0);
	TEST_CHECK("fallback", "the test counts this thread's clock reads and lock takings (a status read moves them)",
		calls_counted());
	TEST_CHECK("fallback", "with no window 1000 answers read no clock and take no lock",
		answers_free(1000));
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("fallback", "no keyboard gamepad is plugged in", insertions == 0 && status.port == -1);
}

static void mode_off()
{
	struct port_window_status status;
	start_input();
	TEST_CHECK("fallback", "without HALO2_PORT_WINDOW=1 no window is asked for", port_window_wanted() == 0);
	int shown = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("fallback", "without the switch a frame is not shown and the window stays off", shown == 0 &&
		status.state == PORT_WINDOW_OFF && status.port == -1);
	host_usleep(20000);
	TEST_CHECK("fallback", "without the switch port_window_answer does nothing (0), and loads nothing",
		port_window_answer() == 0 && port_window_wanted() == 0);
	TEST_CHECK("fallback", "without the switch 1000 answers read no clock and take no lock",
		calls_counted() && answers_free(1000));
	TEST_CHECK("fallback", "without the switch the window library is not loaded", !library_mapped());
}
