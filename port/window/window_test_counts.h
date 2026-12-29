/* port/window/window_test_counts.h checks the window's reports against
   the measurements in window_test.cpp and the library's reports.

   Start with mode_vsync for the wait for the display's refresh.
   mode_cost times frames and gamepad reads.
   mode_events checks where the window counts events and their handling time.
   mode_rate measures the time for each group of frames.
   mode_title checks the frame rate in the title, even while the window is hidden.
   mode_summary supplies pictures whose lit pixels and checksums test.py checks. */

/* ---- the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC,
   docs/picture.md "Waiting for the display's refresh") ----

   test.py sets WINDOW_TEST_RENDERER to the expected renderer and
   WINDOW_TEST_REFRESH to "waits" or "none". It sets WINDOW_TEST_REFRESH_TIMED
   to 1 only for the software renderer, which waits by its own clock.
   The off-screen accelerated renderer accepts the request but never
   displays its buffer, so there is no delay to measure.
   test.py compares the rate printed here with the window's opening line. */

/* Present the first frame and check the renderer and display rate. Return the number shown. */
static int check_vsync_renderer(port_window_status &status, const char *expect, bool waits)
{
	start_input();
	int shown = present(320, 240, 31);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE vsync: renderer %s; waits %d at %d Hz; the window: %s\n", name ? name : "none (the window's surface)",
		status.refresh_wait, status.refresh_hertz, status.backend);
	TEST_CHECK("vsync", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	renderer_matches_setting("vsync", expect, name);
	TEST_CHECK("vsync", waits ? "the window's drawing waits for the display's refresh" :
		"the window's drawing does not wait for the display's refresh", status.refresh_wait == (waits ? 1 : 0));
	/* Ask the library itself for the rate, to compare it with the window's.
	   A failed call or a rate outside 1 to 999 Hz counts as unknown and
	   gives zero. The window has the same limits (window_library_draw.c). */
	library_mode display = {};
	int rate = g_desktop_mode && g_desktop_mode(0, &display) == 0 && display.rate > 0 &&
		display.rate < 1000 ? display.rate : 0;
	printf("NOTE vsync: the library gives the window's display a refresh rate of %d Hz (0: none)\n", rate);
	TEST_CHECK("vsync", "the refresh rate the window tells is the library's for the window's display, and only "
		"with the wait", status.refresh_hertz == (waits ? rate : 0));
	return shown;
}

/* Time the next 30 frames and compare the wait with the window's counters. */
static void check_vsync_wait(port_window_status &status, int shown, bool waits, bool timed)
{
	enum { FRAMES = 30 };
	unsigned long first_show = status.show_microseconds, first_wait = status.wait_microseconds;
	double began = host_seconds(HOST_CLOCK_STEADY);
	for (int i = 0; i < FRAMES; i++)
		shown += present(320, 240, 32 + (unsigned int)i);
	double took = host_seconds(HOST_CLOCK_STEADY) - began;
	port_window_read_status(&status);
	unsigned long waited = status.wait_microseconds - first_wait, showing = status.show_microseconds - first_show;
	printf("NOTE vsync: %d frames took %.1f ms by the test's clock; the window's showing %.1f ms, of which its "
		"hand-overs while waiting %.1f ms\n", (int)FRAMES, took * 1e3, showing / 1e3, waited / 1e3);
	TEST_CHECK("vsync", "every frame shown", shown == FRAMES + 1 && status.frames == FRAMES + 1);
	if (waits)
	{
		TEST_CHECK("vsync", "the hand-overs' time is counted apart, as a part of the showing's",
			waited > 0 && waited <= showing && status.wait_microseconds <= status.show_microseconds);
		if (timed)
		{
			/* at the display's rate (60 Hz when the library knows none), 30
			   frames span at least about 29 refreshes: a fifth of that is
			   left for the clocks' own steps */
			double hertz = status.refresh_hertz > 0 ? status.refresh_hertz : 60.0;
			double least = (FRAMES - 1) / hertz * 0.8;
			TEST_CHECK("vsync", "the frames come no faster than the display's refresh (by the test's clock, and in "
				"the window's waiting hand-overs)", took >= least && waited >= least * 1e6 * 0.9);
		}
	}
	else
		TEST_CHECK("vsync", "no time counted as waiting", status.wait_microseconds == 0);
}

/* Check that hiding the window suspends the wait and showing it restores the previous setting. */
static void check_vsync_visibility(port_window_status &status, bool waits)
{
	if (g_hide && g_show)
	{
		unsigned long before = status.wait_microseconds, undrawn = status.undrawn;
		g_hide(test_window());
		for (int i = 0; i < 5; i++)
			present(320, 240, 70 + (unsigned int)i);
		port_window_read_status(&status);
		TEST_CHECK("vsync", "hidden: nothing drawn and no wait", status.undrawn == undrawn + 5 &&
			status.wait_microseconds == before);
		g_show(test_window());
		port_window_library_keep_drawn(1);
		int shown = present(320, 240, 80);
		port_window_read_status(&status);
		TEST_CHECK("vsync", "shown again: drawn right, and the wait as before", shown == 1 &&
			status.refresh_wait == (waits ? 1 : 0) && (waits ? status.wait_microseconds > before :
			status.wait_microseconds == 0) && shown_right(320, 240, 320 * 4, true));
	}
	else
		TEST_CHECK("vsync", "the library's calls to hide and show a window are there", false);
}

/* Check the refresh setting at opening, over successive frames and across a change of visibility. */
static void mode_vsync()
{
	struct port_window_status status;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	const char *refresh = host_getenv("WINDOW_TEST_REFRESH");
	const char *timed = host_getenv("WINDOW_TEST_REFRESH_TIMED");
	bool waits = refresh && test_same(refresh, "waits");
	int shown = check_vsync_renderer(status, expect, waits);
	check_vsync_wait(status, shown, waits, timed && test_same(timed, "1"));
	check_vsync_visibility(status, waits);
}

/* Flip one pixel's blue byte in the first row so each frame differs from the last. */
static inline __attribute__((always_inline)) void change_frame_pixel(int frame)
{
	g_frame[(frame % 640) * 4] ^= 0xff;
}

enum { COST_FRAMES = 240 };
struct frame_cost
{
	struct port_window_status before, after;
	double took[COST_FRAMES];
	double wall, cpu, show, events, copy, draw, handover;
	int frames_over_elapsed_time, frames_at_least_half_accounted_for;
};

/* Open the window first, then time each frame against the window's counters. */
static void measure_frame_cost(frame_cost &cost)
{
	port_window_status &before = cost.before, &after = cost.after;
	start_input();
	make_frame(640, 480, 640 * 4, 3);
	int shown = port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
	port_window_read_status(&before);
	TEST_CHECK("cost", "the first frame opens the window; the opening's time is counted apart from the frames'",
		shown == 1 && before.frames == 1 && before.open_microseconds > 0);
	double accounted = 0;
	/* A busy host can delay the call outside the parts timed by the window. Compare
	   each frame's counters with the elapsed time for its call. */
	for (int i = 0; i < COST_FRAMES; i++)
	{
		change_frame_pixel(i);
		double wall_before = host_seconds(HOST_CLOCK_STEADY), cpu_before = host_seconds(HOST_CLOCK_THREAD_CPU);
		port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
		double cpu_after = host_seconds(HOST_CLOCK_THREAD_CPU), wall_after = host_seconds(HOST_CLOCK_STEADY);
		cost.took[i] = wall_after - wall_before;
		cost.wall += cost.took[i];
		cost.cpu += cpu_after - cpu_before;
		port_window_read_status(&after);
		double account = (after.show_microseconds + after.events_microseconds) * 1e-6 -
			(before.show_microseconds + before.events_microseconds) * 1e-6;
		cost.frames_over_elapsed_time += account - accounted > cost.took[i] + 5e-6;
		cost.frames_at_least_half_accounted_for += account - accounted >= cost.took[i] * 0.5;
		accounted = account;
	}
	cost.show = (after.show_microseconds - before.show_microseconds) * 1e-6;
	cost.events = (after.events_microseconds - before.events_microseconds) * 1e-6;
	/* Separate the copy, drawing and hand-over to the display. */
	cost.copy = (after.copy_microseconds - before.copy_microseconds) * 1e-6;
	cost.draw = (after.draw_microseconds - before.draw_microseconds) * 1e-6;
	cost.handover = (after.handover_microseconds - before.handover_microseconds) * 1e-6;
}

/* Check the total time, its parts and the per-frame bounds. */
static void check_frame_cost(const frame_cost &cost)
{
	const port_window_status &after = cost.after;
	TEST_CHECK("cost", "every frame was shown", after.frames == cost.before.frames + COST_FRAMES);
	TEST_CHECK("cost", "the window's account of its frames' time (showing and events) lies inside the time the calls "
		"took, and is most of it in most of the calls",
		cost.frames_over_elapsed_time == 0 && cost.frames_at_least_half_accounted_for > COST_FRAMES / 2);
	TEST_CHECK("cost", "the longest frame of the account is no shorter than the mean one",
		after.worst_frame_microseconds + 1 >= (unsigned long)((cost.show + cost.events) / COST_FRAMES * 1e6));
	TEST_CHECK("cost", "the showing's parts (the frame's copy, the drawing, the hand-over) lie inside the showing, and "
		"the copy took time", cost.copy > 0 && cost.copy + cost.draw + cost.handover <= cost.show + 0.001);
}

/* Sort the elapsed times for the median and report both sets of measurements. */
static void report_frame_cost(frame_cost &cost)
{
	const port_window_status &after = cost.after;
	double *took = cost.took;
	for (int i = 1; i < COST_FRAMES; i++) /* in order, for the middle one */
		for (int k = i; k > 0 && took[k] < took[k - 1]; k--)
		{
			double swap = took[k];
			took[k] = took[k - 1];
			took[k - 1] = swap;
		}
	printf("NOTE cost: 640 x 480 at scale %u, %s: a frame takes %lu us in the middle (least %lu, mean %lu, longest %lu; "
		"the thread's own CPU time, mean %lu us); by the window's account showing %lu us and events %lu us a frame; "
		"the opening took %lu us\n", after.scale, after.backend, (unsigned long)(took[COST_FRAMES / 2] * 1e6),
		(unsigned long)(took[0] * 1e6), (unsigned long)(cost.wall / COST_FRAMES * 1e6),
		(unsigned long)(took[COST_FRAMES - 1] * 1e6),
		(unsigned long)(cost.cpu / COST_FRAMES * 1e6), (unsigned long)(cost.show / COST_FRAMES * 1e6),
		(unsigned long)(cost.events / COST_FRAMES * 1e6), cost.before.open_microseconds);
	printf("NOTE cost: 640 x 480 at scale %u, %s: of the showing, the frame's copy %.1f us, the drawing %.1f us and the "
		"hand-over %.1f us a frame\n", after.scale, after.backend, cost.copy / COST_FRAMES * 1e6,
		cost.draw / COST_FRAMES * 1e6, cost.handover / COST_FRAMES * 1e6);
}

/* Time the game's reads of the keyboard port through the window's call. */
static void measure_gamepad_read_cost(DWORD port)
{
	enum { READS = 2000 };
	struct port_window_status before, after;
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("cost", "the game opens the keyboard's port", g_pad != 0);
	if (!g_pad)
		return;
	port_window_read_status(&before);
	double reads_before = host_seconds(HOST_CLOCK_STEADY);
	for (int i = 0; i < READS; i++)
		read_pad(g_pad);
	double reads_wall = host_seconds(HOST_CLOCK_STEADY) - reads_before;
	port_window_read_status(&after);
	double reads_inside = (after.read_microseconds - before.read_microseconds) * 1e-6;
	TEST_CHECK("cost", "every read went through the window's call and was counted", after.reads == before.reads + READS);
	TEST_CHECK("cost", "the window's account of the reads' time lies inside the time the reads took",
		reads_inside > 0 && reads_inside <= reads_wall + 0.001);
	printf("NOTE cost: a read of the keyboard's port takes %lu ns, of which the window's call before it %lu ns "
		"(%d reads, no event waiting)\n", (unsigned long)(reads_wall / READS * 1e9),
		(unsigned long)(reads_inside / READS * 1e9), (int)READS);
}

/* Checks the window's timing counters against independent measurements of
   frame presentation and gamepad reads. The NOTE lines report speed, which
   depends on how busy the host is. */
static void mode_cost()
{
	frame_cost cost = {};
	measure_frame_cost(cost);
	check_frame_cost(cost);
	report_frame_cost(cost);
	measure_gamepad_read_cost((DWORD)cost.after.port);
}

/* For one event source, put the time spent on each part between status
   snapshots a and b into parts, in seconds. Use the nanosecond counters
   because handling a few events can leave the whole microseconds unchanged.
   Whole microseconds can miss the time spent handling events at a read
   in about one run in twenty. */
static void events_parts(const struct port_window_status &a, const struct port_window_status &b, int source,
	double *parts)
{
	for (int i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		parts[i] = (unsigned long)(b.event_part_nanoseconds[source][i] - a.event_part_nanoseconds[source][i]) * 1e-9;
}

/* Return true if the nanosecond and microsecond counters give elapsed
   times within one microsecond of each other for every event source
   and part. Both counters come from the same sums. */
static bool events_parts_agree(const struct port_window_status &a, const struct port_window_status &b)
{
	for (int source = 0; source < PORT_WINDOW_SOURCES; source++)
		for (int i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		{
			double nanoseconds = (unsigned long)(b.event_part_nanoseconds[source][i] -
				a.event_part_nanoseconds[source][i]);
			double microseconds = (double)(b.event_part_microseconds[source][i] -
				a.event_part_microseconds[source][i]);
			if (nanoseconds / 1000.0 - microseconds > 1.0 || microseconds - nanoseconds / 1000.0 > 1.0)
				return false;
		}
	return true;
}

static bool events_ends_with(const char *text, const char *tail)
{
	unsigned long length = test_length(text), tail_length = test_length(tail);
	return length >= tail_length && test_same(text + length - tail_length, tail);
}

static double events_sum(const double *parts)
{
	double sum = 0;
	for (int i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		sum += parts[i];
	return sum;
}

/* Count messages of one kind at this source between the two snapshots. */
static unsigned long count_messages_of_kind(const port_window_status &a, const port_window_status &b,
	int source, int kind)
{
	return b.messages[source][kind] - a.messages[source][kind];
}

/* Count all messages taken at this source between the two snapshots. */
static unsigned long count_event_messages(const struct port_window_status &a, const struct port_window_status &b,
	int source)
{
	unsigned long count = 0;
	for (int kind = 0; kind < PORT_WINDOW_MESSAGE_KINDS; kind++)
		count += count_messages_of_kind(a, b, source, kind);
	return count;
}

/* Check the counts and times of the events over 80 frames, each followed by
   a gamepad read as in the game, with no event waiting. */
static void events_in_rhythm()
{
	enum { FRAMES = 80 };
	struct port_window_status a, b;
	double frame_parts[PORT_WINDOW_EVENT_PARTS], read_parts[PORT_WINDOW_EVENT_PARTS];
	port_window_read_status(&a);
	for (int i = 0; i < FRAMES; i++)
	{
		present_test_frame();
		read_pad(g_pad);
		host_usleep(15000);
	}
	port_window_read_status(&b);
	events_parts(a, b, PORT_WINDOW_AT_FRAME, frame_parts);
	events_parts(a, b, PORT_WINDOW_AT_READ, read_parts);
	double events = (b.events_microseconds - a.events_microseconds) * 1e-6;
	double reads = (b.read_microseconds - a.read_microseconds) * 1e-6;
	TEST_CHECK("events", "every frame and every read took the events once (the takings counted where they were made)",
		b.frames - a.frames == FRAMES && b.takings[PORT_WINDOW_AT_FRAME] - a.takings[PORT_WINDOW_AT_FRAME] == FRAMES &&
		b.reads - a.reads == FRAMES && b.takings[PORT_WINDOW_AT_READ] - a.takings[PORT_WINDOW_AT_READ] == FRAMES &&
		b.takings[PORT_WINDOW_AT_ANSWER] == a.takings[PORT_WINDOW_AT_ANSWER]);
	TEST_CHECK("events", "the frames' events by part lie inside the frames' events, and the queue's empty asks took "
		"time", events_sum(frame_parts) <= events + 0.001 && frame_parts[PORT_WINDOW_EVENT_EMPTY] > 0);
	TEST_CHECK("events", "the parts in nanoseconds agree with the parts in whole microseconds (within one each)",
		events_parts_agree(a, b));
	TEST_CHECK("events", "the reads' events by part lie inside the reads' time, and the gamepad state took time",
		events_sum(read_parts) <= reads + 0.001 && read_parts[PORT_WINDOW_EVENT_STATE] > 0);
	TEST_CHECK("events", "with the frame rate in the title, the title was set within the frames' events (over a "
		"second of frames)", b.title_updates > a.title_updates && frame_parts[PORT_WINDOW_EVENT_TITLE] > 0);
	printf("NOTE events: %s, a frame then a read, nothing waiting (%d of each): the frames' events %.1f us a frame (the "
		"queue asked %.1f, found empty %.1f, messages handled %.1f, the window kept %.1f, the gamepad state %.1f, the "
		"title %.1f); the reads' %.1f us a read (asked %.1f, empty %.1f, handled %.1f, kept %.1f, state %.1f); "
		"messages %lu at the frames, %lu at the reads\n", b.backend, (int)FRAMES, events / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_ASK] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_EMPTY] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_HANDLE] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_KEEP] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_STATE] / FRAMES * 1e6,
		frame_parts[PORT_WINDOW_EVENT_TITLE] / FRAMES * 1e6,
		reads / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_ASK] / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_EMPTY] / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_HANDLE] / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_KEEP] / FRAMES * 1e6,
		read_parts[PORT_WINDOW_EVENT_STATE] / FRAMES * 1e6,
		count_event_messages(a, b, PORT_WINDOW_AT_FRAME), count_event_messages(a, b, PORT_WINDOW_AT_READ));
}

