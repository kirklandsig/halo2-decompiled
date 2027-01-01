/* port/runtime/gamepad_windows_test_halves.h tests how the Windows backend
   presents two Nintendo Joy-Con devices as one gamepad. It is part of
   gamepad_windows_test.cpp. The stand-in represents each half as a Switch
   pad with only one side. See gamepad_reports_halves.c.

   Start at run_halves for pairing, controls and replacement halves.
   run_halves_together tests two pairs that are there at the start.
   run_halves_mute tests a pair beside a third half that answers late.
   That half then gets a partner while an empty side of the grip stays silent.
   run_halves_grip tests the charging grip and retries when a half fails
   to answer. run_halves_beside tests a pair that also appears as an Xbox
   gamepad. */

/* Connects a stand-in Joy-Con half. DEVICE_TYPE is 1 for left and 2 for right.
   The grip test also uses 0 with mute set for an empty side and 13 for
   an unknown device. */
static void half_in(int half, int device_type)
{
	fake_switch_pad &one = g_switch_pads[half];
	one.device_type = device_type;
	one.wireless = half < FAKE_GRIP_SIDE;
	one.full = one.greeted = one.line = one.stays = one.asked = one.motors_on = one.turn = 0;
	one.motor_reports = one.left_step = one.right_step = one.lamps = one.lamp_orders = 0;
	switch_pad_in(half);
}

/* Presses each key of a whole pad on the half that has it. Returns true if
   the game reads each one as expected and reads none once they are let go. */
static bool halves_buttons(HANDLE pad, int left, int right)
{
	enum { LEFT_HALF_KEYS = 0xff2900, RIGHT_HALF_KEYS = 0x0016ff };
	bool good = true;
	for (int i = 0; i < SWITCH_KEYS; i++)
	{
		const unsigned key = switch_game_keys[i].key;
		switch_keys(left, key & LEFT_HALF_KEYS);
		switch_keys(right, key & RIGHT_HALF_KEYS);
		good = switch_key_matches(pad, i) && good;
	}
	switch_keys(left, 0);
	switch_keys(right, 0);
	return switch_keys_released(pad) && good;
}

/* Moves both sticks from end to end, each on its own half. Returns true if
   the game reads each sampled position as expected, then both at rest. */
static bool halves_sticks(HANDLE pad, int left, int right)
{
	bool good = true;
	for (int value = 0; value < 4096; value += 65)
	{
		int places[4], want[4];
		make_switch_positions(value, places);
		for (int i = 0; i < 4; i++)
		{
			g_switch_pads[i < 2 ? left : right].place[i] = (unsigned short)places[i];
			want[i] = switch_place(places[i], switch_ends[i]);
		}
		switch_keys(left, 0);
		switch_keys(right, 0);
		good = read_state(pad) && sticks_are(want[0], want[1], want[2], want[3]) && good;
	}
	for (int i = 0; i < 4; i++)
		g_switch_pads[i < 2 ? left : right].place[i] = (unsigned short)switch_ends[i][1];
	switch_keys(left, 0);
	switch_keys(right, 0);
	return good && read_state(pad) && sticks_are(0, 0, 0, 0);
}

/* Waits for the half to receive its startup orders. Returns true if it
   receives exactly ORDERS requests apart from lamp commands, enables its
   motors, enters full report mode and records no bad orders.
   Four requests read the maker's and player's stick measurements, enable
   the motors and request full reports. A grip adds a request to identify
   the half it holds. Retries count too. */
static bool half_was_asked(int half, long orders)
{
	const fake_switch_pad &one = g_switch_pads[half];
	switch_count_reaches(one.asked, orders);
	switch_count_reaches(one.motors_on, 1);
	switch_count_reaches(one.full, 1);
	return one.asked == orders && one.motors_on && one.full && one.wrong == 0;
}

/* Returns true if the half receives the expected startup orders and
   no port gains or loses a gamepad during the next MILLISECONDS. */
static bool half_waits(int half, long orders, DWORD milliseconds)
{
	return half_was_asked(half, orders) && nothing_changes(milliseconds);
}

