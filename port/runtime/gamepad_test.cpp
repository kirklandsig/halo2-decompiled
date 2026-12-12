/* port/runtime/gamepad_test.cpp: tests of the Linux event-device backend
   (gamepad_evdev.c) through the game's declarations. No event device can be
   made without privileges, so a pipe carries the kernel's input events in
   (port_evdev_attach), and the game's XGetDeviceChanges, XInputOpen and
   XInputGetState must see the gamepad, its buttons where the game reads
   them (function_124c00: analog A, B, X, Y, black, white, left and right
   trigger; digital dpad up, down, left, right, start, back, left and right
   thumb), its sticks up-positive, and the stream's end as a removal.
   test.py runs it with HALO2_PORT_INPUT_DIR set to an empty folder, so the
   device search finds nothing of the machine's own. */

#include "test.h"
#include "host_input.h"

/* the host's own calls */
extern "C" int __cdecl pipe(int fds[2]);
extern "C" int __cdecl write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl close(int fd);
extern "C" int __cdecl setenv(const char *name, const char *value, int overwrite);

/* the kernel's input event on a 32-bit host (16 bytes) and the codes the
   backend reads (the host's linux/input-event-codes.h) */
struct host_input_event
{
	unsigned long seconds;
	unsigned long microseconds;
	unsigned short type;
	unsigned short code;
	long value;
};

enum
{
	EV_SYN = 0, EV_KEY = 1, EV_ABS = 3,
	SYN_REPORT = 0, SYN_DROPPED = 3,
	BTN_A = 0x130, BTN_B = 0x131, BTN_X = 0x133, BTN_Y = 0x134, BTN_TL = 0x136, BTN_TR = 0x137,
	BTN_TL2 = 0x138, BTN_TR2 = 0x139, BTN_SELECT = 0x13a, BTN_START = 0x13b, BTN_THUMBL = 0x13d, BTN_THUMBR = 0x13e,
	BTN_DPAD_UP = 0x220, BTN_DPAD_DOWN = 0x221, BTN_DPAD_LEFT = 0x222, BTN_DPAD_RIGHT = 0x223,
	ABS_X = 0, ABS_Y = 1, ABS_Z = 2, ABS_RX = 3, ABS_RY = 4, ABS_RZ = 5, ABS_GAS = 9, ABS_BRAKE = 10,
	ABS_HAT0X = 0x10, ABS_HAT0Y = 0x11
};

static void send_event(int fd, unsigned short type, unsigned short code, long value)
{
	host_input_event event;
	test_fill(&event, 0, sizeof(event));
	event.type = type;
	event.code = code;
	event.value = value;
	write(fd, &event, sizeof(event));
}

static void report(int fd)
{
	send_event(fd, EV_SYN, SYN_REPORT, 0);
}

static XINPUT_STATE g_state;

/* reads the gamepad until the change counter moves past what it was (the
   backend's thread hands each report over), at most two seconds */
static bool next_state(HANDLE pad, DWORD *counter)
{
	for (long i = 0; i < 2000; i++)
	{
		if (SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.port_unknown00 != *counter)
		{
			*counter = g_state.port_unknown00;
			return true;
		}
		Sleep(1);
	}
	return false;
}

static bool analog_only(BYTE a0, BYTE a1, BYTE a2, BYTE a3, BYTE a4, BYTE a5, BYTE a6, BYTE a7)
{
	const BYTE *b = g_state.Gamepad.bAnalogButtons;
	return b[0] == a0 && b[1] == a1 && b[2] == a2 && b[3] == a3 && b[4] == a4 && b[5] == a5 && b[6] == a6 && b[7] == a7;
}