/* each kind pushed, taken at a read: W, D and the left button down and
   a motion (input), the window uncovered (the window's own), an event
   of a kind the window does not know (other) */
static void events_at_a_read()
{
	struct port_window_status a, b;
	double read_parts[PORT_WINDOW_EVENT_PARTS];
	port_window_read_status(&a);
	push_key(KEY_W, true);
	push_key(KEY_D, true);
	push_button(1, true);
	push_motion(3, 0);
	push_window(LIBRARY_EXPOSED);
	library_event other;
	test_fill(&other, 0, sizeof(other));
	other.kind = 0x8000; /* the library's first event number for a program's own events */
	push(&other);
	read_pad(g_pad);
	port_window_read_status(&b);
	events_parts(a, b, PORT_WINDOW_AT_READ, read_parts);
	TEST_CHECK("events", "a read takes the waiting events: 4 input, 1 of the window's own, 1 other",
		count_messages_of_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 4 &&
		count_messages_of_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW) == 1 &&
		count_messages_of_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_OTHER) == 1 &&
		count_messages_of_kind(a, b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	TEST_CHECK("events", "and the asks that gave them and their handling took time",
		read_parts[PORT_WINDOW_EVENT_ASK] > 0 && read_parts[PORT_WINDOW_EVENT_HANDLE] > 0);
	TEST_CHECK("events", "the read gives W, D and the left button as the input mode does: the left stick up and "
		"right, the right trigger", g_state.Gamepad.sThumbLX == 32767 && g_state.Gamepad.sThumbLY == 32767 &&
		g_state.Gamepad.bAnalogButtons[7] == 255);
}

