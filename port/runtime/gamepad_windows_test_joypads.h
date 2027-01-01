/* port/runtime/gamepad_windows_test_joypads.h tests the Windows joystick
   reader for gamepad_windows_test.cpp. Start at run_with_joypads for the
   controls of two mapped pads and what happens when they come and go.

   run_joypad_search reconnects a pad during a search. run_with_forms
   tests layouts inferred from the controls. run_with_two_sticks tests
   known and unknown models with button triggers. run_with_twins tests
   a pad that the gamepad library also presents. run_with_maps tests
   the player's own mappings and list of devices to ignore. */

static fake_joypad *g_joypads;

/* the controls of a joystick with two sticks and a direction pad */
#define TWO_STICKS (FAKE_HAS_Z | FAKE_HAS_R | FAKE_HAS_DIRECTION)

/* a press that is seen and over before its pad gets a port: longer than the 8 ms between two looks at the pads, shorter
   than the 150 ms in which a press may still prove to be a copy (both in gamepad_windows.c) */
enum { TAP_BEFORE_CLAIM_MS = 60 };

/* Windows measures clockwise from up in hundredths of a degree. */
enum { JOY_ANGLE_STEP = 45 * 100, JOY_CENTERED = 0xffff };

static void joypad_in(int id, unsigned short maker, unsigned short model, unsigned int has)
{
	fake_joypad &pad = g_joypads[id];
	pad.maker = maker;
	pad.model = model;
	pad.has = has;
	for (int i = 0; i < 6; i++)
		pad.axis[i] = 32768;
	if (maker == 0x054c)
		pad.axis[4] = pad.axis[5] = 0; /* its triggers, let go */
	pad.buttons = 0;
	pad.direction = JOY_CENTERED;
	pad.plugged_in = 1;
}

/* each button of a pad alone, by its number, as the game reads it: the
   digital bit, or the analog button of that index */
struct joypad_button
{
	int number;
	unsigned short digital;
	int analog;
};

/* Presses each of the pad's buttons alone, and then each of the eight
   directions. Returns true if the game reads every one as expected and
   nothing once all are let go. Prints a NOTE for each wrong one. */
static bool joypad_buttons(HANDLE pad, int id, const joypad_button *buttons, int count)
{
	bool right = true;
	for (int i = 0; i < count; i++)
	{
		g_joypads[id].buttons = 1ul << buttons[i].number;
		if (sample_and_read(pad) && buttons_are(buttons[i].digital, buttons[i].analog, 0xff))
			continue;
		printf("NOTE wrong for button %d: digital %04x\n", buttons[i].number, g_state.Gamepad.wButtons);
		right = false;
	}
	g_joypads[id].buttons = 0;
	for (int i = 0; i < 8; i++)
	{
		const unsigned long angle = i * JOY_ANGLE_STEP;
		g_joypads[id].direction = angle;
		if (sample_and_read(pad) && buttons_are(direction_masks[i], -1, 0))
			continue;
		printf("NOTE wrong for the direction %lu: digital %04x\n", angle, g_state.Gamepad.wButtons);
		right = false;
	}
	g_joypads[id].direction = JOY_CENTERED;
	return sample_and_read(pad) && buttons_are(0, -1, 0) && right;
}

/* Tests each stick axis alone at every 257th position, covering every
   step of an 8-bit axis. AXES gives the four positions in the joystick
   state in the game's stick order. Returns true if each moving axis has
   the expected value and the other three each read 0 or -1 at center. */
