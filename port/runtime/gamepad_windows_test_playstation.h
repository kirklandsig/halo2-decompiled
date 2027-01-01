/* port/runtime/gamepad_windows_test_playstation.h

   This part of gamepad_windows_test.cpp tests how gamepad_reports.c and
   gamepad_playstation.c handle PlayStation pads through device reports.
   The stand-in has two PlayStation 5 pads (0 and 1), a PlayStation 4 pad
   (2) and its wireless adapter (3).

   Start with run_playstation for wired input, ports and motors.
   The other run_playstation_ functions test start-up port order (order),
   unreadable reports (form), pads reserved by a launcher (kept),
   possible duplicates in XInput (beside), wireless reports, the adapter,
   pending motor writes (busy) and the motor stop after a crash. */

static fake_report_pad *g_report_pads;

/* Finds the stand-in's PlayStation pad records and sets up report reads
   with an empty device list. Returns true if the pad records, device
   list and wait hook are all available. */
static bool report_pads_there(void *library)
{
	g_report_pads = (fake_report_pad *)GetProcAddress(library, "port_fake_report_pads");
	const bool there = reports_can_be_read(library) && g_report_pads;
	TEST_CHECK("XInitDevices", "the stand-in library has the calls for such pads", there);
	return there;
}

/* Packs the sticks, triggers, direction pad and buttons into the pad's
   input report. A stick axis rests at 128. Hat 8 means no direction.
   Button 1 is the lowest bit of buttons: 1 is square, 2 cross, 4 circle
   and 8 triangle. report_buttons below has the rest. */
static void set_report(int pad, int lx, int ly, int rx, int ry, int lt, int rt, int hat, unsigned buttons)
{
	const unsigned char bytes[11] = {1, (unsigned char)lx, (unsigned char)ly, (unsigned char)rx, (unsigned char)ry,
		(unsigned char)lt, (unsigned char)rt, 0, (unsigned char)(hat | (buttons & 15) << 4),
		(unsigned char)(buttons >> 4), (unsigned char)(buttons >> 12)};
	for (int i = 0; i < 11; i++)
		g_report_pads[pad].report[i] = bytes[i];
}

/* Waits for the backend to read the changed report.
   The first read may already be in progress when the test changes the
   report, so the test waits for two more. */
static void reports_pass(int pad)
{
	const long from = g_report_pads[pad].reads;
	DWORD start = GetTickCount();
	while (g_report_pads[pad].reads < from + 3 && GetTickCount() - start < TEST_STANDS_STILL)
		Sleep(1);
	if (g_report_pads[pad].reads < from + 3)
		TEST_CHECK("ReadFile", "the reader finishes the changed report", false);
}

static const long report_pad_part[4] = {FAKE_LIST_REPORT_1, FAKE_LIST_REPORT_2, FAKE_LIST_REPORT_3, FAKE_LIST_REPORT_4};

static void report_pad_in(int pad)
{
	set_report(pad, 128, 128, 128, 128, 0, 0, 8, 0);
	g_report_pads[pad].here = 1;
	__atomic_or_fetch(g_listed, report_pad_part[pad], __ATOMIC_SEQ_CST);
}

static void report_pad_out(int pad)
{
	__atomic_and_fetch(g_listed, ~report_pad_part[pad], __ATOMIC_SEQ_CST);
	g_report_pads[pad].here = 0;
}

/* waits for the backend's search to find a pad and open it */
static void wait_until_opened(int pad)
{
	DWORD start = GetTickCount();
	while (!g_report_pads[pad].opened && GetTickCount() - start < TEST_STANDS_STILL)
		Sleep(10);
	if (!g_report_pads[pad].opened)
		TEST_CHECK("CreateFileW", "the search opens the pad before the timeout", false);
}

/* waits until the backend has read that many of a pad's reports, for ten minutes at most */
static void report_reads_reach(int pad, long count)
{
	for (DWORD start = GetTickCount(); g_report_pads[pad].reads < count && GetTickCount() - start < 10 * TEST_STANDS_STILL;)
		Sleep(10);
	if (g_report_pads[pad].reads < count)
		TEST_CHECK("ReadFile", "the reader reaches the requested report count", false);
}

/* waits for a pending motor report or for the timeout */
static void report_is_kept(int pad)
{
	for (DWORD start = GetTickCount(); !g_report_pads[pad].on_its_way && GetTickCount() - start < TEST_STANDS_STILL;)
		Sleep(1);
	if (!g_report_pads[pad].on_its_way)
		TEST_CHECK("WriteFile", "the motor report is pending before the timeout", false);
}

/* Waits until a pad's two motors run at the given speeds, 0 to 255 each,
   for TEST_STANDS_STILL milliseconds at most. Returns true if they have
   those speeds when the wait ends. */
static bool report_motors_reach(int pad, int strong, int weak)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < TEST_STANDS_STILL && (g_report_pads[pad].strong != strong || g_report_pads[pad].weak != weak))
		Sleep(2);
	return g_report_pads[pad].strong == strong && g_report_pads[pad].weak == weak;
}

/* Sets the left stick's X position and presses and releases cross
   (the game's A). Unless copy is -1, the named library pad mirrors
   the stick position, press and release a little later. */
static void press_report(int pad, int copy, int stick)
{
	set_report(pad, stick, 128, 128, 128, 0, 0, 8, 2);
	if (copy >= 0)
	{
		Sleep(20);
		g_fake[copy].left_x = (short)(stick * 257 - 32768);
		set_buttons(copy, FAKE_A);
	}
	Sleep(60);
	set_report(pad, stick, 128, 128, 128, 0, 0, 8, 0);
	if (copy >= 0)
	{
		Sleep(20);
		set_buttons(copy, 0);
	}
	Sleep(400);
}

