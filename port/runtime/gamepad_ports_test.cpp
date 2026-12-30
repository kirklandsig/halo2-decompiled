/* port/runtime/gamepad_ports_test.cpp: which of the game's four ports a
   gamepad gets on Linux, at first and when it comes back (gamepad_evdev.c),
   and how the search goes through the devices in its folder
   (gamepad_evdev_search.c).

   Two pads of one model differ only in their own number and in the socket
   they are plugged into. If the backend mixed them up, two players would
   trade places when their pads come back. The pads are stand-ins
   (test_stand_in_pads.h).

   Start at main for the order of the checks. The search stays off for the
   first of them. check_flood leaves a stream in the first port that never
   runs dry, so all that follows also shows that such a stream does not hold
   the others up. */

#include "test.h"
#include "test_root.h"
#include "test_stand_in_pads.h"

extern "C" unsigned int __cdecl alarm(unsigned int seconds);

/* a pad with A and one stick, and the model number that the two of a pair share */
#define PAD(name, model) name, 0x7000, model, 0, {BTN_A}, false, {{ABS_X, -32768, 32767, 0, 0, 0}, {ABS_Y, -32768, 32767, 0, 0, 0}}, \
	{{A, 0, EV_KEY, BTN_A, 1}}

static const kind g_radio_one = { PAD("a wireless pad", 1), "00:00:5e:00:53:01", "the same radio" };
static const kind g_radio_two = { PAD("another of the same kind", 1), "00:00:5e:00:53:02", "the same radio" };
static const kind g_radio_new = { PAD("a third one", 1), "00:00:5e:00:53:03", "the same radio" };
/* no number of their own (some drivers give an empty one) */
static const kind g_wired_left = { PAD("a wired pad", 2), NULL, "usb-1/input0" };
static const kind g_wired_right = { PAD("another in the next socket", 2), "", "usb-2/input0" };
/* the maker gave each the same number */
static const kind g_same_left = { PAD("a pad with a number that others have too", 3), "0000000001", "usb-1/input0" };
static const kind g_same_right = { PAD("one of these others", 3), "0000000001", "usb-2/input0" };
static const kind g_numbered_here = { PAD("a wired pad with a number", 4), "00:00:5e:00:53:04", "usb-1/input0" };
static const kind g_numbered_there = { PAD("the same pad in another socket", 4), "00:00:5e:00:53:04", "usb-3/input0" };
static const kind g_beside = { PAD("a pad beside a stream that never runs dry", 5) };

static const kind g_keyboard = { "a keyboard", 0x7000, 6, 0, {KEY_ENTER, KEY_A}, false, {}, {} };
static const kind g_tilted = { "a pad whose right stick is pushed", 0x7000, 7, 0, {BTN_A}, false, {{ABS_RX, -32768, 32767, 0, 0, 0}}, {} };

static const char *const g_call = "port_evdev_attach";
static stand_in *const g_pads = g_stand_ins;

static void both_out(void)
{
	pull_out(&g_pads[0]);
	unplug_and_wait_for_ports(&g_pads[1], 0);
}

/* Checks that two pads that go together and come back in the other order have
   the first two ports as before. Both are still plugged in at the end.
   ports_stay takes a mask with one bit for each port, so 3 is the first two. */
static void check_reverse_order(const kind *one, const kind *two, const char *what)
{
	const bool came = plug_in(&g_pads[0], one) == 0 && plug_in(&g_pads[1], two) == 1 && ports_stay(3);
	both_out();
	const bool two_back = plug_in(&g_pads[1], two) == 1, one_back = plug_in(&g_pads[0], one) == 0;
	TEST_CHECK(g_call, what, came && two_back && one_back && ports_stay(3));
}