static bool joypad_sticks(HANDLE pad, int id, const int axes[4])
{
	const short *const read[4] = {&g_state.Gamepad.sThumbLX, &g_state.Gamepad.sThumbLY, &g_state.Gamepad.sThumbRX, &g_state.Gamepad.sThumbRY};
	bool right = true;
	for (int i = 0; i < 4; i++)
	{
		for (long raw = 0; raw <= 65535; raw += 257)
		{
			/* Raw 0 means left on X and up on Y. The game's Y increases upwards. */
			short want = (short)(i & 1 ? 32767 - raw : raw - 32768), rest = 0;
			port_stick_reach(&want, &rest);
			g_joypads[id].axis[axes[i]] = raw;
			bool good = sample_and_read(pad) && *read[i] == want;
			for (int k = 0; k < 4; k++)
				good = good && (k == i || *read[k] == 0 || *read[k] == -1);
			if (!good && right)
				printf("NOTE wrong for stick axis %d at %ld: %d %d %d %d\n", i, raw, *read[0], *read[1], *read[2], *read[3]);
			right = right && good;
		}
		g_joypads[id].axis[axes[i]] = 32768;
	}
	return right;
}

static bool joypads_there(void *library)
{
	g_joypads = (fake_joypad *)GetProcAddress(library, "port_fake_joypads");
	g_listed = (long *)GetProcAddress(library, "port_fake_listed");
	TEST_CHECK("XInitDevices", "the stand-in library has the joystick calls", g_joypads && g_listed);
	return g_joypads && g_listed;
}

/* The player's DualSense map and the inferred PlayStation 4 layout
   put each control in the same place. Buttons 6 and 7 have separate trigger axes. */
static const joypad_button playstation_buttons[] = {
	{0, 0, 2}, {1, 0, 0}, {2, 0, 1}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4},
	{8, 0x20, -1}, {9, 0x10, -1}, {10, 0x40, -1}, {11, 0x80, -1},
	{6, 0, -1}, {7, 0, -1}, {12, 0, -1}, {13, 0, -1}
};
enum { PLAYSTATION_BUTTON_COUNT = sizeof(playstation_buttons) / sizeof(playstation_buttons[0]) };
static const int straight_axes[] = {0, 1, 2, 3};

/* every control of the DualSense at joystick 3, by the map in windows_tests.py */
static void check_dualsense(HANDLE pad)
{
	static XINPUT_FEEDBACK feedback;
	TEST_CHECK("XInputGetState", "each button of a DualSense and its direction pad",
		pad != NULL && joypad_buttons(pad, 3, playstation_buttons, PLAYSTATION_BUTTON_COUNT));
	TEST_CHECK("XInputGetState", "its sticks, at each of their 256 steps", joypad_sticks(pad, 3, straight_axes));
	bool pulls = true;
	for (long raw = 0; raw <= 65535; raw += 257)
	{
		g_joypads[3].axis[4] = raw;
		g_joypads[3].axis[5] = 65535 - raw;
		pulls = pulls && sample_and_read(pad) && g_state.Gamepad.bAnalogButtons[6] == trigger_place(raw / 257) &&
			g_state.Gamepad.bAnalogButtons[7] == trigger_place(255 - raw / 257);
	}
	g_joypads[3].axis[4] = g_joypads[3].axis[5] = 0;
	TEST_CHECK("XInputGetState", "its triggers, at each of their 256 steps", pulls);
	rumble(pad, 0x1234, 0xabcd, &feedback);
	TEST_CHECK("XInputSetState", "motor speeds for it are done at once, and no gamepad of the library's hears them",
		feedback.Header.dwStatus == ERROR_SUCCESS &&
			g_fake[0].motor_calls + g_fake[1].motor_calls + g_fake[2].motor_calls + g_fake[3].motor_calls == 0);
}

/* a second kind of pad comes, with four axes and triggers that are buttons.
   ANEW counts how often the system was told to look for joysticks again. Gives
   the game's handle */