/* Checks that one half alone, and two left halves, get no port, and that a
   left and a right half together get the first one. Returns the game's handle
   for it, or NULL if the port does not open. */
static HANDLE check_halves_start()
{
	half_in(FAKE_HALF_LEFT, 1);
	XInitDevices(3, g_device_types);
	const bool alone = half_waits(FAKE_HALF_LEFT, 4, 2500);
	TEST_CHECK("WriteFile", "a half without a cable is asked for its measures, its motors and full reports, once each",
		half_was_asked(FAKE_HALF_LEFT, 4) && g_switch_pads[FAKE_HALF_LEFT].greeted == 0);
	switch_keys(FAKE_HALF_LEFT, 0x010000);
	TEST_CHECK("XGetDeviceChanges", "alone it is in no port, pressed or not, and its lamps blink on", alone && nothing_changes(300) &&
		g_switch_pads[FAKE_HALF_LEFT].lamp_orders == 0);
	switch_keys(FAKE_HALF_LEFT, 0);
	half_in(FAKE_HALF_LEFT_2, 1);
	TEST_CHECK("XGetDeviceChanges", "two left halves are no gamepad", half_waits(FAKE_HALF_LEFT_2, 4, 2000));
	switch_pad_out(FAKE_HALF_LEFT_2);
	half_in(FAKE_HALF_RIGHT, 2);
	TEST_CHECK("XGetDeviceChanges", "with a right half it is one gamepad, in one port", changes_are(1, 0) && nothing_changes(1500));
	/* Each successive port lights one more lamp. The first three masks are 1, 3 and 7. */
	TEST_CHECK("WriteFile", "both light the lamp of that port",
		switch_lamps_reach(FAKE_HALF_LEFT, 1) && switch_lamps_reach(FAKE_HALF_RIGHT, 1));
	return open_port(0);
}

static void check_halves_play(HANDLE pad)
{
	TEST_CHECK("XInputGetState", "each key, on the half that has it; the small ones on the edges do nothing",
		halves_buttons(pad, FAKE_HALF_LEFT, FAKE_HALF_RIGHT));
	TEST_CHECK("XInputGetState", "each stick from end to end, by its half's own measures", halves_sticks(pad, FAKE_HALF_LEFT, FAKE_HALF_RIGHT));
	g_switch_pads[FAKE_HALF_LEFT].place[1] = (unsigned short)switch_ends[1][2];
	g_switch_pads[FAKE_HALF_RIGHT].place[2] = (unsigned short)switch_ends[2][0];
	switch_keys(FAKE_HALF_LEFT, 0x020000);
	switch_keys(FAKE_HALF_RIGHT, 0x000004);
	const bool both = read_state(pad) && buttons_are(1, 0, 0xff) && sticks_are(0, 32767, -32767, 0);
	switch_keys(FAKE_HALF_LEFT, 0);
	const bool one = read_state(pad) && buttons_are(0, 0, 0xff) && sticks_are(0, 32767, -32767, 0);
	TEST_CHECK("XInputGetState", "both halves at once, and one let go while the other is held", both && one);
	switch_pad_in(FAKE_HALF_LEFT); /* at rest */
	switch_pad_in(FAKE_HALF_RIGHT);
}

/* the right half goes while the motors run, comes back and goes again.
   A spare takes its place, and the first one plays with another left half */
