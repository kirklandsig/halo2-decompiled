/* port/runtime/gamepad_windows_test_switch.h

   This part of gamepad_windows_test.cpp tests how gamepad_reports.c and
   gamepad_nintendo.c handle Switch Pro Controllers through device reports.

   Start with run_switch for wired and wireless startup, controls, stick
   calibration, lamps and motors. run_switch_silent covers missing replies
   and calibration data. run_switch_open checks a delay while opening a pad.
   run_switch_end checks motor stops on exit and after a crash.

   The first two stand-in pads are Pro Controllers. The Joy-Con and
   charging grip tests in gamepad_windows_test_halves.h use the remaining
   records and share the setup and input helpers here. */

static fake_switch_pad *g_switch_pads;

/* Packs one stick's measure, its calibration, as the pad stores it: six
   numbers of 12 bits in nine bytes. They are three pairs of X and Y.
   put_measures has the order of the pairs, which differs between the sticks. */
static void put_measure(volatile unsigned char *to, int a, int b, int c, int d, int e, int f)
{
	const int numbers[6] = {a, b, c, d, e, f};
	for (int i = 0; i < 6; i += 2)
	{
		*to++ = (unsigned char)numbers[i];
		*to++ = (unsigned char)(numbers[i] >> 8 | (numbers[i + 1] & 15) << 4);
		*to++ = (unsigned char)(numbers[i + 1] >> 4);
	}
}

/* Stick calibrations: least, middle and most of each axis, in the order
   left X, left Y, right X, right Y. switch_ends is the maker's and
   switch_player is a player's own. switch_common is what the backend uses
   for a pad that gives neither. */
static const int switch_ends[4][3] = {{620, 2101, 3490}, {555, 1987, 3333}, {701, 2222, 3601}, {480, 1899, 3207}};
static const int switch_player[4][3] = {{420, 2040, 3700}, {433, 2060, 3650}, {410, 2011, 3777}, {401, 2077, 3696}};
static const int switch_common[4][3] = {{500, 2000, 3500}, {500, 2000, 3500}, {500, 2000, 3500}, {500, 2000, 3500}};

static void put_measures(volatile unsigned char *left, volatile unsigned char *right, const int ends[4][3])
{
	/* Each pair gives X and Y. The left stick stores the distance to
	   maximum, the center and the distance to minimum. The right stick
	   stores the same pairs starting with the center. */
	put_measure(left,
		ends[0][2] - ends[0][1], ends[1][2] - ends[1][1],
		ends[0][1], ends[1][1],
		ends[0][1] - ends[0][0], ends[1][1] - ends[1][0]);
	put_measure(right,
		ends[2][1], ends[3][1],
		ends[2][1] - ends[2][0], ends[3][1] - ends[3][0],
		ends[2][2] - ends[2][1], ends[3][2] - ends[3][1]);
}

/* a pad's bit in the stand-in's list */
static long switch_listed(int pad)
{
	return pad < FAKE_HALF_LEFT ? (long)FAKE_LIST_SWITCH_1 << pad : (long)FAKE_LIST_HALF_1 << (pad - FAKE_HALF_LEFT);
}

static void switch_pad_in(int pad)
{
	fake_switch_pad &one = g_switch_pads[pad];
	put_measures(one.makers, one.makers + 9, switch_ends);
	for (int i = 0; i < 4; i++)
		one.place[i] = (unsigned short)switch_ends[i][1];
	for (int i = 0; i < 3; i++)
		one.keys[i] = 0;
	one.here = 1;
	__atomic_or_fetch(g_listed, switch_listed(pad), __ATOMIC_SEQ_CST);
}

static void switch_pad_out(int pad)
{
	__atomic_and_fetch(g_listed, ~switch_listed(pad), __ATOMIC_SEQ_CST);
	g_switch_pads[pad].here = 0;
}

/* Set the three button bytes and wait for the reader.
   A new ReadFile call means the preceding report has been handled.
   A full report may already be in flight. Short reports come only
   when something changes. */
