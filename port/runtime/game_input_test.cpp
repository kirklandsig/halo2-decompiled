/* port/runtime/game_input_test.cpp: the game's own input layer on the
   runtime. test.py links this with the game's input_gamepads.cpp (device
   changes, the gamepad state each update, rumble), compiled as the game's
   objects are, and the runtime with its event-device backend. A stand-in
   for an event device that takes rumble (test_rumble.h: a socket of the
   kernel's input events, whose force-feedback calls the test answers)
   stands in for a gamepad, so each check runs the game's code from a host
   event to the state the game's menus and players read (input_current_buttons_and_sticks),
   and from the game's rumble request to the runtime and on to the device.
   Then it checks what the game is told as a fourth gamepad joins the
   keyboard's port, and last the type of a gamepad that is plugged in once the
   player has asked for the slim kind.
   The game file includes <string.h>, so this test needs the compiler
   layer's C headers. */

#include "test.h"
#include "test_root.h"
#include "test_rumble.h"
#include "host_input.h"
#include "globals.h"
#include "input_gamepads.h"

/* what input_gamepads.cpp needs from the rest of the game: the device
   changes go to input_on_gamepad_change (recorded here), the rumble test reads the
   game options and game time, and checks whether the player is signed in.
   In g_changes bit N is a removal on port N, and bit 12 + N an insertion */
static dword g_changes;
void input_on_gamepad_change(dword device_changes)
{
	g_changes |= device_changes;
}
s_current_game *g_current_game;
s_game_time_globals *g_game_time_globals;
#undef g_player_slots   /* globals.h: the record has the name of its start */
s_player_slots_storage g_player_slots;

static s_current_game g_options;
static s_game_time_globals g_time;

/* the kernel's numbers for the events used (linux/input-event-codes.h) */
enum
{
	EV_SYN = 0, EV_KEY = 1, EV_ABS = 3,
	SYN_REPORT = 0, BTN_A = 0x130, BTN_START = 0x13b,
	ABS_X = 0, ABS_Y = 1, ABS_Z = 2, ABS_HAT0Y = 0x11
};

/* runs the game's input update (input_update_all, once a frame in the
   main loop and also during initialization and loading) until a condition
   holds, at most 400 tries */
#define UPDATE_UNTIL(condition) \
	do { \
		for (long tries_ = 0; tries_ < 400 && !(condition); tries_++) \
		{ \
			Sleep(5); \
			input_update_all(); \
		} \
	} while (0)

/* the checks, in their order; each goes on from the state the one before it
   left */

/* a gamepad comes; gives the end of its stream that the test writes to */
static int check_comes()
{
	open_rumble_device();
	TEST_CHECK("input_gamepads.cpp", "the backend takes a gamepad on port 0", port_evdev_attach(g_device.fd) == 0);
	UPDATE_UNTIL(input_current_buttons_and_sticks(0) != NULL);
	TEST_CHECK("input_gamepads.cpp", "input_update_device_changes opens it", input_current_buttons_and_sticks(0) != NULL);
	TEST_CHECK("input_gamepads.cpp", "and reports the insertion on port 0 (0x1000)", g_changes == 0x1000);
	TEST_CHECK("input_gamepads.cpp", "a standard gamepad (input_get_gamepad_type gives 1)", input_get_gamepad_type(0) == _gamepad_type_standard);
	return g_device.other;
}

/* Checks how the game reads button presses, the left stick and the left
   trigger, and whether releasing the buttons clears their frame counts. */
