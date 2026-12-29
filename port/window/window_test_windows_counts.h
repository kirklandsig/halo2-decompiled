/* port/window/window_test_windows_counts.h tests window responsiveness,
   frame rates and message counts for window_test_windows.c.
   Start at mode_answer for long frames, mode_title for the displayed
   frame rate, or mode_events for message counts and handling times. */

/* mode_answer checks port_window_answer, which handles waiting messages
   on the presenting thread at most once every 50 ms. The next gamepad
   read must see the input. During a 2.5 s frame, check that calls every
   20 ms keep the window responsive and that the title changes from the
   frame rate to the loading message.

   In this mode the window has no thread of its own. The presenting thread
   owns it (wine_test.py sets HALO2_PORT_WINDOW_THREAD=0). Once the window
   is open, test_clock_stop freezes the test's clock. From then on only
   test_sleep advances it, so the number of answers is exact. */
static int test_answered_elsewhere = -1;

static void *answer_elsewhere(void *unused)
{
	(void)unused;
	test_answered_elsewhere = port_window_answer();
	return NULL;
}

/* the answer called every 20 ms for so long to simulate a long frame */
static void answer_for(double seconds)
{
	struct timespec began, now;
	clock_gettime(CLOCK_MONOTONIC, &began);
	do
	{
		port_window_answer();
		test_sleep(20);
		clock_gettime(CLOCK_MONOTONIC, &now);
	} while ((double)(now.tv_sec - began.tv_sec) + (double)(now.tv_nsec - began.tv_nsec) * 1e-9 < seconds);
}

/* Open the window, request focus if needed and read the gamepad.
   Return 1 after the read, or 0 if the window or the callback that
   runs before a read is missing. */
static int answer_begins(void)
{
	present_test_frame();
	test_window = find_test_window();
	if (!test_window || !test_pad.before_read)
	{
		test_check("answer", "the window is open", 0);
		return 0;
	}
	focus_test_window(NULL);
	read_pad();
	return 1;
}

/* an answer within a frame, and those that come too early or from another thread */
static void answer_when_due(void)
{
	struct port_window_status status;
	unsigned long events, reads;
	int first, quick = 0, i, after_frame, after_read;
	pthread_t thread;
	char text[160];
	port_window_read_status(&status);
	events = status.events;
	reads = status.reads;
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	test_sleep(60);
	first = port_window_answer();
	port_window_read_status(&status);
	test_check("answer", "within a frame, with no read, 50 ms after the last events: the answer takes the waiting "
		"messages (a key and a button)", first == 1 && status.events >= events + 2 && status.reads == reads &&
		status.answers == 1);
	read_pad();
	test_check("answer", "the game's next read: W and the left button held", w_and_left_held());
	for (i = 0; i < 100; i++)
		quick += port_window_answer();
	snprintf(text, sizeof(text), "of 100 calls back to back, %d took the events", quick);
	test_line("NOTE", "answer", text);
	test_check("answer", "called again at once (100 calls back to back): within 50 ms of the last events nothing "
		"is taken", quick == 0);
	test_sleep(60);
	if (pthread_create(&thread, NULL, answer_elsewhere, NULL) == 0)
		pthread_join(thread, NULL);
	test_check("answer", "on a thread other than the presenting one: nothing (0)", test_answered_elsewhere == 0);
	/* A frame or a gamepad read also starts the 50 ms wait. */
	test_sleep(60);
	present_test_frame();
	after_frame = port_window_answer();
	test_sleep(60);
	read_pad();
	after_read = port_window_answer();
	test_check("answer", "an answer at once after a frame, or after a read, takes nothing: they took the messages "
		"themselves", after_frame == 0 && after_read == 0);
}