static void switch_keys(int pad, unsigned keys)
{
	fake_switch_pad &one = g_switch_pads[pad];
	const long from = one.reads;
	for (int i = 0; i < 3; i++)
		one.keys[i] = (unsigned char)(keys >> 8 * i);
	const long wanted = one.full ? one.reads + 2 : from + 1;
	for (DWORD start = GetTickCount(); __atomic_load_n(&one.processed, __ATOMIC_ACQUIRE) < wanted &&
		GetTickCount() - start < TEST_STANDS_STILL;)
		Sleep(1);
	if (__atomic_load_n(&one.processed, __ATOMIC_ACQUIRE) < wanted)
		TEST_CHECK("ReadFile", "the reader finishes the changed Switch report", false);
}

/* Expected motor steps for the game's 16-bit speeds, on whole pads and halves.
   A motor has 101 steps of strength: 0 is off and 100 is full strength. */
enum { STEP_AT_0x1000 = 12, STEP_AT_0x2000 = 18, STEP_AT_0x4000 = 37, STEP_AT_0x8000 = 69 };

static bool switch_motors_reach(int pad, long left, long right)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < TEST_STANDS_STILL && (g_switch_pads[pad].left_step != left || g_switch_pads[pad].right_step != right))
		Sleep(2);
	return g_switch_pads[pad].left_step == left && g_switch_pads[pad].right_step == right;
}

/* Waits until count reaches or exceeds wanted. Returns without reporting
   an error if TEST_STANDS_STILL milliseconds pass first. */
static void switch_count_reaches(const volatile long &count, long wanted)
{
	for (DWORD start = GetTickCount(); count < wanted && GetTickCount() - start < TEST_STANDS_STILL;)
		Sleep(2);
}

/* Waits for the pad to light the requested lamps. Each bit in lamps
   represents one lamp. Returns true if the lit lamps match that mask
   when the wait ends. */
static bool switch_lamps_reach(int pad, long lamps)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < TEST_STANDS_STILL && g_switch_pads[pad].lamps != lamps)
		Sleep(2);
	return g_switch_pads[pad].lamps == lamps;
}

/* Computes the expected stick value using the Linux kernel's scale.
   The center maps to 0 and the two ends to -32767 and 32767.
   Scale each side separately. A small adjustment keeps floating-point
   roundoff from losing a whole step when the result is truncated. */
static int switch_place(int value, const int ends[3])
{
	const double far = value > ends[1] ?
		(double)(value - ends[1]) / (ends[2] - ends[1]) :
		-(double)(ends[1] - value) / (ends[1] - ends[0]);
	return far >= 1 ? 32767 : far <= -1 ? -32767 : (int)(far * 32767 + (far < 0 ? -1e-7 : 1e-7));
}

/* Each row gives the full report's key bits, the game's digital bits
   and its analog button index (-1 for none).
   The keys, from the lowest bit of each byte:
     low byte      Y, X, B, A, two edge buttons, R, ZR
     middle byte   minus, plus, right stick press, left stick press, home,
                   the picture key
     high byte     down, up, right, left, two edge buttons, L, ZL
   The last six rows test the two pairs of edge buttons and four
   combinations of opposing directions. */
static const struct { unsigned key; unsigned short digital; int analog; } switch_game_keys[] = {
	{0x000001, 0, 2}, {0x000002, 0, 3}, {0x000004, 0, 0}, {0x000008, 0, 1}, {0x000040, 0, 4}, {0x000080, 0, 7},
	{0x000100, 0x20, -1}, {0x000200, 0x10, -1}, {0x000400, 0x80, -1}, {0x000800, 0x40, -1}, {0x001000, 0, -1}, {0x002000, 0, -1},
	{0x010000, 2, -1}, {0x020000, 1, -1}, {0x040000, 8, -1}, {0x080000, 4, -1}, {0x050000, 10, -1}, {0x060000, 9, -1},
	{0x090000, 6, -1}, {0x0a0000, 5, -1}, {0x400000, 0, 5}, {0x800000, 0, 6}, {0x000030, 0, -1}, {0x300000, 0, -1},
	{0x030000, 0, -1}, {0x0c0000, 0, -1}, {0x070000, 8, -1}, {0x0f0000, 0, -1},
};
enum { SWITCH_KEYS = sizeof(switch_game_keys) / sizeof(switch_game_keys[0]) };

/* Returns true if the game reads the buttons expected for this row.
   If the buttons differ, prints the input bits and the game's digital
   button bits. If the read fails, prints the input bits and zero for
   the digital button bits. */