/* One entry per report bit, starting at the lowest. digital is the game's
   button bit, or 0 for none. analog is the index of the game's analog
   button, or -1 for none. The wired test includes the microphone button.
   The wireless tests cover the first 14 buttons on both models. */
static const struct { unsigned short digital; int analog; const char *what; } report_buttons[] = {
	{0, 2, "square is X"}, {0, 0, "cross is A"}, {0, 1, "circle is B"}, {0, 3, "triangle is Y"},
	{0, 5, "the left bumper is white"}, {0, 4, "the right bumper is black"},
	{0, -1, "the left trigger's end alone is nothing"}, {0, -1, "the right trigger's end alone is nothing"},
	{0x20, -1, "the left small button is back"}, {0x10, -1, "the right small button is start"},
	{0x40, -1, "the left stick's press"}, {0x80, -1, "the right stick's press"},
	{0, -1, "the maker's button is nothing"}, {0, -1, "the touch pad's press is nothing"},
	{0, -1, "the microphone's button is nothing"}};

/* Presses one button and returns true if the game reads exactly the
   buttons expected for it. All other buttons must be up. If the button
   has no mapping, all buttons must be up. A failed read returns false. */
static bool report_button_matches(HANDLE pad, int number, int bit)
{
	set_report(number, 128, 128, 128, 128, 0, 0, 8, 1u << bit);
	reports_pass(number);
	return read_state(pad) && buttons_are(report_buttons[bit].digital, report_buttons[bit].analog, 0xff);
}

/* Tests the first count direction codes, starting at zero.
   Returns true if every read gives the expected direction and no
   other buttons are down. Codes 0 through 7 give the eight directions.
   All higher codes mean neutral. */
static bool report_directions_match(HANDLE pad, int number, int count)
{
	bool good = true;
	for (int i = 0; i < count; i++)
	{
		set_report(number, 128, 128, 128, 128, 0, 0, i, 0);
		reports_pass(number);
		good = read_state(pad) && buttons_are(direction_masks[i], -1, 0) && good;
	}
	return good;
}

struct report_step_result
{
	bool sticks, triggers;
};

/* Checks both sticks and triggers in one read. The four stick axes follow
   different patterns. The triggers repeat the left stick's X and Y values.
   Multiplying by 257 spreads a byte over the full 16-bit range.
   The game takes up as positive. */
static report_step_result read_report_step(HANDLE pad, int number, int value)
{
	const int lx = value, ly = 255 - value, rx = value ^ 0x55, ry = value ^ 0xaa;
	const int lt = value, rt = 255 - value;
	set_report(number, lx, ly, rx, ry, lt, rt, 8, 0);
	reports_pass(number);
	const bool read = read_state(pad);
	report_step_result result;
	result.sticks = read && sticks_are(lx * 257 - 32768, 32767 - ly * 257, rx * 257 - 32768, 32767 - ry * 257);
	result.triggers = read && g_state.Gamepad.bAnalogButtons[6] == trigger_place(lt) &&
		g_state.Gamepad.bAnalogButtons[7] == trigger_place(rt);
	return result;
}

/* ---- on a cable ---- */

static void check_report_buttons(HANDLE pad)
{
	for (int i = 0; i < 15; i++)
		TEST_CHECK("XInputGetState", report_buttons[i].what, report_button_matches(pad, 0, i));
	TEST_CHECK("XInputGetState", "the direction pad's eight ways, and none for the rest of its numbers",
		report_directions_match(pad, 0, 16));
	set_report(0, 128, 128, 128, 128, 0, 0, 8, 0x7fff);
	reports_pass(0);
	bool good = read_state(pad) && g_state.Gamepad.wButtons == 0xf0;
	for (int i = 0; i < 8; i++)
		good = good && g_state.Gamepad.bAnalogButtons[i] == (i < 6 ? 0xff : 0);
	TEST_CHECK("XInputGetState", "all buttons at once", good);
}

/* Checks all 256 values of each stick axis and each trigger.
   read_report_step gives the two sticks different patterns. */
static void check_report_steps(HANDLE pad)
{
	bool sticks = true, triggers = true;
	for (int i = 0; i < 256; i++)
	{
		const report_step_result step = read_report_step(pad, 0, i);
		sticks = sticks && step.sticks;
		triggers = triggers && step.triggers;
	}
	TEST_CHECK("XInputGetState", "each of a stick's 256 steps, up and right positive, end to end", sticks);
	TEST_CHECK("XInputGetState", "each of a trigger's 256 steps", triggers);
}

/* Checks that a second pad gets the second port, and that both pads get
   their own ports back when they return in the other order. Leaves only
   the first pad plugged in. */
static void check_report_ports()
{
	report_pad_in(1);
	TEST_CHECK("XGetDeviceChanges", "a second one goes into the second port", changes_are(2, 0));
	report_pad_out(0);
	report_pad_out(1);
	TEST_CHECK("XGetDeviceChanges", "both pulled out leave their ports", changes_are(0, 3));
	report_pad_in(1);
	TEST_CHECK("XGetDeviceChanges", "the second one back first has the second port again", changes_are(2, 0));
	report_pad_in(0);
	TEST_CHECK("XGetDeviceChanges", "and the first one the first", changes_are(1, 0));
	report_pad_out(1);
	changes_are(0, 2);
}