static HANDLE check_switch_comes(const long *anew)
{
	static const joypad_button buttons[] = {{0, 0, 0}, {1, 0, 1}, {2, 0, 2}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4}, {6, 0, 6}, {7, 0, 7},
		{8, 0x20, -1}, {9, 0x10, -1}, {10, 0x40, -1}, {11, 0x80, -1}, {12, 0, -1}, {13, 0, -1}};
	static const int sticks[] = {0, 1, 4, 5};
	joypad_in(5, 0x057e, 0x2009, FAKE_HAS_U | FAKE_HAS_V | FAKE_HAS_DIRECTION);
	const long looked = *anew;
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE | FAKE_LIST_SWITCH;
	TEST_CHECK("XGetDeviceChanges", "a Switch Pro Controller that comes later is in the second port, and the system was told to look anew",
		changes_are(2, 0) && *anew > looked);
	HANDLE pad = open_port(1);
	TEST_CHECK("XInputGetState", "each of its buttons, the triggers among them, and its direction pad",
		pad != NULL && joypad_buttons(pad, 5, buttons, 14));
	TEST_CHECK("XInputGetState", "its sticks", joypad_sticks(pad, 5, sticks));
	return pad;
}

/* Checks each trigger separately and releases both axes.
   Returns true if good is true and both triggers give the expected
   analog buttons. If good is false, skips the reads and returns false. */
static bool joypad_triggers(HANDLE pad, int id, int left_axis, int right_axis, bool good)
{
	fake_joypad &one = g_joypads[id];
	one.axis[left_axis] = 65535;
	good = good && sample_and_read(pad) && buttons_are(0, 6, 0xff);
	one.axis[left_axis] = 0;
	one.axis[right_axis] = 65535;
	good = good && sample_and_read(pad) && buttons_are(0, 7, 0xff);
	one.axis[right_axis] = 0;
	return good;
}

/* The DualSense is pulled out and put back under another number, with its last
   three axes in another order: at rest it shows which of them is the stick.
   Gives the game's handle */
