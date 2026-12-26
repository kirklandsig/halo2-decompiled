/* port/window/window_test_windows_counts.h: a part of window_test_windows.c, an
   answer within a long frame, what the title says, and the counts of the events
   against the test's own clock. */

/* the window answered within a long frame (port_window_answer, README.md
   "Answered within a long frame") on the system's own calls: with no
   frame and no read, an answer 50 ms after the last events takes the
   window's waiting messages (a key and a button) and the next read has
   them; called again at once it takes nothing; on another thread
   nothing; a frame of 2.5 s with the answer called every 20 ms keeps
   taking them at most every 50 ms, and
   the title's rate (HALO2_PORT_WINDOW_TITLE_RATE=1, test.py) is given
   again within it, and says at last that the game loads, as the system
   reads the title */
static int test_answered_elsewhere = -1;

static void *answer_elsewhere(void *unused)
{
	(void)unused;
	test_answered_elsewhere = port_window_answer();
	return NULL;
}

static void mode_answer(void)
{
	struct port_window_status status;
	unsigned long events, reads, answers, updates;
	int first, quick = 0, i, after_frame, after_read, wheel[6];
	pthread_t thread;
	struct timespec began, now;
	char text[160], title[96];
	present_test_frame();
	test_window = find_test_window();
	if (!test_window || !test_pad.before_read)
	{
		test_check("answer", "the window is open", 0);
		return;
	}
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	read_pad();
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
	test_check("answer", "the game's next read: W and the left button held", test_pad.left_y == 32767 &&
		test_pad.analog[7] == 255);
	for (i = 0; i < 100; i++)
		quick += port_window_answer();
	snprintf(text, sizeof(text), "of 100 calls back to back, %d took the events", quick);
	test_line("NOTE", "answer", text);
	test_check("answer", "called again at once (100 calls back to back): within 50 ms of the last events nothing "
		"is taken (at most a few of them, a call held up by the host)", quick <= 5);
	test_sleep(60);
	if (pthread_create(&thread, NULL, answer_elsewhere, NULL) == 0)
		pthread_join(thread, NULL);
	test_check("answer", "on a thread other than the presenting one: nothing (0)", test_answered_elsewhere == 0);
	/* the 50 ms run from the last taking of the messages, the frames' and
	   the reads' own as well as the answers' */
	test_sleep(60);
	present_test_frame();
	after_frame = port_window_answer();
	test_sleep(60);
	read_pad();
	after_read = port_window_answer();
	test_check("answer", "an answer at once after a frame, or after a read, takes nothing: they took the messages "
		"themselves", after_frame == 0 && after_read == 0);
	post_key(SCAN_W, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	port_window_read_status(&status);
	updates = status.title_updates;
	answers = status.answers;
	clock_gettime(CLOCK_MONOTONIC, &began);
	do
	{
		port_window_answer();
		test_sleep(20);
		clock_gettime(CLOCK_MONOTONIC, &now);
	} while ((double)(now.tv_sec - began.tv_sec) + (double)(now.tv_nsec - began.tv_nsec) * 1e-9 < 2.5);
	port_window_read_status(&status);
	title[0] = 0;
	system_get_text(test_window, title, (int)sizeof(title));
	snprintf(text, sizeof(text), "a frame of 2.5 s: %lu answers, %lu us in them; the title \"%s\"",
		status.answers - answers, status.answer_microseconds, title);
	test_line("NOTE", "answer", text);
	test_check("answer", "a frame of 2.5 s, the answer called every 20 ms: the answers keep taking the messages, "
		"every 50 ms at most (at least 25 of them, at most 50)", status.answers - answers >= 25 &&
		status.answers - answers <= 50);
	test_check("answer", "and the title's rate given again within it; after two seconds it says that the game loads "
		"(as the system reads the title)", status.title_updates > updates &&
		strcmp(title, "Halo 2 (native port): loading, please wait") == 0);
	read_pad();
	test_check("answer", "the keys let go within it read as let go", nothing_held());
	/* what is pressed and let go early in a frame of
	   1.2 s, whose answers take the messages some twenty times and hand the
	   state over at each once the reads have been quiet for half a second */
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_Q, 0, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)240 << 16, 0);
	clock_gettime(CLOCK_MONOTONIC, &began);
	do
	{
		port_window_answer();
		test_sleep(20);
		clock_gettime(CLOCK_MONOTONIC, &now);
	} while ((double)(now.tv_sec - began.tv_sec) + (double)(now.tv_nsec - began.tv_nsec) * 1e-9 < 1.2);
	for (i = 0; i < 6; i++)
	{
		read_pad();
		wheel[i] = test_pad.analog[3] == 255;
		if (i == 0)
			test_check("answer", "a key of a stick, a key of a button and a mouse button tapped early in a frame of 1.2 s: "
				"all three at the game's next read", test_pad.left_y == 32767 && test_pad.analog[1] == 255 &&
				test_pad.analog[7] == 255);
		else if (i == 1)
			test_check("answer", "the read after that has the three let go", test_pad.left_y == 0 &&
				test_pad.analog[1] == 0 && test_pad.analog[7] == 0);
	}
	test_check("answer", "two notches of the wheel in the frame are two presses of two reads each",
		wheel[0] && wheel[1] && !wheel[2] && wheel[3] && wheel[4] && !wheel[5]);
	/* how long the window went unanswered, as the window counts
	   it: 0.7 s with no frame, read or answer is one stretch of half a
	   second or more, counted at the next taking */
	port_window_read_status(&status);
	answers = status.unanswered_half_seconds;
	test_sleep(700);
	first = port_window_answer();
	port_window_read_status(&status);
	snprintf(text, sizeof(text), "unanswered: the longest stretch between two takings %lu us, %lu of half a second "
		"or more", status.unanswered_longest_microseconds, status.unanswered_half_seconds);
	test_line("NOTE", "answer", text);
	test_check("answer", "0.7 s with no frame, read or answer: the next taking counts one stretch of half a second "
		"or more, and the longest stretch is that long", first == 1 && status.unanswered_half_seconds == answers + 1 &&
		status.unanswered_longest_microseconds >= 700000 && status.unanswered_longest_microseconds < 10000000);
}