static void check_wireless_pads(void)
{
	check_reverse_order(&g_radio_one, &g_radio_two, "two pads of one kind that go together and come back in the other order keep their ports");
	both_out();
	TEST_CHECK(g_call, "the second player's pad comes back to the second player's port while the first's is away",
		plug_in(&g_pads[1], &g_radio_two) == 1 && ports_stay(2));
	const int new_port = plug_in(&g_pads[2], &g_radio_new);
	TEST_CHECK(g_call, "a pad not seen before takes the lowest free port, and one whose port is taken the next",
		new_port == 0 && plug_in(&g_pads[0], &g_radio_one) == 2 && ports_stay(7));
	pull_out(&g_pads[2]);
	both_out();
}

static void check_wired_pads(void)
{
	check_reverse_order(&g_wired_left, &g_wired_right,
		"two wired pads with no number of their own keep their ports by where they are plugged in");
	both_out();
	check_reverse_order(&g_same_left, &g_same_right,
		"two pads with one and the same number keep their ports by where they are plugged in");
	both_out();
	const bool came = plug_in(&g_pads[0], &g_same_left) == 0 && plug_in(&g_pads[1], &g_numbered_here) == 1;
	both_out();
	TEST_CHECK(g_call, "a pad with a number of its own keeps its port in another socket too",
		came && plug_in(&g_pads[1], &g_numbered_there) == 1 && ports_stay(2));
	unplug_and_wait_for_ports(&g_pads[1], 0);
}

/* Checks that a pad is refused while all four ports are taken, and that plug_in
   then closes both ends of its socket. The refusal comes after the socket has
   opened. The backend asks the pad for its identity before it tries to claim a
   port. */
static void check_full_ports(void)
{
	char path[40], target[64];
	stand_in *pad = &g_pads[0];
	for (int i = 0; i < 4; i++)
		port_gamepad_connect(i);
	const int result = plug_in(pad, &g_beside);
	snprintf(path, sizeof(path), "/proc/self/fd/%d", pad->device);
	TEST_CHECK(g_call, "with every port taken the stand-in closes the refused stream",
		result == -1 && pad->asked && readlink(path, target, sizeof(target)) < 0 && pad->other == -1 && !pad->model);
	pull_out(pad);
	for (int i = 0; i < 4; i++)
		port_gamepad_disconnect(i);
}

/* Checks that another pad can connect and send a button press and that
   port_gamepad_stop_rumble returns while the first stream stays readable.
   /dev/zero supplies an endless stream of empty reports. */
