/* port/runtime/gamepad_windows_test_joypads.h is part of gamepad_windows_test.cpp.
   It tests the Windows joystick reader (gamepad_windows_maps.c) with
   player-supplied maps, known models and layouts inferred from the controls.
   It also tests a pad that the gamepad library presents a second time. */

static fake_joypad *g_joypads;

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
	pad.direction = 0xffff;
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

static bool joypad_buttons(HANDLE pad, int id, const joypad_button *buttons, int count)
{
	static const struct { unsigned long angle; unsigned short digital; } directions[] = {
		{0, 1}, {4500, 1 | 8}, {9000, 8}, {13500, 8 | 2}, {18000, 2}, {22500, 2 | 4}, {27000, 4}, {31500, 4 | 1}};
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
		g_joypads[id].direction = directions[i].angle;
		if (sample_and_read(pad) && buttons_are(directions[i].digital, -1, 0))
			continue;
		printf("NOTE wrong for the direction %lu: digital %04x\n", directions[i].angle, g_state.Gamepad.wButtons);
		right = false;
	}
	g_joypads[id].direction = 0xffff;
	return sample_and_read(pad) && buttons_are(0, -1, 0) && right;
}

/* a pad's four stick axes, each alone at every 257th place, which is every
   step of an 8-bit one; the axes by their place in the calls' state */