static HANDLE check_dualsense_returns()
{
	static const int sticks[] = {0, 1, 2, 5};
	g_joypads[3].plugged_in = 0;
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_SWITCH;
	TEST_CHECK("XGetDeviceChanges", "the first pulled out is a removal", changes_are(0, 1));
	fake_joypad &one = g_joypads[11];
	joypad_in(11, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	one.axis[3] = one.axis[4] = 0;
	one.axis[5] = 32768;
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE | FAKE_LIST_SWITCH;
	TEST_CHECK("XGetDeviceChanges", "put back, it has its port again under another number", changes_are(1, 0));
	HANDLE pad = open_port(0);
	bool order = pad != NULL && joypad_sticks(pad, 11, sticks);
	order = joypad_triggers(pad, 11, 3, 4, order);
	TEST_CHECK("XInputGetState", "and its stick and triggers are right with the calls' last axes in another order", order);
	return pad;
}

/* a gamepad of the library's comes beside the two: in with a press of its own */
static void check_library_pad_comes()
{
	g_fake[0].plugged_in = 1;
	TEST_CHECK("XGetDeviceChanges", "a gamepad of the library's that comes while they play waits for a button", nothing_changes(PAST_A_SEARCH_MS));
	set_buttons(0, FAKE_A);
	Sleep(TAP_BEFORE_CLAIM_MS);
	set_buttons(0, 0);
	TEST_CHECK("XGetDeviceChanges", "which brings it into the third port", changes_are(4, 0));
	HANDLE pad = open_port(2);
	TEST_CHECK("XInputGetState", "and which the game has too, though it is up again by then", one_press_is_read(pad));
	g_fake[0].plugged_in = 0;
	const bool gone = changes_are(0, 4);
	g_fake[0].plugged_in = 1;
	TEST_CHECK("XGetDeviceChanges", "one that had a port and comes back does not wait", gone && changes_are(4, 0));
	XInputClose(pad);
}

/* A mapped joystick comes in beside the gamepad of the library's, and its
   button is still held as it gets its port: the game reads that button as
   down until it is let go */
static void check_joypad_comes()
{
	joypad_in(7, 0x046d, 0xc216, TWO_STICKS);
	*g_listed |= FAKE_LIST_TWO_STICKS;
	const bool waited = nothing_changes(PAST_A_SEARCH_MS);
	g_joypads[7].buttons = 2; /* its second one, the game's A */
	TEST_CHECK("XGetDeviceChanges", "a pad of the other kind waits for a button too", waited && changes_are(8, 0));
	HANDLE pad = open_port(3);
	bool down = pad != NULL;
	for (int i = 0; i < 4; i++)
		down = down && sample_and_read(pad) && buttons_are(0, 0, 0xff);
	g_joypads[7].buttons = 0;
	TEST_CHECK("XInputGetState", "with that button down until it is let go", down && sample_and_read(pad) && buttons_are(0, -1, 0));
	XInputClose(pad);
}

/* "joypads": a DualSense and a Switch Pro Controller by the maps in
   windows_tests.py, beside a pad that nobody knows, which stays out of the
   game, and a gamepad of the library's */
static int run_with_joypads(const char *, void *library)
{
	if (!joypads_there(library))
		return 1;
	test_clock_take(2);
	const long *anew = (const long *)GetProcAddress(library, "port_fake_anew");
	joypad_in(3, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	joypad_in(9, 0x1234, 0x0003, FAKE_HAS_ALL);
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "a DualSense is plugged into the first port", changes_are(1, 0));
	HANDLE dualsense = open_port(0);
	check_dualsense(dualsense);
	HANDLE other = check_switch_comes(anew);
	XInputClose(dualsense);
	dualsense = check_dualsense_returns();
	check_library_pad_comes();
	check_joypad_comes();
	XInputClose(other);
	XInputClose(dualsense);
	port_gamepad_stop_rumble();
	return test_done();
}

/* "joypads-search" checks that a search counts the DualSense only once.
   After the search counts it, the stand-in pauses at joystick 0, sets checking
   to 2 and waits for 0. The test unplugs and reconnects the DualSense during
   that pause. This search finds the Switch and the next finds the DualSense. */
static int run_joypad_search(const char *, void *library)
{
	if (!joypads_there(library) || !reports_can_be_read(library))
		return 1;
	joypad_in(3, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	*g_listed = FAKE_LIST_DUALSENSE;
	XInitDevices(3, g_device_types);
	const bool first = changes_are(1, 0);
	g_joypads[0].checking = 1;
	joypad_in(5, 0x057e, 0x2009, FAKE_HAS_U | FAKE_HAS_V | FAKE_HAS_DIRECTION);
	*g_listed |= FAKE_LIST_SWITCH;
	const DWORD start = GetTickCount();
	while (g_joypads[0].checking == 1 && GetTickCount() - start < TEST_STANDS_STILL)
		Sleep(10);
	g_joypads[3].plugged_in = 0;
	const bool gone = changes_are(0, 1);
	g_joypads[3].plugged_in = 1;
	g_joypads[0].checking = 0;
	TEST_CHECK("XGetDeviceChanges", "the search finds the new pad without counting the first twice",
		first && gone && changes_are(1, 0) && g_joypads[5].state_calls);
	TEST_CHECK("XGetDeviceChanges", "the next search brings the returning pad in too", changes_are(2, 0));
	return test_done();
}

/* "joypads-form": two pads of other makers with a PlayStation 4 pad's buttons
   and axes, one of them with a trigger held as it comes, and a wheel that is
   no gamepad but has the same axes and button count as the second pad */
static int run_with_forms(const char *, void *library)
{
	if (!joypads_there(library))
		return 1;
	joypad_in(3, 0x0f0d, 0x0066, FAKE_HAS_ALL);
	joypad_in(6, 0x0f0d, 0x0067, FAKE_HAS_ALL);
	joypad_in(9, 0x1234, 0x0005, FAKE_HAS_ALL);
	g_joypads[3].count = 14;
	g_joypads[6].count = g_joypads[9].count = 13;
	g_joypads[3].axis[4] = g_joypads[3].axis[5] = g_joypads[6].axis[5] = 0; /* the triggers, let go, but for one */
	g_joypads[6].axis[4] = 65535;
	for (int i = 1; i < 6; i++)
		g_joypads[9].axis[i] = 65535; /* the wheel's pedals */
	/* Also list a Switch pad that the report reader cannot open. The search
	   asks about its map before the joystick calls are loaded. That must not
	   load the system's calls in place of the stand-in's. */
	if (!reports_can_be_read(library))
		return 1;
	*g_listed = FAKE_LIST_OTHER_MAKERS | FAKE_LIST_SWITCH_1;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "of two pads with a PlayStation 4 pad's form and a wheel the pad that rests is in a port", just_these_come(1, 3500));
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputGetState", "each of its buttons is where that pad's is",
		pad != NULL && joypad_buttons(pad, 3, playstation_buttons, PLAYSTATION_BUTTON_COUNT));
	TEST_CHECK("XInputGetState", "and its sticks", joypad_sticks(pad, 3, straight_axes));
	const bool pulls = joypad_triggers(pad, 3, 4, 5, true);
	TEST_CHECK("XInputGetState", "and its triggers", pulls && sample_and_read(pad) && buttons_are(0, -1, 0));
	g_joypads[6].axis[4] = 0;
	TEST_CHECK("XGetDeviceChanges", "the other one is in the next port once its trigger is let go", changes_are(2, 0));
	XInputClose(pad);
	port_gamepad_stop_rumble();
	return test_done();
}