/* the motors of the first pad, which is a PlayStation 5 one */
static void check_report_motors()
{
	static XINPUT_FEEDBACK feedback;
	fake_report_pad &one = g_report_pads[0];
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputSetState", "a pad is sent nothing before the game asks for a rumble", pad && one.writes == 0 && one.out_opened == 0);
	if (!pad)
		return;
	const DWORD start = GetTickCount();
	rumble(pad, 0xffff, 0x4000, &feedback);
	TEST_CHECK("XInputSetState", "a rumble: the strong motor at the left speed and the weak one at the right, and nothing else of the pad",
		report_motors_reach(0, 0xff, 0x40) && one.wrong == 0 && one.out_opened == 1);
	Sleep(300); /* An unchanged speed should not be sent again so soon. */
	/* Allow 100 ms of slack on a two-second interval. Count writes before reading the clock. */
	enum { MIN_MOTOR_INTERVAL_MS = 1900 };
	const long writes = one.writes;
	TEST_CHECK("XInputSetState", "speeds that stay the same are not sent at each look", writes >= 1 &&
		writes <= 1 + (long)(GetTickCount() - start) / MIN_MOTOR_INTERVAL_MS);
	while (one.writes == writes && GetTickCount() - start < TEST_STANDS_STILL)
		Sleep(10);
	TEST_CHECK("XInputSetState", "but again after two seconds", one.writes > writes && one.strong == 0xff);
	port_gamepad_away(ALL_FOUR_PORTS);
	TEST_CHECK("port_gamepad_away", "with another program in front the motors stand still", report_motors_reach(0, 0, 0));
	port_gamepad_away(0);
	TEST_CHECK("port_gamepad_away", "the motors restart when the game regains focus", report_motors_reach(0, 0xff, 0x40));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "stops both motors", report_motors_reach(0, 0, 0) && one.wrong == 0);
}

/* The PlayStation 4 pad keeps supplying input when motor writes fail
   and when another program prevents opening it for writing. */
static void check_playstation_4()
{
	static XINPUT_FEEDBACK feedback;
	fake_report_pad &one = g_report_pads[2];
	report_pad_in(2);
	bool in = changes_are(2, 0);
	HANDLE pad = open_port(1);
	TEST_CHECK("XInputOpen", "a PlayStation 4 pad is in the second port", in && pad);
	if (!pad)
		return;
	rumble(pad, 0x1200, 0x3400, &feedback);
	TEST_CHECK("XInputSetState", "its motors run, and the other pad's do not", report_motors_reach(2, 0x12, 0x34) &&
		one.wrong == 0 && g_report_pads[0].strong == 0 && g_report_pads[0].weak == 0);
	/* Three refusals put off further speed changes. A stop must still get through. */
	one.refuses = 1;
	const long writes = one.writes;
	rumble(pad, 0x5600, 0x7800, &feedback);
	for (DWORD start = GetTickCount(); one.writes < writes + 3 && GetTickCount() - start < TEST_STANDS_STILL;)
		Sleep(2);
	Sleep(400); /* Watch for an unwanted fourth attempt. */
	set_report(2, 128, 128, 128, 128, 0, 0, 8, 2);
	reports_pass(2);
	TEST_CHECK("XInputSetState", "a pad that refuses three reports gets a rest", one.writes == writes + 3);
	TEST_CHECK("XInputGetState", "and plays on", read_state(pad) && buttons_are(0, 0, 0xff));
	one.refuses = 0;
	rumble(pad, 0, 0, &feedback);
	TEST_CHECK("XInputSetState", "a stop goes through during the rest", report_motors_reach(2, 0, 0));
	report_pad_out(2);
	changes_are(0, 2);
	/* put back it is asked anew; now another program lets nobody write to it */
	one.out_kept = 1;
	report_pad_in(2);
	in = changes_are(2, 0);
	rumble(pad, 0x100, 0x100, &feedback);
	Sleep(100); /* No new writer should open. */
	set_report(2, 128, 128, 128, 128, 0, 0, 8, 4);
	reports_pass(2);
	TEST_CHECK("XInputGetState", "one that another program lets nobody write to plays too, without its motors", in &&
		one.out_opened == 1 && read_state(pad) && buttons_are(0, 1, 0xff));
}

/* "playstation": every button, trigger, direction and stick step as the game
   reads it, the ports as pads come and go, and the motors */
static int run_playstation(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	g_report_pads[0].silent = 1;
	report_pad_in(0);
	XInitDevices(3, g_device_types);
	wait_until_opened(0);
	TEST_CHECK("XGetDeviceChanges", "a pad that says nothing is in no port", nothing_changes(2500) && g_report_pads[0].opened == 1);
	g_report_pads[0].silent = 0;
	TEST_CHECK("XGetDeviceChanges", "its first report puts it into the first port", changes_are(1, 0));
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputOpen", "opens its port", pad != NULL);
	if (!pad)
		return 1;
	TEST_CHECK("XInputGetState", "at rest nothing is down and the sticks are in the middle",
		read_state(pad) && buttons_are(0, -1, 0) && sticks_are(128, -129, 128, -129));
	check_report_buttons(pad);
	g_report_pads[0].shorter = 40; /* leave 24 bytes of the wired report */
	set_report(0, 0, 255, 128, 128, 7, 200, 3, 2);
	reports_pass(0);
	TEST_CHECK("XInputGetState", "a report shorter than the longest the pad has is read too", read_state(pad) &&
		g_state.Gamepad.wButtons == 10 && g_state.Gamepad.bAnalogButtons[0] == 0xff && g_state.Gamepad.bAnalogButtons[7] == 200 &&
		sticks_are(-32768, -32768, 128, -129));
	g_report_pads[0].shorter = 0;
	check_report_steps(pad);
	set_report(0, 128, 128, 128, 128, 0, 0, 8, 0);
	reports_pass(0);
	XInputClose(pad);
	check_report_ports();
	check_report_motors();
	check_playstation_4();
	return test_done();
}