static void check_presses(int stream)
{
	send_event(stream, EV_KEY, BTN_A, 1);
	send_event(stream, EV_KEY, BTN_START, 1);
	send_event(stream, EV_ABS, ABS_HAT0Y, -1);
	send_event(stream, EV_ABS, ABS_X, 32767);
	send_event(stream, EV_ABS, ABS_Y, -32768);
	send_event(stream, EV_ABS, ABS_Z, 255);
	send_event(stream, EV_SYN, SYN_REPORT, 0);
	const s_input_controller_sample *state = input_current_buttons_and_sticks(0);
	const byte *frames = state->all_button_frames_down;
	UPDATE_UNTIL(state->analog_buttons[_gamepad_button_a] == 0xff && frames[_gamepad_button_pad_up] >= 2);
	TEST_CHECK("input_gamepads.cpp", "input_read_gamepads reads A as analog button 0",
		state->analog_buttons[_gamepad_button_a] == 0xff);
	TEST_CHECK("input_gamepads.cpp", "and counts its frames down", frames[_gamepad_button_a] >= 1);
	TEST_CHECK("input_gamepads.cpp", "the pad up is digital button 0 (the menus' up, player_slot_state.cpp)",
		frames[_gamepad_button_pad_up] >= 2 && frames[_gamepad_button_pad_down] == 0);
	TEST_CHECK("input_gamepads.cpp", "start is digital button 4 (the menus' event 12)", frames[_gamepad_button_start] >= 2);
	TEST_CHECK("input_gamepads.cpp", "the left trigger is analog button 6",
		state->analog_buttons[_gamepad_button_left_trigger] == 255);
	TEST_CHECK("input_gamepads.cpp", "the left stick, past the dead zone, reads right and up",
		state->thumbsticks[_thumbstick_left_x] == 32767 && state->thumbsticks[_thumbstick_left_y] == 32767 &&
		state->thumbsticks[_thumbstick_right_x] == 0 && state->thumbsticks[_thumbstick_right_y] == 0);

	/* release */
	send_event(stream, EV_KEY, BTN_A, 0);
	send_event(stream, EV_KEY, BTN_START, 0);
	send_event(stream, EV_ABS, ABS_HAT0Y, 0);
	send_event(stream, EV_ABS, ABS_X, 0);
	send_event(stream, EV_ABS, ABS_Y, 0);
	send_event(stream, EV_ABS, ABS_Z, 0);
	send_event(stream, EV_SYN, SYN_REPORT, 0);
	UPDATE_UNTIL(state->analog_buttons[_gamepad_button_a] == 0 && frames[_gamepad_button_pad_up] == 0 &&
		frames[_gamepad_button_a] == 0);
	TEST_CHECK("input_gamepads.cpp", "releases clear the frame counts",
		state->analog_buttons[_gamepad_button_a] == 0 && frames[_gamepad_button_a] == 0 &&
		frames[_gamepad_button_pad_up] == 0 && frames[_gamepad_button_start] == 0 &&
		state->thumbsticks[_thumbstick_left_x] == 0 && state->thumbsticks[_thumbstick_left_y] == 0);
}

/* the game's request reaches the runtime and the device when the game is
   running (input_send_rumble: options there and is_running, time not paused),
   and stops when it is not */
static void check_rumble()
{
	unsigned short left = 1, right = 1;
	input_set_gamepad_rumble(0, 0x4000, 0x2000);
	input_update_all();
	port_gamepad_rumble(0, &left, &right);
	TEST_CHECK("input_gamepads.cpp", "no rumble while the game options are missing (input_send_rumble)", left == 0 && right == 0);
	g_options.is_running = 1;
	g_current_game = &g_options;
	g_game_time_globals = &g_time;
	input_update_all();
	port_gamepad_rumble(0, &left, &right);
	TEST_CHECK("input_gamepads.cpp", "input_set_gamepad_rumble's motor speeds reach the runtime", left == 0x4000 && right == 0x2000);
	unsigned short code = 0;
	long value = -1;
	bool sent = device_event(true, &code, &value);
	TEST_CHECK("input_gamepads.cpp", "and the device: one rumble effect, the left speed strong and the right weak, played",
		sent && g_device.uploads == 1 && g_device.last.strong_magnitude == 0x4000 && g_device.last.weak_magnitude == 0x2000 &&
		value == 1);
	for (long frame = 0; frame < 10; frame++)
	{
		Sleep(5);
		input_update_all();
	}
	TEST_CHECK("input_gamepads.cpp", "the game asks again each frame (input_send_rumble); the device hears nothing more",
		!device_event(false, &code, &value) && g_device.uploads == 1);
	g_current_game = NULL;
	input_update_all();
	sent = device_event(true, &code, &value);
	TEST_CHECK("input_gamepads.cpp", "the game's zero speeds when it stops (options gone) stop the effect", sent && value == 0);
}