static bool switch_key_matches(HANDLE pad, int i)
{
	if (read_state(pad) && buttons_are(switch_game_keys[i].digital, switch_game_keys[i].analog, 0xff))
		return true;
	printf("NOTE wrong for the keys %06x: digital %04x\n", switch_game_keys[i].key, g_state.Gamepad.wButtons);
	return false;
}

/* Return true if the game sees every button released. */
static bool switch_keys_released(HANDLE pad)
{
	return read_state(pad) && buttons_are(0, -1, 0);
}

/* Returns true if the game reads every applicable button and direction
   as expected and then reads all buttons released. Short reports omit
   the edge buttons and use a single direction number, so they cannot
   show opposing directions. */
static bool switch_buttons(HANDLE pad, int number, bool shorter)
{
	bool good = true;
	for (int i = 0; i < SWITCH_KEYS - (shorter ? 6 : 0); i++)
	{
		switch_keys(number, switch_game_keys[i].key);
		good = switch_key_matches(pad, i) && good;
	}
	switch_keys(number, 0);
	return switch_keys_released(pad) && good;
}

/* Give each stick axis a distinct 12-bit pattern for the scale check. */
static void make_switch_positions(int value, int places[4])
{
	places[0] = value;
	places[1] = 4095 - value;
	places[2] = value ^ 0x555;
	places[3] = value ^ 0xaaa;
}

/* Send all four positions on one pad. The two-half test sends two axes to each pad. */
static void set_switch_positions(int number, int value, int places[4])
{
	make_switch_positions(value, places);
	for (int i = 0; i < 4; i++)
		g_switch_pads[number].place[i] = (unsigned short)places[i];
	switch_keys(number, 0);
}

static bool switch_sticks(HANDLE pad, int number, const int ends[4][3])
{
	fake_switch_pad &one = g_switch_pads[number];
	bool good = true;
	for (int value = 0; value < 4096; value += 13)
	{
		int places[4];
		set_switch_positions(number, value, places);
		if (read_state(pad) && sticks_are(
			switch_place(places[0], ends[0]), switch_place(places[1], ends[1]),
			switch_place(places[2], ends[2]), switch_place(places[3], ends[3])))
			continue;
		if (good)
			printf("NOTE wrong for the places %d %d %d %d: %d %d %d %d\n", places[0], places[1], places[2], places[3], g_state.Gamepad.sThumbLX,
				g_state.Gamepad.sThumbLY, g_state.Gamepad.sThumbRX, g_state.Gamepad.sThumbRY);
		good = false;
	}
	for (int i = 0; i < 4; i++)
		one.place[i] = (unsigned short)ends[i][1];
	switch_keys(number, 0);
	return good && read_state(pad) && sticks_are(0, 0, 0, 0);
}

/* Check that the stand-in provides Switch pads, a wait hook and a device list before listing any devices. */
static bool switch_pads_there(void *library)
{
	g_switch_pads = (fake_switch_pad *)GetProcAddress(library, "port_fake_switch_pads");
	const bool there = reports_can_be_read(library) && g_switch_pads;
	TEST_CHECK("XInitDevices", "the stand-in library has the calls for a Switch Pro Controller", there);
	return there;
}

/* Tells the runtime that the player goes to another program and comes back,
   as when another program opens its window for the pad that was plugged in.
   The stand-in calls this while a pad is being opened. */
static void __cdecl away_and_back(void)
{
	port_gamepad_away(ALL_FOUR_PORTS);
	port_gamepad_away(0);
}

/* Checks startup, lamps, buttons and sticks on a wired pad. Returns the
   game's handle or NULL if the game cannot open the first port.
   The pad sends nothing until asked. The PC has a hundred other input
   devices. The player briefly switches to another program while the
   pad opens. */
