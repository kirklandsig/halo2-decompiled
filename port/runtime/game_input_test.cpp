/* port/runtime/game_input_test.cpp: the game's own input layer on the
   runtime. test.py links this with the game's unknown_1248b0.cpp (device
   changes, the gamepad state each update, rumble), compiled as the game's
   objects are, and the runtime with its event-device backend. A stand-in
   for an event device that takes rumble (test_rumble.h: a socket of the
   kernel's input events, whose force-feedback calls the test answers)
   stands in for a gamepad, so each check runs the game's code from a host
   event to the state the game's menus and players read (function_1249a0),
   and from the game's rumble request to the runtime and on to the device.
   The game file includes <string.h>, so this test needs the compiler
   layer's C headers. */

#include "test.h"
#include "test_root.h"
#include "test_rumble.h"
#include "host_input.h"
#include "globals.h"
#include "unknown_1248b0.h"

extern "C" int __cdecl pipe(int fds[2]);
extern "C" int __cdecl write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl close(int fd);

/* the game functions this file calls (unknown_1248b0.cpp) */
bool function_1248b0(void);
void function_124950(void);
long function_1249d0(short gamepad_index);
void function_124a40(short gamepad_index, word left, word right);

/* what unknown_1248b0.cpp needs from the rest of the game: the device
   changes go to function_2184a0 (recorded here), the rumble test reads the
   game options and game time, and the player slots' vibration setting */
static dword g_changes;
void function_2184a0(dword device_changes)
{
	g_changes |= device_changes;
}
s_game_options_view *g_4e6948;
s_game_time_globals *g_510c54;
#undef g_54e8e0   /* globals.h: the record has the name of its start */
s_player_slots_storage g_54e8e0;

static s_game_options_view g_options;
static s_game_time_globals g_time;