static void check_halves_change(HANDLE pad)
{
	static XINPUT_FEEDBACK feedback;
	rumble(pad, 0x8000, 0x4000, &feedback);
	TEST_CHECK("XInputSetState", "the motors: both halves are sent both speeds, and each has the motor of its side",
		switch_motors_reach(FAKE_HALF_LEFT, STEP_AT_0x8000, STEP_AT_0x4000) &&
		switch_motors_reach(FAKE_HALF_RIGHT, STEP_AT_0x8000, STEP_AT_0x4000));
	switch_pad_out(FAKE_HALF_RIGHT);
	TEST_CHECK("XGetDeviceChanges", "one half goes: the game sees its gamepad go", changes_are(0, 1));
	TEST_CHECK("XInputSetState", "and the other one's motor stops", switch_motors_reach(FAKE_HALF_LEFT, 0, 0));
	half_in(FAKE_HALF_RIGHT, 2);
	TEST_CHECK("XGetDeviceChanges", "it comes back: the gamepad has its port again", changes_are(1, 0) && switch_lamps_reach(FAKE_HALF_RIGHT, 1));
	half_in(FAKE_HALF_RIGHT_2, 2);
	TEST_CHECK("XGetDeviceChanges", "a third half waits", half_waits(FAKE_HALF_RIGHT_2, 4, 2000));
	switch_pad_out(FAKE_HALF_RIGHT);
	TEST_CHECK("XGetDeviceChanges", "and plays at once when the like one goes", changes_are(1, 1) && switch_lamps_reach(FAKE_HALF_RIGHT_2, 1));
	half_in(FAKE_HALF_RIGHT, 2);
	half_in(FAKE_HALF_LEFT_2, 1);
	TEST_CHECK("XGetDeviceChanges", "a second pair is a second gamepad", changes_are(2, 0) && switch_lamps_reach(FAKE_HALF_LEFT_2, 3) &&
		switch_lamps_reach(FAKE_HALF_RIGHT, 3) && g_switch_pads[FAKE_HALF_LEFT].lamps == 1);
}

static void check_more_pairs()
{
	static XINPUT_FEEDBACK feedback;
	/* After the spare takes over, the first pair is LEFT with RIGHT_2
	   and the second is LEFT_2 with RIGHT. */
	HANDLE first = open_port(0),
		second = open_port(1);
	if (!first || !second)
	{
		TEST_CHECK("XInputOpen", "both gamepads open", false);
		return;
	}
	switch_keys(FAKE_HALF_RIGHT, 0x000008);
	switch_keys(FAKE_HALF_LEFT, 0x040000);
	TEST_CHECK("XInputGetState", "each pair plays for its own player",
		read_state(first) && buttons_are(8, -1, 0) &&
		read_state(second) && buttons_are(0, 1, 0xff));

	rumble(second, 0x2000, 0x1000, &feedback);
	TEST_CHECK("XInputSetState", "with its own motors",
		switch_motors_reach(FAKE_HALF_LEFT_2, STEP_AT_0x2000, STEP_AT_0x1000) &&
		switch_motors_reach(FAKE_HALF_RIGHT, STEP_AT_0x2000, STEP_AT_0x1000) &&
		switch_motors_reach(FAKE_HALF_LEFT, 0, 0) && switch_motors_reach(FAKE_HALF_RIGHT_2, 0, 0));
	port_gamepad_stop_rumble();
	bool right = true;
	for (int half = FAKE_HALF_LEFT; half < FAKE_GRIP_SIDE; half++)
		right = right && switch_motors_reach(half, 0, 0) && g_switch_pads[half].wrong == 0;
	TEST_CHECK("port_gamepad_stop_rumble", "stops them all, and nothing that a half was sent was wrong", right);
	XInputClose(first);
	XInputClose(second);
	half_in(FAKE_GRIP_SIDE, 2);
	half_in(FAKE_GRIP_SIDE_2, 1);
	TEST_CHECK("XGetDeviceChanges", "a pair in the charging grip is a third gamepad", changes_are(4, 0) && switch_lamps_reach(FAKE_GRIP_SIDE, 7));
}

/* halves that fall silent, with no word from the system that they are gone: one
   out of reach, and one taken out of the grip, with another put in for it */