int main()
{
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	DWORD insertions, removals, counter = 0;
	int fds[2], more[3][2];

	/* set before the backend's thread starts, so the later change only
	   replaces the value */
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "0", 1);
	XInitDevices(1, device_types);
	Sleep(50);
	TEST_CHECK("port_evdev_attach", "the device search finds no gamepad in an empty folder",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals));

	pipe(fds);
	int port = port_evdev_attach(fds[0]);
	TEST_CHECK("port_evdev_attach", "plugs the stream into the lowest free port", port == 0);
	TEST_CHECK("port_evdev_attach", "the game sees an insertion on port 0 (input_update_device_changes)",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 1 && removals == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("port_evdev_attach", "the gamepad opens", pad != NULL);
	g_state.port_unknown00 = 0;
	XInputGetState(pad, &g_state);
	counter = g_state.port_unknown00;
	TEST_CHECK("port_evdev_attach", "a new gamepad reads centred, nothing pressed",
		g_state.Gamepad.wButtons == 0 && analog_only(0, 0, 0, 0, 0, 0, 0, 0) &&
		g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0 && g_state.Gamepad.sThumbRX == 0 && g_state.Gamepad.sThumbRY == 0);

	/* A, X, the left bumper (white), start, the pad up, the sticks and the
	   triggers in one report */
	send_event(fds[1], EV_KEY, BTN_A, 1);
	send_event(fds[1], EV_KEY, BTN_X, 1);
	send_event(fds[1], EV_KEY, BTN_TL, 1);
	send_event(fds[1], EV_KEY, BTN_START, 1);
	send_event(fds[1], EV_ABS, ABS_HAT0Y, -1);
	send_event(fds[1], EV_ABS, ABS_X, 32767);
	send_event(fds[1], EV_ABS, ABS_Y, -32768);
	send_event(fds[1], EV_ABS, ABS_RX, -32768);
	send_event(fds[1], EV_ABS, ABS_RY, 32767);
	send_event(fds[1], EV_ABS, ABS_Z, 255);
	send_event(fds[1], EV_ABS, ABS_RZ, 128);
	report(fds[1]);
	bool seen = next_state(pad, &counter);
	TEST_CHECK("port_evdev_attach", "a report reaches XInputGetState", seen);
	TEST_CHECK("port_evdev_attach", "A, X and the left bumper are analog buttons 0, 2 and 5 (A, X, white)",
		analog_only(0xff, 0, 0xff, 0, 0, 0xff, 255, 128));
	TEST_CHECK("port_evdev_attach", "the triggers are analog buttons 6 and 7, 0-255", g_state.Gamepad.bAnalogButtons[6] == 255 && g_state.Gamepad.bAnalogButtons[7] == 128);
	TEST_CHECK("port_evdev_attach", "start and the pad up are digital bits 0x10 and 0x01", g_state.Gamepad.wButtons == 0x11);
	TEST_CHECK("port_evdev_attach", "the left stick right and up reads +x and +y (up positive)",
		g_state.Gamepad.sThumbLX == 32767 && g_state.Gamepad.sThumbLY == 32767);
	TEST_CHECK("port_evdev_attach", "the right stick left and down reads -x and -y",
		g_state.Gamepad.sThumbRX == -32768 && g_state.Gamepad.sThumbRY == -32767);

	/* nothing shows before the report that ends it */
	send_event(fds[1], EV_KEY, BTN_B, 1);
	Sleep(100);
	XInputGetState(pad, &g_state);
	TEST_CHECK("port_evdev_attach", "events wait for their report", g_state.Gamepad.bAnalogButtons[1] == 0);
	report(fds[1]);
	next_state(pad, &counter);
	TEST_CHECK("port_evdev_attach", "B is analog button 1", g_state.Gamepad.bAnalogButtons[1] == 0xff);

	/* releases, the rest of the buttons */
	send_event(fds[1], EV_KEY, BTN_A, 0);
	send_event(fds[1], EV_KEY, BTN_B, 0);
	send_event(fds[1], EV_KEY, BTN_X, 0);
	send_event(fds[1], EV_KEY, BTN_TL, 0);
	send_event(fds[1], EV_KEY, BTN_START, 0);
	send_event(fds[1], EV_KEY, BTN_Y, 1);
	send_event(fds[1], EV_KEY, BTN_TR, 1);
	send_event(fds[1], EV_KEY, BTN_SELECT, 1);
	send_event(fds[1], EV_KEY, BTN_THUMBL, 1);
	send_event(fds[1], EV_KEY, BTN_THUMBR, 1);
	send_event(fds[1], EV_ABS, ABS_HAT0Y, 1);
	send_event(fds[1], EV_ABS, ABS_HAT0X, 1);
	send_event(fds[1], EV_ABS, ABS_X, 0);
	send_event(fds[1], EV_ABS, ABS_Y, 0);
	send_event(fds[1], EV_ABS, ABS_Z, 0);
	send_event(fds[1], EV_ABS, ABS_RZ, 0);
	report(fds[1]);
	next_state(pad, &counter);
	TEST_CHECK("port_evdev_attach", "Y and the right bumper are analog buttons 3 and 4 (Y, black); releases clear",
		analog_only(0, 0, 0, 0xff, 0xff, 0, 0, 0));
	TEST_CHECK("port_evdev_attach", "back, the thumbs, the pad down and right are bits 0x20, 0x40, 0x80, 0x02, 0x08",
		g_state.Gamepad.wButtons == (0x20 | 0x40 | 0x80 | 0x02 | 0x08));
	TEST_CHECK("port_evdev_attach", "a centred stick reads 0", g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0);

	/* the pad as buttons, and triggers as buttons or as the other axes */
	send_event(fds[1], EV_KEY, BTN_Y, 0);
	send_event(fds[1], EV_KEY, BTN_TR, 0);
	send_event(fds[1], EV_KEY, BTN_SELECT, 0);
	send_event(fds[1], EV_KEY, BTN_THUMBL, 0);
	send_event(fds[1], EV_KEY, BTN_THUMBR, 0);
	send_event(fds[1], EV_ABS, ABS_HAT0Y, 0);
	send_event(fds[1], EV_ABS, ABS_HAT0X, 0);
	send_event(fds[1], EV_KEY, BTN_DPAD_LEFT, 1);
	send_event(fds[1], EV_KEY, BTN_DPAD_UP, 1);
	send_event(fds[1], EV_KEY, BTN_TL2, 1);
	send_event(fds[1], EV_ABS, ABS_GAS, 51);
	report(fds[1]);
	next_state(pad, &counter);
	TEST_CHECK("port_evdev_attach", "the pad's buttons are bits 0x04 and 0x01", g_state.Gamepad.wButtons == 0x05);
	TEST_CHECK("port_evdev_attach", "BTN_TL2 is the left trigger, ABS_GAS the right", analog_only(0, 0, 0, 0, 0, 0, 0xff, 51));
	send_event(fds[1], EV_KEY, BTN_DPAD_LEFT, 0);
	send_event(fds[1], EV_KEY, BTN_DPAD_UP, 0);
	send_event(fds[1], EV_KEY, BTN_TL2, 0);
	send_event(fds[1], EV_ABS, ABS_BRAKE, 255);
	send_event(fds[1], EV_ABS, ABS_GAS, 0);
	send_event(fds[1], EV_KEY, BTN_DPAD_DOWN, 1);
	send_event(fds[1], EV_KEY, BTN_DPAD_RIGHT, 1);
	report(fds[1]);
	next_state(pad, &counter);
	TEST_CHECK("port_evdev_attach", "BTN_DPAD_DOWN and _RIGHT are bits 0x02 and 0x08, ABS_BRAKE the left trigger",
		g_state.Gamepad.wButtons == 0x0a && analog_only(0, 0, 0, 0, 0, 0, 0xff, 0));
	send_event(fds[1], EV_KEY, BTN_DPAD_DOWN, 0);
	send_event(fds[1], EV_KEY, BTN_DPAD_RIGHT, 0);
	send_event(fds[1], EV_ABS, ABS_BRAKE, 0);
	report(fds[1]);
	next_state(pad, &counter);

	/* the kernel dropped events: what follows up to the next report is
	   skipped, then the state is read again (a device; a pipe keeps it) */
	send_event(fds[1], EV_SYN, SYN_DROPPED, 0);
	send_event(fds[1], EV_KEY, BTN_A, 1);
	report(fds[1]);
	next_state(pad, &counter);
	TEST_CHECK("port_evdev_attach", "events after SYN_DROPPED wait for the next report", g_state.Gamepad.bAnalogButtons[0] == 0);
	send_event(fds[1], EV_KEY, BTN_A, 1);
	report(fds[1]);
	next_state(pad, &counter);
	TEST_CHECK("port_evdev_attach", "and the following ones count", g_state.Gamepad.bAnalogButtons[0] == 0xff);

	/* an event split across two writes */
	{
		host_input_event split[2];
		test_fill(split, 0, sizeof(split));
		split[0].type = EV_KEY;
		split[0].code = BTN_A;
		split[0].value = 0;
		write(fds[1], split, 10);
		Sleep(50);
		write(fds[1], (char *)split + 10, sizeof(split[0]) - 10);
		report(fds[1]);
		next_state(pad, &counter);
		TEST_CHECK("port_evdev_attach", "an event that comes in two parts counts once whole", g_state.Gamepad.bAnalogButtons[0] == 0);
	}

	/* a second gamepad, attached with the X and Y swap */
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	pipe(more[0]);
	TEST_CHECK("port_evdev_attach", "a second gamepad takes port 1", port_evdev_attach(more[0][0]) == 1);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("port_evdev_attach", "an insertion on port 1", insertions == 2);
	HANDLE second = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	DWORD second_counter = 0;
	XInputGetState(second, &g_state);
	second_counter = g_state.port_unknown00;
	send_event(more[0][1], EV_KEY, BTN_X, 1);
	report(more[0][1]);
	next_state(second, &second_counter);
	TEST_CHECK("port_evdev_attach", "HALO2_PORT_GAMEPAD_SWAP_XY=1 makes BTN_X the game's Y", analog_only(0, 0, 0, 0xff, 0, 0, 0, 0));
	XInputGetState(pad, &g_state);
	TEST_CHECK("port_evdev_attach", "each gamepad keeps its own state", g_state.Gamepad.bAnalogButtons[3] == 0);

	pipe(more[1]);
	pipe(more[2]);
	TEST_CHECK("port_evdev_attach", "ports 2 and 3", port_evdev_attach(more[1][0]) == 2 && port_evdev_attach(more[2][0]) == 3);
	int extra[2];
	pipe(extra);
	TEST_CHECK("port_evdev_attach", "a fifth gamepad finds no port (-1)", port_evdev_attach(extra[0]) == -1);
	close(extra[0]);
	close(extra[1]);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);

	/* the end of a stream (an unplugged device) is a removal */
	close(fds[1]);
	bool removed = false;
	for (long i = 0; i < 2000 && !removed; i++)
	{
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
			removed = removals == 1 && insertions == 0;
		else
			Sleep(1);
	}
	TEST_CHECK("port_evdev_attach", "the end of the stream is a removal on its port", removed);
	TEST_CHECK("port_evdev_attach", "XInputGetState then fails (not SUCCEEDED)", !SUCCEEDED(XInputGetState(pad, &g_state)));
	XInputClose(pad);
	pipe(fds);
	TEST_CHECK("port_evdev_attach", "the freed port is taken again", port_evdev_attach(fds[0]) == 0);
	XInputClose(second);

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