/* "playstation-order": three pads that are there at the start have their ports
   in the order of the system's list, though the first of them is the last to
   say something */
static int run_playstation_order(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	g_report_pads[0].silent = 1;
	for (int pad = 0; pad < 3; pad++)
		report_pad_in(pad);
	XInitDevices(3, g_device_types);
	report_reads_reach(1, 3);
	report_reads_reach(2, 3);
	TEST_CHECK("XGetDeviceChanges", "later pads wait for the first silent pad", nothing_changes(300));
	/* (the second is quiet as the first one speaks, and still comes before the third) */
	g_report_pads[1].silent = 1;
	set_report(1, 128, 128, 128, 128, 0, 0, 8, 2); /* A held */
	reports_pass(2);
	g_report_pads[0].silent = 0;
	TEST_CHECK("XGetDeviceChanges", "then it plays, and the third waits for the second", changes_are(1, 0) && nothing_changes(300));
	g_report_pads[1].silent = 0;
	TEST_CHECK("XGetDeviceChanges", "which brings both in", changes_are(6, 0));
	HANDLE second = open_port(1);
	TEST_CHECK("XInputGetState", "each in the port of its place in the list", second && read_state(second) && buttons_are(0, 0, 0xff));
	if (second)
		XInputClose(second);
	return test_done();
}

/* "playstation-form": a pad in a form nobody can read. It gets no port, and the
   log names it once (output_checks.py reads that), until it is switched off and on */
static int run_playstation_form(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	report_pad_in(0);
	g_report_pads[0].report[0] = 0x33;
	XInitDevices(3, g_device_types);
	wait_until_opened(0);
	/* (the word about it comes after 500 such reports) */
	report_reads_reach(0, 510);
	TEST_CHECK("XGetDeviceChanges", "a pad that reports in a form of its own is in no port",
		nothing_changes(100) && g_report_pads[0].opened == 1);
	report_pad_out(0);
	for (DWORD start = GetTickCount(); !g_report_pads[0].closed && GetTickCount() - start < TEST_STANDS_STILL;)
		Sleep(2);
	report_pad_in(0);
	TEST_CHECK("XGetDeviceChanges", "switched off and on it is in the first port", changes_are(1, 0));
	TEST_CHECK("CloseHandle", "the pad that went was closed", g_report_pads[0].closed == 1 && g_report_pads[0].opened == 2);
	return test_done();
}

/* "playstation-kept": a launcher's list of pads that it keeps names the first
   kind (windows_tests.py sets it); the other kind plays */
static int run_playstation_kept(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	report_pad_in(0);
	report_pad_in(2);
	XInitDevices(3, g_device_types);
	const bool one_plays = just_these_come(1, 3000);
	HANDLE other = open_port(0);
	set_report(2, 128, 128, 128, 128, 0, 0, 8, 2);
	reports_pass(2);
	TEST_CHECK("XGetDeviceChanges", "a pad that a launcher keeps for itself is not even opened", one_plays &&
		g_report_pads[0].opened == 0);
	TEST_CHECK("XInputGetState", "and the one it does not keep plays", other && read_state(other) && buttons_are(0, 0, 0xff));
	return test_done();
}

/* ---- beside a gamepad of the library ---- */

/* Checks that a pad gets no port if the library has a copy of it from the
   start that shares its presses. The copy stands for another program that
   shows the pad to Windows a second time. */
static void check_twin_from_the_start()
{
	g_fake[0].plugged_in = 1;
	report_pad_in(0);
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "with both there from the start only the library's gamepad is in a port", just_these_come(1, 3000));
	for (int i = 0; i < 6; i++)
		press_report(0, 0, i & 1 ? 128 : 220);
	TEST_CHECK("XGetDeviceChanges", "a pad whose presses the library's gamepad shares never gets a port", nothing_changes(300));
}

/* Taps cross (the game's A) and leaves the pad silent, like a pad that reports only when something changes. The caller sets
   silent to 0 before it uses the pad again. */
static void tap_and_say_no_more(int pad)
{
	set_report(pad, 128, 128, 128, 128, 0, 0, 8, 2);
	reports_pass(pad);
	set_report(pad, 128, 128, 128, 128, 0, 0, 8, 0);
	reports_pass(pad);
	g_report_pads[pad].silent = 1;
}

/* another player's pad comes, and its own press brings it in */
static void check_second_player()
{
	report_pad_in(1);
	/* Begin with a neutral sample. Being absent from the game's ports
	   alone says nothing about whether the reader has started. */
	reports_pass(1);
	TEST_CHECK("XGetDeviceChanges", "a second one has no port before it is pressed", nothing_changes(2500));
	tap_and_say_no_more(1);
	TEST_CHECK("XGetDeviceChanges", "a press of its own puts it into the next port", changes_are(2, 0));
	g_report_pads[1].silent = 0;
	HANDLE pad = open_port(1);
	TEST_CHECK("XInputGetState", "and the game has that press too, though it is over by then", one_press_is_read(pad));
	set_report(1, 0, 128, 128, 128, 0, 0, 8, 8);
	reports_pass(1);
	TEST_CHECK("XInputGetState", "and it plays there", pad && read_state(pad) && buttons_are(0, 3, 0xff) && sticks_are(-32768, -129, 128, -129));
	set_report(1, 128, 128, 128, 128, 0, 0, 8, 0);
	report_pad_out(1);
	changes_are(0, 2);
	if (pad)
		XInputClose(pad);
	report_pad_in(1);
	TEST_CHECK("XGetDeviceChanges", "put back it has its port with no press, since it is known", changes_are(2, 0));
	/* Remove the second player's pad and the library's copy of the first.
	   The original PlayStation pad can take the first port. */
	report_pad_out(1);
	g_fake[0].plugged_in = 0;
	TEST_CHECK("XGetDeviceChanges", "when the library's gamepad goes, the first one plays", changes_are(1, 3));
}