static void check_silent_halves()
{
	static XINPUT_FEEDBACK feedback;
	fake_switch_pad &far = g_switch_pads[FAKE_HALF_RIGHT_2], &grip = g_switch_pads[FAKE_GRIP_SIDE];
	HANDLE pad = open_port(0);
	if (pad)
		rumble(pad, 0x8000, 0x8000, &feedback);
	switch_keys(FAKE_HALF_RIGHT_2, 0x000004);
	switch_motors_reach(FAKE_HALF_RIGHT_2, STEP_AT_0x8000, STEP_AT_0x8000);
	far.quiet = 1;
	TEST_CHECK("XGetDeviceChanges", "a half out of reach: the game sees its gamepad go", changes_are(0, 1));
	const long writes = far.writes;
	TEST_CHECK("WriteFile", "it is sent nothing meanwhile, and the others play on", nothing_changes(1000) && far.writes == writes);
	switch_pad_in(FAKE_HALF_RIGHT_2); /* at rest */
	if (pad)
		XInputClose(pad);
	far.quiet = 0;
	TEST_CHECK("XGetDeviceChanges", "back in reach it plays in its port, without being asked anew, and its motor is stopped", changes_are(1, 0) &&
		far.asked == 4 && switch_motors_reach(FAKE_HALF_RIGHT_2, 0, 0));
	pad = open_port(0);
	TEST_CHECK("XInputGetState", "with each key and nothing held", pad && halves_buttons(pad, FAKE_HALF_LEFT, FAKE_HALF_RIGHT_2));
	if (pad)
		XInputClose(pad);
	/* A power cycle on the same handle brings back only short reports. */
	far.quiet = 1;
	const bool asleep = changes_are(0, 1);
	far.full = far.motors_on = far.lamps = 0;
	far.keys[0] = 4;
	far.quiet = 0;
	TEST_CHECK("XGetDeviceChanges", "a half back in its short form gets full reports, motors and lamps again",
		asleep && changes_are(1, 0) && switch_lamps_reach(FAKE_HALF_RIGHT_2, 1) && far.full && far.motors_on && far.wrong == 0);

	/* Leave the grip connected. Replace its right half with one whose
	   stick has a different center. */
	grip.mute = 1;
	grip.full = 0;
	const bool gone = changes_are(0, 4);
	grip.greeted = grip.stays = grip.asked = 0;
	put_measures(grip.makers, grip.makers + 9, switch_player);
	grip.place[2] = switch_player[2][1];
	grip.place[3] = switch_player[3][1];
	grip.mute = 0;
	TEST_CHECK("XGetDeviceChanges", "a half taken out of the grip goes too, and the next one there is greeted and plays", gone && changes_are(4, 0) &&
		half_was_asked(FAKE_GRIP_SIDE, 5) && grip.greeted == 2);
	pad = open_port(2);
	TEST_CHECK("XInputGetState", "the new half has its own stick center", pad && read_state(pad) && sticks_are(0, 0, 0, 0));
	if (pad)
		XInputClose(pad);
}

/* Checks that returning wireless halves wait for their partners and
   regain their old ports. Holding L and R together makes a new pair
   from halves that played with different partners. */
static void check_returning_pairs()
{
	for (int i = FAKE_HALF_LEFT; i < FAKE_GRIP_SIDE; i++)
		switch_pad_out(i);
	const bool gone = changes_are(0, 3);
	half_in(FAKE_HALF_RIGHT, 2);
	half_in(FAKE_HALF_LEFT, 1);
	TEST_CHECK("XGetDeviceChanges", "halves from different pairs wait", gone && half_was_asked(FAKE_HALF_RIGHT, 4) &&
		half_waits(FAKE_HALF_LEFT, 4, 1500));
	half_in(FAKE_HALF_LEFT_2, 1);
	TEST_CHECK("XGetDeviceChanges", "the second pair plays in its own port", changes_are(2, 0) && switch_lamps_reach(FAKE_HALF_RIGHT, 3));
	half_in(FAKE_HALF_RIGHT_2, 2);
	TEST_CHECK("XGetDeviceChanges", "and the first in its own", changes_are(1, 0) && switch_lamps_reach(FAKE_HALF_RIGHT_2, 1));
	switch_pad_out(FAKE_HALF_RIGHT);
	switch_pad_out(FAKE_HALF_LEFT);
	const bool apart = changes_are(0, 3);
	switch_keys(FAKE_HALF_LEFT_2, 0x400000);
	const bool waits = nothing_changes(200);
	switch_keys(FAKE_HALF_RIGHT_2, 0x40);
	TEST_CHECK("XGetDeviceChanges", "L and R together join two that played with others", apart && waits && changes_are(2, 0));
}

/* "halves" tests two wireless pairs and a pair in the charging grip.
   Check their controls, replacement halves, lost reports and pairing
   when the halves return in a different order. */
