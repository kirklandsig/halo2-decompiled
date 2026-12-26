/* port/window/window_test_counts.h: a part of window_test.cpp, what the window
   says of itself: the wait for the display's refresh, its cost, the events'
   parts, the frame rate, the table of frames and the title. */

/* ---- the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC,
   README.md "Waiting for the display's refresh") ----

   test.py names the renderer the run must have (WINDOW_TEST_RENDERER, as
   in the renderer mode) and whether its hand-overs must wait
   (WINDOW_TEST_REFRESH: waits, or none) and, where they wait, whether the
   wait can be timed on this driver (WINDOW_TEST_REFRESH_TIMED: 1 for the
   library's software renderer, which waits by its own clock at the
   display's rate; the off-screen driver's accelerated renderer takes the
   wait, but its drawing buffer is never shown, so nothing waits there).
   The display's refresh rate the window told is printed for test.py,
   which finds it in the opening line. */
static void mode_vsync()
{
	enum { FRAMES = 30 };
	struct port_window_status status;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	const char *refresh = host_getenv("WINDOW_TEST_REFRESH");
	const char *timed = host_getenv("WINDOW_TEST_REFRESH_TIMED");
	bool waits = refresh && test_same(refresh, "waits");
	start_input();
	int shown = present(320, 240, 31);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE vsync: renderer %s; waits %d at %d Hz; the window: %s\n", name ? name : "none (the window's surface)",
		status.refresh_wait, status.refresh_hertz, status.backend);
	TEST_CHECK("vsync", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	bool as_expected = expect && (test_same(expect, "none") ? name == 0 :
		test_same(expect, "accelerated") ? (name != 0 && !test_same(name, "software")) :
		(name != 0 && test_same(name, expect)));
	TEST_CHECK("vsync", "the way to draw is the one the setting and the driver give", as_expected);
	TEST_CHECK("vsync", waits ? "the window's drawing waits for the display's refresh" :
		"the window's drawing does not wait for the display's refresh", status.refresh_wait == (waits ? 1 : 0));
	/* the rate the library gives for the window's display, asked here
	   apart from the window's code (0 where it knows none) */
	library_mode display;
	test_fill(&display, 0, sizeof(display));
	int rate = g_window_mode && g_window_mode(test_window(), &display) == 0 && display.rate > 0 &&
		display.rate < 1000 ? display.rate : 0;
	printf("NOTE vsync: the library gives the window's display a refresh rate of %d Hz (0: none)\n", rate);
	TEST_CHECK("vsync", "the refresh rate the window tells is the library's for the window's display, and only "
		"with the wait", status.refresh_hertz == (waits ? rate : 0));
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
		if (timed && test_same(timed, "1"))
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
	/* hidden: nothing drawn, so no hand-over and no wait */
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
		shown = present(320, 240, 80);
		port_window_read_status(&status);
		TEST_CHECK("vsync", "shown again: drawn right, and the wait as before", shown == 1 &&
			status.refresh_wait == (waits ? 1 : 0) && (waits ? status.wait_microseconds > before :
			status.wait_microseconds == 0) && shown_right(320, 240, 320 * 4, true));
	}
	else
		TEST_CHECK("vsync", "the library's calls to hide and show a window are there", false);
}

/* the window's own cost: frames of the game's size presented one after
   another and the port read many times, each timed from outside the call
   and by the window's own account (port_window_read_status), which a frame
   rate measurement takes off. The numbers go out as NOTE lines; the checks
   are of the account, not of the speed (the host may be busy). */