/* a friend's gamepad comes while the first pad plays */
static void check_friend()
{
	g_fake[1].plugged_in = 1;
	TEST_CHECK("XGetDeviceChanges", "a gamepad of the library that comes then takes a port of its own", changes_are(2, 0));
	/* it goes and comes back while the friend's stays: no copy of it, which would have gone too */
	report_pad_out(0);
	changes_are(0, 1);
	report_pad_in(0);
	TEST_CHECK("XGetDeviceChanges", "one that played before the friend's came is back in its port with no press", changes_are(1, 0));
	/* and a gamepad of the library that came while it was away may be its copy */
	report_pad_out(0);
	changes_are(0, 1);
	g_fake[1].plugged_in = 0;
	changes_are(0, 2);
	g_fake[1].plugged_in = 1;
	changes_are(2, 0);
	report_pad_in(0);
	const bool waited = nothing_changes(2500);
	press_report(0, -1, 128);
	TEST_CHECK("XGetDeviceChanges", "beside one that came while it was away it waits for a press of its own", waited && changes_are(1, 0));
	for (int i = 0; i < 6; i++)
	{
		set_buttons(1, FAKE_B);
		press_report(0, -1, 250);
		set_buttons(1, 0);
	}
	TEST_CHECK("XGetDeviceChanges", "pressed at the same time with the sticks elsewhere, both stay where they are", nothing_changes(300));
}

/* Presses the same button on both pads over and over for nine seconds, each
   at a pace of its own, as two players do who want a film to end. Now and
   then both also push their left stick forward. The requested pauses, 50 to 139 ms,
   come from a fixed random sequence that is the same in every run.
   The test rounds each pause up to a multiple of 10 ms. */
static void press_over_and_over()
{
	unsigned long luck = 363;
	int next[2] = {0, 0}, down[2] = {0, 0}, presses[2] = {0, 0};
	for (int at = 0; at < 9000; at += 10)
	{
		for (int one = 0; one < 2; one++)
		{
			if (at < next[one])
				continue;
			luck = luck * 1103515245u + 12345u;
			down[one] = !down[one];
			presses[one] += down[one];
			next[one] = at + 50 + (int)(luck >> 16) % 90;
			if (one)
				set_buttons(1, (unsigned short)(down[1] ? FAKE_A : 0));
			else
				set_report(0, 128, at / 1500 & 1 ? 0 : 128, 128, 128, 0, 0, 8, down[0] ? 2 : 0);
			g_fake[1].left_y = (short)(at / 1500 & 1 ? 32767 : 0);
		}
		Sleep(10);
	}
	set_buttons(1, 0);
	set_report(0, 128, 128, 128, 128, 0, 0, 8, 0);
	g_fake[1].left_y = 0;
	printf("NOTE two players press A over and over for 9 s: %d and %d presses\n", presses[0], presses[1]);
}

static void check_same_button()
{
	const long began = test_clock_now();
	press_over_and_over();
	TEST_CHECK("Sleep", "the two players' presses span nine seconds on the test clock", test_clock_now() - began == 9000);
	TEST_CHECK("XGetDeviceChanges", "two players who press the same button over and over both stay", nothing_changes(300));
	/* and quite evenly, at one pace */
	for (int i = 0; i < 20; i++)
	{
		set_report(0, 128, 128, 128, 128, 0, 0, 8, 2);
		Sleep(60);
		set_buttons(1, FAKE_A);
		Sleep(60);
		set_report(0, 128, 128, 128, 128, 0, 0, 8, 0);
		Sleep(60);
		set_buttons(1, 0);
		Sleep(60);
	}
	TEST_CHECK("XGetDeviceChanges", "also where both do so evenly at one pace, with their sticks at rest", nothing_changes(300));
	g_fake[1].plugged_in = 0;
	changes_are(0, 2);
}

/* Checks that a library gamepad that copies the first pad's presses takes
   over that pad's port after enough of them. The port the copy had is then
   empty, and the copy's motors run. */
static void check_twin_that_comes_later()
{
	DWORD seen_in, seen_out;
	g_fake[2].left_x = g_fake[2].left_y = g_fake[2].right_x = g_fake[2].right_y = 0;
	g_fake[2].plugged_in = 1;
	wait_for_changes(2, 0, TEST_STANDS_STILL, &seen_in, &seen_out);
	for (int i = 0; i < 8; i++)
		press_report(0, 2, i & 1 ? 200 : 128);
	TEST_CHECK("XGetDeviceChanges", "eight shared presses change nothing yet", nothing_changes(200));
	/* Keep pressing until the copy takes over or the test runs out of presses. */
	seen_in = seen_out = 0;
	for (int i = 0; i < 40 && !seen_in; i++)
	{
		press_report(0, 2, i & 1 ? 40 : 128);
		wait_for_changes(0, 0, 20, &seen_in, &seen_out);
	}
	TEST_CHECK("XGetDeviceChanges", "after more the library's gamepad has the player's port, and the other is empty",
		seen_in == 1 && seen_out == 3);
	HANDLE pad = open_port(0);
	set_buttons(2, FAKE_X);
	TEST_CHECK("XInputGetState", "and plays there", pad && sample_and_read(pad) && buttons_are(0, 2, 0xff));
	static XINPUT_FEEDBACK feedback;
	if (pad)
		rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "with its motors", pad && motors_reach(2, 3000, 6000));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "stops them", motors_reach(2, 0, 0));
}