static bool joypad_sticks(HANDLE pad, int id, const int axes[4])
{
	const short *const read[4] = {&g_state.Gamepad.sThumbLX, &g_state.Gamepad.sThumbLY, &g_state.Gamepad.sThumbRX, &g_state.Gamepad.sThumbRY};
	bool right = true;
	for (int i = 0; i < 4; i++)
	{
		for (long raw = 0; raw <= 65535; raw += 257)
		{
			/* Raw 0 means left on X and up on Y. The game's Y increases upwards. */
			const long want = i & 1 ? 32767 - raw : raw - 32768;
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

/* "joypads" checks every control on a DualSense and a Switch Pro Controller
   using the maps in windows_tests.py. An unknown pad stays out of the game.
   Then the DualSense returns under a different joystick number and a
   library pad joins the game. */
static int run_with_joypads(const char *, void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	if (!joypads_there(library))
		return 1;
	const long *anew = (const long *)GetProcAddress(library, "port_fake_anew");
	joypad_in(3, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	joypad_in(9, 0x1234, 0x0003, FAKE_HAS_ALL);
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a DualSense is plugged into the first port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	static const joypad_button sony[] = {{0, 0, 2}, {1, 0, 0}, {2, 0, 1}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4}, {8, 0x20, -1}, {9, 0x10, -1},
		{10, 0x40, -1}, {11, 0x80, -1}, {6, 0, -1}, {7, 0, -1}, {12, 0, -1}, {13, 0, -1}};
	TEST_CHECK("XInputGetState", "each button of a DualSense and its direction pad", pad != NULL && joypad_buttons(pad, 3, sony, 14));
	static const int sony_sticks[] = {0, 1, 2, 3};
	TEST_CHECK("XInputGetState", "its sticks, at each of their 256 steps", joypad_sticks(pad, 3, sony_sticks));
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

	/* the second kind, with four axes and triggers that are buttons */
	joypad_in(5, 0x057e, 0x2009, FAKE_HAS_U | FAKE_HAS_V | FAKE_HAS_DIRECTION);
	const long looked = *anew;
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE | FAKE_LIST_SWITCH;
	wait_for_changes(2, 0, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a Switch Pro Controller that comes later is in the second port, and the system was told to look anew",
		seen_in == 2 && seen_out == 0 && *anew > looked);
	HANDLE second = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	static const joypad_button nintendo[] = {{0, 0, 0}, {1, 0, 1}, {2, 0, 2}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4}, {6, 0, 6}, {7, 0, 7},
		{8, 0x20, -1}, {9, 0x10, -1}, {10, 0x40, -1}, {11, 0x80, -1}, {12, 0, -1}, {13, 0, -1}};
	TEST_CHECK("XInputGetState", "each of its buttons, the triggers among them, and its direction pad",
		second != NULL && joypad_buttons(second, 5, nintendo, 14));
	static const int nintendo_sticks[] = {0, 1, 4, 5};
	TEST_CHECK("XInputGetState", "its sticks", joypad_sticks(second, 5, nintendo_sticks));

	/* pulled out, and put back under another number */
	g_joypads[3].plugged_in = 0;
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_SWITCH;
	wait_for_changes(0, 1, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the first pulled out is a removal", seen_out == 1 && seen_in == 0);
	XInputClose(pad);
	/* with its last three axes in another order: at rest it shows which of
	   them is the stick */
	joypad_in(11, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	g_joypads[11].axis[3] = g_joypads[11].axis[4] = 0;
	g_joypads[11].axis[5] = 32768;
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE | FAKE_LIST_SWITCH;
	wait_for_changes(1, 0, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "put back, it has its port again under another number", seen_in == 1 && seen_out == 0);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	static const int other_sticks[] = {0, 1, 2, 5};
	bool order = pad != NULL && joypad_sticks(pad, 11, other_sticks);
	g_joypads[11].axis[3] = 65535;
	order = order && sample_and_read(pad) && buttons_are(0, 6, 0xff);
	g_joypads[11].axis[3] = 0;
	g_joypads[11].axis[4] = 65535;
	order = order && sample_and_read(pad) && buttons_are(0, 7, 0xff);
	g_joypads[11].axis[4] = 0;
	TEST_CHECK("XInputGetState", "and its stick and triggers are right with the calls' last axes in another order", order);

	/* one of the library's beside them: in with a press of its own */
	g_fake[0].plugged_in = 1;
	wait_for_changes(0, 0, 1800, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a gamepad of the library's that comes while they play waits for a button", !seen_in && !seen_out);
	set_buttons(0, FAKE_A);
	wait_for_changes(4, 0, 2000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "which brings it into the third port", seen_in == 4 && !seen_out);
	HANDLE third = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "with that button down", third != NULL && sample_and_read(third) && buttons_are(0, 0, 0xff));
	set_buttons(0, 0);
	g_fake[0].plugged_in = 0;
	wait_for_changes(0, 4, 2000, &seen_in, &seen_out);
	g_fake[0].plugged_in = 1;
	wait_for_changes(4, 0, 2000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "one that had a port and comes back does not wait", seen_in == 4);
	XInputClose(third);
	XInputClose(second);
	XInputClose(pad);
	port_gamepad_stop_rumble();
	return test_done();
}

/* "joypads-search" pauses the search at joystick 0 after it counts
   the DualSense. The stand-in sets checking to 2 and waits for 0.
   Unplug and reconnect the DualSense during that pause. This search
   should find the Switch and the next should find the DualSense. */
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
	while (g_joypads[0].checking == 1 && GetTickCount() - start < 5000)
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
   and axes, one of them with a trigger held as it comes, and a wheel with as
   many buttons and axes, which is no gamepad */
static int run_with_forms(const char *, void *library)
{
	DWORD seen_in, seen_out;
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
	/* The report reader sees a Switch before the joystick calls are loaded. */
	if (!reports_can_be_read(library))
		return 1;
	*g_listed = FAKE_LIST_OTHER_MAKERS | FAKE_LIST_SWITCH_1;
	XInitDevices(3, g_device_types);
	wait_for_changes(3, 0, 3500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "of two pads with a PlayStation 4 pad's form and a wheel the pad that rests is in a port", seen_in == 1 && !seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	static const joypad_button numbers[] = {{0, 0, 2}, {1, 0, 0}, {2, 0, 1}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4}, {8, 0x20, -1}, {9, 0x10, -1},
		{10, 0x40, -1}, {11, 0x80, -1}, {6, 0, -1}, {7, 0, -1}, {12, 0, -1}, {13, 0, -1}};
	TEST_CHECK("XInputGetState", "each of its buttons is where that pad's is", pad != NULL && joypad_buttons(pad, 3, numbers, 14));
	static const int sticks[] = {0, 1, 2, 3};
	TEST_CHECK("XInputGetState", "and its sticks", joypad_sticks(pad, 3, sticks));
	g_joypads[3].axis[4] = 65535;
	bool pulls = sample_and_read(pad) && buttons_are(0, 6, 0xff);
	g_joypads[3].axis[4] = 0;
	g_joypads[3].axis[5] = 65535;
	pulls = pulls && sample_and_read(pad) && buttons_are(0, 7, 0xff);
	g_joypads[3].axis[5] = 0;
	TEST_CHECK("XInputGetState", "and its triggers", pulls && sample_and_read(pad) && buttons_are(0, -1, 0));
	g_joypads[6].axis[4] = 0;
	wait_for_changes(2, 0, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the other one is in the next port once its trigger is let go", seen_in == 2 && !seen_out);
	XInputClose(pad);
	port_gamepad_stop_rumble();
	return test_done();
}

/* Test joystick 0 with triggers that act as buttons. Each character in
   the string gives the game control for the next button, starting at 0.
   A B X Y are the face buttons. W K are white and black, L R the triggers,
   < > back and start, ( ) the stick presses. A dash means no control. */
#define TWO_STICKS (FAKE_HAS_Z | FAKE_HAS_R | FAKE_HAS_DIRECTION)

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
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	const bool right = pad != NULL && joypad_buttons(pad, 0, wanted, count) && joypad_sticks(pad, 0, sticks);
	if (pad)
		XInputClose(pad);
	return right;
}

/* "joypads-sticks": one pad of each order that the port knows by the model,
   then one that nobody knows with a PlayStation 3 pad's form, a flight stick
   with one fewer button and as many axes, and a pad whose buttons are too few to tell */
static int run_with_two_sticks(const char *, void *library)
{
	static const int straight[] = {0, 1, 2, 3}, right_xy_swapped[] = {0, 1, 3, 2};
	static const struct { unsigned short maker, model; const char *buttons; const int *sticks; const char *what; } known[] = {
		{0x046d, 0xc216, "XABYWKLR<>()", straight, "a pad of Logitech's plays"},
		{0x20d6, 0xa711, "XABYWKLR<>()--", straight, "a pad with a cable for the Switch plays"},
		{0x2563, 0x0575, "YBAXWKLR<>()-", straight, "one whose buttons are counted from the uppermost plays"},
		{0x146b, 0x0c01, "ABXYWKLR<>()-", straight, "one whose buttons are counted from A plays"},
		{0x0810, 0x0001, "YBAXLRWK<>()", right_xy_swapped, "a PlayStation 2 pad's adapter plays"},
		{0x0925, 0x8866, "YBAXLRWK><()", straight, "another maker's adapter plays"},
		{0x2dc8, 0x6002, "BA-YX-WKLR<>-()", straight, "one with gaps in its numbers plays"}};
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
	TEST_CHECK("XInputGetState", "and plays as a PlayStation 3 pad", two_sticks_play("XABYWKLR<>()--", straight));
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

/* a press on both, the second a little later, as a program that shows a pad
   twice hands it on */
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
   library occupy one port, even when the copy disappears and returns. */
static int run_with_twins(const char *, void *library)
{
	DWORD seen_in, seen_out;
	if (!joypads_there(library))
		return 1;
	joypad_in(3, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE;
	g_fake[1].plugged_in = 1;
	XInitDevices(3, g_device_types);
	wait_for_changes(3, 0, 2500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "one pad that Windows shows twice is in one port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	for (int i = 0; i < 4; i++)
		press_twins(FAKE_A, 2);
	wait_for_changes(0, 0, 200, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "its presses, which come from both, bring no second player", !seen_in && !seen_out);
	set_buttons(1, FAKE_B);
	TEST_CHECK("XInputGetState", "the game reads it as the library gives it", pad != NULL && sample_and_read(pad) && buttons_are(0, 1, 0xff));
	set_buttons(1, 0);
	/* the program that showed it a second time ends */
	g_fake[1].plugged_in = 0;
	wait_for_changes(1, 1, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "when the program that shows it twice ends, the pad itself is in the port", seen_in == 1 && seen_out == 1);
	XInputClose(pad);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	g_joypads[3].buttons = 4;
	TEST_CHECK("XInputGetState", "and plays", pad != NULL && sample_and_read(pad) && buttons_are(0, 1, 0xff));
	g_joypads[3].buttons = 0;
	XInputClose(pad);
	/* and starts again: the one that comes second is the library's now */
	g_fake[2].plugged_in = 1;
	for (int i = 0; i < 3; i++)
	{
		g_joypads[3].buttons = 2;
		Sleep(20);
		set_buttons(2, FAKE_A);
		Sleep(400);
		g_joypads[3].buttons = 0;
		set_buttons(2, 0);
		Sleep(300);
	}
	wait_for_changes(0, 0, 200, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "started again while the pad plays, it brings no second player either", !seen_in && !seen_out);
	port_gamepad_stop_rumble();
	return test_done();
}

/* "joypads-map" uses JOYPAD_MAPS in windows_tests.py to map an unknown
   pad, swap A and B on the DualSense and reverse its two trigger halves.
   SDL_GAMECONTROLLER_IGNORE_DEVICES excludes the Switch pad. */
static int run_with_maps(const char *, void *library)
{
	DWORD seen_in, seen_out;
	if (!joypads_there(library))
		return 1;
	joypad_in(0, 0x1234, 0x0003, FAKE_HAS_Z | FAKE_HAS_R | FAKE_HAS_DIRECTION);
	*g_listed = FAKE_LIST_MIXED;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a pad with a line of the player's is in a port", seen_in == 1 && !seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	/* a:b6,b:b1,lefttrigger:+a2,righttrigger:-a2,leftx:a0,lefty:a1~,dpup:-a3,dpdown:+a3,back:h0.1 */
	g_joypads[0].buttons = 1 << 6;
	bool right = pad != NULL && sample_and_read(pad) && buttons_are(0, 0, 0xff);
	g_joypads[0].buttons = 1 << 2;
	right = right && sample_and_read(pad) && buttons_are(0, -1, 0);
	g_joypads[0].buttons = 0;
	TEST_CHECK("XInputGetState", "its buttons are the line's", right);
	g_joypads[0].axis[2] = 65535;
	right = sample_and_read(pad) && buttons_are(0, 6, 0xff);
	g_joypads[0].axis[2] = 0;
	right = right && sample_and_read(pad) && buttons_are(0, 7, 0xff);
	g_joypads[0].axis[2] = 32768;
	TEST_CHECK("XInputGetState", "two triggers on the halves of one axis", right && sample_and_read(pad) && buttons_are(0, -1, 0));
	g_joypads[0].axis[3] = 0;
	right = sample_and_read(pad) && buttons_are(1, -1, 0);
	g_joypads[0].axis[3] = 65535;
	right = right && sample_and_read(pad) && buttons_are(2, -1, 0);
	g_joypads[0].axis[3] = 32768;
	g_joypads[0].direction = 0;
	right = right && sample_and_read(pad) && buttons_are(0x20, -1, 0);
	g_joypads[0].direction = 0xffff;
	TEST_CHECK("XInputGetState", "a direction pad that is an axis, a button that is a direction", right);
	g_joypads[0].axis[1] = 0;
	TEST_CHECK("XInputGetState", "an axis turned round", sample_and_read(pad) && g_state.Gamepad.sThumbLY == -32768);
	XInputClose(pad);
	joypad_in(1, 0x054c, 0x0ce6, FAKE_HAS_ALL);
	joypad_in(2, 0x057e, 0x2009, FAKE_HAS_U | FAKE_HAS_V | FAKE_HAS_DIRECTION);
	*g_listed = FAKE_LIST_MIXED | FAKE_LIST_DUALSENSE | FAKE_LIST_SWITCH;
	wait_for_changes(0, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a pad that another program keeps for itself is in none", seen_in == 2 && !seen_out);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	g_joypads[1].axis[0] = 65535;
	g_joypads[1].buttons = 1 << 2;
	TEST_CHECK("XInputGetState", "a line of the player's goes before the port's own", pad != NULL && sample_and_read(pad) && buttons_are(0, 0, 0xff));
	g_joypads[1].buttons = 0;

	/* Each raw value is a quarter of the way along its half of the axis.
	   Reversing that half gives a three-quarter pull (191 out of 255). */
	g_joypads[1].axis[0] = 40959;
	right = sample_and_read(pad) && buttons_are(0, 6, 191);
	g_joypads[1].axis[0] = 24576;
	right = right && sample_and_read(pad) && buttons_are(0, 7, 191);
	g_joypads[1].axis[0] = 65535;
	TEST_CHECK("XInputGetState", "each half reversed within its own travel, the other trigger up",
		right && sample_and_read(pad) && buttons_are(0, -1, 0));
	XInputClose(pad);
	port_gamepad_stop_rumble();
	return test_done();
}