/* Check that a frame takes the releases of W, D and the left button, which
   events_at_a_read left held, and that the next read has nothing held. */
static void events_at_a_frame()
{
	struct port_window_status a, b;
	port_window_read_status(&a);
	push_key(KEY_W, false);
	push_key(KEY_D, false);
	push_button(1, false);
	present_test_frame();
	port_window_read_status(&b);
	TEST_CHECK("events", "a frame takes the waiting events: 3 input",
		count_messages_of_kind(a, b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		count_messages_of_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 0);
	host_usleep(20000);
	read_pad(g_pad);
	TEST_CHECK("events", "the next read: nothing held", analog_is(0, 0, 0, 0, 0, 0, 0, 0) &&
		g_state.Gamepad.wButtons == 0 && g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0);
}

/* the window's title as the library reads it, 0 when it cannot */
static const char *library_title(unsigned int window_id)
{
	void *window = g_window_from_id(window_id);
	return g_get_title && window ? g_get_title(window) : 0;
}

/* a pause with answers every 20 ms (docs/picture.md "While the game loads"):
   after a rate or two the title says that the game loads, and is then
   left alone until frames come */
static void events_in_a_pause()
{
	struct port_window_status a, b;
	port_window_read_status(&a);
	double began = host_seconds(HOST_CLOCK_STEADY), said = 0;
	struct port_window_status first = a;
	do
	{
		port_window_answer();
		host_usleep(20000);
		port_window_read_status(&b);
		if (!said && events_ends_with(b.title, "): loading, please wait"))
		{
			said = host_seconds(HOST_CLOCK_STEADY);
			first = b;
		}
	} while (host_seconds(HOST_CLOCK_STEADY) - began < 9.0 && !(said && host_seconds(HOST_CLOCK_STEADY) - said > 1.5));
	const char *kept = library_title(b.window_id);
	printf("NOTE events: a pause with answers: %lu rates, then after %.1f s the title \"%s\", the library keeps \"%s\"\n",
		b.title_updates - a.title_updates, said - began, b.title, kept ? kept : "(not read)");
	TEST_CHECK("events", "in a pause of over two seconds the title says that the game loads, as the library reads it too, "
		"and no rate comes after that", said && said - began > 1.4 && b.title_updates == first.title_updates &&
		events_ends_with(b.title, "): loading, please wait") && kept && test_same(kept, b.title));
	present_test_frame();
	present_test_frame();
	port_window_read_status(&b);
	kept = library_title(b.window_id);
	TEST_CHECK("events", "with the next frames it is the window's own again", events_ends_with(b.title, "(native port)") &&
		kept && test_same(kept, b.title));
}

/* Check event counts and times at frames and gamepad reads, first with
   an empty queue and then with known events. Check the resulting gamepad
   state and the title during play and a pause in frame presentation. */
static void mode_events()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	read_pad(g_pad);
	events_in_rhythm();
	events_at_a_read();
	events_at_a_frame();
	events_in_a_pause();
}

