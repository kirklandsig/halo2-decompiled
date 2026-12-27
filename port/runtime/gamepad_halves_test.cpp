/* port/runtime/gamepad_halves_test.cpp tests how the Linux backend pairs
   Joy-Con halves and reads them as one gamepad (gamepad_evdev_halves.c).
   Stand-ins (test_stand_in_pads.h) supply the events that the kernel's
   hid-nintendo driver would send.

   Start at main for the order of the checks. check_pair leaves its halves
   connected for check_leaving. check_copy tests how the backend recognizes
   a second copy of the pair that another program presents as one gamepad.
   check_search checks that the device search pairs the halves and ignores
   a motion sensor and a touch pad. */

#include "test.h"
#include "test_root.h"
#include "test_stand_in_pads.h"

#define WAITS (-2) /* port_evdev_attach: taken, with no port yet */

#define STICK(code) {code, -32767, 32767, 0, 250, 0}
#define LEFT_KEYS {BTN_TL, BTN_TL2, BTN_SELECT, BTN_THUMBL, BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT, BTN_Z, BTN_TR, BTN_TR2}
#define RIGHT_KEYS {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TR, BTN_TR2, BTN_START, BTN_THUMBR, BTN_MODE, BTN_TL, BTN_TL2}

static const kind g_left = { "the left half", 0x057e, 0x2006, 0x8001, LEFT_KEYS, false, {STICK(ABS_X), STICK(ABS_Y)},
	{{UP, 0, EV_KEY, BTN_DPAD_UP, 1}, {DOWN, 0, EV_KEY, BTN_DPAD_DOWN, 1}, {LEFT, 0, EV_KEY, BTN_DPAD_LEFT, 1},
		{RIGHT, 0, EV_KEY, BTN_DPAD_RIGHT, 1}, {WHITE, 0, EV_KEY, BTN_TL, 1}, {LEFT_TRIGGER, 0, EV_KEY, BTN_TL2, 1},
		{BACK, 0, EV_KEY, BTN_SELECT, 1}, {LEFT_THUMB, 0, EV_KEY, BTN_THUMBL, 1}, {LEFT_X, -1, EV_ABS, ABS_X, -32767},
		{LEFT_X, 1, EV_ABS, ABS_X, 32767}, {LEFT_Y, 1, EV_ABS, ABS_Y, -32767}, {LEFT_Y, -1, EV_ABS, ABS_Y, 32767},
		/* the picture button, and the two on the edge */
		{NOTHING, 0, EV_KEY, BTN_Z, 1}, {NOTHING, 0, EV_KEY, BTN_TR, 1}, {NOTHING, 0, EV_KEY, BTN_TR2, 1}} };