static HANDLE check_switch_start(void *library)
{
	fake_switch_pad &one = g_switch_pads[0];
	*(long *)GetProcAddress(library, "port_fake_keyboards") = 100;
	*(void (__cdecl **)(void))GetProcAddress(library, "port_fake_open_hook") = away_and_back;
	switch_pad_in(0);
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "a pad on a cable, which says nothing by itself, is in the first port", changes_are(1, 0));
	TEST_CHECK("WriteFile", "it was greeted, told of the faster line and greeted again, told to stay, and asked for its address, measures, motors "
		"and full reports, once each", one.greeted == 2 && one.line == 1 && one.stays == 1 && one.asked == 5 && one.motors_on &&
		one.full && one.wrong == 0 && one.out_opened == 1);
	TEST_CHECK("WriteFile", "it lights one lamp for the first port, and is told so once", switch_lamps_reach(0, 1) && one.lamp_orders == 1 &&
		one.wrong == 0);
	HANDLE pad = open_port(0);
	if (!pad)
		return NULL;
	TEST_CHECK("XInputGetState", "at rest nothing is down, and its sticks are in the middle that the pad tells of", read_state(pad) &&
		buttons_are(0, -1, 0) && sticks_are(0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "each of its keys, by its place, and its direction pad", switch_buttons(pad, 0, false));
	TEST_CHECK("XInputGetState", "its sticks from end to end, by the measures the maker took", switch_sticks(pad, 0, switch_ends));
	return pad;
}

static void check_switch_motors(HANDLE pad)
{
	static XINPUT_FEEDBACK feedback;
	fake_switch_pad &one = g_switch_pads[0];
	Sleep(300); /* No motor report should arrive. */
	TEST_CHECK("XInputSetState", "it is sent nothing for its motors before the game asks for a rumble", one.motor_reports == 0 && one.asked == 5);
	rumble(pad, 0xffff, 0x4000, &feedback);
	TEST_CHECK("XInputSetState", "a rumble: the left motor at the left speed and the right one at the right",
		switch_motors_reach(0, 100, STEP_AT_0x4000) && one.wrong == 0);
	const long before = one.motor_reports;
	DWORD start = GetTickCount();
	switch_count_reaches(one.motor_reports, before + 20);
	const long times = one.motor_reports - before, most = (long)(GetTickCount() - start) / 50 + 1;
	printf("NOTE a held speed was sent %ld times in %lu ms\n", times, GetTickCount() - start);
	TEST_CHECK("XInputSetState", "held, it is sent again and again, 20 times a second at most", times >= 20 && times <= most);
	static const struct { WORD speed; long step; } steps[] = {
		{0x0100, 1}, {0x1000, STEP_AT_0x1000}, {0x2000, STEP_AT_0x2000},
		{0x8000, STEP_AT_0x8000}, {0xc000, 87}, {0x00ff, 0}
	};
	bool good = true;
	for (unsigned i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
	{
		rumble(pad, steps[i].speed, 0xffff, &feedback);
		good = switch_motors_reach(0, steps[i].step, 100) && good;
	}
	TEST_CHECK("XInputSetState", "a weaker one by the pad's own steps", good && one.wrong == 0);
	port_gamepad_away(ALL_FOUR_PORTS);
	TEST_CHECK("port_gamepad_away", "with another program in front the motors stand still", switch_motors_reach(0, 0, 0));
	port_gamepad_away(0);
	TEST_CHECK("port_gamepad_away", "the motors restart when the game regains focus", switch_motors_reach(0, 0, 100));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "stops both motors", switch_motors_reach(0, 0, 0) && one.wrong == 0);
	/* Wait for 700 milliseconds with no new motor reports. Stop waiting
	   after TEST_STANDS_STILL milliseconds even if reports keep coming. */
	long stops = -1;
	for (start = GetTickCount(); one.motor_reports != stops && GetTickCount() - start < TEST_STANDS_STILL; Sleep(700))
		stops = one.motor_reports;
	TEST_CHECK("XInputSetState", "a stop is sent a few times and no more", one.motor_reports == stops && one.asked == 5);
}

/* Checks wireless startup, lamps, buttons, sticks and motors. The player
   calibrates only the right stick. After the pad disconnects with its
   motors running, it must regain its port and lamps with the motors off. */