/* Tests joystick 0 with triggers that act as buttons. Returns true if
   the first port opens and the game reads the buttons, direction pad
   and both sticks as expected. STICKS gives the joystick axis numbers
   in the game's stick order.
   Each character in BUTTONS gives the game control for the next button,
   starting at 0. A B X Y are the face buttons. W K are white and black,
   L R the triggers, < > back and start, ( ) the stick presses.
   A dash means no control. */
static bool two_sticks_play(const char *buttons, const int sticks[4])
{
	static const struct { char letter; unsigned short digital; int analog; } meanings[] = {
		{'A', 0, 0}, {'B', 0, 1}, {'X', 0, 2}, {'Y', 0, 3},
		{'K', 0, 4}, {'W', 0, 5}, {'L', 0, 6}, {'R', 0, 7},
		{'<', 0x20, -1}, {'>', 0x10, -1}, {'(', 0x40, -1}, {')', 0x80, -1},
		{'-', 0, -1}};
	joypad_button wanted[16];
	int count = 0;
	for (; buttons[count]; count++)
		for (const auto &meaning : meanings)
			if (meaning.letter == buttons[count])
				wanted[count] = {count, meaning.digital, meaning.analog};
	HANDLE pad = open_port(0);
	const bool right = pad != NULL && joypad_buttons(pad, 0, wanted, count) && joypad_sticks(pad, 0, sticks);
	if (pad)
		XInputClose(pad);
	return right;
}

/* "joypads-sticks" checks how the port recognizes two-stick pads and
   maps their buttons and sticks. An unknown pad plays once its sticks
   are centered. A flight stick and a pad with too few buttons stay out. */