/* Presents frames a fixed pause apart and prints the elapsed time for each
   group so test.py can check the window's reported frame rate. The first
   interval starts after the first frame and includes one fewer pause. */
static void mode_rate()
{
	enum { FRAMES = 90, EVERY = 30, PAUSE_US = 10000 };
	start_input();
	make_frame(640, 480, 640 * 4, 3);
	double mark = 0;
	int shown = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		change_frame_pixel(i);
		shown += port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
		double now = host_seconds(HOST_CLOCK_STEADY);
		if (i == 0)
			mark = now;         /* the window's own first count starts when it has opened */
		if ((i + 1) % EVERY == 0)
		{
			printf("NOTE rate: frames %d to %d took %lu us by the test's clock (a pause of %d us after each)\n",
				i + 2 - EVERY, i + 1, (unsigned long)((now - mark) * 1e6), (int)PAUSE_US);
			mark = now;
		}
		host_usleep(PAUSE_US);
	}
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("rate", "every frame was shown", shown == FRAMES && status.frames == FRAMES);
}

#include "window_test_rate.h"

enum { TITLE_FRAMES = 260, TITLE_HIDE_AT = 150, TITLE_PAUSE_US = 10000 };

struct title_run
{
	int last = -1, updates = 0, hidden_updates = 0, shown = 0;
	bool rates_formatted = true, library_agrees = true, frames_match = true;
	bool spaced = true, bounded = true, rates_agree = true, waited = true;
	bool hidden = false;
	double longest = 0, first_frame = 0;
	unsigned long seen = 0;
};