static void check_flood(void)
{
	const int flood = port_evdev_attach(open("/dev/zero", 0));
	TEST_CHECK(g_call, "beside a stream that never runs dry another pad plugs in",
		flood == 0 && plug_in(&g_pads[0], &g_beside) == 1 && ports_stay(3));
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	report(&g_pads[0], EV_KEY, BTN_A, 1);
	TEST_CHECK(g_call, "and is read: its button reaches the game", wait_for_act(pad, &g_beside.acts[0]));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with such a stream plugged in (it needs the backend's lock)", true);
	XInputClose(pad);
	unplug_and_wait_for_ports(&g_pads[0], 1);
}

enum { DEVICES = 70, FIRST_NUMBER = 100, SEARCH_POLLS = 10000 };

/* Waits until the search has asked the first COUNT devices who they are,
   with up to SEARCH_POLLS one-millisecond sleeps. The search runs once a second and
   when the folder watch reports a change. Returns how many it has asked just
   once, and in *IN_ORDER how many of them had their turn by their number. */
static int asked_once(int count, int *in_order)
{
	int once = 0;
	for (long i = 0; i < SEARCH_POLLS && number_now(&g_turns) < count; i++)
		Sleep(1);
	*in_order = 0;
	for (int i = 0; i < count; i++)
	{
		once += g_pads[i].asked == 1;
		*in_order += g_pads[i].turn == i + 1;
	}
	return once;
}

/* Checks that the search opens each of many devices that are no gamepads only
   once, in the order of their numbers, and looks again at one that went and came
   back. Each look at a device opens it, so the search has to leave alone those
   that it knows. */
static void check_other_devices(const char *folder)
{
	int in_order;
	g_turns = 0;
	for (int i = 0; i < DEVICES; i++)
		lay_down(&g_pads[i], &g_keyboard, folder, FIRST_NUMBER + i);
	asked_once(DEVICES, &in_order);
	Sleep(2400); /* Watch for unwanted reopens on the next two periodic searches. */
	const int once = asked_once(DEVICES, &in_order);
	printf("NOTE  %d of %d devices looked at once, %d in the order of their numbers\n", once, DEVICES, in_order);
	TEST_CHECK(g_call, "the search opens each of 70 devices that are no gamepads once, not every second", once == DEVICES);
	TEST_CHECK(g_call, "and takes them by their numbers", in_order == DEVICES);
	for (int i = 0; i < DEVICES; i++)
		unlink_from_folder(folder, FIRST_NUMBER + i);
	/* A search already in progress could have seen the old links.
	   Wait for a second search, identified by a fresh device each time. */
	for (int i = 0; i < 2; i++)
	{
		stand_in *marker = &g_pads[DEVICES + 2 + i];
		lay_down(marker, &g_keyboard, folder, FIRST_NUMBER + DEVICES + i);
		for (int poll = 0; poll < SEARCH_POLLS && !number_now(&marker->asked); poll++)
			Sleep(1);
		TEST_CHECK(g_call, "the search reaches the new device", number_now(&marker->asked) == 1);
		unlink_from_folder(folder, FIRST_NUMBER + DEVICES + i);
	}
	link_in_folder(&g_pads[0], folder, FIRST_NUMBER);
	for (long i = 0; i < SEARCH_POLLS && number_now(&g_pads[0].asked) < 2; i++)
		Sleep(1);
	TEST_CHECK(g_call, "a device that went and came again is looked at again (its number may be another's now)", g_pads[0].asked == 2);
	unlink_from_folder(folder, FIRST_NUMBER);
}

/* Is the right stick of the pad in this port at PLACE? */
static bool tilted_to(int port, long place)
{
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
	bool at_target = false;
	for (long i = 0; i < DEFAULT_MAX_READS && !at_target; i++)
	{
		at_target = SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.Gamepad.sThumbRX == place;
		if (!at_target)
			Sleep(PAD_POLL_MS);
	}
	XInputClose(pad);
	return at_target;
}

/* Checks that two pads found by one search get their ports by number, event9
   before event10. An alphabetical search would give event10 the lower port.
   The stream of check_flood still has the first port. Leave the search off
   until both links exist. Keep the first DEVICES stand-ins free for
   check_other_devices. The two stick positions identify the pads. */
static void check_two_found_together(const char *folder)
{
	enum { FIRST_EVENT = 9, FIRST_STICK_POSITION = 1000 };
	for (int i = 0; i < 2; i++)
	{
		stand_in *pad = &g_pads[DEVICES + i];
		open_terminal(pad, &g_tilted);
		pad->axis_values[ABS_RX] = FIRST_STICK_POSITION + i;
		link_in_folder(pad, folder, FIRST_EVENT + i);
	}
	setenv("HALO2_PORT_GAMEPADS", "", 1);
	TEST_CHECK(g_call, "two pads found together: event9 gets the lower port, event10 the next",
		ports_stay(7) && tilted_to(1, FIRST_STICK_POSITION) && tilted_to(2, FIRST_STICK_POSITION + 1));
}

int main()
{
	char folder[300];
	test_own_root();
	snprintf(folder, sizeof(folder), "%s/input", getenv("HALO2_PORT_ROOT"));
	mkdir(folder, 0755);
	setenv("HALO2_PORT_INPUT_DIR", folder, 1);
	setenv("HALO2_PORT_GAMEPADS", "0", 1); /* none is searched for yet */
	/* A backend that keeps its lock (a fault) would hold this test up for
	   good. The host's alarm ends it after two minutes; it takes seconds. */
	alarm(120);
	XInitDevices(0, NULL);
#ifdef HOST_IOCTL
	check_wireless_pads();
	check_wired_pads();
	check_full_ports();
	check_flood();
	check_two_found_together(folder);
	check_other_devices(folder);
#else
	TEST_CHECK(g_call, "test.py names the backend's ioctl (HOST_IOCTL), so the stand-ins answer", false);
#endif
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