static void check_switch_wireless()
{
	static XINPUT_FEEDBACK feedback;
	fake_switch_pad &one = g_switch_pads[0], &two = g_switch_pads[1];
	two.wireless = 1;
	/* Each stick has a two-byte validity mark followed by nine calibration
	   bytes. Fill both records but mark only the right stick as valid. */
	put_measures(two.players + 2, two.players + 13, switch_player);
	two.players[11] = 0xb2;
	two.players[12] = 0xa1;
	switch_pad_in(1);
	TEST_CHECK("XGetDeviceChanges", "one without a cable goes into the second port, with no button pressed", changes_are(2, 0));
	TEST_CHECK("WriteFile", "it is not greeted, and asked for the rest", two.greeted + two.line + two.stays == 0 && two.asked == 4 &&
		two.motors_on && two.full && two.wrong == 0);
	TEST_CHECK("WriteFile", "and it lights two lamps, while the first one keeps its one", switch_lamps_reach(1, 3) && one.lamps == 1 &&
		one.lamp_orders == 1);
	HANDLE pad = open_port(1);
	if (!pad)
		return;
	int ends[4][3];
	for (int axis = 0; axis < 4; axis++)
		memcpy(ends[axis], axis < 2 ? switch_ends[axis] : switch_player[axis], sizeof(ends[axis]));
	TEST_CHECK("XInputGetState", "its keys", switch_buttons(pad, 1, false));
	TEST_CHECK("XInputGetState", "its left stick by the maker's measures and its right one by the player's", switch_sticks(pad, 1, ends));
	rumble(pad, 0x2000, 0x1000, &feedback);
	TEST_CHECK("XInputSetState", "its motors run, and the other pad's do not",
		switch_motors_reach(1, STEP_AT_0x2000, STEP_AT_0x1000) && two.wrong == 0 && one.left_step == 0 && one.right_step == 0);
	/* switched off while they run, and on again */
	XInputClose(pad);
	switch_pad_out(1);
	TEST_CHECK("CloseHandle", "one that goes is closed both ways", changes_are(0, 2) && two.closed == 1 && two.out_closed == 1);
	two.full = two.motors_on = two.asked = two.turn = two.motor_reports = two.lamps = 0;
	two.left_step = two.right_step = 0;
	switch_pad_in(1);
	const bool in = changes_are(2, 0);
	switch_count_reaches(two.asked, 4);
	Sleep(300); /* The motors must stay off. */
	TEST_CHECK("XGetDeviceChanges", "back it is asked anew and has its port, and its motors stand still", in && two.asked == 4 &&
		two.full && two.motors_on && two.wrong == 0 && two.motor_reports == 0);
	TEST_CHECK("WriteFile", "and its lamps are lit again", switch_lamps_reach(1, 3));
}

/* X and Y swapped for a pad plugged in while the variable is set */
static void check_switch_swapped(HANDLE pad)
{
	fake_switch_pad &one = g_switch_pads[0];
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	switch_pad_out(0);
	changes_are(0, 1);
	one.full = one.greeted = one.stays = one.turn = 0;
	switch_pad_in(0);
	changes_are(1, 0);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "", 1);
	switch_keys(0, 1);
	TEST_CHECK("XInputGetState", "HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y for one that is plugged in then", read_state(pad) &&
		buttons_are(0, 3, 0xff) && one.wrong == 0);
}

/* "switch" checks wired and wireless start-up, buttons, directions,
   stick positions across the calibrated range, lamps and motors. */
static int run_switch(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	HANDLE pad = check_switch_start(library);
	if (!pad)
		return 1;
	check_switch_motors(pad);
	check_switch_wireless();
	check_switch_swapped(pad);
	XInputClose(pad);
	return test_done();
}

/* Check that a silent wired pad keeps getting greetings without taking a port.
   Watch each clock step so a long gap cannot hide a short one. The first
   three greetings take about 700 ms. Allow four seconds for those and
   three more at one-second intervals. */
static void check_silent_pad_waits_for_a_port()
{
	fake_switch_pad &one = g_switch_pads[0];
	one.mute = 1;
	switch_pad_in(0);
	const DWORD start = GetTickCount();
	const __int64 host_start = test_clock_host_ns();
	long greetings = 0;
	DWORD last = start;
	bool spaced = true;
	XInitDevices(3, g_device_types);
	while (GetTickCount() - start < 4000)
	{
		Sleep(TEST_CLOCK_STEP_MS);
		const long count = one.writes;
		if (count == greetings)
			continue;
		const DWORD now = GetTickCount();
		const long host_ms = (long)((test_clock_host_ns() - host_start) / 1000000);
		printf("NOTE silent wired pad, greeting %ld after %lu ms on the test clock, %ld ms on the host\n",
			count, now - start, host_ms);
		if (count != greetings + 1 || (greetings >= 3 && now - last < 1000))
			spaced = false;
		last = now;
		greetings = count;
	}
	TEST_CHECK("XGetDeviceChanges", "a silent wired pad gets no port", nothing_changes(0));
	TEST_CHECK("WriteFile", "six greetings in four seconds, with at least a second before each of the last three",
		greetings == 6 && spaced && one.asked == 0 && one.wrong == 0);
}