static int run_with_two_sticks(const char *, void *library)
{
	static const int right_xy_swapped[] = {0, 1, 3, 2};
	static const struct { unsigned short maker, model; const char *buttons; const int *sticks; const char *what; } known[] = {
		{0x046d, 0xc216, "XABYWKLR<>()", straight_axes, "a pad of Logitech's plays"},
		{0x20d6, 0xa711, "XABYWKLR<>()--", straight_axes, "a pad with a cable for the Switch plays"},
		{0x2563, 0x0575, "YBAXWKLR<>()-", straight_axes, "one whose buttons are counted from the uppermost plays"},
		{0x146b, 0x0c01, "ABXYWKLR<>()-", straight_axes, "one whose buttons are counted from A plays"},
		{0x0810, 0x0001, "YBAXLRWK<>()", right_xy_swapped, "a PlayStation 2 pad's adapter plays"},
		{0x0925, 0x8866, "YBAXLRWK><()", straight_axes, "another maker's adapter plays"},
		{0x2dc8, 0x6002, "BA-YX-WKLR<>-()", straight_axes, "one with gaps in its numbers plays"}};
	if (!joypads_there(library))
		return 1;
	*g_listed = FAKE_LIST_TWO_STICKS;
	XInitDevices(3, g_device_types);
	for (const auto &pad : known)
	{
		joypad_in(0, pad.maker, pad.model, TWO_STICKS);
		const bool in = changes_are(1, 0), plays = in && two_sticks_play(pad.buttons, pad.sticks);
		g_joypads[0].plugged_in = 0;
		TEST_CHECK("XInputGetState", pad.what, plays && changes_are(0, 1));
	}
	/* with its right stick held as it comes nothing tells it from a flight stick */
	joypad_in(0, 0x1234, 0x0006, TWO_STICKS);
	g_joypads[0].count = 14;
	g_joypads[0].axis[3] = 65535;
	const bool waits = nothing_changes(2500);
	g_joypads[0].axis[3] = 32768;
	TEST_CHECK("XGetDeviceChanges", "one that nobody knows is in a port once its sticks are let go", waits && changes_are(1, 0));
	TEST_CHECK("XInputGetState", "and plays as a PlayStation 3 pad", two_sticks_play("XABYWKLR<>()--", straight_axes));
	g_joypads[0].plugged_in = 0;
	const bool gone = changes_are(0, 1);
	joypad_in(0, 0x1234, 0x0007, TWO_STICKS);
	g_joypads[0].count = 13;
	g_joypads[0].axis[2] = 0; /* its throttle */
	joypad_in(1, 0x1234, 0x0008, TWO_STICKS);
	g_joypads[1].count = 12;
	TEST_CHECK("XGetDeviceChanges", "a flight stick and a pad with too few buttons to tell are in none", gone && nothing_changes(2500));
	port_gamepad_stop_rumble();
	return test_done();
}

/* Presses and lets go JOYPAD_BUTTON on joystick 3 and BUTTON on the library's
   gamepad 1. The library's follows a little later each time, as when a
   program shows one pad twice. */
static void press_twins(unsigned short button, unsigned long joypad_button)
{
	g_joypads[3].buttons = joypad_button;
	Sleep(20);
	set_buttons(1, button);
	Sleep(120);
	g_joypads[3].buttons = 0;
	Sleep(20);
	set_buttons(1, 0);
	Sleep(300);
}

/* "joypads-twin" checks that a joystick and its copy in the gamepad
   library occupy one port, even when the copy disappears and returns. Whether
   two presses are one goes by the milliseconds between them, so the backend's
   two threads, the reader and the search, have the test's clock. */
static int run_with_twins(const char *, void *library)
{
	enum { DUALSENSE_CROSS = 1 << 1, DUALSENSE_CIRCLE = 1 << 2 };
	if (!joypads_there(library))
		return 1;
	test_clock_take(2);
	joypad_in(3, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE;
	g_fake[1].plugged_in = 1;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "one pad that Windows shows twice is in one port", just_these_come(1, 2500));
	HANDLE pad = open_port(0);
	for (int i = 0; i < 4; i++)
		press_twins(FAKE_A, DUALSENSE_CROSS);
	TEST_CHECK("XGetDeviceChanges", "its presses, which come from both, bring no second player", nothing_changes(200));
	set_buttons(1, FAKE_B);
	TEST_CHECK("XInputGetState", "the game reads it as the library gives it", pad != NULL && sample_and_read(pad) && buttons_are(0, 1, 0xff));
	set_buttons(1, 0);
	/* the program that showed it a second time ends */
	g_fake[1].plugged_in = 0;
	TEST_CHECK("XGetDeviceChanges", "when the program that shows it twice ends, the pad itself is in the port", changes_are(1, 1));
	XInputClose(pad);
	pad = open_port(0);
	g_joypads[3].buttons = DUALSENSE_CIRCLE;
	TEST_CHECK("XInputGetState", "and plays", pad != NULL && sample_and_read(pad) && buttons_are(0, 1, 0xff));
	g_joypads[3].buttons = 0;
	XInputClose(pad);
	/* and starts again: the one that comes second is the library's now */
	g_fake[2].plugged_in = 1;
	for (int i = 0; i < 3; i++)
	{
		g_joypads[3].buttons = DUALSENSE_CROSS;
		Sleep(20);
		set_buttons(2, FAKE_A);
		Sleep(400);
		g_joypads[3].buttons = 0;
		set_buttons(2, 0);
		Sleep(300);
	}
	TEST_CHECK("XGetDeviceChanges", "started again while the pad plays, it brings no second player either", nothing_changes(200));
	port_gamepad_stop_rumble();
	return test_done();
}