static int run_halves(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	HANDLE pad = check_halves_start();
	if (!pad)
		return 1;
	check_halves_play(pad);
	check_halves_change(pad);
	XInputClose(pad);
	check_more_pairs();
	check_silent_halves();
	check_returning_pairs();
	return test_done();
}

/* Returns true if the game's gamepad PAD has the keys of both halves. Tries
   one key on each: the direction pad's right key on the left half, and B on
   the right half, which is the game's A. */
static bool halves_are_of(HANDLE pad, int left, int right)
{
	bool are = pad != NULL;
	switch_keys(left, 0x040000);
	are = are && read_state(pad) && buttons_are(8, -1, 0);
	switch_keys(left, 0);
	switch_keys(right, 0x000004);
	are = are && read_state(pad) && buttons_are(0, 0, 0xff);
	switch_keys(right, 0);
	return are;
}

/* "halves-together" checks two players' halves that are all there at the
   start. The right half of the first pair and the left half of the second
   answer later. The halves still pair up in the order of the system's list. */
static int run_halves_together(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	fake_switch_pad &slow = g_switch_pads[FAKE_HALF_RIGHT], &slow_too = g_switch_pads[FAKE_HALF_LEFT_2];
	slow.mute = slow_too.mute = 1;
	for (int half = FAKE_HALF_LEFT; half < FAKE_GRIP_SIDE; half++)
		half_in(half, half == FAKE_HALF_LEFT || half == FAKE_HALF_LEFT_2 ? 1 : 2);
	XInitDevices(3, g_device_types);
	const bool two_ready = half_was_asked(FAKE_HALF_LEFT, 4) && half_was_asked(FAKE_HALF_RIGHT_2, 4);
	TEST_CHECK("XGetDeviceChanges", "of four halves the first two that are ready wait for the others", two_ready && nothing_changes(500));
	slow.mute = 0;
	switch_count_reaches(slow.full, 1);
	slow_too.mute = 0;
	TEST_CHECK("XGetDeviceChanges", "then they are two gamepads", changes_are(3, 0));
	HANDLE first = open_port(0), second = open_port(1);
	/* Check which halves pair up in the order of the system's list.
	   Either pair may get the first port if a busy PC delays a reply
	   past the time the backend waits for the other devices. */
	const bool one_way = halves_are_of(first, FAKE_HALF_LEFT, FAKE_HALF_RIGHT) && halves_are_of(second, FAKE_HALF_LEFT_2, FAKE_HALF_RIGHT_2);
	TEST_CHECK("XInputGetState", "the halves go together in the order of the system's list", one_way ||
		(halves_are_of(first, FAKE_HALF_LEFT_2, FAKE_HALF_RIGHT_2) && halves_are_of(second, FAKE_HALF_LEFT, FAKE_HALF_RIGHT)));
	if (first)
		XInputClose(first);
	if (second)
		XInputClose(second);
	return test_done();
}

/* Checks that two new halves pair with each other while the original
   left half waits for its right half to return. An empty side of the
   grip never answers. Pause reports from both new halves as the wait
   for the grip ends. This gives the original left half the first chance
   to look for a partner. */
static void check_new_pair_beside_half()
{
	fake_switch_pad &left = g_switch_pads[FAKE_HALF_LEFT_2], &right = g_switch_pads[FAKE_HALF_RIGHT_2];
	fake_switch_pad &silent = g_switch_pads[FAKE_GRIP_SIDE];
	switch_pad_out(FAKE_HALF_RIGHT);
	bool gone = changes_are(0, 1);
	left.mute = 0;
	switch_count_reaches(left.full, 1);
	gone = nothing_changes(300) && gone;
	silent.mute = 1;
	silent.writes = 0;
	half_in(FAKE_GRIP_SIDE, 0);
	half_in(FAKE_HALF_RIGHT_2, 2);
	switch_count_reaches(silent.writes, 1);
	const bool waits = nothing_changes(4500); /* (it is waited for five seconds long) */
	left.quiet = right.quiet = 1;
	Sleep(900);
	left.quiet = right.quiet = 0;
	const bool came = changes_are(1, 0);
	HANDLE pad = open_port(0);
	TEST_CHECK("XGetDeviceChanges", "a new pair plays together beside a half that waits for its own", gone && waits && came &&
		halves_are_of(pad, FAKE_HALF_LEFT_2, FAKE_HALF_RIGHT_2));
	if (pad)
		XInputClose(pad);
	half_in(FAKE_HALF_RIGHT, 2);
	TEST_CHECK("XGetDeviceChanges", "and that one plays again once its own is back", changes_are(2, 0));
}