/* Check that the wired pad gets a port as soon as it answers. */
static void check_answering_pad_gets_a_port()
{
	fake_switch_pad &one = g_switch_pads[0];
	one.mute = 0;
	TEST_CHECK("XGetDeviceChanges", "as soon as it answers it plays", changes_are(1, 0) && one.greeted == 2 && one.wrong == 0);
	switch_pad_out(0);
	changes_are(0, 1);
}

/* Check the total number of startup commands sent to a silent wireless
   pad. Four commands with three attempts each give 12 in all. The
   counter combines the attempts for all four commands. */
static void check_wireless_commands_get_three_attempts()
{
	fake_switch_pad &two = g_switch_pads[1];
	two.wireless = two.mute = 1;
	switch_pad_in(1);
	switch_count_reaches(two.asked, 12);
	const bool waits = nothing_changes(1500);
	TEST_CHECK("WriteFile", "one without a cable that answers no order is asked three times for each", waits && two.asked == 12 && two.wrong == 0);
}

/* Check that the first button press gives the wireless pad a port and return its handle. */
static HANDLE check_first_press_gets_a_port()
{
	switch_keys(1, 4);
	const bool in = changes_are(1, 0);
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputGetState", "its first press puts it into a port", in && pad && read_state(pad) && buttons_are(0, 0, 0xff));
	return pad;
}

/* Check each button and direction that a short report can carry. */
static void check_short_reports_give_buttons(HANDLE pad)
{
	TEST_CHECK("XInputGetState", "its keys, by the short reports", switch_buttons(pad, 1, true));
}

/* Check that the lamp command also stops after three attempts. */
static void check_lamp_commands_stop_after_three_attempts()
{
	fake_switch_pad &two = g_switch_pads[1];
	switch_count_reaches(two.lamp_orders, 3);
	Sleep(1200); /* Watch for a fourth lamp command. */
	TEST_CHECK("WriteFile", "its lamps are asked for three times too, and no more", two.lamp_orders == 3 && two.wrong == 0);
}

/* Check that the motors run even when the pad answers no commands. */
static void check_motors_run_without_replies(HANDLE pad)
{
	static XINPUT_FEEDBACK feedback;
	fake_switch_pad &two = g_switch_pads[1];
	rumble(pad, 0x8000, 0x4000, &feedback);
	TEST_CHECK("XInputSetState", "and its motors run all the same",
		switch_motors_reach(1, STEP_AT_0x8000, STEP_AT_0x4000) && two.wrong == 0);
	rumble(pad, 0, 0, &feedback);
	switch_motors_reach(1, 0, 0);
}

/* Check that the game reads up and right as positive from short reports.
   The stand-in shifts each 12-bit position into the high bits of a
   16-bit word and reverses Y because the report counts down as positive.
   The game reads these positions without stick calibration. */
static void check_short_reports_give_stick_positions(HANDLE pad, int number)
{
	bool good = true;
	for (int value = 0; value < 4096; value += 65)
	{
		int places[4];
		set_switch_positions(number, value, places);
		good = read_state(pad) && sticks_are(
			places[0] * 16 - 32768, places[1] * 16 - 32768,
			places[2] * 16 - 32768, places[3] * 16 - 32768) && good;
	}
	TEST_CHECK("XInputGetState", "and its sticks, up and right positive", good);
}

/* Test a wireless pad that sends short reports but answers no commands. */
static void check_wireless_without_replies()
{
	check_wireless_commands_get_three_attempts();
	HANDLE pad = check_first_press_gets_a_port();
	if (!pad)
		return;
	check_short_reports_give_buttons(pad);
	check_lamp_commands_stop_after_three_attempts();
	check_motors_run_without_replies(pad);
	check_short_reports_give_stick_positions(pad, 1);
	XInputClose(pad);
	switch_pad_out(1);
	changes_are(0, 1);
}