static void mode_cost()
{
	enum { FRAMES = 240, READS = 2000 };
	static double took[FRAMES];
	struct port_window_status before, after;
	start_input();
	make_frame(640, 480, 640 * 4, 3);
	int shown = port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&before);
	TEST_CHECK("cost", "the first frame opens the window; the opening's time is counted apart from the frames'",
		shown == 1 && before.frames == 1 && before.open_microseconds > 0);
	double wall = 0, cpu = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		g_frame[(i * 4) % (640 * 4)] ^= 0xff; /* each frame differs from the last */
		double wall_before = host_seconds(HOST_CLOCK_STEADY), cpu_before = host_seconds(HOST_CLOCK_THREAD_CPU);
		port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		double cpu_after = host_seconds(HOST_CLOCK_THREAD_CPU), wall_after = host_seconds(HOST_CLOCK_STEADY);
		took[i] = wall_after - wall_before;
		wall += took[i];
		cpu += cpu_after - cpu_before;
	}
	port_window_read_status(&after);
	double show = (after.show_microseconds - before.show_microseconds) * 1e-6;
	double events = (after.events_microseconds - before.events_microseconds) * 1e-6;
	TEST_CHECK("cost", "every frame was shown", after.frames == before.frames + FRAMES);
	TEST_CHECK("cost", "the window's account of its frames' time (showing and events) lies inside the time the calls "
		"took, and is most of it", show + events <= wall + 0.001 && show + events >= wall * 0.5);
	TEST_CHECK("cost", "the longest frame of the account is no shorter than the mean one",
		after.worst_frame_microseconds + 1 >= (unsigned long)((show + events) / FRAMES * 1e6));
	/* the showing's parts (the frame's copy, the drawing, the
	   hand-over) lie inside the showing, the copy is never nothing */
	double copy = (after.copy_microseconds - before.copy_microseconds) * 1e-6;
	double draw = (after.draw_microseconds - before.draw_microseconds) * 1e-6;
	double handover = (after.handover_microseconds - before.handover_microseconds) * 1e-6;
	TEST_CHECK("cost", "the showing's parts (the frame's copy, the drawing, the hand-over) lie inside the showing, and "
		"the copy took time", copy > 0 && copy + draw + handover <= show + 0.001);
	for (int i = 1; i < FRAMES; i++) /* in order, for the middle one */
		for (int k = i; k > 0 && took[k] < took[k - 1]; k--)
		{
			double swap = took[k];
			took[k] = took[k - 1];
			took[k - 1] = swap;
		}
	printf("NOTE cost: 640 x 480 at scale %u, %s: a frame takes %lu us in the middle (least %lu, mean %lu, longest %lu; "
		"the thread's own CPU time, mean %lu us); by the window's account showing %lu us and events %lu us a frame; "
		"the opening took %lu us\n", after.scale, after.backend, (unsigned long)(took[FRAMES / 2] * 1e6),
		(unsigned long)(took[0] * 1e6), (unsigned long)(wall / FRAMES * 1e6), (unsigned long)(took[FRAMES - 1] * 1e6),
		(unsigned long)(cpu / FRAMES * 1e6), (unsigned long)(show / FRAMES * 1e6),
		(unsigned long)(events / FRAMES * 1e6), before.open_microseconds);
	printf("NOTE cost: 640 x 480 at scale %u, %s: of the showing, the frame's copy %.1f us, the drawing %.1f us and the "
		"hand-over %.1f us a frame\n", after.scale, after.backend, copy / FRAMES * 1e6, draw / FRAMES * 1e6,
		handover / FRAMES * 1e6);

	/* the game's reads of the port, each through the window's call */
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)after.port, XDEVICE_NO_SLOT, 0);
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

/* where the events' time goes (README.md "Where the events'
   time goes"). The game's rhythm, a frame and then a read of the window's
   port, nothing waiting; then events of each kind pushed into the
   library's own queue and taken at a read, and again at a frame; with
   HALO2_PORT_WINDOW_TITLE_RATE=1 the frames run over a second, so the
   title is set. The window's account by where the events were taken and
   by part must lie inside its own times for them, count every taking and
   each message by its kind, and leave the answers as they were: the state
   each read gives is the input mode's. The parts are read in
   nanoseconds (window.h, event_part_nanoseconds): the whole microseconds
   are cut from running sums, so one read's handling of a few events, under
   a microsecond, could leave them unchanged (a check below failed so in
   about one run of twenty) */