/* Unplugging still leaves a reader to wake and close its handle. */
static int playstation_readers()
{
	int readers = 0;
	for (int i = 0; i < FAKE_REPORT_PADS; i++)
		readers += (int)(g_report_pads[i].opened - g_report_pads[i].closed);
	return readers;
}

/* "playstation-beside": a gamepad of the library beside the pads, the same one
   shown twice or a friend's */
static int run_playstation_beside(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	take_gamepad_clock(playstation_readers);
	check_twin_from_the_start();
	check_second_player();
	check_friend();
	check_same_button();
	check_twin_that_comes_later();
	return test_done();
}

/* ---- without a cable ---- */

/* a press of cross and of the left small button, the direction pad down and to
   the right, the left stick in a corner, both triggers pulled part of the way:
   as set_report takes it, and as the game is to read it */
static void set_mixed_report(int number)
{
	set_report(number, 0, 255, 128, 64, 90, 200, 3, 2 | 0x100);
	reports_pass(number);
}

static bool mixed_report_is_read(HANDLE pad)
{
	const BYTE *analog = g_state.Gamepad.bAnalogButtons;
	return read_state(pad) && g_state.Gamepad.wButtons == (FAKE_DOWN | FAKE_RIGHT | FAKE_BACK) &&
		analog[0] == 0xff && analog[1] == 0 && analog[6] == 90 && analog[7] == 200 &&
		sticks_are(-32768, -32768, 128, 16319);
}

/* Checks the maker's long wireless reports. Tests the first 14 buttons,
   all eight directions and neutral. For the sticks and triggers, it gives
   read_report_step every fifth value from 0 through 255. That function
   derives a different pattern for each stick axis. */
static void check_own_form(HANDLE pad, int number)
{
	bool good = true;
	for (int i = 0; i < 14; i++)
		good = report_button_matches(pad, number, i) && good;
	TEST_CHECK("XInputGetState", "each of its buttons alone, in that form", good);
	TEST_CHECK("XInputGetState", "and each direction", report_directions_match(pad, number, 9));
	good = true;
	for (int i = 0; i < 256; i += 5)
	{
		const report_step_result step = read_report_step(pad, number, i);
		good = step.sticks && step.triggers && good;
	}
	TEST_CHECK("XInputGetState", "and its sticks and triggers from end to end", good);
}

/* Checks that sound-only reports leave the last valid button press intact.
   The PlayStation 4 pad first reports cross. Its sound-only reports carry
   the bit for square instead. The game must still read cross. */
static void check_sound_reports(HANDLE pad)
{
	fake_report_pad &one = g_report_pads[2];
	set_report(2, 128, 128, 128, 128, 0, 0, 8, 2);
	reports_pass(2);
	const long before = one.reads;
	one.sound_only = 1;
	set_report(2, 128, 128, 128, 128, 0, 0, 8, 1);
	reports_pass(2);
	report_reads_reach(2, before + 510);
	/* Count both pages, buttons as well as sticks, triggers and directions. */
	TEST_CHECK("ReadFile", "over 500 sound reports without asking the library for buttons",
		one.reads >= before + 510 && !one.sound_lookups);
	TEST_CHECK("XInputGetState", "a report that has sound alone changes nothing", read_state(pad) && buttons_are(0, 0, 0xff));
	one.sound_only = 0;
}

/* Checks one wireless pad: its port, its input and its motors. number is its
   place in the stand-in, and port is the game port it should get. The pad
   begins with short reports. Its first motor report puts it into the maker's
   own form, the long wireless reports. It is read in both. */
static void run_wireless_pad(int number, int port)
{
	fake_report_pad &one = g_report_pads[number];
	static XINPUT_FEEDBACK feedback;
	report_pad_in(number);
	TEST_CHECK("XGetDeviceChanges", "a pad without a cable goes into the next port", changes_are(1u << port, 0));
	HANDLE pad = open_port(port);
	set_mixed_report(number);
	TEST_CHECK("XInputGetState", "it is read in the form it begins with, and has been sent nothing", pad && mixed_report_is_read(pad) &&
		one.writes == 0 && one.out_opened == 0 && !one.own_form);
	if (!pad)
		return;
	rumble(pad, 0x5000, 0x20ff, &feedback);
	TEST_CHECK("XInputSetState", "its motors run: the strong one at the left speed, the weak one at the right, with a checksum",
		report_motors_reach(number, 0x50, 0x20) && one.wrong == 0 && one.out_opened == 1);
	reports_pass(number);
	TEST_CHECK("XInputGetState", "it reports in the maker's own form now, and is read as before", one.own_form && mixed_report_is_read(pad));
	check_own_form(pad, number);
	if (number == 2)
		check_sound_reports(pad);
	set_report(number, 128, 128, 128, 128, 0, 0, 8, 0);
	reports_pass(number);
	rumble(pad, 0, 0, &feedback);
	TEST_CHECK("XInputSetState", "its motors stop", report_motors_reach(number, 0, 0) && one.wrong == 0);
	XInputClose(pad);
}

/* the PlayStation 5 pad goes, and comes back in the maker's own form, into which
   another program has put it */
static void check_wireless_returns()
{
	fake_report_pad &one = g_report_pads[0];
	report_pad_out(0);
	TEST_CHECK("CloseHandle", "a pad that goes is closed both ways", changes_are(0, 1) && one.closed == 1 && one.out_closed == 1);
	one.own_form = 1;
	one.writes = 0;
	report_pad_in(0);
	TEST_CHECK("XGetDeviceChanges", "one that is in the maker's own form already plays at once", changes_are(1, 0));
}