/* Compare a new title with the library's copy and the rate measured since the previous update. */
static void record_title_update(title_run &run, const struct port_window_status &status, int i, const double *after)
{
	double rate = 0;
	const char *read = library_title(status.window_id);
	bool form = title_rate(status.title, &rate);
	double window_rate = status.title_microseconds ? status.title_frames * 1e6 / status.title_microseconds : 0;
	unsigned long expected = run.last < 0 ? (unsigned long)i + 1 : (unsigned long)(i - run.last);
	double since = after[i] - (run.last < 0 ? after[0] : after[run.last]);
	double own = since > 0 ? expected / since : 0;
	printf("NOTE title: frame %d, %.3f s after the first by the test's clock%s: \"%s\" (the library reads "
		"\"%s\"); the window counted %lu frames in %.3f s, the test %lu in %.3f s\n", i + 1,
		after[i] - after[0], i >= TITLE_HIDE_AT && run.hidden ? ", the window hidden" : "", status.title,
		read ? read : "(nothing)", status.title_frames, status.title_microseconds / 1e6, expected, since);
	/* The title gives one decimal, so it can be half a tenth off the window's
	   rate. The limit of 0.051 leaves a little more. */
	run.rates_formatted = run.rates_formatted && form && status.title_updates == run.seen + 1 &&
		rate - window_rate < 0.051 && window_rate - rate < 0.051;
	run.library_agrees = run.library_agrees && read && test_same(read, status.title);
	run.frames_match = run.frames_match && status.title_frames == expected;
	if (run.last < 0)
		run.waited = run.waited && since + run.first_frame >= 0.9;
	else
	{
		run.spaced = run.spaced && since >= 0.9;
		/* each frame since the last rate is followed by a pause of
		   the test's, so no rate after the first can be above one
		   frame a pause */
		run.bounded = run.bounded && window_rate <= 1e6 / TITLE_PAUSE_US + 0.001;
		run.rates_agree = run.rates_agree && window_rate >= own * 0.75 && window_rate <= own * 1.25;
	}
	if (since > run.longest)
		run.longest = since;
	run.updates++;
	if (i >= TITLE_HIDE_AT && run.hidden)
		run.hidden_updates++;
	run.last = i;
	run.seen = status.title_updates;
}