/* a title of the form "Halo 2 (native port), R frames a second", R with
   one decimal: 1, with R in rate; 0 for any other text */
static int title_rate(const char *title, double *rate)
{
	static const char head[] = "Halo 2 (native port), ";
	const char *at;
	double value = 0;
	int digits = 0;
	if (strncmp(title, head, sizeof(head) - 1) != 0)
		return 0;
	for (at = title + sizeof(head) - 1; *at >= '0' && *at <= '9'; at++, digits++)
		value = value * 10 + (*at - '0');
	if (!digits || at[0] != '.' || at[1] < '0' || at[1] > '9' || strcmp(at + 2, " frames a second") != 0)
		return 0;
	*rate = value + (at[1] - '0') / 10.0;
	return 1;
}

/* the game's frame rate in the title (HALO2_PORT_WINDOW_TITLE_RATE=1, which
   test.py sets for this mode): 160 frames 10 ms apart, the last 50 with the
   window minimised (not drawn, still the game's frames). Each time the
   status says the title was given a new rate, the system's own reading of
   the window's text is held against it, its form ("Halo 2 (native port),
   R frames a second", R with one decimal the window's frames over its
   seconds) and the frames handed over since the one before (the first:
   since the window opened, its first frame too). A NOTE line gives each */
static void mode_title(void)
{
	enum { FRAMES = 160, MINIMISE_AT = 110 };
	struct port_window_status status;
	unsigned long seen = 0;
	int last = -1, updates = 0, minimised_updates = 0, minimised = 0, i;
	int forms = 1, same = 1, counted = 1;
	char read[128], text[400];
	for (i = 0; i < FRAMES; i++)
	{
		if (i == MINIMISE_AT && test_window)
		{
			system_show_window(test_window, 6);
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
			if (i >= MINIMISE_AT && minimised)
				minimised_updates++;
			last = i;
			seen = status.title_updates;
		}
		test_sleep(10);
	}
	if (minimised)
		system_show_window(test_window, 9);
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
		"opened), the minimised window's too", updates >= 1 && counted && (!minimised || minimised_updates >= 1 ||
		FRAMES - MINIMISE_AT < 100));
}

/* where the events' time goes (README.md "Where the events'
   time goes"), as window_test.cpp's events mode: the game's rhythm (a
   frame, then a read) with nothing waiting and the title's rate on; then
   messages of each kind in the window's queue (keys and a mouse button
   posted, a part of the window marked for repainting, a message of the
   program's own), taken at a read and at a frame. The window's account by
   where they were taken and by part lies inside its own times, counts
   every taking and each message by kind, and the reads' answers are the
   input mode's. The parts are read in nanoseconds (window.h,
   event_part_nanoseconds), as window_test.cpp reads them: the whole
   microseconds are cut from running sums, so one read's handling, under a
   microsecond, could leave them unchanged */
static void events_parts(const struct port_window_status *a, const struct port_window_status *b, int source,
	double *parts)
{
	int i;
	for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		parts[i] = (unsigned long)(b->event_part_nanoseconds[source][i] - a->event_part_nanoseconds[source][i]) * 1e-9;
}

/* the same parts in whole microseconds agree with them: within a
   microsecond each, both being cut from the same sums */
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

/* the same, where the window's own thread takes the messages, at a frame or a read or between them */
static unsigned long events_taken(const struct port_window_status *a, const struct port_window_status *b, int source,
	int kind)
{
	return settles ? b->thread_messages[kind] - a->thread_messages[kind] : events_kind(a, b, source, kind);
}

