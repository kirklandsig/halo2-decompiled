/* port/runtime/input_test.cpp: tests of the input device calls through the
   game's declarations, following input_update_device_changes,
   function_124c00 and function_124ee0 (unknown_1248b0.cpp): with no backend
   there are no gamepads; a gamepad a backend plugs in shows as an
   insertion, opens, reports its sub-type and state, takes rumble, and
   shows as a removal when taken out. A backend that reads its devices
   when asked is called just before the game reads a port, and is told to
   send the motor speeds when every motor is stopped; a call kept for one
   port (port_gamepad_port_calls) is made before the backend's, only for
   its port, until the port's gamepad is taken out; and when the program
   ends through exit, every motor is stopped before the exit-time functions
   registered ahead of XInitDevices run, and stays stopped whatever the
   game asks for after that (the test's last checks, made by one of those
   functions, which writes the last line). */

#include "test.h"
#include "test_root.h"
/* the runtime's gamepad hooks, which a host input backend calls */
#include "host_input.h"

/* a backend that reads when asked: before each read of a port it counts
   the call and gives the port a new state, or takes the gamepad out; it
   records the speeds it is told to send */
static int g_reads_asked, g_last_port_asked = -1, g_unplug_on_read, g_sends_asked;
static unsigned short g_sent_left = 0xffff, g_sent_right = 0xffff;