/* Checks a wireless pad that falls silent while its motors run. It leaves its
   port, is sent nothing meanwhile and comes back with its motors stopped.
   Also checks that a pending rumble is taken back when the pad leaves.
   The maker's own form comes many times a second, so the backend
   treats the pad as out of reach after a timeout. */
static void check_wireless_falls_silent()
{
	fake_report_pad &one = g_report_pads[0];
	static XINPUT_FEEDBACK feedback;
	HANDLE pad = open_port(0);
	if (pad)
		rumble(pad, 0x5000, 0x2000, &feedback);
	const bool runs = report_motors_reach(0, 0x50, 0x20);
	one.silent = 1;
	const bool gone = changes_are(0, 1);
	const long writes = one.writes;
	TEST_CHECK("XGetDeviceChanges", "one that says nothing any more is out of its port, and is sent nothing", gone && nothing_changes(1000) &&
		one.writes == writes);
	if (pad)
		XInputClose(pad);
	one.own_form = 0;
	one.silent = 0;
	TEST_CHECK("XGetDeviceChanges", "and has it again with its next report, and its motors are stopped", changes_are(1, 0) && runs &&
		report_motors_reach(0, 0, 0));

	/* A rumble that is asked for a second into the silence is taken back when
	   the pad leaves its port, and not only once it has waited too long. */
	pad = open_port(0);
	reports_pass(0);
	one.silent = 1;
	one.busy = 1;
	Sleep(1000);
	if (pad)
		rumble(pad, 0x3000, 0x4000, &feedback);
	report_is_kept(0);
	const bool pending = one.on_its_way != NULL;
	TEST_CHECK("CancelIoEx", "a second silence takes back a pending rumble", pending && changes_are(0, 1) &&
		nothing_changes(100) && one.taken_back == 1 && !one.on_its_way);
	one.busy = 0;
	one.silent = 0;
	if (pad)
		XInputClose(pad);
	TEST_CHECK("XGetDeviceChanges", "the pad returns again", changes_are(1, 0));
}

/* "playstation-wireless": two pads without a cable, a PlayStation 5 and a
   PlayStation 4 one */
static int run_playstation_wireless(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	take_gamepad_clock(playstation_readers);
	XInitDevices(3, g_device_types);
	g_report_pads[0].wireless = g_report_pads[2].wireless = 1;
	run_wireless_pad(0, 0);
	run_wireless_pad(2, 1);
	check_wireless_returns();
	check_wireless_falls_silent();
	/* on a cable a pad need not tell of what stays the same */
	report_pad_in(1);
	const bool there = changes_are(4, 0);
	g_report_pads[1].silent = 1;
	TEST_CHECK("XGetDeviceChanges", "one on a cable keeps its port", there && nothing_changes(3000));
	return test_done();
}

/* "playstation-adapter": the wireless adapter for a PlayStation 4 pad. It
   reports with nobody at its other end, sticks at the end of their way, and
   says so in a bit */
static int run_playstation_adapter(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	enum { ADAPTER_STATUS = 31, ADAPTER_PAD_OFF = 1 << 2 };
	fake_report_pad &one = g_report_pads[3];
	set_report(3, 0, 0, 0, 0, 0, 0, 8, 0);
	one.report[ADAPTER_STATUS] = ADAPTER_PAD_OFF;
	one.here = 1;
	__atomic_or_fetch(g_listed, report_pad_part[3], __ATOMIC_SEQ_CST);
	XInitDevices(3, g_device_types);
	wait_until_opened(3);
	report_reads_reach(3, 101);
	TEST_CHECK("XGetDeviceChanges", "an adapter whose pad is off is in no port", nothing_changes(1500) && one.opened == 1 && one.reads > 100);
	set_report(3, 128, 128, 128, 128, 0, 0, 8, 0);
	one.report[ADAPTER_STATUS] = 0;
	const bool there = changes_are(1, 0);
	HANDLE pad = open_port(0);
	set_mixed_report(3);
	TEST_CHECK("XInputGetState", "the pad switched on is in the first port, and plays", there && pad && mixed_report_is_read(pad));
	if (!pad)
		return 1;
	static XINPUT_FEEDBACK feedback;
	rumble(pad, 0x5000, 0x20ff, &feedback);
	TEST_CHECK("XInputSetState", "its motors run, by the reports of a pad on a cable", report_motors_reach(3, 0x50, 0x20) && one.wrong == 0);
	XInputClose(pad);
	one.report[ADAPTER_STATUS] = ADAPTER_PAD_OFF;
	TEST_CHECK("XGetDeviceChanges", "switched off it leaves its port, while the adapter stays", changes_are(0, 1) && one.closed == 0);
	/* Another pad takes the first port. The adapter's pad returns in the second. */
	report_pad_in(0);
	changes_are(1, 0);
	one.report[ADAPTER_STATUS] = 0;
	TEST_CHECK("XGetDeviceChanges", "switched on again it plays, in the next port where another pad has its own", changes_are(2, 0));
	return test_done();
}

/* While the first pad keeps a report, the wired one's motors stop, a
   third pad is found, and the first one is sent the newest speeds later. */