/* the title's cut (README.md "Where the events' time goes"): the
   system's title call counted by a stand-in of the test's in front of the
   system's own. In a pause with answers every 20 ms the rates of 0.0
   frames a second after the first are the title's text already: given
   without asking the system (its calls are the rates less those), which
   reads the same title. Then frames again: each rate that differs asks the
   system once */
static unsigned long test_titles_asked;
static int (TEST_SYSTEM_CALL *test_real_title)(void *window, const char *text);

static int TEST_SYSTEM_CALL counted_title(void *window, const char *text)
{
	test_titles_asked++;
	return test_real_title(window, text);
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
	/* after a rate or two the title says that the game loads, and is then
	   left alone until frames come (window_test.cpp's events mode has the
	   same) */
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
		test_titles_asked - asked == (b.title_updates - a.title_updates) - (b.title_same - a.title_same) + 1);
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
		test_titles_asked - asked == (b.title_updates - a.title_updates) - (b.title_same - a.title_same) + 1 &&
		strcmp(read, b.title) == 0);
	port_window_system_stand_in("SetWindowTextA", NULL);
}

static void mode_events(void)
{
	enum { FRAMES = 80 };
	struct port_window_status a, b;
	double frame_parts[PORT_WINDOW_EVENT_PARTS], read_parts[PORT_WINDOW_EVENT_PARTS], events, reads;
	unsigned long other;
	char text[600];
	int i;
	if (!present_test_frame())
	{
		test_check("events", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	if (!test_window || !test_pad.before_read)
	{
		test_check("events", "the window and its call before a read", 0);
		return;
	}
	if (system_get_focus() != test_window)
		system_set_focus(test_window);
	present_test_frame();
	read_pad();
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
	/* with the game reading every frame and nothing in
	   the queue, the frames leave their taking to the read */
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
		events / FRAMES * 1e6, frame_parts[0] / FRAMES * 1e6, frame_parts[1] / FRAMES * 1e6,
		frame_parts[2] / FRAMES * 1e6, frame_parts[3] / FRAMES * 1e6, frame_parts[4] / FRAMES * 1e6,
		frame_parts[5] / FRAMES * 1e6, b.title_updates - a.title_updates, reads / FRAMES * 1e6,
		read_parts[0] / FRAMES * 1e6, read_parts[1] / FRAMES * 1e6, read_parts[2] / FRAMES * 1e6,
		read_parts[3] / FRAMES * 1e6, read_parts[4] / FRAMES * 1e6,
		events_kind(&a, &b, 0, 0) + events_kind(&a, &b, 0, 1) + events_kind(&a, &b, 0, 2),
		events_kind(&a, &b, 1, 0) + events_kind(&a, &b, 1, 1) + events_kind(&a, &b, 1, 2));
	test_line("NOTE", "events", text);

	/* each kind waiting, taken at a read: W, D and the left button down
	   (input), a part of the window marked for repainting (the window's
	   own), a message of the program's own (other) */
	port_window_read_status(&a);
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_D, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_invalidate(test_window, NULL, 0);
	system_post(test_window, 0x400 /* the first message number for a program's own */, 0, 0);
	read_pad();
	port_window_read_status(&b);
	events_parts(&a, &b, PORT_WINDOW_AT_READ, read_parts);
	/* (what the test waits by is a message of the program's own too) */
	other = events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_OTHER);
	snprintf(text, sizeof(text), "at the read: %lu input, %lu of the window's own, %lu other",
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT),
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW), other);
	test_line("NOTE", "events", text);
	test_check("events", "a read takes the waiting messages: 3 input, 1 of the window's own (the repaint), 1 other",
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		events_taken(&a, &b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW) == 1 && (settles ? other > 1 : other == 1) &&
		events_kind(&a, &b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	test_check("events", "and the asks that gave them and their handling took time",
		settles ? b.thread_microseconds > a.thread_microseconds :
			read_parts[PORT_WINDOW_EVENT_ASK] > 0 && read_parts[PORT_WINDOW_EVENT_HANDLE] > 0);
	test_check("events", "the read gives W, D and the left button as the input mode does: the left stick up and "
		"right, the right trigger", test_pad.left_x == 32767 && test_pad.left_y == 32767 && test_pad.analog[7] == 255);
	/* let go, taken by a frame this time, then a read gives nothing held */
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
	/* a frame left to the read (nothing waiting, a read before it), then a
	   key and a button tapped before the read: the read has them */
	port_window_read_status(&a);
	present_test_frame();
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_Q, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	read_pad();
	port_window_read_status(&b);
	test_check("events", "a frame with nothing waiting after a read leaves its taking to the read; the read takes a "
		"tap of Q and the right button that came after the frame: B and the left trigger held",
		b.left_to_read - a.left_to_read == 1 && test_pad.analog[1] == 255 && test_pad.analog[6] == 255);
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	read_pad();
	test_check("events", "and let go at the read after it", nothing_held());
	events_title();
}