/* Check that a wired pad already reporting for another program skips the greeting. */
static void check_reporting_pad_skips_greeting()
{
	fake_switch_pad &one = g_switch_pads[0];
	one.full = 1;
	one.greeted = one.line = one.stays = one.asked = one.turn = 0;
	const long wrong = one.wrong;
	const long before = one.reads;
	switch_pad_in(0);
	const bool in = changes_are(1, 0);
	/* The first full report can give the pad a port before setup ends. */
	switch_count_reaches(one.asked, 5);
	switch_count_reaches(one.processed, before + 1);
	TEST_CHECK("WriteFile", "one that reports already is not greeted", in &&
		__atomic_load_n(&one.processed, __ATOMIC_ACQUIRE) > before &&
		one.greeted + one.line + one.stays == 0 && one.asked == 5 && one.wrong == wrong);
	switch_pad_out(0);
	changes_are(0, 1);
}

/* Check that a read-only pad uses the common stick measures and return its handle. */
static HANDLE check_read_only_pad_uses_common_measures()
{
	fake_switch_pad &one = g_switch_pads[0];
	one.out_kept = 1;
	one.asked = one.writes = 0;
	switch_pad_in(0);
	const bool in = changes_are(1, 0);
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputGetState", "one that nobody may write to plays by the measures of a common pad", in && pad &&
		switch_sticks(pad, 0, switch_common) && one.writes == 0);
	return pad;
}

/* Check that a rumble request sends nothing to a read-only pad. */
static void check_read_only_pad_gets_no_rumble(HANDLE pad)
{
	static XINPUT_FEEDBACK feedback;
	fake_switch_pad &one = g_switch_pads[0];
	if (pad)
		rumble(pad, 0x4000, 0x4000, &feedback);
	Sleep(100); /* No motor report to a read-only pad. */
	TEST_CHECK("XInputSetState", "without its motors", one.writes == 0);
}

/* Check that a read-only pad loses its port in silence and regains it when reports resume. */
static void check_read_only_pad_returns_with_reports()
{
	fake_switch_pad &one = g_switch_pads[0];
	one.quiet = 1;
	const bool gone = changes_are(0, 1);
	one.quiet = 0;
	TEST_CHECK("XGetDeviceChanges", "even without a writer, silence takes the pad out until its reports resume",
		gone && changes_are(1, 0) && one.writes == 0);
}

/* Check the common stick measures through the same handle after reconnecting with invalid calibration. */
static void check_unmeasured_pad_uses_common_measures(HANDLE pad)
{
	fake_switch_pad &one = g_switch_pads[0];
	switch_pad_out(0);
	changes_are(0, 1);
	one.out_kept = 0;
	one.turn = 0;
	switch_pad_in(0);
	for (int i = 0; i < 18; i++)
		one.makers[i] = 0xff;
	const bool in = changes_are(1, 0);
	TEST_CHECK("XInputGetState", "and so does one that was never measured", in && pad && switch_sticks(pad, 0, switch_common));
}

/* Count each reader until its input handle closes, even after unplugging. */
static int switch_readers()
{
	int readers = 0;
	for (int i = 0; i < FAKE_SWITCH_PADS; i++)
		readers += (int)(g_switch_pads[i].opened - g_switch_pads[i].closed);
	return readers;
}

/* Run the "switch-silent" checks for pads that ignore commands or lack usable stick measures. What the backend sends goes
   by how many milliseconds a pad has been silent. */
static int run_switch_silent(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	take_gamepad_clock(switch_readers);
	check_silent_pad_waits_for_a_port();
	check_answering_pad_gets_a_port();
	check_wireless_without_replies();
	check_reporting_pad_skips_greeting();

	HANDLE pad = check_read_only_pad_uses_common_measures();
	check_read_only_pad_gets_no_rumble(pad);
	check_read_only_pad_returns_with_reports();
	check_unmeasured_pad_uses_common_measures(pad);
	return test_done();
}

/* "switch-open" checks that the sender leaves a pad alone while Windows is
   still opening it. The pad goes first and comes back at the same path.
   Setting opening to 1 makes the stand-in hold the next opening for reading.
   It sets 2 once it waits there. 0 lets the opening go on, and it fails. */