static void check_unplugged(int stream)
{
	g_changes = 0;
	close(stream);
	UPDATE_UNTIL(input_current_buttons_and_sticks(0) == NULL);
	TEST_CHECK("input_gamepads.cpp", "the end of the stream closes the gamepad", input_current_buttons_and_sticks(0) == NULL);
	TEST_CHECK("input_gamepads.cpp", "and reports the removal on port 0 (0x1)", g_changes == 0x1);
}

/* Checks which device changes the game sees when a fourth gamepad shares
   the keyboard's port. Joining an open port must cause no change because
   input_on_gamepad_change can end the film that plays when the menus sit
   idle. Unplugging the gamepad must report a removal. The next key press
   must report an insertion. */
static void check_keyboard_and_four()
{
	const unsigned char still[k_gamepad_analog_button_count] = {0};
	const unsigned char key[k_gamepad_analog_button_count] = {0xff};
	port_gamepad_connect(0);
	port_gamepad_lend(0, 0, key, 0, 0, 0, 0);
	for (int port = 1; port < k_maximum_gamepads; port++)
		port_gamepad_connect(port);
	g_changes = 0;
	input_update_all();
	TEST_CHECK("input_gamepads.cpp", "the keyboard and three gamepads come: four insertions (0xf000)", g_changes == 0xf000);
	g_changes = 0;
	const int joined = port_gamepad_claim();
	input_update_all();
	TEST_CHECK("input_gamepads.cpp", "a fourth gamepad joins the keyboard: no change for the game, the key still down",
		joined == 0 && g_changes == 0 && input_current_buttons_and_sticks(0) != NULL &&
		input_current_buttons_and_sticks(0)->analog_buttons[_gamepad_button_a] == 0xff);
	port_gamepad_set_state(0, 0, still, 0, 32767, 0, 0);
	input_update_all();
	TEST_CHECK("input_gamepads.cpp", "the game reads both in that port",
		input_current_buttons_and_sticks(0)->analog_buttons[_gamepad_button_a] == 0xff &&
		input_current_buttons_and_sticks(0)->thumbsticks[_thumbstick_left_y] == 32767);
	port_gamepad_disconnect(joined);
	input_update_all();
	TEST_CHECK("input_gamepads.cpp", "pulled out it is a removal, and its player's port is empty",
		g_changes == 0x1 && input_current_buttons_and_sticks(0) == NULL && input_current_buttons_and_sticks(1) != NULL);
	g_changes = 0;
	const int keyboard_must_share = port_gamepad_lend(0, 0, key, 0, 0, 0, 0);
	port_gamepad_beside(0, 0, key, 0, 0, 0, 0);
	input_update_all();
	TEST_CHECK("input_gamepads.cpp", "the next key is an insertion, and it plays there again",
		keyboard_must_share && g_changes == 0x1000 && input_current_buttons_and_sticks(0) != NULL &&
		input_current_buttons_and_sticks(0)->analog_buttons[_gamepad_button_a] == 0xff);
}

/* Checks that a gamepad that is plugged in once the player has asked for the slim kind is of the game's other type, and
   that one which stayed plugged in keeps its type. The game's screens choose their pictures by it. */
static void check_slim_kind()
{
	port_gamepad_disconnect(3);
	input_update_all();
	setenv("HALO2_PORT_GAMEPAD_KIND", "slim", 1);
	port_gamepad_connect(3);
	input_update_all();
	TEST_CHECK("input_gamepads.cpp", "for a player who asks for the slim one it is the game's other kind (2)",
		input_get_gamepad_type(3) == _gamepad_type_alternate && input_get_gamepad_type(2) == _gamepad_type_standard);
	setenv("HALO2_PORT_GAMEPAD_KIND", "", 1);
}

int main()
{
	test_own_root();
	TEST_CHECK("input_gamepads.cpp", "input_open_devices starts the input layer", input_open_devices());
	input_update_all();
	TEST_CHECK("input_gamepads.cpp", "no gamepad at first (input_current_buttons_and_sticks gives NULL)", input_current_buttons_and_sticks(0) == NULL && g_changes == 0);
	const int stream = check_comes();
	check_presses(stream);
	check_rumble();
	check_unplugged(stream);
	check_keyboard_and_four();
	check_slim_kind();

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