/* Time the frames and title changes, including the last stretch without an update. */
static void measure_title_updates(title_run &run)
{
	static double after[TITLE_FRAMES];
	struct port_window_status status;
	for (int i = 0; i < TITLE_FRAMES; i++)
	{
		if (i == TITLE_HIDE_AT && g_hide)
		{
			g_hide(test_window());
			run.hidden = true;
		}
		change_frame_pixel(i);
		run.shown += port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
		after[i] = host_seconds(HOST_CLOCK_STEADY);
		port_window_read_status(&status);
		/* the window's first rate counts from its opening, which comes
		   before the first frame's showing and events: their time, by the
		   window's own count, is added to the test's clock for the first */
		if (i == 0)
			run.first_frame = (status.show_microseconds + status.events_microseconds) / 1e6;
		if (status.title_updates != run.seen)
			record_title_update(run, status, i, after);
		host_usleep(TITLE_PAUSE_US);
	}
	if (run.hidden && g_show)
		g_show(test_window());
	double tail = after[TITLE_FRAMES - 1] - (run.last < 0 ? after[0] : after[run.last]);
	if (tail > run.longest)
		run.longest = tail;
}

/* Check that the window accounts for every frame and draws only the visible ones. */
static void hidden_frames_are_not_drawn(const title_run &run, const struct port_window_status &status)
{
	TEST_CHECK("title", "every frame was handed to the window; those after it was hidden were not drawn",
		status.frames + status.undrawn == TITLE_FRAMES && run.shown == (run.hidden ? TITLE_HIDE_AT : TITLE_FRAMES));
}