/* the kernel's input event on a 32-bit host and the codes used */
struct host_input_event
{
	unsigned long seconds;
	unsigned long microseconds;
	unsigned short type;
	unsigned short code;
	long value;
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

/* runs the game's input update (function_124950, once a frame in the
   game) until a condition holds, at most two seconds */
#define UPDATE_UNTIL(condition) \
	do { \
		for (long tries_ = 0; tries_ < 400 && !(condition); tries_++) \
		{ \
			Sleep(5); \
			function_124950(); \
		} \
	} while (0)

int main()
{
	test_own_root();
	int fds[2];
	TEST_CHECK("unknown_1248b0.cpp", "function_1248b0 starts the input layer", function_1248b0());
	function_124950();
	TEST_CHECK("unknown_1248b0.cpp", "no gamepad at first (function_1249a0 gives NULL)", function_1249a0(0) == NULL && g_changes == 0);

	socketpair(HOST_AF_UNIX, HOST_SOCK_STREAM, 0, fds);
	g_device.fd = fds[0];
	g_device.other = fds[1];
	TEST_CHECK("unknown_1248b0.cpp", "the backend takes a gamepad on port 0", port_evdev_attach(fds[0]) == 0);
	UPDATE_UNTIL(function_1249a0(0) != NULL);
	TEST_CHECK("unknown_1248b0.cpp", "input_update_device_changes opens it", function_1249a0(0) != NULL);
	TEST_CHECK("unknown_1248b0.cpp", "and reports the insertion on port 0 (0x1000)", g_changes == 0x1000);
	TEST_CHECK("unknown_1248b0.cpp", "a standard gamepad (function_1249d0 gives 1)", function_1249d0(0) == 1);

	/* A, start, the pad up, the left stick up and right, the left trigger
	   (kernel codes: BTN_A 0x130, BTN_START 0x13b, ABS_HAT0Y 0x11, ABS_X 0,
	   ABS_Y 1, ABS_Z 2) */
	send_event(fds[1], 1, 0x130, 1);
	send_event(fds[1], 1, 0x13b, 1);
	send_event(fds[1], 3, 0x11, -1);
	send_event(fds[1], 3, 0, 32767);
	send_event(fds[1], 3, 1, -32768);
	send_event(fds[1], 3, 2, 255);
	send_event(fds[1], 0, 0, 0);
	const s_type_ff3a2a *state = function_1249a0(0);
	UPDATE_UNTIL(state->analog_buttons[0] == 0xff && state->button_frames_down[0] >= 2);
	TEST_CHECK("unknown_1248b0.cpp", "function_124c00 reads A as analog button 0", state->analog_buttons[0] == 0xff);
	TEST_CHECK("unknown_1248b0.cpp", "and counts its frames down", state->analog_button_frames_down[0] >= 1);
	TEST_CHECK("unknown_1248b0.cpp", "the pad up is digital button 0 (the menus' up, unknown_190001.cpp)", state->button_frames_down[0] >= 2 && state->button_frames_down[1] == 0);
	TEST_CHECK("unknown_1248b0.cpp", "start is digital button 4 (the menus' event 12)", state->button_frames_down[4] >= 2);
	TEST_CHECK("unknown_1248b0.cpp", "the left trigger is analog button 6", state->analog_buttons[6] == 255);
	TEST_CHECK("unknown_1248b0.cpp", "the left stick, past the dead zone, reads right and up",
		state->thumbsticks[0] == 32767 && state->thumbsticks[1] == 32767 && state->thumbsticks[2] == 0 && state->thumbsticks[3] == 0);

	/* release */
	send_event(fds[1], 1, 0x130, 0);
	send_event(fds[1], 1, 0x13b, 0);
	send_event(fds[1], 3, 0x11, 0);
	send_event(fds[1], 3, 0, 0);
	send_event(fds[1], 3, 1, 0);
	send_event(fds[1], 3, 2, 0);
	send_event(fds[1], 0, 0, 0);
	UPDATE_UNTIL(state->analog_buttons[0] == 0 && state->button_frames_down[0] == 0 && state->analog_button_frames_down[0] == 0);
	TEST_CHECK("unknown_1248b0.cpp", "releases clear the frame counts",
		state->analog_buttons[0] == 0 && state->analog_button_frames_down[0] == 0 && state->button_frames_down[0] == 0 &&
		state->button_frames_down[4] == 0 && state->thumbsticks[0] == 0 && state->thumbsticks[1] == 0);

	/* rumble: the game's request reaches the runtime and the device when
	   the game is running (function_124ee0: options present, flag1120 set,
	   time not paused), and stops when it is not */
	unsigned short left = 1, right = 1;
	function_124a40(0, 0x4000, 0x2000);
	function_124950();
	port_gamepad_rumble(0, &left, &right);
	TEST_CHECK("unknown_1248b0.cpp", "no rumble while the game options are missing (function_124ee0)", left == 0 && right == 0);
	g_options.flag1120 = 1;
	g_4e6948 = &g_options;
	g_510c54 = &g_time;
	function_124950();
	port_gamepad_rumble(0, &left, &right);
	TEST_CHECK("unknown_1248b0.cpp", "function_124a40's motor speeds reach the runtime", left == 0x4000 && right == 0x2000);
	unsigned short code = 0;
	long value = -1;
	bool sent = device_event(true, &code, &value);
	TEST_CHECK("unknown_1248b0.cpp", "and the device: one rumble effect, the left speed strong and the right weak, played",
		sent && g_device.uploads == 1 && g_device.last.strong_magnitude == 0x4000 && g_device.last.weak_magnitude == 0x2000 &&
		value == 1);
	for (long frame = 0; frame < 10; frame++)
	{
		Sleep(5);
		function_124950();
	}
	TEST_CHECK("unknown_1248b0.cpp", "the game asks again each frame (function_124ee0); the device hears nothing more",
		!device_event(false, &code, &value) && g_device.uploads == 1);
	g_4e6948 = NULL;
	function_124950();
	sent = device_event(true, &code, &value);
	TEST_CHECK("unknown_1248b0.cpp", "the game's zero speeds when it stops (options gone) stop the effect", sent && value == 0);

	/* unplugged */
	g_changes = 0;
	close(fds[1]);
	UPDATE_UNTIL(function_1249a0(0) == NULL);
	TEST_CHECK("unknown_1248b0.cpp", "the end of the stream closes the gamepad", function_1249a0(0) == NULL);
	TEST_CHECK("unknown_1248b0.cpp", "and reports the removal on port 0 (0x1)", g_changes == 0x1);

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