/* Checks a pad that nobody knows, at joystick 0. The other lines for it in
   JOYPAD_MAPS (windows_tests.py) put A and B on button 2. They must not
   apply, so button 2 does nothing. This is the line that counts:
   a:b6,b:b1,lefttrigger:+a2,righttrigger:-a2,leftx:a0,lefty:a1~,dpup:-a3,dpdown:+a3,back:h0.1 */
static void check_own_line(HANDLE pad)
{
	fake_joypad &one = g_joypads[0];
	one.buttons = 1 << 6;
	bool right = pad != NULL && sample_and_read(pad) && buttons_are(0, 0, 0xff);
	one.buttons = 1 << 2;
	right = right && sample_and_read(pad) && buttons_are(0, -1, 0);
	one.buttons = 0;
	TEST_CHECK("XInputGetState", "its buttons are the line's", right);
	one.axis[2] = 65535;
	right = sample_and_read(pad) && buttons_are(0, 6, 0xff);
	one.axis[2] = 0;
	right = right && sample_and_read(pad) && buttons_are(0, 7, 0xff);
	one.axis[2] = 32768;
	TEST_CHECK("XInputGetState", "two triggers on the halves of one axis", right && sample_and_read(pad) && buttons_are(0, -1, 0));
	one.axis[3] = 0;
	right = sample_and_read(pad) && buttons_are(1, -1, 0);
	one.axis[3] = 65535;
	right = right && sample_and_read(pad) && buttons_are(2, -1, 0);
	one.axis[3] = 32768;
	one.direction = 0;
	right = right && sample_and_read(pad) && buttons_are(0x20, -1, 0);
	one.direction = JOY_CENTERED;
	TEST_CHECK("XInputGetState", "a direction pad that is an axis, a button that is a direction", right);
	one.axis[1] = 0;
	TEST_CHECK("XInputGetState", "an axis turned round", sample_and_read(pad) && g_state.Gamepad.sThumbLY == -32768);
}

/* a DualSense, at joystick 1, whose line has A and B changed about and each
   trigger on a half of one axis, turned round:
   a:b2,b:b1,lefttrigger:+a0~,righttrigger:-a0~ */
static void check_line_before_the_ports_own(HANDLE pad)
{
	fake_joypad &one = g_joypads[1];
	one.axis[0] = 65535;
	one.buttons = 1 << 2;
	TEST_CHECK("XInputGetState", "a line of the player's goes before the port's own", pad != NULL && sample_and_read(pad) && buttons_are(0, 0, 0xff));
	one.buttons = 0;

	/* Each raw value is a quarter of the way along its half of the axis.
	   Reversing that half gives a three-quarter pull (191 out of 255). */
	one.axis[0] = 40959;
	bool right = sample_and_read(pad) && buttons_are(0, 6, 191);
	one.axis[0] = 24576;
	right = right && sample_and_read(pad) && buttons_are(0, 7, 191);
	one.axis[0] = 65535;
	TEST_CHECK("XInputGetState", "each half reversed within its own travel, the other trigger up",
		right && sample_and_read(pad) && buttons_are(0, -1, 0));
}

/* a pad with four buttons where others have the right stick, at joystick 3, by
   the player's line for it: each button pushes that stick to one side, and the
   direction pad and the third axis push the left stick as its own axes do:
   a:b0,leftx:a0,lefty:a1,-leftx:h0.8,+leftx:h0.2,-rightx:b1,+rightx:b2,
   -righty:b3,+righty:b4,-lefty:+a2 (down is positive in a line) */