/* Check that the window and library keep the original title when the rate is off. */
static void title_stays_unchanged(const title_run &run, const struct port_window_status &status, const char *read)
{
	TEST_CHECK("title", "without HALO2_PORT_WINDOW_TITLE_RATE=1 the title stays the window's own, with no rate, "
		"as the library reads it too", status.title_rate == 0 && status.title_updates == 0 && run.updates == 0 &&
		test_same(status.title, "Halo 2 (native port)") && read && test_same(read, status.title));
}

/* Check that the window reports the requested title setting. */
static void status_reports_title_rate(const struct port_window_status &status)
{
	TEST_CHECK("title", "with HALO2_PORT_WINDOW_TITLE_RATE=1 the status says the title shows the frame rate",
		status.title_rate == 1);
}

/* Check that no gap between rates exceeds two seconds, including the end of the run. */
static void title_updates_within_two_seconds(const title_run &run)
{
	TEST_CHECK("title", "the title is given a rate at least every 2 s by the test's clock (2 or more in the frames' "
		"2.6 s)", run.updates >= 2 && run.longest <= 2.0);
}

/* Check the delay from opening to the first rate, including the first frame. */
static void first_rate_waits_for_a_second(const title_run &run)
{
	TEST_CHECK("title", "the first rate not before about a second after the window opened (0.9 s by the test's "
		"clock and the first frame's own time)", run.updates > 0 && run.waited);
}

/* Check that later rates also wait about a second. */
static void rates_are_at_least_a_second_apart(const title_run &run)
{
	TEST_CHECK("title", "no two rates within about a second (0.9 s by the test's clock)", run.spaced);
}

/* Check the title format and rounding of every rate the window reported. */
static void title_shows_rate_to_one_decimal(const title_run &run)
{
	TEST_CHECK("title", "each title reads \"Halo 2 (native port), R frames a second\", R with one decimal the "
		"window's frames over its seconds", run.updates > 0 && run.rates_formatted);
}

/* Check that the library returned every title the window set. */
static void library_reads_the_same_title(const title_run &run)
{
	TEST_CHECK("title", "the library reads the title the window set", run.updates > 0 && run.library_agrees);
}

/* Check each frame count, including at least one update while hidden if the window could hide. */
static void rates_count_hidden_frames_too(const title_run &run)
{
	TEST_CHECK("title", "each rate counts the frames handed over since the one before (the first since the window "
		"opened, its first frame too), the hidden window's frames as well", run.updates > 0 && run.frames_match &&
		(!run.hidden || run.hidden_updates >= 1));
}

/* Check later rates against the pause limit and the rate measured by the test. */
static void rates_match_the_test_clock(const title_run &run)
{
	TEST_CHECK("title", "no rate after the first above one frame a pause (100 a second), and each within a quarter "
		"of the test's own count over its clock", run.bounded && run.rates_agree);
}

