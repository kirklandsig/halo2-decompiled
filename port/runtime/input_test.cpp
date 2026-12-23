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

/* the next reads of a pad's button 0x10 and of its first analog button and
   its left trigger, a letter each: D down, . up, ? told apart (one of them
   down and another up) */
static BYTE g_trigger_highest;

static void reads(HANDLE pad, char *found, int count)
{
	int i;
	g_trigger_highest = 0;
	for (i = 0; i < count; i++)
	{
		XINPUT_STATE state;
		memset(&state, 0, sizeof(state));
		XInputGetState(pad, &state);
		const int down = (state.Gamepad.wButtons == 0x10) + (state.Gamepad.bAnalogButtons[0] == 255) +
			(state.Gamepad.bAnalogButtons[6] > 100);
		found[i] = down == 3 ? 'D' : down ? '?' : '.';
		if (state.Gamepad.bAnalogButtons[6] > g_trigger_highest)
			g_trigger_highest = state.Gamepad.bAnalogButtons[6];
	}
	found[count] = 0;
}

/* the button, the analog button and the trigger down or up together, MS
   milliseconds after the change before; the trigger is let up no further
   than REST */
static void change(int down, unsigned long ms, BYTE rest)
{
	BYTE analog[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	if (ms)
		Sleep(ms);
	analog[0] = down ? 255 : 0;
	analog[6] = down ? 200 : rest;
	port_gamepad_set_state(2, down ? 0x10 : 0, analog, 0, 0, 0, 0);
}

/* two presses of one button between two reads of the game's: the second
   comes after a read with the button up, and a button that is held is down
   at every read */
static void check_two_taps(HANDLE pad)
{
	char found[16];
	const unsigned long let_go = 60;
	int i;
	change(0, 0, 0);
	reads(pad, found, 2);
	TEST_CHECK("XInputGetState", "nothing is pressed before the taps", !strcmp(found, ".."));

	for (i = 0; i < 2; i++)
		change(1, let_go, 0), change(0, 5, 0);
	reads(pad, found, 5);
	TEST_CHECK("XInputGetState", "two taps between two reads are two presses, with a read between them that has the button up",
		!strcmp(found, "D.D.."));

	for (i = 0; i < 5; i++)
		change(1, let_go, 0), change(0, 5, 0);
	reads(pad, found, 6);
	TEST_CHECK("XInputGetState", "and five are two, so none comes long after the player's hand", !strcmp(found, "D.D..."));

	change(1, let_go, 0);
	reads(pad, found, 1);
	change(0, 5, 0);
	change(1, let_go, 0);
	change(0, 5, 0);
	reads(pad, found + 1, 4);
	TEST_CHECK("XInputGetState", "a tap after a read that had the button down is a press of its own", !strcmp(found, "D.D.."));

	change(1, let_go, 0);
	change(0, 5, 0);
	change(1, let_go, 0);
	reads(pad, found, 5);
	TEST_CHECK("XInputGetState", "a tap and a hold are a press and a hold", !strcmp(found, "D.DDD"));
	change(1, let_go, 0);
	reads(pad, found, 2);
	change(1, let_go, 0);
	reads(pad, found + 2, 2);
	TEST_CHECK("XInputGetState", "a button that is held is down at every read", !strcmp(found, "DDDD"));
	change(0, let_go, 0);
	change(1, 0, 0);
	change(0, 0, 0);
	change(1, 0, 0);
	reads(pad, found, 4);
	TEST_CHECK("XInputGetState", "and stays so while a worn contact lets it go for a moment", !strcmp(found, "DDDD"));
	change(0, let_go, 0);
	change(1, 0, 0);
	change(0, 0, 0);
	reads(pad, found, 3);
	TEST_CHECK("XInputGetState", "such a contact's moments as the button comes up are no press", !strcmp(found, "..."));
	change(1, let_go, 0);
	change(0, 0, 0);
	change(1, 0, 0);
	change(0, let_go, 0);
	reads(pad, found, 4);
	TEST_CHECK("XInputGetState", "and as it goes down they are the same press", !strcmp(found, "D..."));

	change(1, let_go, 0);
	change(0, 5, 90);
	change(1, let_go, 0);
	change(0, 5, 90);
	reads(pad, found, 5);
	TEST_CHECK("XInputGetState", "a trigger let half way up between two pulls gives two, each at its highest",
		!strcmp(found, "D.D..") && g_trigger_highest == 200);
	change(0, 0, 0);
	reads(pad, found, 1);

	change(1, let_go, 0);
	TEST_CHECK("port_gamepad_state_read", "a press waits to be read", !port_gamepad_state_read(2));
	change(0, 5, 0);
	change(1, let_go, 0);
	change(0, 5, 0);
	reads(pad, found, 2);
	TEST_CHECK("port_gamepad_state_read", "and so does the second one while the button is up for it", !port_gamepad_state_read(2));
	reads(pad, found, 1);
	TEST_CHECK("port_gamepad_state_read", "until its read", port_gamepad_state_read(2));
	reads(pad, found, 1);

	for (i = 0; i < 3; i++)
		change(1, let_go, 0), change(0, 5, 0);
	Sleep(1100);
	reads(pad, found, 4);
	TEST_CHECK("XInputGetState", "of the presses made while the game read nothing for over a second one is left",
		!strcmp(found, "D..."));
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

	/* a press let go before the next read by the game: the game reads
	   once a frame, and a quick tap is shorter than a slow frame */
	{
		BYTE none[8] = {0, 0, 0, 0, 0, 0, 0, 0}, tap[8] = {255, 0, 0, 0, 0, 0, 90, 0}, half[8] = {0, 0, 0, 0, 0, 0, 40, 0};
		port_gamepad_set_state(2, 0, none, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("XInputGetState", "a button let go after a read saw it is up at the next", read && state.Gamepad.wButtons == 0 &&
			state.Gamepad.bAnalogButtons[6] == 0 && state.Gamepad.bAnalogButtons[7] == 0);
		port_gamepad_set_state(2, 0x10, tap, 500, 0, 0, 0);
		port_gamepad_set_state(2, 0, none, 0, 0, 0, 0);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("XInputGetState", "buttons pressed and let go between two reads are down at the next one, each analog one at its "
			"highest", read && state.Gamepad.wButtons == 0x10 && state.Gamepad.bAnalogButtons[0] == 255 &&
			state.Gamepad.bAnalogButtons[6] == 90 && state.Gamepad.bAnalogButtons[1] == 0);
		TEST_CHECK("XInputGetState", "a stick is read where it is", state.Gamepad.sThumbLX == 0);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("XInputGetState", "and they are up at the one after", read && state.Gamepad.wButtons == 0 &&
			state.Gamepad.bAnalogButtons[0] == 0 && state.Gamepad.bAnalogButtons[6] == 0);
		port_gamepad_set_state(2, 0x10, tap, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		port_gamepad_set_state(2, 0x10, half, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		TEST_CHECK("XInputGetState", "a trigger let half way up is read where it is", state.Gamepad.bAnalogButtons[6] == 40 &&
			state.Gamepad.wButtons == 0x10);
		port_gamepad_set_state(2, 0x10, tap, 0, 0, 0, 0);
		port_gamepad_set_state(2, 0x10, half, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		TEST_CHECK("XInputGetState", "one pulled and let half way up between two reads has its pull at the next one",
			state.Gamepad.bAnalogButtons[6] == 90);
		XInputGetState(pad, &state);
		TEST_CHECK("XInputGetState", "and is read where it is at the one after", state.Gamepad.bAnalogButtons[6] == 40);
		port_gamepad_set_state(2, 0, none, 0, 0, 0, 0);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("XInputGetState", "a button held over many reads is up at the first after it is let go", read &&
			state.Gamepad.wButtons == 0 && state.Gamepad.bAnalogButtons[6] == 0);
		port_gamepad_set_state(2, 0x10, tap, 0, 0, 0, 0);
		port_gamepad_disconnect(2);
		port_gamepad_connect(2);
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("XInputGetState", "a gamepad put in again has no press of before", read && state.Gamepad.wButtons == 0 &&
			state.Gamepad.bAnalogButtons[0] == 0);
	}

	check_two_taps(pad);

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

	/* a keyboard and mouse that play in a gamepad's port beside it */
	port_gamepad_backend_calls(NULL, NULL);
	{
		static const BYTE none[8] = {0, 0, 0, 0, 0, 0, 0, 0}, key[8] = {200, 0, 0, 0, 0, 0, 0, 90}, thumb[8] = {0, 150, 0, 0, 0, 0, 0, 120};
		TEST_CHECK("port_gamepad_beside", "nothing is beside a port at first, or beside one out of range",
			!port_gamepad_beside_there(0) && !port_gamepad_beside_there(4) && !port_gamepad_beside_there(-1));
		port_gamepad_beside(0, 0, none, 0, 0, 0, 0);
		TEST_CHECK("port_gamepad_beside", "the keyboard alone plugs its port in", port_gamepad_beside_there(0) &&
			XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 1 && removals == 0);
		pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
		port_gamepad_beside(0, 16, key, 0, 32767, 0, 0);
		read = pad != NULL && SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_beside", "and the game reads its keys", read && state.Gamepad.wButtons == 16 &&
			state.Gamepad.bAnalogButtons[0] == 200 && state.Gamepad.sThumbLY == 32767);
		TEST_CHECK("port_gamepad_beside", "a gamepad that comes gets the keyboard's port, and the game, which has it open, is "
			"told of no change", port_gamepad_claim() == 0 && !XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals));
		/* a tap of either between two reads, the other held or tapped too */
		port_gamepad_beside(0, 0, none, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		port_gamepad_set_state(0, 32, thumb, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		port_gamepad_beside(0, 16, key, 0, 0, 0, 0);
		TEST_CHECK("port_gamepad_state_read", "a key the game has not read yet is told as such", !port_gamepad_state_read(0));
		port_gamepad_beside(0, 0, none, 0, 0, 0, 0);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_beside", "a key let go before the next read is down at it, beside a gamepad's held button",
			read && state.Gamepad.wButtons == 48 && state.Gamepad.bAnalogButtons[0] == 200 && state.Gamepad.bAnalogButtons[1] == 150 &&
			state.Gamepad.bAnalogButtons[7] == 120);
		TEST_CHECK("port_gamepad_state_read", "and then the game has read it", port_gamepad_state_read(0));
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_beside", "and up at the one after, the gamepad's button still held", read &&
			state.Gamepad.wButtons == 32 && state.Gamepad.bAnalogButtons[0] == 0 && state.Gamepad.bAnalogButtons[1] == 150);
		port_gamepad_beside(0, 16, key, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		port_gamepad_set_state(0, 0, none, 0, 0, 0, 0);
		XInputGetState(pad, &state);
		port_gamepad_set_state(0, 64, thumb, 0, 0, 0, 0);
		port_gamepad_set_state(0, 0, none, 0, 0, 0, 0);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_beside", "a gamepad's button tapped between two reads is down at the next one, beside a held "
			"key", read && state.Gamepad.wButtons == 80 && state.Gamepad.bAnalogButtons[0] == 200 && state.Gamepad.bAnalogButtons[1] == 150);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_beside", "and up at the one after, the key still held", read && state.Gamepad.wButtons == 16 &&
			state.Gamepad.bAnalogButtons[0] == 200 && state.Gamepad.bAnalogButtons[1] == 0);
		port_gamepad_beside(0, 16, key, 0, 32767, 0, 0);
		port_gamepad_set_state(0, 32, thumb, 9000, 0, -8000, 0);
		read = SUCCEEDED(XInputGetState(pad, &state));
		TEST_CHECK("port_gamepad_beside", "the game reads both: every button, the further push of each",
			read && state.Gamepad.wButtons == 48 && state.Gamepad.bAnalogButtons[0] == 200 && state.Gamepad.bAnalogButtons[1] == 150 &&
			state.Gamepad.bAnalogButtons[7] == 120 && state.Gamepad.sThumbLX == 0 && state.Gamepad.sThumbLY == 32767 &&
			state.Gamepad.sThumbRX == -8000);
		port_gamepad_disconnect(0);
		TEST_CHECK("port_gamepad_beside", "the gamepad pulled out takes the keyboard along: a removal, and no state",
			XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 0 && removals == 1 &&
			!SUCCEEDED(XInputGetState(pad, &state)) && !port_gamepad_beside_there(0));
		XInputClose(pad);
		port_gamepad_beside(0, 16, none, 0, 0, 0, 0);
		read = XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 1 && removals == 0;
		pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
		TEST_CHECK("port_gamepad_beside", "its next key plugs it in again, and the game reads that key and nothing the "
			"gamepad held", read && pad != NULL && SUCCEEDED(XInputGetState(pad, &state)) && state.Gamepad.wButtons == 16 &&
			state.Gamepad.bAnalogButtons[1] == 0 && state.Gamepad.sThumbRX == 0);
		XInputClose(pad);
	}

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