static int run_switch_open(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	fake_switch_pad &one = g_switch_pads[0];
	one.wireless = 1;
	switch_pad_in(0);
	XInitDevices(3, g_device_types);
	const bool played = changes_are(1, 0);
	switch_pad_out(0);
	TEST_CHECK("CloseHandle", "the pad went and both handles closed", played && changes_are(0, 1) && one.out_closed == 1);
	one.opening = 1;
	switch_pad_in(0);
	const DWORD start = GetTickCount();
	while (one.opening == 1 && GetTickCount() - start < TEST_STANDS_STILL)
		Sleep(10);
	port_report_pads_send();
	TEST_CHECK("WriteFile", "no writer for a pad still opening", one.opening == 2 && one.out_opened == 1);
	one.opening = 0;
	nothing_changes(100);
	return test_done();
}

/* g_switch_crash is true when run_switch_end ends the program by a crash
   and not through exit. switch_heard sets g_switch_over when it runs the
   final checks, so that they run only once. */
static bool g_switch_crash;
static volatile long g_switch_over;

static void switch_end_checks()
{
	/* Shutdown sends a stop and five repeats. A regular stop may already be on its way. */
	enum { SWITCH_STOP_REPORTS = 1 + 5 };
	for (int i = 0; i < 2; i++)
		printf("NOTE pad %d: %ld reports, %ld wrong, %s, sent back to short reports %ld times\n", i, g_switch_pads[i].writes, g_switch_pads[i].wrong,
			g_switch_pads[i].full ? "full" : "short", g_switch_pads[i].shortened);
	const char *const call = g_switch_crash ? "port_windows_gamepads_motors_off" : "port_gamepad_stop_rumble";
	TEST_CHECK(call, g_switch_crash ? "the crash report stops a Switch pad's motors before the program ends" :
		"the program's end stops a Switch pad's motors", g_switch_pads[0].left_step == 0 && g_switch_pads[0].right_step == 0 &&
		g_switch_pads[1].left_step == 0 && g_switch_pads[1].right_step == 0 &&
		g_switch_pads[0].stop_reports >= SWITCH_STOP_REPORTS && g_switch_pads[1].stop_reports >= SWITCH_STOP_REPORTS);
	TEST_CHECK(call, "one without a cable is told to go back to its short reports, and nothing of what they were sent was wrong",
		g_switch_pads[1].shortened == 1 && !g_switch_pads[1].full && g_switch_pads[0].full && g_switch_pads[0].wrong == 0 && g_switch_pads[1].wrong == 0);
	test_done();
	_flushall();
}

static void __cdecl switch_heard(int pad)
{
	/* The final command returns the wireless pad to short reports.
	   By then both pads have received their motor stops. */
	if (pad == 1 && g_switch_pads[1].shortened && !g_switch_over)
	{
		g_switch_over = 1;
		switch_end_checks();
	}
}

static void __cdecl switch_exit_function(void)
{
	switch_end_checks();
}

/* "switch-end" and "switch-crash" check that the motors of a wired and a
   wireless pad stop as the program ends, through exit or by a crash.
   switch_end_checks looks at the result. It runs from an exit function, or
   at a crash from switch_heard, which the stand-in calls after each report
   it is sent. */
static int run_switch_end(const char *mode, void *library)
{
	static XINPUT_FEEDBACK first, second;
	void (__cdecl **heard)(int) = (void (__cdecl **)(int))GetProcAddress(library, "port_fake_switch_hook");
	if (!switch_pads_there(library) || !heard)
		return 1;
	g_switch_crash = test_same(mode, "switch-crash");
	/* Exit functions run in reverse order. The runtime registers its motor
	   stop later, in XInitDevices, so these checks run after that stop. */
	if (!g_switch_crash)
		atexit(switch_exit_function);
	g_switch_pads[1].wireless = 1;
	switch_pad_in(0);
	switch_pad_in(1);
	XInitDevices(3, g_device_types);
	changes_are(3, 0);
	HANDLE pads[2] = {open_port(0), open_port(1)};
	if (pads[0] && pads[1])
	{
		rumble(pads[0], 0x8000, 0x8000, &first);
		rumble(pads[1], 0x8000, 0x8000, &second);
	}
	TEST_CHECK("XInputSetState", "both pads' motors run", pads[0] && pads[1] &&
		switch_motors_reach(0, STEP_AT_0x8000, STEP_AT_0x8000) && switch_motors_reach(1, STEP_AT_0x8000, STEP_AT_0x8000));
	if (!g_switch_crash)
		return 0;
	*heard = switch_heard;
	_flushall();
	/* Write to an invalid address to trigger the crash handler. */
	*(volatile int *)16 = 1;
	return 1;
}