/* With HALO2_PORT_WINDOW_TITLE_RATE=1, check each title's format and
   compare it with the library's copy. Check the rate against the test's
   frame count and clock. The first interval starts when the window opens
   and includes the first frame. Frames still count while the window is
   hidden. With any other setting or none, the title stays unchanged. */
static void mode_title()
{
	const char *setting = host_getenv("HALO2_PORT_WINDOW_TITLE_RATE");
	bool on = setting && test_same(setting, "1");
	start_input();
	make_frame(640, 480, 640 * 4, 5);
	title_run run;
	measure_title_updates(run);
	struct port_window_status status;
	port_window_read_status(&status);
	const char *read = library_title(status.window_id);
	printf("NOTE title: %d titles with a rate (%d while hidden), the longest stretch without a new one %.3f s by the "
		"test's clock; the title at the end \"%s\" (the library reads \"%s\")\n", run.updates, run.hidden_updates,
		run.longest, status.title, read ? read : "(nothing)");

	hidden_frames_are_not_drawn(run, status);
	if (!on)
	{
		title_stays_unchanged(run, status, read);
		return;
	}
	status_reports_title_rate(status);
	title_updates_within_two_seconds(run);
	first_rate_waits_for_a_second(run);
	rates_are_at_least_a_second_apart(run);
	title_shows_rate_to_one_decimal(run);
	library_reads_the_same_title(run);
	rates_count_hidden_frames_too(run);
	rates_match_the_test_clock(run);
}

/* Fills g_frame with a pattern whose lit pixel count and checksum test.py
   checks independently with HALO2_PORT_WINDOW_COUNTS=1.
   Rule 0 gives black, 1 lights one pixel, 2 derives colors from x and y,
   and 3 lights three pixels in different color channels.
   Neither the fourth byte of each pixel nor the row padding counts. */
static void summary_frame(unsigned int width, unsigned int height, unsigned int pitch, int rule, unsigned char fourth,
	unsigned char filler)
{
	memset(g_frame, filler, (size_t)pitch * height);
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width; x++)
		{
			unsigned char *p = g_frame + y * pitch + x * 4;
			if (rule == 2)
			{
				p[0] = (unsigned char)(x * 3 + y);
				p[1] = (unsigned char)(x ^ y);
				p[2] = (unsigned char)(x * y);
			}
			else
			{
				p[0] = (rule == 1 || rule == 3) && x == 5 && y == 7;
				p[1] = rule == 3 && x == 6 && y == 7 ? 2 : 0;
				p[2] = rule == 3 && x == 7 && y == 7 ? 0x80 : 0;
			}
			p[3] = fourth;
		}
}

static void mode_summary()
{
	static const struct
	{
		unsigned int width, height, row_padding_bytes;
		int rule;
		unsigned char fourth, filler;
		unsigned int format;
	} frames[] = {
		{64, 48, 0, 0, 0xff, 0xff, PORT_WINDOW_FORMAT_LINEAR_ARGB8888},
		{64, 48, 12, 1, 0x00, 0xee, PORT_WINDOW_FORMAT_LINEAR_ARGB8888},
		{64, 48, 12, 2, 0x5a, 0x11, PORT_WINDOW_FORMAT_LINEAR_ARGB8888},
		{64, 48, 0, 2, 0xa5, 0x00, PORT_WINDOW_FORMAT_LINEAR_XRGB8888},
		{32, 24, 4, 2, 0x01, 0x77, PORT_WINDOW_FORMAT_LINEAR_ARGB8888},
		{64, 48, 0, 3, 0x80, 0x00, PORT_WINDOW_FORMAT_LINEAR_XRGB8888},
	};
	enum { FRAMES = sizeof(frames) / sizeof(frames[0]), PAUSE_US = 50000 };
	start_input();
	int shown = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		unsigned int pitch = frames[i].width * 4 + frames[i].row_padding_bytes;
		summary_frame(frames[i].width, frames[i].height, pitch, frames[i].rule, frames[i].fourth, frames[i].filler);
		shown += port_window_present(g_frame, frames[i].width, frames[i].height, pitch, frames[i].format);
		printf("NOTE summary: frame %d rule %d size %u x %u pause %d us\n", i + 1, frames[i].rule, frames[i].width,
			frames[i].height, (int)PAUSE_US);
		host_usleep(PAUSE_US);
	}
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("summary", "every frame was shown", shown == FRAMES && status.frames == FRAMES);
}