/* "halves-mute" checks that a pair can play while a third half stays
   silent. That half then answers and gets a new partner while an empty
   side of the grip stays silent. */
static int run_halves_mute(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	take_gamepad_clock(switch_readers);
	g_switch_pads[FAKE_HALF_LEFT_2].mute = 1;
	half_in(FAKE_HALF_LEFT, 1);
	half_in(FAKE_HALF_RIGHT, 2);
	half_in(FAKE_HALF_LEFT_2, 1);
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "a pair plays beside a half that never answers", changes_are(1, 0));
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputGetState", "with its own keys", halves_are_of(pad, FAKE_HALF_LEFT, FAKE_HALF_RIGHT));
	if (pad)
		XInputClose(pad);
	check_new_pair_beside_half();
	return test_done();
}

/* "halves-grip": the charging grip on a cable, whose two sides have the same
   model: one empty side, then both filled, then with something else in it; and
   a half that does not do as it is told at first */
static int run_halves_grip(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	fake_switch_pad &empty = g_switch_pads[FAKE_GRIP_SIDE], &late = g_switch_pads[FAKE_HALF_RIGHT];
	empty.mute = 1;
	half_in(FAKE_GRIP_SIDE, 0);
	half_in(FAKE_GRIP_SIDE_2, 1);
	XInitDevices(3, g_device_types);
	switch_count_reaches(empty.writes, 4);
	/* (longer than it waits for the silent side, so the log says that it is alone) */
	const bool waits = half_waits(FAKE_GRIP_SIDE_2, 5, 5500);
	TEST_CHECK("WriteFile", "a half in the grip is greeted and asked which one it is", waits && half_was_asked(FAKE_GRIP_SIDE_2, 5) &&
		g_switch_pads[FAKE_GRIP_SIDE_2].greeted == 2 && g_switch_pads[FAKE_GRIP_SIDE_2].stays == 1);
	TEST_CHECK("WriteFile", "the empty side is greeted on", empty.writes >= 4 && empty.asked == 0 && empty.wrong == 0);
	empty.reject = FAKE_DEVICE_INFO;
	empty.device_type = 2;
	empty.mute = 0;
	TEST_CHECK("XGetDeviceChanges", "a refused question about the half is asked again and the two play",
		changes_are(1, 0) && half_was_asked(FAKE_GRIP_SIDE, 6));
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputGetState", "with every key and both sticks", pad && halves_buttons(pad, FAKE_GRIP_SIDE_2, FAKE_GRIP_SIDE) &&
		halves_sticks(pad, FAKE_GRIP_SIDE_2, FAKE_GRIP_SIDE));
	if (pad)
		XInputClose(pad);
	switch_pad_out(FAKE_GRIP_SIDE);
	const bool gone = changes_are(0, 1);
	half_in(FAKE_GRIP_SIDE, 13);
	TEST_CHECK("XGetDeviceChanges", "something in it that is no half plays with nobody", gone && half_waits(FAKE_GRIP_SIDE, 5, 2000));

	/* A half goes out of the grip before it has told which one it is, and another one is put in later. The side stays silent
	   for 3 seconds. By then the three tries of the order that it missed are over, and the start-up greets the side anew
	   (port_switch_is_lost, gamepad_nintendo.c) */
	const long closed = empty.closed;
	switch_pad_out(FAKE_GRIP_SIDE);
	switch_count_reaches(empty.closed, closed + 1);
	empty.leaves = 1;
	half_in(FAKE_GRIP_SIDE, 2);
	switch_count_reaches(empty.stays, 1);
	const bool out = nothing_changes(3000);
	empty.greeted = empty.line = empty.stays = empty.leaves = 0;
	empty.mute = empty.quiet = 0;
	TEST_CHECK("XGetDeviceChanges", "a half taken out in the middle of its start, and one put in later, which is greeted and plays",
		out && changes_are(1, 0) && empty.greeted >= 2);
	switch_pad_out(FAKE_GRIP_SIDE);
	changes_are(0, 1);

	late.mute = 1;
	const DWORD start = GetTickCount();
	half_in(FAKE_HALF_RIGHT, 2);
	/* three times for each of the four orders, and from then on once a second for the full reports */
	switch_count_reaches(late.asked, 14);
	const bool none = nothing_changes(1000);
	switch_keys(FAKE_HALF_RIGHT, 0x000004);
	switch_keys(FAKE_HALF_RIGHT, 0);
	TEST_CHECK("XGetDeviceChanges", "a half's short reports, made for one held on its side, bring it into no port", none && nothing_changes(300));
	const long asked = late.asked, waited = (long)(GetTickCount() - start);
	TEST_CHECK("WriteFile", "it is asked on for the full ones", asked > 12 && asked <= 12 + waited / 1000 && late.wrong == 0);
	late.full = 1;
	TEST_CHECK("XGetDeviceChanges", "and plays once it sends them, answered or not", changes_are(1, 0));
	return test_done();
}

