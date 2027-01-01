/* port/window/window_test_answer.h checks port_window_answer during a long frame.
   Start at mode_answer. The close and fallback tests in window_test_close.h
   share the interrupt handler and the checks for calls with no window open. */

#include "window_test_clock.h"

/* Call port_window_answer count times with no window open and return true if
   every call returns 0 without reading the clock or taking a lock on this
   thread. Compare this thread's call counts in window_test_calls.c. */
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

/* port_window_answer processes events between frames on the presenting
   thread, at least 50 ms after the last event poll. The checks and window.h
   call such a poll a taking of the events. The tests below check
   input, title updates, gaps between polls and closing during a long frame.
   test.py enables the frame rate in the title for these tests. */
enum { ANSWER_EVERY_US = 50000 };
/* Wait 60 ms to put the next call past the 50 ms minimum between polls. */
enum { WAIT_PAST_POLL_US = 60000, ANSWER_CALL_INTERVAL_US = 20000 };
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
	window_test_advance(WAIT_PAST_POLL_US);
	if (after_pad_read)
		read_pad(g_pad);
	else
		present_test_frame();
	return port_window_answer();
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
	window_test_advance(WAIT_PAST_POLL_US);
	int first = port_window_answer();
	port_window_read_status(&status);
	TEST_CHECK("answer", "after a 60 ms wait the window takes the key and button without a gamepad read",
		first == 1 && status.events == events + 2 && status.reads == reads &&
		status.answers == 1);
	TEST_CHECK("answer", "the game's next read: W and the left button held", read_pad(g_pad) &&
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[_gamepad_button_right_trigger] == 255);
	int quick = 0;
	for (int i = 0; i < 100; i++)
		quick += port_window_answer();
	printf("NOTE answer: of 100 calls back to back, %d took the events too early\n", quick);
	TEST_CHECK("answer", "called again at once (100 calls back to back): within 50 ms of the last events nothing "
		"is taken", !quick);
	window_test_advance(WAIT_PAST_POLL_US);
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
	struct port_window_status before, status;
	push_key(KEY_W, false);
	push_button(1, false);
	port_window_read_status(&before);
	unsigned long updates = before.title_updates;
	unsigned long handed = before.frames + before.undrawn;
	long first_update_frames = -1;
	int last = 0;
	int early = 0, missed = 0;
	unsigned long taken = before.answers;
	for (int us = 0; us < 2500000; us += ANSWER_CALL_INTERVAL_US)
	{
		port_window_answer();
		port_window_read_status(&status);
		if (status.answers != taken)
		{
			taken = status.answers;
			early += us - last < ANSWER_EVERY_US;
			last = us;
		}
		else
			missed += us - last >= ANSWER_EVERY_US;
		if (first_update_frames < 0 && status.title_updates > updates)
			first_update_frames = (long)status.title_frames;
		window_test_advance(ANSWER_CALL_INTERVAL_US);
	}
	port_window_read_status(&status);
	TEST_CHECK("answer", "a frame of 2.5 s with calls every 20 ms has no stretch of half a second unanswered",
		status.unanswered_half_seconds == before.unanswered_half_seconds);
	TEST_CHECK("answer", "the first rate counts the frames handed before it, no more (an answer hands no frame)",
		updates == 0 && first_update_frames == (long)handed);
	const frame_answers frame = answers_between(&before, &status);
	printf("NOTE answer: a frame of 2.5 s: %lu answers, %lu us in them; the title \"%s\"\n",
		frame.count, frame.microseconds, status.title);
	/* With calls 20 ms apart, the usual gap between polls is 60 ms. */
	TEST_CHECK("answer", "poll on the first call at least 50 ms after the previous poll",
		last && !early && !missed);
	TEST_CHECK("answer", "and the title's rate given again within it; after two seconds it says that the game loads",
		status.title_updates > updates && test_same(status.title, "Halo 2 (native port): loading, please wait"));
	TEST_CHECK("answer", "the keys let go within it read as let go", read_pad(g_pad) && nothing_held());
}

static void answer_taps()
{
	/* Send complete taps, two wheel notches and mouse motion before a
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
	for (int us = 0; us < 1200000; us += ANSWER_CALL_INTERVAL_US)
	{
		port_window_answer();
		window_test_advance(ANSWER_CALL_INTERVAL_US);
	}
	/* Each wheel notch holds Y for two reads, then releases it for one. */
	bool wheel[6];
	for (int i = 0; i < 6; i++)
	{
		const bool read = read_pad(g_pad);
		const unsigned char *buttons = g_state.Gamepad.bAnalogButtons;
		wheel[i] = read && buttons[_gamepad_button_y] == 255;
		if (i == 0)
		{
			bool tapped = read && g_state.Gamepad.sThumbLY == 32767 &&
				buttons[_gamepad_button_b] == 255 && buttons[_gamepad_button_right_trigger] == 255;
			TEST_CHECK("answer", "a key of a stick, a key of a button and a mouse button tapped early in a frame of 1.2 s: all "
				"three at the game's next read", tapped);
			TEST_CHECK("answer", "and the mouse's motion of the whole frame", g_state.Gamepad.sThumbRX > STICK_DEAD_ZONE);
		}
		else if (i == 1)
		{
			bool gone = read && g_state.Gamepad.sThumbLY == 0 &&
				buttons[_gamepad_button_b] == 0 && buttons[_gamepad_button_right_trigger] == 0;
			TEST_CHECK("answer", "the read after that has the three let go", gone);
		}
	}
	TEST_CHECK("answer", "two notches of the wheel in the frame are two presses of two reads each",
		wheel[0] && wheel[1] && !wheel[2] && wheel[3] && wheel[4] && !wheel[5]);
}

static void answer_late()
{
	struct port_window_status status;
	const unsigned long gap_us = 700000;
	/* Converting seconds to whole microseconds discards the fractional part. */
	/* 0.7 s with no frame, read or answer: one stretch of half
	   a second or more, counted at the next taking */
	port_window_read_status(&status);
	unsigned long long_stretches = status.unanswered_half_seconds;
	window_test_advance(gap_us);
	int late = port_window_answer();
	port_window_read_status(&status);
	TEST_CHECK("answer", "0.7 s with no frame, read or answer: the next taking counts one stretch of half a second "
		"or more, and the longest stretch is that long", late == 1 && status.unanswered_half_seconds == long_stretches + 1 &&
		status.unanswered_longest_microseconds >= gap_us - 1 && status.unanswered_longest_microseconds <= gap_us + 1);
}

/* Check that port_window_answer handles a close request, runs the
   interrupt handler once and leaves the window closed and hidden.
   Later calls must return 0 without reading the clock or taking a lock. */
static void answer_close()
{
	struct port_window_status status;
	push_window(LIBRARY_CLOSE);
	window_test_advance(WAIT_PAST_POLL_US);
	int closing = port_window_answer();
	wait_for_interrupt();
	port_window_read_status(&status);
	TEST_CHECK("answer", "the close taken by an answer: the program's handler ran once, the window closed and "
		"hidden", closing == 1 && g_interrupts == 1 && status.state == PORT_WINDOW_CLOSED && status.hidden_at_close == 1);
	window_test_advance(WAIT_PAST_POLL_US);
	TEST_CHECK("answer", "after the close an answer does nothing (0)", port_window_answer() == 0);
	TEST_CHECK("answer", "after the close 1000 answers read no clock and take no lock",
		answers_free(1000));
}

static void mode_answer()
{
	window_test_clock_freeze();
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