static void check_busy_pad_holds_up_nobody(HANDLE wireless, HANDLE wired)
{
	static XINPUT_FEEDBACK first, second;
	fake_report_pad &one = g_report_pads[0];
	rumble(wireless, 0x5000, 0x2000, &first);
	rumble(wired, 0x6000, 0x3000, &second);
	TEST_CHECK("XInputSetState", "two pads' motors run",
		report_motors_reach(0, 0x50, 0x20) && report_motors_reach(2, 0x60, 0x30));
	one.busy = 2;
	rumble(wireless, 0x7000, 0x7000, &first);
	report_is_kept(0);
	const long writes = one.writes;
	rumble(wired, 0, 0, &second);
	const DWORD start = GetTickCount();
	const bool stopped = report_motors_reach(2, 0, 0);
	printf("NOTE the other pad's motors stopped after %lu ms\n", GetTickCount() - start);
	TEST_CHECK("WriteFile", "while one pad keeps a report, the other's motors stop at once", stopped && one.on_its_way != NULL &&
		one.taken_back == 0);
	report_pad_in(1);
	TEST_CHECK("XGetDeviceChanges", "a third one that is plugged in then plays", changes_are(4, 0));
	TEST_CHECK("WriteFile", "the busy one is sent no more meanwhile", one.writes == writes && one.wrong == 0);
	one.busy = 0;
	rumble(wireless, 0x4000, 0x1000, &first);
	TEST_CHECK("WriteFile", "once it has taken the report it gets the newest speeds", report_motors_reach(0, 0x40, 0x10) && one.wrong == 0);
}

/* a report that the first pad never takes: it is taken back after two seconds,
   three times. The pad plays on, and rumbles again once it has been away */
static void check_report_never_taken(HANDLE wireless)
{
	static XINPUT_FEEDBACK feedback;
	fake_report_pad &one = g_report_pads[0];
	one.busy = 1;
	rumble(wireless, 0x8000, 0x8000, &feedback);
	const DWORD start = GetTickCount();
	while (one.taken_back < 3 && GetTickCount() - start < TEST_STANDS_STILL)
		Sleep(10);
	const DWORD took = GetTickCount() - start;
	const long writes = one.writes;
	Sleep(2600); /* Watch for another send beyond the refresh interval. */
	printf("NOTE three reports were taken back in %lu ms\n", took);
	TEST_CHECK("CancelIoEx", "a report that a pad never takes is taken back, and after three the next attempt waits", one.taken_back == 3 && took > 5500 &&
		one.writes == writes && one.wrong == 0);
	reports_pass(0);
	TEST_CHECK("XInputGetState", "it still plays", read_state(wireless));
	one.silent = 1;
	const bool gone = changes_are(0, 1);
	one.busy = 0;
	one.silent = 0;
	TEST_CHECK("XGetDeviceChanges", "a pad that refused three writes still leaves and returns", gone && changes_are(1, 0));
	rumble(wireless, 0x5000, 0x3000, &feedback);
	TEST_CHECK("WriteFile", "the returning pad can rumble again", report_motors_reach(0, 0x50, 0x30));
}

/* Checks that port_gamepad_stop_rumble returns while the wired pad keeps a
   report and that the pad can be pulled out with it. */
static void check_end_with_a_busy_pad(HANDLE wired)
{
	static XINPUT_FEEDBACK feedback;
	fake_report_pad &two = g_report_pads[2];
	rumble(wired, 0x6000, 0x3000, &feedback);
	report_motors_reach(2, 0x60, 0x30);
	two.busy = 2;
	rumble(wired, 0x7000, 0x3000, &feedback);
	report_is_kept(2);
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with a pad that keeps its report", two.on_its_way != NULL && two.taken_back == 0);
	report_pad_out(2);
	TEST_CHECK("CloseHandle", "a pad that is pulled out with a report on its way leaves its port", changes_are(0, 2) && two.closed == 1 &&
		two.out_closed == 1);
}

/* "playstation-busy" checks that a pending motor write leaves other pads
   free to play. It also checks cancellation, recovery and unplugging a busy pad.
   It starts with a wireless PlayStation 5 pad and a wired PlayStation 4 pad.
   A third pad joins while the first is busy. */
static int run_playstation_busy(const char *, void *library)
{
	if (!report_pads_there(library))
		return 1;
	g_report_pads[0].wireless = 1;
	report_pad_in(0);
	XInitDevices(3, g_device_types);
	changes_are(1, 0);
	report_pad_in(2);
	changes_are(2, 0);
	HANDLE wireless = open_port(0), wired = open_port(1);
	if (!wireless || !wired)
		return 1;
	check_busy_pad_holds_up_nobody(wireless, wired);
	check_report_never_taken(wireless);
	check_end_with_a_busy_pad(wired);
	return test_done();
}

/* ---- the end ---- */

/* Checks that the crash report stops both motors and prints the test result.
   The test installs this callback once the motors run. The stop is the
   only motor report it expects before the program ends. */
static void __cdecl report_way_out_heard(int number, int strong, int weak)
{
	TEST_CHECK("port_windows_gamepads_motors_off", "the crash report stops a PlayStation pad's motors before the program ends",
		number == 0 && strong == 0 && weak == 0 && g_report_pads[0].wrong == 0);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	_flushall();
}

/* "playstation-crash" checks that a crash stops a pad's motors. It starts
   them, then writes to an invalid address to trigger the crash handler.
   The check itself is in report_way_out_heard. */
static int run_playstation_crash(const char *, void *library)
{
	static XINPUT_FEEDBACK feedback;
	void (__cdecl **heard)(int, int, int) = (void (__cdecl **)(int, int, int))GetProcAddress(library, "port_fake_report_motor_hook");
	if (!report_pads_there(library) || !heard)
		return 1;
	g_report_pads[0].wireless = 1;
	report_pad_in(0);
	XInitDevices(3, g_device_types);
	changes_are(1, 0);
	HANDLE pad = open_port(0);
	if (pad)
		rumble(pad, 0x3000, 0x6000, &feedback);
	TEST_CHECK("XInputSetState", "a PlayStation pad's motors run", pad && report_motors_reach(0, 0x30, 0x60));
	if (test_failures)
		return test_done();
	*heard = report_way_out_heard;
	_flushall();
	*(volatile int *)16 = 1;
	return 1;
}