/* Sets the left stick's X position and taps B on the right half
   (the game's A). Library pad COPY repeats the stick position and
   button changes a little later. A negative COPY means no second pad. */
static void press_halves(int copy, int place)
{
	g_switch_pads[FAKE_HALF_LEFT].place[0] = (unsigned short)place;
	switch_keys(FAKE_HALF_LEFT, 0);
	switch_keys(FAKE_HALF_RIGHT, 0x000004);
	if (copy >= 0)
	{
		Sleep(20);
		g_fake[copy].left_x = (short)switch_place(place, switch_ends[0]);
		set_buttons(copy, FAKE_A);
	}
	Sleep(60);
	switch_keys(FAKE_HALF_RIGHT, 0);
	if (copy >= 0)
	{
		Sleep(20);
		set_buttons(copy, 0);
	}
	Sleep(400);
}

/* "halves-beside" tests an Xbox copy of a Joy-Con pair. When both
   appear at start-up, the pair needs a press of its own to get a port.
   A copy that arrives later takes the pair's port after matching presses.
   Two presses match if they are close enough in time and the stick
   positions are close enough. */
static int run_halves_beside(const char *, void *library)
{
	if (!switch_pads_there(library))
		return 1;
	take_gamepad_clock(switch_readers);
	DWORD seen_in, seen_out;
	g_fake[0].plugged_in = 1;
	half_in(FAKE_HALF_LEFT, 1);
	half_in(FAKE_HALF_RIGHT, 2);
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "with both there from the start only the library's gamepad is in a port", just_these_come(1, 3000));
	for (int i = 0; i < 6; i++)
		press_halves(0, i & 1 ? switch_ends[0][1] : 3200);
	TEST_CHECK("XGetDeviceChanges", "two halves whose presses it shares never get a port", nothing_changes(300));
	press_halves(-1, switch_ends[0][1]);
	TEST_CHECK("XGetDeviceChanges", "a press of their own puts them into the next one", changes_are(2, 0));
	g_fake[0].plugged_in = 0;
	bool changed = changes_are(0, 1);
	g_fake[2].plugged_in = 1;
	changed = changes_are(1, 0) && changed;
	seen_in = seen_out = 0;
	int presses = 0;
	for (; presses < 40 && !seen_in; presses++)
	{
		press_halves(2, presses & 1 ? 1000 : switch_ends[0][1]);
		wait_for_changes(0, 0, 20, &seen_in, &seen_out);
	}
	TEST_CHECK("XGetDeviceChanges", "a copy of the two that comes later has their port after twelve shared presses, and its first one is empty",
		changed && presses == 12 && seen_in == 2 && seen_out == 3);
	return test_done();
}