static void check_sides_of_a_stick(HANDLE pad)
{
	fake_joypad &one = g_joypads[3];
	bool right = pad != NULL && sample_and_read(pad) && sticks_are(0, 0, 0, 0);
	static const struct { int number; short x, y; } sides[] = {{1, -32768, 0}, {2, 32767, 0}, {3, 0, 32767}, {4, 0, -32768}};
	for (int i = 0; i < 4; i++)
	{
		one.buttons = 1 << sides[i].number;
		right = right && sample_and_read(pad) && sticks_are(0, 0, sides[i].x, sides[i].y);
	}
	one.buttons = 0;
	TEST_CHECK("XInputGetState", "each of four buttons pushes the right stick to its side", right && sample_and_read(pad) && sticks_are(0, 0, 0, 0));
	one.direction = 6 * JOY_ANGLE_STEP;     /* left */
	right = sample_and_read(pad) && sticks_are(-32768, 0, 0, 0);
	one.direction = 2 * JOY_ANGLE_STEP;     /* right */
	right = right && sample_and_read(pad) && sticks_are(32767, 0, 0, 0);
	one.direction = JOY_CENTERED;
	one.axis[0] = 65535;
	right = right && sample_and_read(pad) && sticks_are(32767, 0, 0, 0);
	one.axis[0] = 32768;
	TEST_CHECK("XInputGetState", "the direction pad pushes the left stick, and so does the stick itself", right);
	one.axis[2] = 65535;
	right = sample_and_read(pad) && sticks_are(0, 32767, 0, 0);
	one.axis[2] = 0;
	TEST_CHECK("XInputGetState", "half an axis pushes it to one side, the other half to none", right && sample_and_read(pad) && sticks_are(0, 0, 0, 0));
}

/* the same pad: its line has two buttons for one trigger, lefttrigger:b5,lefttrigger:b6 */
static void check_two_buttons_for_a_trigger(HANDLE pad)
{
	fake_joypad &one = g_joypads[3];
	bool right = pad != NULL;
	for (int number = 5; number <= 6; number++)
	{
		one.buttons = 1 << number;
		right = right && sample_and_read(pad) && buttons_are(0, 6, 0xff);
	}
	one.buttons = 0;
	TEST_CHECK("XInputGetState", "each of two buttons for one trigger pulls it", right && sample_and_read(pad) && buttons_are(0, -1, 0));
}

/* "joypads-map": pads by the player's lines (JOYPAD_MAPS in windows_tests.py).
   SDL_GAMECONTROLLER_IGNORE_DEVICES keeps the Switch pad from the game. */
static int run_with_maps(const char *, void *library)
{
	if (!joypads_there(library))
		return 1;
	joypad_in(0, 0x1234, 0x0003, TWO_STICKS);
	*g_listed = FAKE_LIST_MIXED;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "a pad with a line of the player's is in a port", changes_are(1, 0));
	HANDLE pad = open_port(0);
	check_own_line(pad);
	XInputClose(pad);
	joypad_in(1, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	joypad_in(2, 0x057e, 0x2009, FAKE_HAS_U | FAKE_HAS_V | FAKE_HAS_DIRECTION);
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE | FAKE_LIST_SWITCH;
	TEST_CHECK("XGetDeviceChanges", "a pad that another program keeps for itself is in none", just_these_come(2, 3000));
	pad = open_port(1);
	check_line_before_the_ports_own(pad);
	XInputClose(pad);
	joypad_in(3, 0x1234, 0x0004, FAKE_HAS_Z | FAKE_HAS_DIRECTION);
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE;
	TEST_CHECK("XGetDeviceChanges", "a pad with buttons for a stick is in the next port", just_these_come(4, 3000));
	pad = open_port(2);
	check_sides_of_a_stick(pad);
	check_two_buttons_for_a_trigger(pad);
	XInputClose(pad);
	port_gamepad_stop_rumble();
	return test_done();
}