/* a frame of 2.5 seconds, answered all the while; W and the left button are let go in it */
static void answer_long_frame(void)
{
	struct port_window_status status;
	unsigned long answers, updates;
	char text[160], title[96];
	post_key(SCAN_W, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	port_window_read_status(&status);
	updates = status.title_updates;
	answers = status.answers;
	answer_for(2.5);
	port_window_read_status(&status);
	title[0] = 0;
	system_get_text(test_window, title, (int)sizeof(title));
	snprintf(text, sizeof(text), "a frame of 2.5 s: %lu answers, %lu us in them; the title \"%s\"",
		status.answers - answers, status.answer_microseconds, title);
	test_line("NOTE", "answer", text);
	test_check("answer", "a frame of 2.5 s, the answer called every 20 ms: the answers keep taking the messages, "
		"the first past every 50 ms (each third of the 125)", status.answers - answers == 41);
	test_check("answer", "and the title's rate given again within it; after two seconds it says that the game loads "
		"(as the system reads the title)", status.title_updates > updates &&
		strcmp(title, "Halo 2 (native port): loading, please wait") == 0);
	read_pad();
	test_check("answer", "the keys let go within it read as let go", nothing_held());
}

/* After half a second without a read, each answer supplies the gamepad
   state again. Taps and wheel notches must survive until the game reads
   them, even when they come early in this 1.2 s frame. */
static void answer_early_taps(void)
{
	int wheel[6], i;
	post_key_tap(SCAN_W);
	post_key_tap(SCAN_Q);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	post_wheel(2 * TEST_WHEEL_NOTCH);
	answer_for(1.2);
	for (i = 0; i < 6; i++)
	{
		read_pad();
		wheel[i] = test_pad.analog[PAD_Y] == 255;
		if (i == 0)
			test_check("answer", "a key of a stick, a key of a button and a mouse button tapped early in a frame of 1.2 s: "
				"all three at the game's next read", w_and_left_held() && test_pad.analog[PAD_B] == 255);
		else if (i == 1)
			test_check("answer", "the read after that has the three let go", test_pad.left_y == 0 &&
				test_pad.analog[PAD_B] == 0 && test_pad.analog[PAD_RIGHT_TRIGGER] == 0);
	}
	test_check("answer", "two notches of the wheel in the frame are two presses of two reads each",
		wheel[0] && wheel[1] && !wheel[2] && wheel[3] && wheel[4] && !wheel[5]);
}

/* Check that the next call to port_window_answer records a gap of
   0.7 seconds without a frame, gamepad read or answer. The gap counts
   as one interval of at least half a second between checks for messages. */
static void answer_none_for_long(void)
{
	enum { GAP_MS = 700, MINUTE_US = 60 * 1000000 };
	struct port_window_status status;
	unsigned long before;
	int taken;
	char text[160];
	port_window_read_status(&status);
	before = status.unanswered_half_seconds;
	test_sleep(GAP_MS);
	taken = port_window_answer();
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "unanswered: the longest stretch between two takings %lu us, %lu of half a second "
		"or more", status.unanswered_longest_microseconds, status.unanswered_half_seconds);
	test_line("NOTE", "answer", text);
	/* (the window reckons in seconds, so its microseconds may be one short) */
	test_check("answer", "0.7 s with no frame, read or answer: the next taking counts one stretch of half a second "
		"or more, and the longest stretch is that long", taken == 1 && status.unanswered_half_seconds == before + 1 &&
		status.unanswered_longest_microseconds >= GAP_MS * 1000 - 1 &&
		status.unanswered_longest_microseconds < MINUTE_US);
}

static void mode_answer(void)
{
	if (!answer_begins())
		return;
	test_clock_stop();
	answer_when_due();
	answer_long_frame();
	answer_early_taps();
	answer_none_for_long();
}

#include "window_test_rate.h"

/* Check that the system shows the title the window reports and that
   each displayed rate agrees with the frame count and elapsed time.
   The title has one decimal place, so a rate may be off by half a step
   (0.05). The check allows 0.001 more.
   wine_test.py enables HALO2_PORT_WINDOW_TITLE_RATE for this mode.
   Present 160 frames 10 ms apart and minimize the window for the last 50.
   Count every frame since the previous update, including undrawn frames.
   The first interval starts when the window opens. */