static void events_parts(const struct port_window_status &a, const struct port_window_status &b, int source,
	double *parts)
{
	for (int i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		parts[i] = (unsigned long)(b.event_part_nanoseconds[source][i] - a.event_part_nanoseconds[source][i]) * 1e-9;
}

/* the same parts in whole microseconds agree with them: within a
   microsecond each, both being cut from the same sums */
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

static unsigned long events_kind(const struct port_window_status &a, const struct port_window_status &b, int source,
	int kind)
{
	return b.messages[source][kind] - a.messages[source][kind];
}

static void mode_events()
{
	enum { FRAMES = 80 };
	struct port_window_status a, b;
	double frame_parts[PORT_WINDOW_EVENT_PARTS], read_parts[PORT_WINDOW_EVENT_PARTS];
	start_input();
	if (!open_window_and_pad(0))
		return;
	read_pad(g_pad);
	/* the game's rhythm with nothing waiting: a frame, then a read */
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
		frame_parts[0] / FRAMES * 1e6, frame_parts[1] / FRAMES * 1e6, frame_parts[2] / FRAMES * 1e6,
		frame_parts[3] / FRAMES * 1e6, frame_parts[4] / FRAMES * 1e6, frame_parts[5] / FRAMES * 1e6,
		reads / FRAMES * 1e6, read_parts[0] / FRAMES * 1e6, read_parts[1] / FRAMES * 1e6, read_parts[2] / FRAMES * 1e6,
		read_parts[3] / FRAMES * 1e6, read_parts[4] / FRAMES * 1e6,
		events_kind(a, b, 0, 0) + events_kind(a, b, 0, 1) + events_kind(a, b, 0, 2),
		events_kind(a, b, 1, 0) + events_kind(a, b, 1, 1) + events_kind(a, b, 1, 2));

	/* each kind pushed, taken at a read: W, D and the left button down and
	   a motion (input), the window uncovered (the window's own), an event
	   of a kind the window does not know (other) */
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
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 4 &&
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW) == 1 &&
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_OTHER) == 1 &&
		events_kind(a, b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	TEST_CHECK("events", "and the asks that gave them and their handling took time",
		read_parts[PORT_WINDOW_EVENT_ASK] > 0 && read_parts[PORT_WINDOW_EVENT_HANDLE] > 0);
	TEST_CHECK("events", "the read gives W, D and the left button as the input mode does: the left stick up and "
		"right, the right trigger", sticks_are(32767, 32767, g_state.Gamepad.sThumbRX, g_state.Gamepad.sThumbRY) &&
		g_state.Gamepad.bAnalogButtons[7] == 255);
	/* let go, taken by a frame this time, then a read gives nothing held */
	port_window_read_status(&a);
	push_key(KEY_W, false);
	push_key(KEY_D, false);
	push_button(1, false);
	present_test_frame();
	port_window_read_status(&b);
	TEST_CHECK("events", "a frame takes the waiting events: 3 input",
		events_kind(a, b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 0);
	host_usleep(20000);
	read_pad(g_pad);
	TEST_CHECK("events", "the next read: nothing held", analog_is(0, 0, 0, 0, 0, 0, 0, 0) &&
		g_state.Gamepad.wButtons == 0 && g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0);
	/* a pause with answers every 20 ms (README.md "While the game loads"):
	   after a rate or two the title says that the game loads, and is then
	   left alone until frames come */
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
	const char *kept = g_get_title ? g_get_title(g_window_from_id(b.window_id)) : NULL;
	printf("NOTE events: a pause with answers: %lu rates, then after %.1f s the title \"%s\", the library keeps \"%s\"\n",
		b.title_updates - a.title_updates, said - began, b.title, kept ? kept : "(not read)");
	TEST_CHECK("events", "in a pause of over two seconds the title says that the game loads, as the library reads it too, "
		"and no rate comes after that", said && said - began > 1.4 && b.title_updates == first.title_updates &&
		events_ends_with(b.title, "): loading, please wait") && kept && test_same(kept, b.title));
	present_test_frame();
	present_test_frame();
	port_window_read_status(&b);
	kept = g_get_title ? g_get_title(g_window_from_id(b.window_id)) : NULL;
	TEST_CHECK("events", "with the next frames it is the window's own again", events_ends_with(b.title, "(native port)") &&
		kept && test_same(kept, b.title));
}

/* the frame rate in the line of counts (HALO2_PORT_WINDOW_COUNTS=30):
   frames presented a known pause apart, so no more than 100 a second can
   be shown. The time each 30 frames took by the test's own clock goes out
   as a NOTE line; test.py holds the window's lines against them. */
static void mode_rate()
{
	enum { FRAMES = 90, EVERY = 30, PAUSE_US = 10000 };
	start_input();
	make_frame(640, 480, 640 * 4, 3);
	double mark = 0;
	int shown = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		g_frame[(i * 4) % (640 * 4)] ^= 0xff; /* each frame differs from the last */
		shown += port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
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

/* the window's title as the library reads it, 0 when it cannot */
static const char *library_title()
{
	void *window = test_window();
	return g_get_title && window ? g_get_title(window) : 0;
}

/* a title of the form "Halo 2 (native port), R frames a second", R with
   one decimal: true, with R in rate; false for any other text */
static bool title_rate(const char *title, double *rate)
{
	static const char head[] = "Halo 2 (native port), ";
	unsigned long i = 0;
	if (!title)
		return false;
	for (; head[i]; i++)
		if (title[i] != head[i])
			return false;
	const char *at = title + i;
	double value = 0;
	int digits = 0;
	for (; *at >= '0' && *at <= '9'; at++, digits++)
		value = value * 10 + (*at - '0');
	if (!digits || *at != '.' || at[1] < '0' || at[1] > '9')
		return false;
	value += (at[1] - '0') / 10.0;
	if (!test_same(at + 2, " frames a second"))
		return false;
	*rate = value;
	return true;
}

/* the game's frame rate in the title (HALO2_PORT_WINDOW_TITLE_RATE=1): 260
   frames a pause of 10 ms apart, the last 110 with the window hidden (not
   drawn, still the game's frames). Each time the status says the title
   was given a new rate, the title is held against its form, the library's
   own reading of it, the frames the test handed over since the last one
   (the first: since the window opened, the first frame too) and the
   test's own clock for them. Without the setting (or with 0, or another
   word) the title stays the window's own. A NOTE line gives each title. */
static void mode_title()
{
	enum { FRAMES = 260, HIDE_AT = 150, PAUSE_US = 10000 };
	const char *setting = host_getenv("HALO2_PORT_WINDOW_TITLE_RATE");
	bool on = setting && test_same(setting, "1");
	static double after[FRAMES];
	struct port_window_status status;
	start_input();
	make_frame(640, 480, 640 * 4, 5);
	int last = -1, updates = 0, hidden_updates = 0, shown = 0;
	bool forms = true, library = true, counted = true, spaced = true, bounded = true, agree = true, early = true;
	bool hidden = false;
	double longest = 0, first_frame = 0;
	unsigned long seen = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		if (i == HIDE_AT && g_hide)
		{
			g_hide(test_window());
			hidden = true;
		}
		g_frame[(i * 4) % (640 * 4)] ^= 0xff; /* each frame differs from the last */
		shown += port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		after[i] = host_seconds(HOST_CLOCK_STEADY);
		port_window_read_status(&status);
		/* the window's first rate counts from its opening, which comes
		   before the first frame's showing and events: their time, by the
		   window's own count, is added to the test's clock for the first */
		if (i == 0)
			first_frame = (status.show_microseconds + status.events_microseconds) / 1e6;
		if (status.title_updates != seen)
		{
			double rate = 0;
			const char *read = library_title();
			bool form = title_rate(status.title, &rate);
			double window_rate = status.title_microseconds ? status.title_frames * 1e6 / status.title_microseconds : 0;
			unsigned long expected = last < 0 ? (unsigned long)i + 1 : (unsigned long)(i - last);
			double since = after[i] - (last < 0 ? after[0] : after[last]);
			double own = since > 0 ? expected / since : 0;
			printf("NOTE title: frame %d, %.3f s after the first by the test's clock%s: \"%s\" (the library reads "
				"\"%s\"); the window counted %lu frames in %.3f s, the test %lu in %.3f s\n", i + 1,
				after[i] - after[0], i >= HIDE_AT && hidden ? ", the window hidden" : "", status.title,
				read ? read : "(nothing)", status.title_frames, status.title_microseconds / 1e6, expected, since);
			forms = forms && form && status.title_updates == seen + 1 && rate - window_rate < 0.051 &&
				window_rate - rate < 0.051;
			library = library && read && test_same(read, status.title);
			counted = counted && status.title_frames == expected;
			if (last < 0)
				early = early && since + first_frame >= 0.9;
			else
			{
				spaced = spaced && since >= 0.9;
				/* each frame since the last rate is followed by a pause of
				   the test's, so no rate after the first can be above one
				   frame a pause */
				bounded = bounded && window_rate <= 1e6 / PAUSE_US + 0.001;
				agree = agree && window_rate >= own * 0.75 && window_rate <= own * 1.25;
			}
			if (since > longest)
				longest = since;
			updates++;
			if (i >= HIDE_AT && hidden)
				hidden_updates++;
			last = i;
			seen = status.title_updates;
		}
		host_usleep(PAUSE_US);
	}
	if (hidden && g_show)
		g_show(test_window());
	double tail = after[FRAMES - 1] - (last < 0 ? after[0] : after[last]);
	if (tail > longest)
		longest = tail;
	port_window_read_status(&status);
	const char *read = library_title();
	printf("NOTE title: %d titles with a rate (%d while hidden), the longest stretch without a new one %.3f s by the "
		"test's clock; the title at the end \"%s\" (the library reads \"%s\")\n", updates, hidden_updates, longest,
		status.title, read ? read : "(nothing)");
	TEST_CHECK("title", "every frame was handed to the window; those after it was hidden were not drawn",
		status.frames + status.undrawn == FRAMES && shown == (hidden ? HIDE_AT : FRAMES));
	if (!on)
	{
		TEST_CHECK("title", "without HALO2_PORT_WINDOW_TITLE_RATE=1 the title stays the window's own, with no rate, "
			"as the library reads it too", status.title_rate == 0 && status.title_updates == 0 && updates == 0 &&
			test_same(status.title, "Halo 2 (native port)") && read && test_same(read, status.title));
		return;
	}
	TEST_CHECK("title", "with HALO2_PORT_WINDOW_TITLE_RATE=1 the status says the title shows the frame rate",
		status.title_rate == 1);
	TEST_CHECK("title", "the title is given a rate at least every 2 s by the test's clock (2 or more in the frames' "
		"2.6 s)", updates >= 2 && longest <= 2.0);
	TEST_CHECK("title", "the first rate not before about a second after the window opened (0.9 s by the test's "
		"clock and the first frame's own time)", updates > 0 && early);
	TEST_CHECK("title", "no two rates within about a second (0.9 s by the test's clock)", spaced);
	TEST_CHECK("title", "each title reads \"Halo 2 (native port), R frames a second\", R with one decimal the "
		"window's frames over its seconds", updates > 0 && forms);
	TEST_CHECK("title", "the library reads the title the window set", updates > 0 && library);
	TEST_CHECK("title", "each rate counts the frames handed over since the one before (the first since the window "
		"opened, its first frame too), the hidden window's frames as well", updates > 0 && counted &&
		(!hidden || hidden_updates >= 1));
	TEST_CHECK("title", "no rate after the first above one frame a pause (100 a second), and each within a quarter "
		"of the test's own count over its clock", bounded && agree);
}

/* the frame's line in the counts (HALO2_PORT_WINDOW_COUNTS=1: when the
   frame came, its pixels that are not black, a checksum of its colours).
   Each frame here follows a rule test.py knows, and test.py works the
   numbers out itself: rule 0 is black, rule 1 one pixel with one colour
   byte at 1, rule 2 a pattern of the pixel's place, rule 3 three pixels
   lit in one colour byte each. The fourth bytes and
   the room after the rows differ from frame to frame and must not count;
   a NOTE line says what each frame was. */
static void summary_frame(unsigned int width, unsigned int height, unsigned int pitch, int rule, unsigned char fourth,
	unsigned char room)
{
	memset(g_frame, room, (size_t)pitch * height);
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width; x++)
		{
			unsigned char *p = g_frame + y * pitch + x * 4;
			p[0] = rule == 2 ? (unsigned char)(x * 3 + y) : (unsigned char)((rule == 1 || rule == 3) && x == 5 && y == 7);
			p[1] = rule == 2 ? (unsigned char)(x ^ y) : (unsigned char)(rule == 3 && x == 6 && y == 7 ? 2 : 0);
			p[2] = rule == 2 ? (unsigned char)(x * y) : (unsigned char)(rule == 3 && x == 7 && y == 7 ? 0x80 : 0);
			p[3] = fourth;
		}
}

static void mode_summary()
{
	static const struct
	{
		unsigned int width, height, room;
		int rule;
		unsigned char fourth, filler;
		unsigned int format;
	} frames[] = {
		{64, 48, 0, 0, 0xff, 0xff, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 12, 1, 0x00, 0xee, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 12, 2, 0x5a, 0x11, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 0, 2, 0xa5, 0x00, PORT_WINDOW_FORMAT_LINEAR_B},
		{32, 24, 4, 2, 0x01, 0x77, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 0, 3, 0x80, 0x00, PORT_WINDOW_FORMAT_LINEAR_B},
	};
	enum { FRAMES = sizeof(frames) / sizeof(frames[0]), PAUSE_US = 50000 };
	start_input();
	int shown = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		unsigned int pitch = frames[i].width * 4 + frames[i].room;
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
