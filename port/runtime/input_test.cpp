/* port/runtime/input_test.cpp: tests of the input device calls through the
   game's declarations, following input_update_device_changes,
   function_124c00 and function_124ee0 (unknown_1248b0.cpp): with no backend
   there are no gamepads; a gamepad a backend plugs in shows as an
   insertion, opens, reports its sub-type and state, takes rumble, and
   shows as a removal when taken out. */

#include "test.h"

/* the runtime's gamepad hooks, which a host input backend calls */
extern "C" void __cdecl port_gamepad_connect(int port);
extern "C" void __cdecl port_gamepad_disconnect(int port);
extern "C" void __cdecl port_gamepad_set_state(int port, WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y);
extern "C" void __cdecl port_gamepad_rumble(int port, WORD *left, WORD *right);

int main()
{
	XDEVICE_PREALLOC_TYPE device_types[] =
	{
		{ XDEVICE_TYPE_GAMEPAD, 4 },
		{ XDEVICE_TYPE_VOICE_MICROPHONE, 4 },
		{ XDEVICE_TYPE_VOICE_HEADPHONE, 4 }
	};
	DWORD insertions = 99, removals = 99;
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

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