static void mode_title(void)
{
	enum { FRAMES = 160, MINIMISE_AT = 110 };
	struct port_window_status status;
	unsigned long seen = 0;
	int last = -1, updates = 0, minimised = 0, i;
	int forms = 1, same = 1, counted = 1;
	char read[128], text[400];
	for (i = 0; i < FRAMES; i++)
	{
		if (i == MINIMISE_AT && test_window)
		{
			system_show_window(test_window, TEST_MINIMISE);
			minimised = system_iconic(test_window) != 0;
		}
		present_sized(320, 240, 40 + (unsigned)i);
		if (i == 0)
			test_window = find_test_window();
		port_window_read_status(&status);
		if (status.title_updates != seen)
		{
			double rate = 0, window_rate = status.title_microseconds ?
				status.title_frames * 1e6 / status.title_microseconds : 0;
			unsigned long expected = last < 0 ? (unsigned long)i + 1 : (unsigned long)(i - last);
			int form = title_rate(status.title, &rate) && rate - window_rate < 0.051 && window_rate - rate < 0.051;
			read[0] = 0;
			if (test_window)
				system_get_text(test_window, read, (int)sizeof(read));
			snprintf(text, sizeof(text), "frame %d%s: \"%s\" (the system reads \"%s\"); the window counted %lu "
				"frames in %.3f s, the test %lu", i + 1, i >= MINIMISE_AT && minimised ? ", minimised" : "",
				status.title, read, status.title_frames, status.title_microseconds / 1e6, expected);
			test_line("NOTE", "title", text);
			forms = forms && form && status.title_updates == seen + 1;
			same = same && strcmp(read, status.title) == 0;
			counted = counted && status.title_frames == expected;
			updates++;
			last = i;
			seen = status.title_updates;
		}
		test_sleep(10);
	}
	if (minimised)
		system_show_window(test_window, TEST_RESTORE);
	port_window_read_status(&status);
	test_check("title", "the window opens, and the status says the title shows the frame rate",
		test_window != NULL && status.title_rate == 1);
	test_check("title", "every frame was handed to the window; those while it was minimised were not drawn",
		status.frames + status.undrawn == FRAMES && (!minimised || status.undrawn == FRAMES - MINIMISE_AT));
	test_check("title", "the title was given a rate at least once (160 frames 10 ms apart)", updates >= 1);
	test_check("title", "each title reads \"Halo 2 (native port), R frames a second\", R with one decimal the "
		"window's frames over its seconds", updates >= 1 && forms);
	test_check("title", "the system reads the title the window set", updates >= 1 && same);
	test_check("title", "each rate counts the frames handed over since the one before (the first since the window "
		"opened), the minimised window's too", updates >= 1 && counted);
}

/* The events mode checks message counts and timings, first with an empty
   queue, then with input, a repaint and an application message waiting.
   It also checks that the gamepad reads match those in the input mode.
   Last it pauses the frames, starts them again and counts the calls that
   change the title (events_title).

   wine_test.py runs the mode twice. In the second run, marked +own, the
   window has a thread of its own that handles the messages. Then settles
   is set, and each frame and read of the test waits for that thread. */

/* Fill parts with the seconds spent on each part of event handling at
   source between snapshots a and b. Use the nanosecond counters because
   a single read may leave the whole microsecond counters unchanged. */
static void events_parts(const struct port_window_status *a, const struct port_window_status *b, int source,
	double *parts)
{
	int i;
	for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		parts[i] = (unsigned long)(b->event_part_nanoseconds[source][i] - a->event_part_nanoseconds[source][i]) * 1e-9;
}

/* Return true if the nanosecond and microsecond counters give elapsed
   times within one microsecond of each other for every source and part
   of event handling. Both counters come from the same sums. */
static int events_parts_agree(const struct port_window_status *a, const struct port_window_status *b)
{
	int source, i;
	for (source = 0; source < PORT_WINDOW_SOURCES; source++)
		for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		{
			double nanoseconds = (unsigned long)(b->event_part_nanoseconds[source][i] -
				a->event_part_nanoseconds[source][i]);
			double microseconds = (double)(b->event_part_microseconds[source][i] -
				a->event_part_microseconds[source][i]);
			if (nanoseconds / 1000.0 - microseconds > 1.0 || microseconds - nanoseconds / 1000.0 > 1.0)
				return 0;
		}
	return 1;
}