static void PORT_HOST_CALL backend_before_read(int port)
{
	static const BYTE analog[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	g_reads_asked++;
	g_last_port_asked = port;
	if (g_unplug_on_read)
		port_gamepad_disconnect(port);
	else
		port_gamepad_set_state(port, (unsigned short)g_reads_asked, analog, 0, 0, 0, 0);
}

/* a call kept for one port: it counts, and notes how many backend calls
   had been made when it came */
static int g_port_calls, g_port_call_port = -1, g_port_call_backend_reads = -1;

static void PORT_HOST_CALL port_before_read(int port)
{
	g_port_calls++;
	g_port_call_port = port;
	g_port_call_backend_reads = g_reads_asked;
}

static void PORT_HOST_CALL backend_send_rumble(void)
{
	g_sends_asked++;
	port_gamepad_rumble(1, &g_sent_left, &g_sent_right);
}

/* the way out: the backend's sends after main has returned, and the speeds
   of port 3 they read */
static int g_main_returned, g_exit_sends;
static unsigned short g_exit_left = 0xffff, g_exit_right = 0xffff;
static HANDLE g_exit_pad;

static void PORT_HOST_CALL backend_send_at_exit(void)
{
	if (!g_main_returned)
		return;
	g_exit_sends++;
	port_gamepad_rumble(3, &g_exit_left, &g_exit_right);
}

extern "C" int __cdecl atexit(void (__cdecl *function)(void));

/* registered before XInitDevices, as the port's end of a run is
   registered before the game's main function runs: so it runs after the
   runtime's exit-time stop */
static void __cdecl check_at_exit(void)
{
	XINPUT_FEEDBACK feedback;
	unsigned short left = 0xffff, right = 0xffff;
	TEST_CHECK("XInitDevices", "every motor is stopped when the program ends through exit, before the exit-time "
		"functions registered ahead of it", g_exit_sends == 1 && g_exit_left == 0 && g_exit_right == 0);
	/* the game still running on another thread while the program ends (as
	   after Ctrl+C on Windows) asks for the motors again */
	memset(&feedback, 0, sizeof(feedback));
	feedback.Header.dwStatus = 99;
	feedback.Rumble.wLeftMotorSpeed = 555;
	feedback.Rumble.wRightMotorSpeed = 666;
	XInputSetState(g_exit_pad, &feedback);
	port_gamepad_rumble(3, &left, &right);
	TEST_CHECK("XInputSetState", "after that stop the motors stay stopped, and the game is still told its speeds "
		"were taken", g_exit_pad != NULL && left == 0 && right == 0 && feedback.Header.dwStatus == ERROR_SUCCESS);
	printf("done %s\n", test_failures ? "with failures" : "ok");
}

int main()
{
	test_own_root();
	XDEVICE_PREALLOC_TYPE device_types[] =
	{
		{ XDEVICE_TYPE_GAMEPAD, 4 },
		{ XDEVICE_TYPE_VOICE_MICROPHONE, 4 },
		{ XDEVICE_TYPE_VOICE_HEADPHONE, 4 }
	};
	DWORD insertions = 99, removals = 99;
	atexit(check_at_exit);
	XInitDevices(3, device_types);
	TEST_CHECK("XInitDevices", "returns", true);
	TEST_CHECK("XGetDeviceChanges", "no gamepads without a backend",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 0 && removals == 0);
	TEST_CHECK("XGetDeviceChanges", "no memory units", !XGetDeviceChanges(XDEVICE_TYPE_MEMORY_UNIT, &insertions, &removals));
	TEST_CHECK("XInputOpen", "fails on an empty port", XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL) == NULL);

	port_gamepad_connect(2);
	TEST_CHECK("XGetDeviceChanges", "a plugged-in gamepad is an insertion on its port",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 4 && removals == 0);
	TEST_CHECK("XGetDeviceChanges", "reported once", !XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals));
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens a plugged-in gamepad", pad != NULL);
	XINPUT_CAPABILITIES capabilities;
	capabilities.SubType = 0;
	TEST_CHECK("XInputGetCapabilities", "a gamepad (sub-type 1)",
		XInputGetCapabilities(pad, &capabilities) == ERROR_SUCCESS && capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD);

	BYTE analog[8] = {0, 10, 20, 30, 40, 50, 255, 128};
	port_gamepad_set_state(2, 0x81, analog, 1000, -1000, 32767, -32768);
	XINPUT_STATE state;
	test_fill(&state, 0, sizeof(state));
	bool read = SUCCEEDED(XInputGetState(pad, &state));
	TEST_CHECK("XInputGetState", "succeeds (SUCCEEDED, as function_124c00 tests)", read);
	TEST_CHECK("XInputGetState", "gives buttons, analog buttons and sticks",
		state.Gamepad.wButtons == 0x81 && state.Gamepad.bAnalogButtons[6] == 255 && state.Gamepad.bAnalogButtons[7] == 128 &&
		state.Gamepad.sThumbLX == 1000 && state.Gamepad.sThumbLY == -1000 && state.Gamepad.sThumbRX == 32767 && state.Gamepad.sThumbRY == -32768);

	static XINPUT_FEEDBACK feedback;
	test_fill(&feedback, 0, sizeof(feedback));
	feedback.Rumble.wLeftMotorSpeed = 0x1234;
	feedback.Rumble.wRightMotorSpeed = 0x5678;
	XInputSetState(pad, &feedback);
	WORD left = 0, right = 0;
	port_gamepad_rumble(2, &left, &right);
	TEST_CHECK("XInputSetState", "passes the motor speeds on", left == 0x1234 && right == 0x5678);
	TEST_CHECK("XInputSetState", "the request is done at once (ERROR_SUCCESS, function_124ee0)", feedback.Header.dwStatus == ERROR_SUCCESS);

	port_gamepad_disconnect(2);
	TEST_CHECK("XGetDeviceChanges", "a gamepad taken out is a removal",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 0 && removals == 4);
	TEST_CHECK("XInputGetState", "fails once the gamepad is gone (not SUCCEEDED)", !SUCCEEDED(XInputGetState(pad, &state)));
	XInputClose(pad);
	TEST_CHECK("XInputClose", "closes the handle", XInputGetCapabilities(pad, &capabilities) != ERROR_SUCCESS);

	/* a backend that reads when asked */
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns without a backend", true);
	port_gamepad_backend_calls(backend_before_read, backend_send_rumble);
	port_gamepad_connect(1);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("port_gamepad_backend_calls", "the backend is not asked before the game reads", pad != NULL && g_reads_asked == 0);
	read = SUCCEEDED(XInputGetState(pad, &state));
	TEST_CHECK("port_gamepad_backend_calls", "the backend is asked once, for the port read, before each XInputGetState",
		read && g_reads_asked == 1 && g_last_port_asked == 1);
	TEST_CHECK("XInputGetState", "gives the state the backend set when asked", state.Gamepad.wButtons == 1);
	read = SUCCEEDED(XInputGetState(pad, &state));
	TEST_CHECK("XInputGetState", "and the next one at the next read", read && g_reads_asked == 2 && state.Gamepad.wButtons == 2);
	feedback.Rumble.wLeftMotorSpeed = 111;
	feedback.Rumble.wRightMotorSpeed = 222;
	XInputSetState(pad, &feedback);
	TEST_CHECK("port_gamepad_backend_calls", "the game's XInputSetState does not call the backend (it sends from its own thread)",
		g_sends_asked == 0);
	port_gamepad_stop_rumble();
	port_gamepad_rumble(1, &left, &right);
	TEST_CHECK("port_gamepad_stop_rumble", "zeroes the speeds and has the backend send them before it returns",
		g_sends_asked == 1 && g_sent_left == 0 && g_sent_right == 0 && left == 0 && right == 0);
	/* a call kept for one port, beside the backend's */
	{
		int reads_before = g_reads_asked;
		port_gamepad_port_calls(1, port_before_read);
		port_gamepad_port_calls(4, port_before_read);
		port_gamepad_port_calls(-1, port_before_read);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_port_calls", "the port's call is made once at the game's read of its port, before the "
			"backend's", read && g_port_calls == 1 && g_port_call_port == 1 && g_port_call_backend_reads == reads_before &&
			g_reads_asked == reads_before + 1);
		port_gamepad_connect(2);
		HANDLE other = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
		read = other != NULL && SUCCEEDED(XInputGetState(other, &state));
		TEST_CHECK("port_gamepad_port_calls", "a read of another port does not make it (ports out of range are left "
			"alone)", read && g_port_calls == 1);
		port_gamepad_disconnect(2);
		XInputClose(other);
		port_gamepad_disconnect(1);
		port_gamepad_connect(1);
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_port_calls", "port_gamepad_disconnect takes the port's call away",
			read && g_port_calls == 1);
		port_gamepad_port_calls(1, port_before_read);
		port_gamepad_port_calls(1, NULL);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_port_calls", "and so does NULL", read && g_port_calls == 1);
	}
	g_unplug_on_read = 1;
	TEST_CHECK("XInputGetState", "fails when the backend finds the gamepad gone at the read", !SUCCEEDED(XInputGetState(pad, &state)));
	TEST_CHECK("XGetDeviceChanges", "and the port shows a removal",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && removals == 2);
	XInputClose(pad);

	/* the way out: a gamepad's motors left running when main returns */
	port_gamepad_connect(3);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL);
	feedback.Rumble.wLeftMotorSpeed = 333;
	feedback.Rumble.wRightMotorSpeed = 444;
	XInputSetState(pad, &feedback);
	port_gamepad_rumble(3, &left, &right);
	TEST_CHECK("XInputSetState", "the motors run until the program ends", pad != NULL && left == 333 && right == 444);
	g_exit_pad = pad;
	port_gamepad_backend_calls(NULL, backend_send_at_exit);
	g_main_returned = 1;
	/* "done" is written by check_at_exit */
	return test_failures != 0;
}