/* (X lies above, where the console's pad has Y) */
static const kind g_right = { "the right half", 0x057e, 0x2007, 0x8001, RIGHT_KEYS, false, {STICK(ABS_RX), STICK(ABS_RY)},
	{{A, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {Y, 0, EV_KEY, BTN_X, 1}, {X, 0, EV_KEY, BTN_Y, 1}, {BLACK, 0, EV_KEY, BTN_TR, 1},
		{RIGHT_TRIGGER, 0, EV_KEY, BTN_TR2, 1}, {START, 0, EV_KEY, BTN_START, 1}, {RIGHT_THUMB, 0, EV_KEY, BTN_THUMBR, 1},
		{RIGHT_X, -1, EV_ABS, ABS_RX, -32767}, {RIGHT_X, 1, EV_ABS, ABS_RX, 32767}, {RIGHT_Y, 1, EV_ABS, ABS_RY, -32767},
		{RIGHT_Y, -1, EV_ABS, ABS_RY, 32767}, {NOTHING, 0, EV_KEY, BTN_MODE, 1}, {NOTHING, 0, EV_KEY, BTN_TL, 1},
		{NOTHING, 0, EV_KEY, BTN_TL2, 1}} };
/* Both halves report the grip's product ID. Their controls tell them apart. */
static const kind g_grip_left = { "the left half in a grip", 0x057e, 0x200e, 0x8111, LEFT_KEYS, false,
	{STICK(ABS_X), STICK(ABS_Y)}, {} };
static const kind g_grip_right = { "the right half in a grip", 0x057e, 0x200e, 0x8111, RIGHT_KEYS, false,
	{STICK(ABS_RX), STICK(ABS_RY)}, {} };

/* Each pad below can play alone. */
#define WHOLE_KEYS {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_SELECT, BTN_START, BTN_THUMBL, BTN_THUMBR}
static const kind g_whole = { "a whole gamepad", 0x045e, 0x028e, 0x0114, WHOLE_KEYS, false,
	{STICK(ABS_X), STICK(ABS_Y), STICK(ABS_RX), STICK(ABS_RY)}, {} };
static const kind g_shown = { "a gamepad that a program shows", 0x28de, 0x11ff, 0x0001, WHOLE_KEYS, false,
	{STICK(ABS_X), STICK(ABS_Y), STICK(ABS_RX), STICK(ABS_RY)}, {} };
static const kind g_one_stick = { "Nintendo's pad with one stick", 0x057e, 0x2019, 0x8001, {BTN_A, BTN_B, BTN_TL, BTN_TR, BTN_START}, false,
	{STICK(ABS_X), STICK(ABS_Y), {ABS_HAT0X, -1, 1, 0, 0, 0}, {ABS_HAT0Y, -1, 1, 0, 0, 0}}, {} };
static const kind g_own_line = { "a half with a line of the player's", 0x057e, 0x2017, 0x8001, LEFT_KEYS, false, {STICK(ABS_X), STICK(ABS_Y)}, {} };
static const char g_line[] = "030000007e0500001720000001800000,A Half On Its Side,a:b0,b:b1,leftx:a1,lefty:a0,platform:Linux,";

/* a launcher's list, with a line for each half alone and one for a PlayStation pad */
static const char g_launchers[] =
	"030000007e0500000620000000000000,A Left Half,a:b0,b:b1,leftx:a1,lefty:a0,platform:Linux,\n"
	"030000007e0500000720000000000000,A Right Half,a:b0,b:b1,leftx:a1,lefty:a0,platform:Linux,\n"
	"030000004c050000e60c000000000000,A PlayStation Pad,a:b0,b:b1,leftx:a0,lefty:a1,platform:Linux,\n";

static const char *const g_call = "port_evdev_attach";
static stand_in *const g_pads = g_stand_ins;

/* Returns the mask of occupied ports after up to LONGEST / 2 polls, with
   at least one poll, stopping when it matches WANTED. Each poll waits two
   milliseconds. Each occupied port sets one bit, so ~0u makes it use all the polls. */
static DWORD ports(DWORD wanted, long longest = 3000)
{
	static DWORD there;
	for (long i = 0; i == 0 || (i < longest / 2 && there != wanted); i++)
	{
		DWORD in = 0, out = 0;
		Sleep(2);
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
		there = (there & ~out) | in;
	}
	return there;
}

/* Does the mask reach WANTED and still match 300 ms later? */
static bool ports_stay(DWORD wanted)
{
	return ports(wanted) == wanted && ports(~0u, 300) == wanted;
}

/* Unplugs PAD and waits for the remaining ports to match WANTED. */
static void unplug_and_wait_for_ports(stand_in *pad, DWORD wanted)
{
	pull_out(pad);
	ports(wanted);
}

/* Unplugs a waiting half and waits for the backend to close its end of
   the socket, since the half has no port to lose. */
static void waiting_one_out(stand_in *pad)
{
	char end[40], what[40];
	snprintf(end, sizeof(end), "/proc/self/fd/%d", pad->device);
	pull_out(pad);
	for (int i = 0; i < 1500 && readlink(end, what, sizeof(what)) >= 0; i++)
		Sleep(2);
}

static void check_pair(void)
{
	int left_count, right_count;
	TEST_CHECK(g_call, "the left half alone waits", plug_in(&g_pads[0], &g_left) == WAITS && ports_stay(0));
	report(&g_pads[0], EV_KEY, BTN_TL, 1);
	report(&g_pads[0], EV_KEY, BTN_TL, 0);
	TEST_CHECK(g_call, "and takes no port by a press", ports_stay(0));
	TEST_CHECK(g_call, "a whole gamepad beside it plays", plug_in(&g_pads[2], &g_whole) == 0 && ports_stay(1));
	unplug_and_wait_for_ports(&g_pads[2], 0);
	TEST_CHECK(g_call, "a gamepad that a program shows beside it plays at once", plug_in(&g_pads[2], &g_shown) == 0 && ports_stay(1));
	unplug_and_wait_for_ports(&g_pads[2], 0);
	TEST_CHECK(g_call, "with the right half they are one gamepad", plug_in(&g_pads[1], &g_right) == 0 && ports_stay(1));

	HANDLE game = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	const int left_wrong = wrong_acts(&g_pads[0], game, &left_count), right_wrong = wrong_acts(&g_pads[1], game, &right_count);
	TEST_CHECK(g_call, "each button and the stick of the left half is the game's at its place", !left_wrong && left_count == 15);
	TEST_CHECK(g_call, "and of the right half", !right_wrong && right_count == 15);

	event(&g_pads[0], EV_ABS, ABS_Y, -32767);
	report(&g_pads[0], EV_KEY, BTN_TL2, 1);
	event(&g_pads[1], EV_ABS, ABS_RX, 32767);
	report(&g_pads[1], EV_KEY, BTN_TR2, 1);
	bool both = false;
	for (long i = 0; i < 1500 && !both; i++)
	{
		Sleep(2);
		XInputGetState(game, &g_state);
		both = g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.sThumbRX == 32767 &&
			g_state.Gamepad.bAnalogButtons[LEFT_TRIGGER] == 255 &&
			g_state.Gamepad.bAnalogButtons[RIGHT_TRIGGER] == 255;
	}
	TEST_CHECK(g_call, "walking, turning and both triggers at once are there together", both);

	XINPUT_FEEDBACK feedback;
	test_fill(&feedback, 0, sizeof(feedback));
	feedback.Rumble.wLeftMotorSpeed = 0x4000;
	feedback.Rumble.wRightMotorSpeed = 0x2000;
	XInputSetState(game, &feedback);
	for (long i = 0; i < 1500 && !(g_pads[0].speeds[0] && g_pads[1].speeds[0]); i++)
		Sleep(2);
	TEST_CHECK(g_call, "both halves have the motors' speeds", g_pads[0].speeds[0] == 0x4000 && g_pads[0].speeds[1] == 0x2000 &&
		g_pads[1].speeds[0] == 0x4000 && g_pads[1].speeds[1] == 0x2000);
	TEST_CHECK(g_call, "a gamepad that a program shows beside the two waits", plug_in(&g_pads[2], &g_shown) == WAITS);
	pull_out(&g_pads[2]);
	XInputClose(game);
}

/* Checks how a pair loses and regains a port when one half leaves.
   The pair from check_pair starts in the first port. The remaining half
   must leave that port free and can pair with a replacement half. */
static void check_leaving(void)
{
	pull_out(&g_pads[1]);
	TEST_CHECK(g_call, "when one half goes the gamepad is gone", ports_stay(0));
	TEST_CHECK(g_call, "another gamepad takes the free port", plug_in(&g_pads[2], &g_whole) == 0);
	HANDLE game = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	report(&g_pads[0], EV_KEY, BTN_TL, 1);
	TEST_CHECK(g_call, "and has nothing of what is pressed on the other half", stays(game, 0));
	report(&g_pads[0], EV_KEY, BTN_TL, 0);
	XInputClose(game);
	TEST_CHECK(g_call, "and the half that comes back plays in the next with the one that waited", plug_in(&g_pads[1], &g_right) == 1);
	unplug_and_wait_for_ports(&g_pads[2], 2);
	unplug_and_wait_for_ports(&g_pads[0], 0);
	TEST_CHECK(g_call, "a gamepad of two halves has its last port again", plug_in(&g_pads[0], &g_left) == 1);

	TEST_CHECK(g_call, "a third half waits", plug_in(&g_pads[3], &g_grip_left) == WAITS);
	unplug_and_wait_for_ports(&g_pads[0], 0);
	TEST_CHECK(g_call, "and takes the place of one that goes", ports_stay(2));
	TEST_CHECK(g_call, "the next two halves are a gamepad of their own",
		plug_in(&g_pads[0], &g_left) == WAITS && plug_in(&g_pads[4], &g_grip_right) == 0 && ports_stay(3));
	for (int i = 0; i < 5; i++)
		if (i != 2)
			pull_out(&g_pads[i]);
	ports(0);
}

/* Checks that two players get their own pairs and ports back, and that
   holding both bumpers lets them form a new pair. Stand-ins 4 and 5
   represent the first player's halves and 6 and 7 the second player's.
   All four halves are new to the backend. Stand-in 4 now represents a
   left half instead of the right half in a grip from check_leaving. */
static void check_two_players(void)
{
	plug_in(&g_pads[4], &g_left);
	const int first = plug_in(&g_pads[5], &g_right);
	plug_in(&g_pads[6], &g_left);
	const int second = plug_in(&g_pads[7], &g_right);
	const DWORD one = first >= 0 && first < 4 ? 1u << first : 0;
	const DWORD both = second >= 0 && second < 4 ? one | (1u << second) : 0;
	TEST_CHECK(g_call, "two gamepads of two halves each play in two ports", one && both && first != second && ports_stay(both));
	unplug_and_wait_for_ports(&g_pads[7], one);
	unplug_and_wait_for_ports(&g_pads[4], 0);
	TEST_CHECK(g_call, "what is left of the two is no gamepad", ports_stay(0));
	waiting_one_out(&g_pads[5]);
	waiting_one_out(&g_pads[6]);
	plug_in(&g_pads[4], &g_left);
	TEST_CHECK(g_call, "after a break the right half of another waits", plug_in(&g_pads[7], &g_right) == WAITS && ports_stay(0));
	report(&g_pads[4], EV_KEY, BTN_TL, 1);
	report(&g_pads[4], EV_KEY, BTN_TL, 0);
	report(&g_pads[7], EV_KEY, BTN_TR, 1);
	TEST_CHECK(g_call, "also when one bumper is pressed after the other", ports_stay(0));
	report(&g_pads[7], EV_KEY, BTN_TR, 0);
	TEST_CHECK(g_call, "and each player has the gamepad and the port from before, in whatever order the halves come",
		plug_in(&g_pads[6], &g_left) == second && plug_in(&g_pads[5], &g_right) == first && ports_stay(both));
	HANDLE game = XInputOpen(XDEVICE_TYPE_GAMEPAD, first, XDEVICE_NO_SLOT, NULL);
	int count;
	TEST_CHECK(g_call, "the first player's left half is the first player's", !wrong_acts(&g_pads[4], game, &count) && count == 15);
	XInputClose(game);

	/* Leave the second player's left half (6) and the first player's right
	   half (5). The new pair takes the right half's old port. */
	unplug_and_wait_for_ports(&g_pads[4], both & ~one);
	unplug_and_wait_for_ports(&g_pads[7], 0);
	report(&g_pads[6], EV_KEY, BTN_TL, 1);
	report(&g_pads[5], EV_KEY, BTN_TR, 1);
	TEST_CHECK(g_call, "two halves of different gamepads go together when both bumpers are held", ports_stay(one));
	report(&g_pads[6], EV_KEY, BTN_TL, 0);
	report(&g_pads[5], EV_KEY, BTN_TR, 0);
	plug_in(&g_pads[4], &g_left);
	unplug_and_wait_for_ports(&g_pads[5], 0);
	TEST_CHECK(g_call, "from then on they are the ones that find each other", plug_in(&g_pads[5], &g_right) == first && ports_stay(one));
	report(&g_pads[6], EV_KEY, BTN_DPAD_UP, 1);
	game = XInputOpen(XDEVICE_TYPE_GAMEPAD, first, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK(g_call, "and not the one from before", wait_for_act(game, &g_left.acts[0]));
	XInputClose(game);
	for (int i = 4; i < 7; i++)
		pull_out(&g_pads[i]);
	ports(0);
}

static void check_pads_that_play_alone(void)
{
	TEST_CHECK(g_call, "a pad of the same maker with one stick and the buttons plays alone", plug_in(&g_pads[0], &g_one_stick) >= 0);
	TEST_CHECK(g_call, "and so does a half that the player has a line for", plug_in(&g_pads[1], &g_own_line) >= 0);
	pull_out(&g_pads[0]);
	pull_out(&g_pads[1]);
	ports(0);
}

/* Returns the only occupied port, or -1 for an empty or invalid mask. */
static int single_port_number(DWORD mask)
{
	for (int port = 0; port < 4; port++)
		if (mask == (1u << port))
			return port;
	return -1;
}

/* Checks that the two halves take over the port of a program's copy
   once the backend recognizes it. The copy plays first. Then the test
   alternates between Up on the left half and A on the right half.
   The copy sends A each time. The backend matches presses by their
   timing, so the buttons can differ. */
static void check_copy(void)
{
	plug_in(&g_pads[3], &g_whole);
	plug_in(&g_pads[2], &g_shown); /* (it waits beside a real one) */
	unplug_and_wait_for_ports(&g_pads[3], 0);
	report(&g_pads[2], EV_KEY, BTN_A, 1);
	report(&g_pads[2], EV_KEY, BTN_A, 0);
	DWORD there = 0;
	for (int i = 0; i < 300 && !there; i++) /* (it has a port once its press was looked at) */
		there = ports(~0u, 10);
	const int shown = single_port_number(there);
	plug_in(&g_pads[6], &g_left);
	const int two = plug_in(&g_pads[7], &g_right);
	const bool separate = shown >= 0 && two >= 0 && two < 4 && two != shown;
	const DWORD both = separate ? there | (1u << two) : 0;
	TEST_CHECK(g_call, "two halves beside a gamepad that a program shows and that has played have a port of their own",
		separate && ports(both) == both);
	/* (a press each 200 ms: two closer ones could both be the copy's) */
	for (int i = 0; i < 40 && ports(there, 200) != there; i++)
	{
		const int code = i % 2 ? BTN_DPAD_UP : BTN_A;
		for (int down = 1; down >= 0; down--)
		{
			report(&g_pads[i % 2 ? 6 : 7], EV_KEY, code, down);
			report(&g_pads[2], EV_KEY, BTN_A, down);
			ports(~0u, 10);
		}
	}
	HANDLE game = shown >= 0 ? XInputOpen(XDEVICE_TYPE_GAMEPAD, shown, XDEVICE_NO_SLOT, NULL) : NULL;
	report(&g_pads[6], EV_KEY, BTN_DPAD_UP, 1);
	TEST_CHECK(g_call, "once it is known as their copy they play in its port", shown >= 0 && ports(there) == there && wait_for_act(game, &g_left.acts[0]));
	if (game)
		XInputClose(game);
	pull_out(&g_pads[2]);
	pull_out(&g_pads[6]);
	pull_out(&g_pads[7]);
	ports(0);
}

static void check_full(void)
{
	const DWORD all_ports = (1u << 4) - 1;
	for (int i = 0; i < 4; i++)
		plug_in(&g_pads[i], &g_whole);
	TEST_CHECK(g_call, "two halves beside four gamepads wait",
		ports(all_ports) == all_ports && plug_in(&g_pads[4], &g_left) == WAITS && plug_in(&g_pads[5], &g_right) == WAITS);
	unplug_and_wait_for_ports(&g_pads[2], all_ports & ~(1u << 2));
	report(&g_pads[4], EV_KEY, BTN_TL, 1);
	report(&g_pads[4], EV_KEY, BTN_TL, 0);
	TEST_CHECK(g_call, "and take a port that is free again by a press", ports_stay(all_ports));
	for (int i = 0; i < 6; i++)
		if (i != 2)
			pull_out(&g_pads[i]);
	ports(0);
}

/* The search must pair the halves and ignore a motion sensor and a touch pad.
   Each has the numbers of its gamepad, which has a launcher's line, and axes, but
   no key of a gamepad's. */
static void check_search(const char *folder)
{
	static const kind motion = { "a half's sense of motion", 0x057e, 0x2006, 0x8001, {}, false,
		{STICK(ABS_X), STICK(ABS_Y), STICK(ABS_RX)}, {} };
	static const kind touch = { "a PlayStation pad's touch pad", 0x054c, 0x0ce6, 0x8111, {BTN_LEFT, BTN_TOOL_FINGER, BTN_TOUCH}, false,
		{{ABS_X, 0, 1919, 0, 0, 0}, {ABS_Y, 0, 1079, 0, 0, 0}}, {} };
	lay_down(&g_pads[4], &g_left, folder, 5);
	lay_down(&g_pads[6], &motion, folder, 6);
	lay_down(&g_pads[5], &g_right, folder, 7);
	lay_down(&g_pads[7], &touch, folder, 8);
	setenv("HALO2_PORT_GAMEPADS", "", 1);
	const DWORD previous_pair_port_mask = 1u << 2; /* the port freed in check_full */
	TEST_CHECK(g_call, "the search finds both halves and makes one gamepad of them",
		ports(previous_pair_port_mask) == previous_pair_port_mask);
	TEST_CHECK(g_call, "and one alone", ports(~0u, 1500) == previous_pair_port_mask); /* (after one more search) */
}

int main()
{
	char folder[300];
	test_own_root();
	snprintf(folder, sizeof(folder), "%s/input", getenv("HALO2_PORT_ROOT"));
	mkdir(folder, 0755);
	setenv("HALO2_PORT_INPUT_DIR", folder, 1);
	setenv("HALO2_PORT_GAMEPADS", "0", 1); /* none is searched for yet */
	setenv("HALO2_PORT_GAMEPAD_MAP", g_line, 1);
	setenv("SDL_GAMECONTROLLERCONFIG", g_launchers, 1);
	g_numbered = true;
	XInitDevices(0, NULL);
#ifdef HOST_IOCTL
	check_pair();
	check_leaving();
	check_two_players();
	check_pads_that_play_alone();
	check_copy();
	check_full();
	check_search(folder);
#endif
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