static double events_sum(const double *parts)
{
	double sum = 0;
	int i;
	for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		sum += parts[i];
	return sum;
}

static unsigned long events_kind(const struct port_window_status *a, const struct port_window_status *b, int source,
	int kind)
{
	return b->messages[source][kind] - a->messages[source][kind];
}

/* Count all messages handled at this source between the two snapshots. */
static unsigned long count_events_from(const struct port_window_status *a, const struct port_window_status *b, int source)
{
	unsigned long total = 0;
	int kind;
	for (kind = 0; kind < PORT_WINDOW_MESSAGE_KINDS; kind++)
		total += events_kind(a, b, source, kind);
	return total;
}

/* Counts messages of this kind between snapshots. In +own modes the
   window thread handles them independently, so source does not apply. */
static unsigned long events_taken(const struct port_window_status *a, const struct port_window_status *b, int source,
	int kind)
{
	return settles ? b->thread_messages[kind] - a->thread_messages[kind] : events_kind(a, b, source, kind);
}

/* Count calls to SetWindowTextA while frames pause and resume. Each
   rate update costs one call unless the text is unchanged. Each phase
   also costs one call to change the title, first to show the loading
   message and then to restore the game's name. */
static unsigned long test_titles_asked;
static int (TEST_SYSTEM_CALL *test_real_title)(void *window, const char *text);

static int TEST_SYSTEM_CALL counted_title(void *window, const char *text)
{
	test_titles_asked++;
	return test_real_title(window, text);
}

/* Count changed rates plus one switch to or from the loading message. */
static unsigned long expected_title_changes(const struct port_window_status *a, const struct port_window_status *b)
{
	return (b->title_updates - a->title_updates) - (b->title_same - a->title_same) + 1;
}

static void events_title(void)
{
	struct port_window_status a, b;
	char read[128], text[300];
	double began, said = 0;
	unsigned long asked;
	*(void **)&test_real_title = dlsym(dlopen("user32.dll", RTLD_NOW), "SetWindowTextA");
	if (!test_real_title || !port_window_system_stand_in("SetWindowTextA", (void *)counted_title))
	{
		test_check("events", "the title's call handed to the test's counting stand-in", 0);
		return;
	}
	/* Record when the loading message first appears. Keep answering for
	   another 1.5 s to check that no rate update replaces it. */
	port_window_read_status(&a);
	asked = test_titles_asked;
	began = port_window_clock();
	do
	{
		port_window_answer();
		test_sleep(20);
		port_window_read_status(&b);
		if (!said && strstr(b.title, "): loading, please wait") != NULL)
			said = port_window_clock();
	} while (port_window_clock() - began < 9.0 && !(said && port_window_clock() - said > 1.5));
	read[0] = 0;
	system_get_text(test_window, read, (int)sizeof(read));
	snprintf(text, sizeof(text), "a pause with answers: %lu rates, %lu of them the title's text already, %lu calls of "
		"the system's; the title \"%s\", the system reads \"%s\"", b.title_updates - a.title_updates,
		b.title_same - a.title_same, test_titles_asked - asked, b.title, read);
	test_line("NOTE", "events", text);
	test_check("events", "in a pause of over two seconds the title says that the game loads, by one call of the "
		"system's beside those for the rates before it, and the system reads that title",
		said && strstr(b.title, "): loading, please wait") != NULL && strcmp(read, b.title) == 0 &&
		test_titles_asked - asked == expected_title_changes(&a, &b));
	/* frames again, 10 ms apart for 2.5 s: the rates differ from 0.0 */
	port_window_read_status(&a);
	asked = test_titles_asked;
	began = port_window_clock();
	while (port_window_clock() - began < 2.5)
	{
		present_test_frame();
		test_sleep(10);
	}
	port_window_read_status(&b);
	read[0] = 0;
	system_get_text(test_window, read, (int)sizeof(read));
	test_check("events", "frames again: the window's own title and then the rates came, each one the title's text already "
		"or one call of the system's, and the system reads the title the window set", b.title_updates > a.title_updates &&
		test_titles_asked - asked == expected_title_changes(&a, &b) &&
		strcmp(read, b.title) == 0);
	port_window_system_stand_in("SetWindowTextA", NULL);
}

/* Open the window, request focus if needed, present another frame
   and read the gamepad. Return 1 after the read. Return 0 if the
   first frame fails or the window or the callback that runs before
   a read is missing. */
static int events_begin(void)
{
	if (!present_test_frame())
	{
		test_check("events", "the window opens", 0);
		return 0;
	}
	test_window = find_test_window();
	if (!test_window || !test_pad.before_read)
	{
		test_check("events", "the window and its call before a read", 0);
		return 0;
	}
	/* This mode needs the extra frame even if the window already has focus. */
	if (system_get_focus() != test_window)
		system_set_focus(test_window);
	present_test_frame();
	read_pad();
	return 1;
}

/* Check message counts and handling times when each frame is followed
   by a gamepad read and no input is waiting. Most frames should leave
   the check for messages to the next read. */
static void events_in_rhythm(void)
{
	enum { FRAMES = 80 };
	struct port_window_status a, b;
	double frame_parts[PORT_WINDOW_EVENT_PARTS], read_parts[PORT_WINDOW_EVENT_PARTS], events, reads;
	char text[600];
	int i;
	port_window_read_status(&a);
	for (i = 0; i < FRAMES; i++)
	{
		present_test_frame();
		read_pad();
		test_sleep(15);
	}
	port_window_read_status(&b);
	events_parts(&a, &b, PORT_WINDOW_AT_FRAME, frame_parts);
	events_parts(&a, &b, PORT_WINDOW_AT_READ, read_parts);
	events = (b.events_microseconds - a.events_microseconds) * 1e-6;
	reads = (b.read_microseconds - a.read_microseconds) * 1e-6;
	test_check("events", "every read took the events, and every frame took them or left them to the next read (the "
		"takings counted where they were made)", b.frames - a.frames == FRAMES &&
		(b.takings[PORT_WINDOW_AT_FRAME] - a.takings[PORT_WINDOW_AT_FRAME]) + (b.left_to_read - a.left_to_read) ==
			FRAMES && b.reads - a.reads == FRAMES &&
		b.takings[PORT_WINDOW_AT_READ] - a.takings[PORT_WINDOW_AT_READ] == FRAMES &&
		b.takings[PORT_WINDOW_AT_ANSWER] == a.takings[PORT_WINDOW_AT_ANSWER]);
	test_check("events", "in the game's rhythm with nothing waiting, the frames left their taking to the next read "
		"(at least 3 in 4 of them; the queue held nothing for the others' asks to take)",
		(b.left_to_read - a.left_to_read) * 4 >= FRAMES * 3 &&
		events_kind(&a, &b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	test_check("events", "the frames' events by part lie inside the frames' events, and the queue's empty asks took "
		"time", events_sum(frame_parts) <= events + 0.001 && frame_parts[PORT_WINDOW_EVENT_EMPTY] > 0);
	test_check("events", "the parts in nanoseconds agree with the parts in whole microseconds (within one each)",
		events_parts_agree(&a, &b));
	test_check("events", "the reads' events by part lie inside the reads' time, and the gamepad state took time",
		events_sum(read_parts) <= reads + 0.001 && read_parts[PORT_WINDOW_EVENT_STATE] > 0);
	test_check("events", "with the frame rate in the title, the title was set within the frames' events (over a "
		"second of frames)", b.title_updates > a.title_updates && frame_parts[PORT_WINDOW_EVENT_TITLE] > 0);
	snprintf(text, sizeof(text), "a frame then a read, nothing waiting (%d of each; %lu frames left to the next "
		"read): the frames' events %.1f us a frame (the queue asked %.1f, found empty %.1f, messages handled %.1f, "
		"the window kept %.1f, the gamepad state %.1f, the title %.1f; the title set %lu times); the reads' %.1f us a "
		"read (asked %.1f, empty %.1f, handled %.1f, kept %.1f, state %.1f); messages %lu at the frames, %lu at the "
		"reads", (int)FRAMES, b.left_to_read - a.left_to_read,
		events / FRAMES * 1e6, frame_parts[PORT_WINDOW_EVENT_ASK] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_EMPTY] / FRAMES * 1e6, frame_parts[PORT_WINDOW_EVENT_HANDLE] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_KEEP] / FRAMES * 1e6, frame_parts[PORT_WINDOW_EVENT_STATE] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_TITLE] / FRAMES * 1e6, b.title_updates - a.title_updates, reads / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_ASK] / FRAMES * 1e6, read_parts[PORT_WINDOW_EVENT_EMPTY] / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_HANDLE] / FRAMES * 1e6, read_parts[PORT_WINDOW_EVENT_KEEP] / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_STATE] / FRAMES * 1e6,
		count_events_from(&a, &b, PORT_WINDOW_AT_FRAME), count_events_from(&a, &b, PORT_WINDOW_AT_READ));
	test_line("NOTE", "events", text);
}

/* Check the message counts and gamepad state at the next read.
   The read handles the messages itself or, in +own modes, waits for
   the window thread to handle them. W, D and the left button are input.
   A repaint of the whole client area is a window message. The program's
   own message counts as other. */
static void events_at_a_read(void)
{
	struct port_window_status a, b;
	double read_parts[PORT_WINDOW_EVENT_PARTS];
	unsigned long other;
	char text[200];
	port_window_read_status(&a);
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_D, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_invalidate(test_window, NULL, 0);
	system_post(test_window, MESSAGE_APPLICATION, 0, 0);
	read_pad();
	port_window_read_status(&b);
	events_parts(&a, &b, PORT_WINDOW_AT_READ, read_parts);
	/* In +own modes settle() also posts a timer message, counted as other. */
	other = events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_OTHER);
	snprintf(text, sizeof(text), "at the read: %lu input, %lu of the window's own, %lu other",
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT),
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW), other);
	test_line("NOTE", "events", text);
	test_check("events", settles ?
		"by the read the window thread takes 3 input messages, 1 repaint and at least 2 others (application and timer)" :
		"a read takes the waiting messages: 3 input, 1 of the window's own (the repaint), 1 other",
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW) == 1 && (settles ? other > 1 : other == 1) &&
		events_kind(&a, &b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	test_check("events", "and the asks that gave them and their handling took time",
		settles ? b.thread_microseconds > a.thread_microseconds :
			read_parts[PORT_WINDOW_EVENT_ASK] > 0 && read_parts[PORT_WINDOW_EVENT_HANDLE] > 0);
	test_check("events", "the read gives W, D and the left button as the input mode does: the left stick up and "
		"right, the right trigger",
		test_pad.left_x == 32767 && w_and_left_held());
}

/* Check that the releases reach the window by the next frame and
   that the following read finds nothing held. The presenting thread
   handles the releases at the frame. In +own modes the window thread
   handles them independently. */
static void events_at_a_frame(void)
{
	struct port_window_status a, b;
	port_window_read_status(&a);
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_D, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	present_test_frame();
	port_window_read_status(&b);
	test_check("events", "a frame takes the waiting messages: 3 input",
		events_taken(&a, &b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		events_kind(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 0);
	read_pad();
	test_check("events", "the next read: nothing held", nothing_held());
}

/* With the queue empty, the frame leaves events to the next read.
   Tap Q and hold the right mouse button between the frame and that read. */
static void events_after_a_frame(void)
{
	struct port_window_status a, b;
	port_window_read_status(&a);
	present_test_frame();
	post_key_tap(SCAN_Q);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	read_pad();
	port_window_read_status(&b);
	test_check("events", "a frame with nothing waiting after a read leaves its taking to the read; the read takes a "
		"tap of Q and the right button that came after the frame: B and the left trigger held",
		b.left_to_read - a.left_to_read == 1 && test_pad.analog[PAD_B] == 255 && test_pad.analog[PAD_LEFT_TRIGGER] == 255);
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	read_pad();
	test_check("events", "and let go at the read after it", nothing_held());
}

static void mode_events(void)
{
	if (!events_begin())
		return;
	events_in_rhythm();
	events_at_a_read();
	events_at_a_frame();
	events_after_a_frame();
	events_title();
}
