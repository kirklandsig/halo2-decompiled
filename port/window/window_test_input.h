/* port/window/window_test_input.h: tests how the game reads the keyboard
   and mouse as a gamepad in window_test.cpp. Start at mode_input for keys,
   taps, films, mouse motion, the wheel and focus. mode_late_input opens
   the window before the game starts input.
   See mode_script and mode_keys for scripts, mode_walk for the walk key,
   mode_map and the next two modes for custom maps, and mode_beside and
   the following modes for gamepads alongside the keyboard.

   bAnalogButtons and analog_is follow gamepad_buttons.h, in the order
   A, B, X, Y, black, white, left trigger, right trigger. push_button takes
   1 for the left mouse button, 2 for the middle one and 3 for the right one. */

#include "window_test_clock.h"

#include "gamepad_buttons.h"
#include "window_test_screen.h"

/* The eight digital buttons in wButtons. */
enum
{
	PAD_UP = 0x01, PAD_DOWN = 0x02, PAD_LEFT = 0x04, PAD_RIGHT = 0x08,
	PAD_START = 0x10, PAD_BACK = 0x20, PAD_LEFT_STICK = 0x40, PAD_RIGHT_STICK = 0x80
};

enum { STICK_DEAD_ZONE = 9000 }; /* input_gamepads.cpp, on each axis */

static void input_keys()
{
	struct port_window_status status;
	port_window_read_status(&status);
	/* keys reach the read with no frame between: the call before the read
	   takes the waiting events on the presenting thread */
	unsigned long reads = status.reads;
	push_key(KEY_W, true);
	push_key(KEY_D, true);
	TEST_CHECK("keyboard", "W and D: the left stick up and right, at the game's read (no frame between)",
		read_pad(g_pad) && sticks_are(32767, 32767, 0, 0));
	port_window_read_status(&status);
	TEST_CHECK("keyboard", "the read went through the window's call before it", status.reads > reads);
	push_key(KEY_W, false);
	push_key(KEY_D, false);
	push_key(KEY_S, true);
	push_key(KEY_A, true);
	TEST_CHECK("keyboard", "S and A: down and left", read_pad(g_pad) && sticks_are(-32768, -32768, 0, 0));
	push_key(KEY_W, true);
	TEST_CHECK("keyboard", "W with S: the stick's y centered, A still left", read_pad(g_pad) &&
		sticks_are(-32768, 0, 0, 0));
	push_key(KEY_W, false);
	push_key(KEY_S, false);
	push_key(KEY_A, false);
	TEST_CHECK("keyboard", "every key up: nothing held", read_pad(g_pad) && nothing_held());

	push_key(KEY_SPACE, true);
	push_key(KEY_Q, true);
	push_key(KEY_E, true);
	push_key(KEY_1, true);
	TEST_CHECK("keyboard", "space, Q, E, 1: A, B, X, Y at 255",
		read_pad(g_pad) && analog_is(255, 255, 255, 255, 0, 0, 0, 0));
	push_key(KEY_SPACE, false);
	push_key(KEY_Q, false);
	push_key(KEY_E, false);
	push_key(KEY_1, false);
	push_key(KEY_G, true);
	push_key(KEY_F, true);
	TEST_CHECK("keyboard", "G and F: black and white", read_pad(g_pad) && analog_is(0, 0, 0, 0, 255, 255, 0, 0));
	push_key(KEY_G, false);
	push_key(KEY_F, false);
	push_key(KEY_UP, true);
	push_key(KEY_LEFT, true);
	push_key(KEY_ESCAPE, true);
	push_key(KEY_TAB, true);
	push_key(KEY_LCTRL, true);
	TEST_CHECK("keyboard", "up and left arrows, escape, tab, left control: the pad's up and left, start, back, the "
		"left stick's press", read_pad(g_pad) &&
		g_state.Gamepad.wButtons == (PAD_UP | PAD_LEFT | PAD_START | PAD_BACK | PAD_LEFT_STICK));
	push_key(KEY_UP, false);
	push_key(KEY_LEFT, false);
	push_key(KEY_ESCAPE, false);
	push_key(KEY_TAB, false);
	push_key(KEY_LCTRL, false);
	push_key(KEY_DOWN, true);
	push_key(KEY_RIGHT, true);
	push_key(KEY_ENTER, true);
	TEST_CHECK("keyboard", "down and right arrows, enter: the pad's down and right, A", read_pad(g_pad) &&
		g_state.Gamepad.wButtons == (PAD_DOWN | PAD_RIGHT) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_DOWN, false);
	push_key(KEY_RIGHT, false);
	push_key(KEY_ENTER, false);
	push_key(KEY_I, true);
	push_key(KEY_L, true);
	TEST_CHECK("keyboard", "I and L: the right stick up and right", read_pad(g_pad) && sticks_are(0, 0, 32767, 32767));
	push_key(KEY_I, false);
	push_key(KEY_L, false);
	TEST_CHECK("keyboard", "all up again", read_pad(g_pad) && nothing_held());
}

/* Queue a complete left click before the next gamepad read. */
static void push_left_click()
{
	push_button(1, true);
	push_button(1, false);
}

static void input_crouch()
{
	push_key(KEY_W, true);
	push_key(KEY_C, true);
	TEST_CHECK("crouch", "the first read of C eases a run and the second restores it",
		read_pad(g_pad) && g_state.Gamepad.wButtons == PAD_LEFT_STICK && sticks_are(0, 20883, 0, 0) &&
		read_pad(g_pad) && g_state.Gamepad.wButtons == PAD_LEFT_STICK && sticks_are(0, 32767, 0, 0));
	push_key(KEY_C, false);
	read_pad(g_pad);
	push_key(KEY_A, true);
	push_key(KEY_LCTRL, true);
	TEST_CHECK("crouch", "on a diagonal both axes ease for just the press of Control",
		read_pad(g_pad) && g_state.Gamepad.wButtons == PAD_LEFT_STICK && sticks_are(-14941, 14941, 0, 0) &&
		read_pad(g_pad) && sticks_are(-32768, 32767, 0, 0));
	push_key(KEY_W, false);
	push_key(KEY_A, false);
	push_key(KEY_LCTRL, false);
	read_pad(g_pad);
}

static void input_taps()
{
	/* a tap: down and up again before the state is next handed over */
	push_key_tap(KEY_SPACE);
	push_left_click();
	TEST_CHECK("keyboard", "a key and a button tapped between two reads still read as held at the next one",
		read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 255));
	TEST_CHECK("keyboard", "and as let go at the read after it", read_pad(g_pad) && nothing_held());
	/* the game reading less often than it presents: after half a second
	   with no read, a frame's events hand the state over themselves; a tap
	   they show must still be there for the read that follows */
	window_test_advance(600000);
	push_key_tap(KEY_Q);
	present_test_frame();
	TEST_CHECK("keyboard", "a tap a frame's events handed over while the reads had paused is still held at the next "
		"read", read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	TEST_CHECK("keyboard", "and let go at the read after that", read_pad(g_pad) && nothing_held());
}

static void input_presses()
{
	/* two presses between two reads */
	bool presses_match = true;
	for (int i = 0; i < 2; i++)
	{
		push_key_tap(KEY_W);
		push_key_tap(KEY_Q);
		push_left_click();
	}
	for (int i = 0; i < 5; i++)
	{
		bool read = read_pad(g_pad);
		if (i == 0 || i == 2)
			presses_match &= read && g_state.Gamepad.sThumbLY == 32767 && analog_is(0, 255, 0, 0, 0, 0, 0, 255);
		else
			presses_match &= read && nothing_held();
	}
	TEST_CHECK("keyboard", "a key of a stick, a key of a button and a mouse button tapped twice between two reads: two "
		"presses, with a read between them that has all three let go", presses_match);
	push_key(KEY_Q, true);
	read_pad(g_pad);
	bool held = analog_is(0, 255, 0, 0, 0, 0, 0, 0);
	for (int i = 0; i < 4; i++)
	{
		/* another key-down event while the key is held, with the repeat flag clear */
		push_key(KEY_Q, true);
		present_test_frame();
		held = read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) && held;
	}
	TEST_CHECK("keyboard", "a key that is held is down at every read", held);
	push_key(KEY_Q, false);
	push_key(KEY_Q, true);
	bool released = read_pad(g_pad) && nothing_held();
	bool down = read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0);
	bool still_down = read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0);
	TEST_CHECK("keyboard", "let go and pressed again between two reads it is let go for one read, and then held",
		released && down && still_down);
	push_key(KEY_Q, false);
	TEST_CHECK("keyboard", "and let go when it is", read_pad(g_pad) && nothing_held());
}

static void input_film()
{
	bool all_released = true;
	/* An analog button, Start or Back can skip a film. Discard completed presses
	   when the film starts or a port is read more than a second after both the
	   start of the film and its last read. Keep buttons still held. */
	push_key_tap(KEY_Q);
	push_left_click();
	push_wheel(1);
	push_wheel(1);
	present_test_frame();
	port_gamepad_film(1);
	for (int i = 0; i < 6; i++)
		all_released = read_pad(g_pad) && nothing_held() && all_released;
	TEST_CHECK("film", "a key, a mouse button and the wheel's notches that were over before a film began are none",
		all_released);
	push_key_tap(KEY_Q);
	TEST_CHECK("film", "a key tapped while it is shown is a press",
		read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) &&
		read_pad(g_pad) && nothing_held());
	push_key(KEY_Q, true);
	present_test_frame();
	port_gamepad_film(1);
	TEST_CHECK("film", "a key still held as it begins is down", read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) &&
		read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	push_key(KEY_Q, false);
	read_pad(g_pad);
	push_left_click();
	for (int i = 0; i < 12; i++)
	{
		present_test_frame();
		window_test_advance(100000);
	}
	TEST_CHECK("film", "a click made while a film hid a loading, in which the game read nothing, is none",
		read_pad(g_pad) && nothing_held() && read_pad(g_pad) && nothing_held());
	port_gamepad_film(0);
}

static void input_mouse()
{
	push_button(1, true);
	push_button(3, true);
	push_button(2, true);
	TEST_CHECK("mouse", "left and right buttons: the right and left triggers; the middle: the right stick's press",
		read_pad(g_pad) && analog_is(0, 0, 0, 0, 0, 0, 255, 255) && g_state.Gamepad.wButtons == PAD_RIGHT_STICK);
	push_button(1, false);
	push_button(3, false);
	push_button(2, false);
	present_test_frame();
	window_test_advance(30000);
	push_motion(30, 15);
	present_test_frame();
	TEST_CHECK("mouse", "motion right and down: the right stick right and down, past the game's dead zone (9000)",
		read_pad(g_pad) && g_state.Gamepad.sThumbRX > STICK_DEAD_ZONE && g_state.Gamepad.sThumbRY < -STICK_DEAD_ZONE &&
		g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0);
	short faster_x = g_state.Gamepad.sThumbRX;
	TEST_CHECK("mouse", "the same state at a second read before the next frame", read_pad(g_pad) &&
		g_state.Gamepad.sThumbRX == faster_x);
	window_test_advance(30000);
	present_test_frame();
	TEST_CHECK("mouse", "no motion since: the stick back in the middle", read_pad(g_pad) && sticks_are(0, 0, 0, 0));
	window_test_advance(30000);
	push_motion(-3, 0);
	present_test_frame();
	TEST_CHECK("mouse", "a slow motion left: left, still past the dead zone, less than the fast one",
		read_pad(g_pad) && g_state.Gamepad.sThumbRX < -STICK_DEAD_ZONE && -g_state.Gamepad.sThumbRX < faster_x);
	window_test_advance(30000);
	present_test_frame();
	read_pad(g_pad);

	/* the wheel: Y down for two reads, then up for one */
	push_wheel(1);
	bool first = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 255;
	bool second = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 255;
	bool third = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 0;
	TEST_CHECK("mouse", "a wheel notch: Y held for two reads, then let go", first && second && third);
	push_wheel(-2);
	int presses = 0, previous = 0;
	for (int i = 0; i < 12; i++)
	{
		read_pad(g_pad);
		int now = g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 255;
		if (now && !previous)
			presses++;
		previous = now;
	}
	TEST_CHECK("mouse", "two notches the other way: two presses of Y", presses == 2);
}

static void input_focus()
{
	struct port_window_status status;
	/* the focus lost lets go of the keys and mouse buttons */
	push_key(KEY_W, true);
	push_button(1, true);
	TEST_CHECK("focus", "held: W and the left button", read_pad(g_pad) && g_state.Gamepad.sThumbLY == 32767 &&
		g_state.Gamepad.bAnalogButtons[_gamepad_button_right_trigger] == 255);
	push_key(KEY_E, true); /* down just before the focus goes: not kept as a tap either */
	push_window(LIBRARY_FOCUS_LOST);
	TEST_CHECK("focus", "the focus lost: nothing stays held", read_pad(g_pad) && nothing_held());
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus lost: the capture let go", status.focused == 0 && status.capture_wanted == 0 &&
		status.captured == 0);
	push_key(KEY_W, false);
	push_key(KEY_E, false);
	push_button(1, false);
	push_window(LIBRARY_FOCUS_GAINED);
	read_pad(g_pad);
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus back: the capture asked for again", status.capture_wanted == 1);
	printf("NOTE events handled %lu, reads %lu\n", status.events, status.reads);
}

/* Check keys, taps, repeated presses, input during films, the mouse,
   the wheel and focus, in that order in one run. */
static void mode_input()
{
	window_test_clock_freeze();
	struct port_window_status status;
	start_input();
	if (!open_window_and_pad(0))
		return;
	port_window_read_status(&status);
	TEST_CHECK("gamepad", "the runtime calls the window before each read of its port", status.before_read == 1);
	TEST_CHECK("gamepad", "a new keyboard gamepad reads nothing held", read_pad(g_pad) && nothing_held());

	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus asks for the mouse's capture", status.focused == 1 && status.capture_wanted == 1);
	printf("NOTE the library's answer to the capture on this driver: %s\n", status.captured ? "captured" : "refused");
	input_keys();
	input_crouch();
	input_taps();
	input_presses();
	input_film();
	input_mouse();
	input_focus();
}

/* Check that keyboard and mouse input still reaches the game when the
   first frame opens the window before the game starts input. If the event
   device thread starts, the backend installs a callback before reads.
   The window keeps a separate callback for its own port through
   port_gamepad_port_calls. Every read of that port must still call it.
   Check a held key, a tap shorter than a frame and a wheel notch. */
static void mode_late_input()
{
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	TEST_CHECK("late-input", "the first frame opens the window before the game's input starts",
		present_test_frame() == 1);
	start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	port_window_read_status(&status);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)status.port, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("late-input", "the keyboard's port is still plugged in after the input start, and the game opens it",
		status.port == 0 && (insertions & 1) != 0 && g_pad != 0);
	if (!g_pad)
		return;
	push_key(KEY_W, true);
	present_test_frame();
	TEST_CHECK("late-input", "a key held reaches the game's read after the frame's events", read_pad(g_pad) &&
		sticks_are(0, 32767, 0, 0));
	TEST_CHECK("late-input", "and stays until the next frame's events (a second read)", read_pad(g_pad) &&
		sticks_are(0, 32767, 0, 0));
	port_window_read_status(&status);
	TEST_CHECK("late-input", "both reads went through the window's call, kept for its port though another backend's "
		"start took the runtime's own", status.reads == 2 && status.before_read == 1);
	push_key(KEY_W, false);
	present_test_frame();
	TEST_CHECK("late-input", "the key let go: nothing held after the next frame", read_pad(g_pad) && nothing_held());
	push_key_tap(KEY_Q);
	push_left_click();
	present_test_frame();
	TEST_CHECK("late-input", "a key and a button tapped within one frame read as held for that frame",
		read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 255));
	present_test_frame();
	TEST_CHECK("late-input", "and as let go after the next frame", read_pad(g_pad) && nothing_held());
	push_wheel(1);
	present_test_frame();
	bool first = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 255;
	present_test_frame();
	bool second = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 255;
	present_test_frame();
	bool third = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 0;
	TEST_CHECK("late-input", "a wheel notch: Y held for two frames, then let go", first && second && third);
}

/* Check that the gamepad script keeps port 0 and the window takes port 1
   in either startup order. The script (HALO2_PORT_GAMEPAD_SCRIPT) holds
   Start for 60 reads after 30 reads of port 0. With input_first, input
   starts before the first frame. Otherwise the window opens first. */
static void mode_script(bool input_first)
{
	window_test_clock_freeze();
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	const char *part = input_first ? "script-first" : "script";
	if (input_first)
		start_input();
	TEST_CHECK(part, "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	TEST_CHECK(part, "the window takes port 1 and leaves port 0 to the script", status.port == 1 &&
		status.script_port == 0);
	if (!input_first)
		start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK(part, "the game sees two gamepads come (the script's in port 0, the window's in port 1) and none go",
		insertions == 3 && removals == 0);
	HANDLE script_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, 0);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, 0);
	TEST_CHECK(part, "the game opens both ports", script_pad != 0 && g_pad != 0);
	if (!script_pad || !g_pad)
		return;
	/* 150 frames, 10 ms apart, each port read after each frame's events:
	   the script's start must show in port 0 and go again, the window's
	   port must stay at rest */
	int down = 0, up_after = 0, window_quiet = 1;
	for (int frame = 0; frame < 150; frame++)
	{
		present_test_frame();
		if (read_pad(script_pad) && g_state.Gamepad.wButtons == PAD_START)
			down++;
		else if (down && read_pad(script_pad) && nothing_held())
			up_after++;
		if (!read_pad(g_pad) || !nothing_held())
			window_quiet = 0;
		window_test_advance(10000);
	}
	TEST_CHECK(part, "the script's start press reaches the game in port 0 after the window's frames", down >= 10);
	TEST_CHECK(part, "and its release after it", up_after >= 10);
	TEST_CHECK(part, "the window's port stays at rest meanwhile", window_quiet);
	push_key(KEY_W, true);
	present_test_frame();
	TEST_CHECK(part, "a key held reaches the window's port", read_pad(g_pad) && sticks_are(0, 32767, 0, 0));
	TEST_CHECK(part, "and not the script's", read_pad(script_pad) && nothing_held());
	push_key(KEY_W, false);
	present_test_frame();
}

/* A run is a group of consecutive reads with the same nonzero signature
   (keys_signature). length counts its reads. The other fields give the
   right stick's two axes: the value at the middle read, and the lowest and
   highest values over the run. */
struct keys_run
{
	unsigned int signature;
	int length;
	int rx_middle, ry_middle, rx_low, rx_high, ry_low, ry_high;
};

/* A signature has one byte each for digital buttons, fully pressed analog
   buttons and stick directions. Each axis (LX, LY, RX, RY) takes two bits,
   0 at rest, 1 positive, 2 negative. Bit 31 flags a partial analog press. */
enum
{
	RUN_DIGITAL = 0xffu, RUN_ANALOG = 0xff00u, RUN_DIRECTIONS = 0xff0000u,
	RUN_FIRST_ANALOG = 1u << 8, RUN_PARTIAL_PRESS = 1u << 31,
	RUN_A = RUN_FIRST_ANALOG << _gamepad_button_a, RUN_B = RUN_FIRST_ANALOG << _gamepad_button_b,
	RUN_X = RUN_FIRST_ANALOG << _gamepad_button_x, RUN_Y = RUN_FIRST_ANALOG << _gamepad_button_y,
	RUN_BOTH_TRIGGERS = (RUN_FIRST_ANALOG << _gamepad_button_left_trigger) |
		(RUN_FIRST_ANALOG << _gamepad_button_right_trigger),
	RUN_AXIS_SHIFT = 16, RUN_LEFT_STICK_UP = 1u << 18,
	RUN_RIGHT_STICK_RIGHT = 1u << 20, RUN_RIGHT_STICK_UP = 1u << 22
};

/* Encode the buttons and stick directions of one read, ignoring how far each stick moved. */
static unsigned int keys_signature(const XINPUT_STATE &state)
{
	unsigned int signature = state.Gamepad.wButtons & RUN_DIGITAL;
	for (int i = 0; i < 8; i++)
		if (state.Gamepad.bAnalogButtons[i] == 255)
			signature |= RUN_FIRST_ANALOG << i;
		else if (state.Gamepad.bAnalogButtons[i] != 0)
			signature |= RUN_PARTIAL_PRESS;
	const int sticks[4] = { state.Gamepad.sThumbLX, state.Gamepad.sThumbLY, state.Gamepad.sThumbRX,
		state.Gamepad.sThumbRY };
	for (int i = 0; i < 4; i++)
		signature |= (sticks[i] > 0 ? 1u : sticks[i] < 0 ? 2u : 0u) << (RUN_AXIS_SHIFT + 2 * i);
	return signature;
}

/* Return true if both ports give the game the same state. A stick axis at
   -32767 from the gamepad script matches -32768 from a key. */
static bool keys_same(const XINPUT_STATE &pad, const XINPUT_STATE &keys)
{
	if (pad.Gamepad.wButtons != keys.Gamepad.wButtons)
		return false;
	for (int i = 0; i < 8; i++)
		if (pad.Gamepad.bAnalogButtons[i] != keys.Gamepad.bAnalogButtons[i])
			return false;
	const int a[4] = { pad.Gamepad.sThumbLX, pad.Gamepad.sThumbLY, pad.Gamepad.sThumbRX, pad.Gamepad.sThumbRY };
	const int b[4] = { keys.Gamepad.sThumbLX, keys.Gamepad.sThumbLY, keys.Gamepad.sThumbRX, keys.Gamepad.sThumbRY };
	for (int i = 0; i < 4; i++)
		if (a[i] != b[i] && !(a[i] == -32767 && b[i] == -32768))
			return false;
	return true;
}

/* Print a gamepad state without a line break: the digital buttons and the
   eight analog buttons in hexadecimal, then the left stick's x and y and the
   right stick's x and y in decimal. STATE_RE in test_tools.py reads this
   format. The mismatch reports use it too. */
static void print_pad_state(const XINPUT_STATE &state)
{
	const unsigned char *buttons = state.Gamepad.bAnalogButtons;
	printf("%04x %02x%02x%02x%02x%02x%02x%02x%02x %d %d %d %d", state.Gamepad.wButtons,
		buttons[_gamepad_button_a], buttons[_gamepad_button_b], buttons[_gamepad_button_x], buttons[_gamepad_button_y],
		buttons[_gamepad_button_black], buttons[_gamepad_button_white], buttons[_gamepad_button_left_trigger],
		buttons[_gamepad_button_right_trigger], state.Gamepad.sThumbLX, state.Gamepad.sThumbLY,
		state.Gamepad.sThumbRX, state.Gamepad.sThumbRY);
}

/* Prints one STATE line per read of the window's port. wine_test.py
   compares the Linux and Windows runs through the last step timed in reads. */
static void keys_state_line(int read, const XINPUT_STATE &state)
{
	printf("STATE %d ", read);
	print_pad_state(state);
	printf("\n");
}

/* The two speed checks allow 3% at the middle read. A separate check
   reports any departure from the exact speed anywhere in either run. */
static bool keys_near(int value, int wanted)
{
	int apart = value - wanted;
	if (apart < 0)
		apart = -apart;
	return apart * 100 <= (wanted < 0 ? -wanted : wanted) * 3;
}

enum { KEY_RUN_CAPACITY = 64, KEY_SAMPLE_CAPACITY = 600 };
static keys_run g_key_runs[KEY_RUN_CAPACITY];
static int g_key_run_count;

/* Add the current read to its run. Start a new run if the previous read
   was idle (!in_run) or the signature changes. Record each right stick
   axis's range and its value at the middle read. Return false if no
   room for another run or its middle sample. Only the first half
   of the longest run needs to be stored. */
static bool keys_add(unsigned int signature, bool in_run)
{
	static int rx_values[KEY_SAMPLE_CAPACITY], ry_values[KEY_SAMPLE_CAPACITY];
	if (!g_key_run_count || !in_run || g_key_runs[g_key_run_count - 1].signature != signature)
	{
		if (g_key_run_count == KEY_RUN_CAPACITY)
			return false;
		keys_run &run = g_key_runs[g_key_run_count++];
		run.signature = signature;
		run.length = 0;
		run.rx_low = run.rx_high = g_state.Gamepad.sThumbRX;
		run.ry_low = run.ry_high = g_state.Gamepad.sThumbRY;
	}
	keys_run &run = g_key_runs[g_key_run_count - 1];
	if (run.length + 1 >= 2 * KEY_SAMPLE_CAPACITY)
		return false;
	if (g_state.Gamepad.sThumbRX < run.rx_low)
		run.rx_low = g_state.Gamepad.sThumbRX;
	if (g_state.Gamepad.sThumbRX > run.rx_high)
		run.rx_high = g_state.Gamepad.sThumbRX;
	if (g_state.Gamepad.sThumbRY < run.ry_low)
		run.ry_low = g_state.Gamepad.sThumbRY;
	if (g_state.Gamepad.sThumbRY > run.ry_high)
		run.ry_high = g_state.Gamepad.sThumbRY;
	if (run.length < KEY_SAMPLE_CAPACITY)
	{
		rx_values[run.length] = g_state.Gamepad.sThumbRX;
		ry_values[run.length] = g_state.Gamepad.sThumbRY;
	}
	run.length++;
	run.rx_middle = rx_values[run.length / 2];
	run.ry_middle = ry_values[run.length / 2];
	return true;
}

/* Compare the two ports on every read while the scripts play their
   matching steps. mirrored is the number of matching script steps.
   reads counts pairs of reads, one from each port. Stop after those
   steps and three consecutive pairs with nothing held, or at 600 pairs. */
static void keys_with_twins(HANDLE script_pad, unsigned long mirrored, int &reads)
{
	struct port_window_status status;
	/* a frame every 10 ms; after each, one read of the gamepad script's
	   port and one of the window's, as the game reads every port in a pass */
	int differing = 0, held_reads = 0, quiet = 0;
	unsigned int seen = 0;
	bool both_triggers = false, a_with_left_stick_up = false;
	while (reads < 600)
	{
		XINPUT_STATE pad, keys;
		present_test_frame();
		bool pad_read = read_pad(script_pad);
		pad = g_state;
		bool keys_read = read_pad(g_pad);
		keys = g_state;
		reads++;
		keys_state_line(reads, keys);
		if (!pad_read || !keys_read || !keys_same(pad, keys))
		{
			if (differing++ < 6)
			{
				printf("NOTE keys: read %d differs: the gamepad script's port ", reads);
				print_pad_state(pad);
				printf(", the window's ");
				print_pad_state(keys);
				printf("\n");
			}
		}
		unsigned int signature = keys_signature(keys);
		if (signature)
			held_reads++;
		seen |= signature;
		if ((signature & RUN_BOTH_TRIGGERS) == RUN_BOTH_TRIGGERS)
			both_triggers = true;
		if ((signature & RUN_A) && (signature & RUN_LEFT_STICK_UP))
			a_with_left_stick_up = true;
		port_window_read_status(&status);
		quiet = signature == 0 && keys_signature(pad) == 0 ? quiet + 1 : 0;
		if (status.key_script_made >= mirrored && quiet >= 3)
			break;
		window_test_advance(10000);
	}
	printf("NOTE keys: %d reads of each port while the mirrored steps ran, %d of them with something held\n", reads,
		held_reads);
	TEST_CHECK("keys", "every read of the two ports gave the game the same state: the gamepad script's presses and "
		"the key script's keys through the default map", differing == 0 && held_reads >= 60);
	TEST_CHECK("keys", "the keys reached each of the pad's eight digital buttons", (seen & RUN_DIGITAL) == RUN_DIGITAL);
	TEST_CHECK("keys", "and each of its eight analog buttons, at 255", (seen & RUN_ANALOG) == RUN_ANALOG);
	TEST_CHECK("keys", "and both ends of each stick axis", (seen & RUN_DIRECTIONS) == RUN_DIRECTIONS);
	TEST_CHECK("keys", "and two at once: both triggers, and A with the left stick up", both_triggers && a_with_left_stick_up);
}

/* Return true if the run exists and has the expected signature and number of reads. */
static bool run_is(int index, unsigned int signature, int least, int most)
{
	if (index >= g_key_run_count)
		return false;
	const keys_run &run = g_key_runs[index];
	return run.signature == signature && run.length >= least && run.length <= most;
}

/* Report each run and check the mouse, wheel and button presses in script order. */
static void check_key_runs(bool all_steps_made)
{
	/* The first nine runs are timed in reads. The final B press is timed in seconds. */
	const bool have_first_nine = g_key_run_count >= 9;
	for (int i = 0; i < g_key_run_count; i++)
	{
		const keys_run &run = g_key_runs[i];
		printf("NOTE keys: run %d: signature %08x for %d reads, the right stick in its middle read %d, %d (over the "
			"run %d to %d, %d to %d)\n", i + 1, run.signature, run.length, run.rx_middle, run.ry_middle,
			run.rx_low, run.rx_high, run.ry_low, run.ry_high);
	}
	TEST_CHECK("keys", "the script made every step it read", all_steps_made);
	/* the mouse at 500 pixels a second to the right: the right stick's x at
	   the dead zone and half the travel past it (9000 + 0.5 x 23767) */
	TEST_CHECK("keys", "the mouse at 500 pixels a second to the right: the right stick right, half its travel past "
		"the game's dead zone, for the ten reads and no more than two after", have_first_nine &&
		run_is(0, RUN_RIGHT_STICK_RIGHT, 9, 12) && keys_near(g_key_runs[0].rx_middle, 20883));
	TEST_CHECK("keys", "the mouse at 250 pixels a second up: the right stick up, a quarter of its travel past the "
		"dead zone", have_first_nine &&
		run_is(1, RUN_RIGHT_STICK_UP, 9, 12) && keys_near(g_key_runs[1].ry_middle, 14941));
	/* The script supplies motion up to the sampling instant. Every read
	   should give the same speed throughout each run, even on a busy host.
	   The expected values are 9000 plus half or a quarter of 23767, truncated. */
	TEST_CHECK("keys", "every read of the mouse's two runs gave the same speed, the first and the last too: 20883 "
		"to the right, then 14941 up", have_first_nine &&
		g_key_runs[0].rx_low == 20883 && g_key_runs[0].rx_high == 20883 &&
		g_key_runs[0].ry_low == 0 && g_key_runs[0].ry_high == 0 &&
		g_key_runs[1].ry_low == 14941 && g_key_runs[1].ry_high == 14941 &&
		g_key_runs[1].rx_low == 0 && g_key_runs[1].rx_high == 0);

	TEST_CHECK("keys", "a notch of the wheel up, then one down: Y for two reads each", have_first_nine &&
		run_is(2, RUN_Y, 2, 2) && run_is(3, RUN_Y, 2, 2));

	TEST_CHECK("keys", "the map's second keys: enter A, backspace B, R X, C the left stick pressed, Z the right, "
		"each for its two reads", have_first_nine &&
		run_is(4, RUN_A, 2, 2) && run_is(5, RUN_B, 2, 2) && run_is(6, RUN_X, 2, 2) &&
		run_is(7, PAD_LEFT_STICK, 2, 2) && run_is(8, PAD_RIGHT_STICK, 2, 2));

	TEST_CHECK("keys", "a press timed and held in seconds (0.3 s after the step before, for 0.2 s): B, for some "
		"reads, and nothing after it", g_key_run_count == 10 && run_is(9, RUN_B, 2, 40));
}

/* Play and check the key script's steps that have no matching step in the
   gamepad script (KEYS_ALONE in test_tools.py). Read only the window's port,
   group the reads into runs and check each run in order. reads goes on from
   the count of keys_with_twins. Stop when every step is made and 40 reads in
   a row have nothing held, at 1400 reads, or after 60 seconds. */
static void keys_without_twins(int &reads)
{
	bool in_run = false, all_steps_made = false;
	int quiet = 0;
	double began = host_seconds(HOST_CLOCK_STEADY);
	while (reads < 1400 && host_seconds(HOST_CLOCK_STEADY) - began < 60.0)
	{
		struct port_window_status status;
		present_test_frame();
		if (!read_pad(g_pad))
			break;
		reads++;
		keys_state_line(reads, g_state);
		unsigned int signature = keys_signature(g_state);
		if (signature)
		{
			if (!keys_add(signature, in_run))
				break;
			in_run = true;
			quiet = 0;
		}
		else
		{
			in_run = false;
			quiet++;
		}
		port_window_read_status(&status);
		all_steps_made = status.key_script_made == (unsigned long)status.key_script_steps;
		if (all_steps_made && quiet >= 40)
			break;
		window_test_advance(10000);
	}
	check_key_runs(all_steps_made);
}

/* Check that scripted keys and mouse buttons give the game the same state as
   a scripted gamepad, then check the key script's remaining steps alone.
   test.py supplies a gamepad script for port 0 and a keyboard and mouse
   script (HALO2_PORT_WINDOW_KEY_SCRIPT) for port 1. Their first steps match
   under the default map. mirrored_text gives the number of these steps. */
static void mode_keys(const char *mirrored_text)
{
	window_test_clock_freeze();
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	enum { EXPECTED_REFUSED_LINES = 9 }; /* KEYS_REFUSED in test_tools.py */
	unsigned long mirrored = decimal_argument(mirrored_text);
	TEST_CHECK("keys", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	TEST_CHECK("keys", "the window read its key script: steps, and the lines it cannot read counted and left out",
		status.key_script_steps > (int)mirrored && status.key_script_refused == EXPECTED_REFUSED_LINES &&
		status.key_script_made == 0);
	TEST_CHECK("keys", "the window takes port 1 beside the gamepad script's port 0", status.port == 1 &&
		status.script_port == 0);
	start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	HANDLE script_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, 0);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("keys", "the game opens both ports", insertions == 3 && script_pad != 0 && g_pad != 0);
	if (!script_pad || !g_pad)
		return;
	int reads = 0;
	keys_with_twins(script_pad, mirrored, reads);
	keys_without_twins(reads);
	TEST_CHECK("keys", "the gamepad script's port stayed at rest through the steps with no twin",
		read_pad(script_pad) && nothing_held());
}

/* Return what the game makes of a stick axis value with its own dead zone
   (input_gamepads.cpp). A value inside the dead zone gives 0. The travel
   past it is stretched to the full range. Only the printed notes use this. */
static int walk_game_sees(int value)
{
	if (value > STICK_DEAD_ZONE)
		return (value - STICK_DEAD_ZONE) * 32767 / (32767 - STICK_DEAD_ZONE);
	if (value < -STICK_DEAD_ZONE)
		return (value + STICK_DEAD_ZONE) * -32768 / (-32768 + STICK_DEAD_ZONE);
	return 0;
}

/* Check each direction, then release and press the walk key again with S and A held. */
static void check_walk_directions(int key, int high, int low)
{
	push_key(key, true);
	TEST_CHECK("walk", "the walk key alone: nothing held", read_pad(g_pad) && nothing_held());
	push_key(KEY_W, true);
	TEST_CHECK("walk", "the walk key with W: the left stick up, part of the way", read_pad(g_pad) &&
		sticks_are(0, high, 0, 0));
	TEST_CHECK("walk", "the same at the next read", read_pad(g_pad) && sticks_are(0, high, 0, 0));
	push_key(KEY_D, true);
	TEST_CHECK("walk", "with W and D: up and right, each axis that part", read_pad(g_pad) &&
		sticks_are(high, high, 0, 0));
	push_key(KEY_W, false);
	push_key(KEY_D, false);
	push_key(KEY_S, true);
	push_key(KEY_A, true);
	TEST_CHECK("walk", "with S and A: down and left, each axis that part", read_pad(g_pad) &&
		sticks_are(low, low, 0, 0));
	push_key(KEY_W, true);
	TEST_CHECK("walk", "W with S: the stick's y centered, A still that part to the left", read_pad(g_pad) &&
		sticks_are(low, 0, 0, 0));
	push_key(KEY_W, false);
	/* the walk key let go and pressed again while the stick's keys stay down */
	push_key(key, false);
	TEST_CHECK("walk", "the walk key up, S and A still down: the stick at its end again", read_pad(g_pad) &&
		sticks_are(-32768, -32768, 0, 0));
	push_key(KEY_RSHIFT, true);
	TEST_CHECK("walk", "the right shift is no walk key: the stick stays at its end", read_pad(g_pad) &&
		sticks_are(-32768, -32768, 0, 0));
	push_key(KEY_RSHIFT, false);
	push_key(key, true);
	TEST_CHECK("walk", "and down again: part of the way again", read_pad(g_pad) && sticks_are(low, low, 0, 0));
	push_key(KEY_S, false);
	push_key(KEY_A, false);
}

/* With the walk key still down, check that only the left stick is affected. */
static void check_other_controls(int key)
{
	push_key(KEY_I, true);
	push_key(KEY_L, true);
	push_key(KEY_SPACE, true);
	push_key(KEY_UP, true);
	push_button(1, true);
	TEST_CHECK("walk", "with the walk key down the right stick's keys keep its end, and the buttons, the pad's "
		"directions and the triggers are as without it", read_pad(g_pad) && sticks_are(0, 0, 32767, 32767) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 255) && g_state.Gamepad.wButtons == PAD_UP);
	push_key(KEY_I, false);
	push_key(KEY_L, false);
	push_key(KEY_SPACE, false);
	push_key(KEY_UP, false);
	push_button(1, false);
	push_key(key, false);
	TEST_CHECK("walk", "every key up: nothing held", read_pad(g_pad) && nothing_held());
}

/* A tap between reads must limit W for just the next read.
   With full travel or no walk binding, W stays at full travel. */
static void check_walk_tap(int key, int high)
{
	push_key(KEY_W, true);
	push_key_tap(key);
	TEST_CHECK("walk", "the walk key tapped between two reads while W is down: that read has the stick part of "
		"the way", read_pad(g_pad) && sticks_are(0, high, 0, 0));
	TEST_CHECK("walk", "and the read after it at its end", read_pad(g_pad) && sticks_are(0, 32767, 0, 0));
	push_key(KEY_W, false);
	read_pad(g_pad);
}

/* Losing focus must release the walk key along with W. */
static void check_walk_focus(int key, int high)
{
	push_key(key, true);
	push_key(KEY_W, true);
	TEST_CHECK("walk", "held: the walk key and W", read_pad(g_pad) && sticks_are(0, high, 0, 0));
	push_window(LIBRARY_FOCUS_LOST);
	TEST_CHECK("walk", "the focus lost: nothing stays held", read_pad(g_pad) && nothing_held());
	push_key(key, false);
	push_key(KEY_W, false);
	push_window(LIBRARY_FOCUS_GAINED);
	push_key(KEY_W, true);
	TEST_CHECK("walk", "the focus back and W alone: the stick at its end (the walk key did not stay down)",
		read_pad(g_pad) && sticks_are(0, 32767, 0, 0));
	push_key(KEY_W, false);
	TEST_CHECK("walk", "all up again", read_pad(g_pad) && nothing_held());
}

/* Check how the walk key limits the left stick through the game's input calls.
   test.py supplies the expected positive axis value and the position of the key to test.
   One map has no walk key.
   HALO2_PORT_WINDOW_WALK scales the travel beyond the dead zone. */
static void mode_walk(const char *value_text, const char *key_text)
{
	const int high = (int)decimal_argument(value_text), key = (int)decimal_argument(key_text);
	const int low = high == 32767 ? -32768 : -high;
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	read_pad(g_pad);
	printf("NOTE walk: a held key of the left stick must give %d (the game's dead zone makes that %d of 32767) with "
		"the walk key, position %d, down\n", high, walk_game_sees(high), key);

	check_walk_directions(key, high, low);
	check_other_controls(key);
	check_walk_tap(key, high);
	check_walk_focus(key, high);

	/* what the game makes of it: its own dead zone gives the part asked for */
	printf("NOTE walk: the game's dead zone makes %d and %d of the two directions\n", walk_game_sees(high),
		walk_game_sees(low));
}

/* Checks that a missing gamepad or key script reserves no port and the
   window's gamepad alone appears on the first port. */
static void mode_script_missing()
{
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	TEST_CHECK("script-missing", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("script-missing", "the window takes port 0, no port is left to a script, and only the window's "
		"gamepad comes", status.port == 0 && status.script_port == -1 && insertions == 1 && removals == 0);
}

/* Check the custom map that test.py gives in HALO2_PORT_WINDOW_MAP
   (MAP_LINES in test.py). The last keyboard line for Linux replaces the
   earlier one and the default map. */
static void mode_map()
{
	window_test_clock_freeze();
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key(KEY_K, true);
	TEST_CHECK("map", "the last keyboard line rules: K is A", read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_K, false);
	push_key(KEY_SPACE, true);
	push_key(KEY_W, true);
	TEST_CHECK("map", "keys the line does not bind do nothing (space, W)", read_pad(g_pad) && nothing_held());
	push_key(KEY_SPACE, false);
	push_key(KEY_W, false);
	push_key(KEY_ENTER, true);
	push_key(KEY_RIGHT, true);
	TEST_CHECK("map", "enter is start, the right arrow the left stick's right half", read_pad(g_pad) &&
		g_state.Gamepad.wButtons == PAD_START && sticks_are(32767, 0, 0, 0));
	push_key(KEY_ENTER, false);
	push_key(KEY_RIGHT, false);
	push_key(KEY_C, true);
	TEST_CHECK("map", "a key by its position number (key6, C) is B", read_pad(g_pad) &&
		analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	push_key(KEY_C, false);
	push_button(5, true);
	TEST_CHECK("map", "the fifth mouse button is the right trigger", read_pad(g_pad) &&
		analog_is(0, 0, 0, 0, 0, 0, 0, 255));
	push_button(5, false);
	present_test_frame();
	window_test_advance(30000);
	push_motion(0, 20);
	present_test_frame();
	TEST_CHECK("map", "mousey~: the mouse's y turned round (down is up)", read_pad(g_pad) &&
		g_state.Gamepad.sThumbRY > STICK_DEAD_ZONE && g_state.Gamepad.sThumbRX == 0);
}

/* Check the changes in CHANGES from test_tools.py. F pulls the left
   trigger, V presses White and the right mouse button presses the right
   stick. Each changed control loses its old bindings. The middle mouse
   button now does nothing. Unaffected controls keep their defaults. */
static void mode_changes()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key(KEY_F, true);
	push_key(KEY_V, true);
	push_button(3, true);
	TEST_CHECK("map", "changes: the two keys and the mouse button do what the line says, and not what they did",
		read_pad(g_pad) &&
		analog_is(0, 0, 0, 0, 0, 255, 255, 0) && g_state.Gamepad.wButtons == PAD_RIGHT_STICK);
	push_key(KEY_F, false);
	push_key(KEY_V, false);
	push_button(3, false);
	push_button(2, true);
	TEST_CHECK("map", "changes: the middle mouse button, which had the right stick, does nothing", read_pad(g_pad) &&
		nothing_held());
	push_button(2, false);
	push_key(KEY_SPACE, true);
	push_key(KEY_W, true);
	push_button(1, true);
	TEST_CHECK("map", "changes: what the line does not name is as it was", read_pad(g_pad) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 255) && sticks_are(0, 32767, 0, 0));
	reported_screen = PORT_WINDOW_MENU;
	port_window_report_input_mode(0, 1);
	TEST_CHECK("map", "held keys and a click do not choose on entering a menu", read_pad(g_pad) && nothing_held());
	push_key(KEY_F, true);
	TEST_CHECK("map", "F chooses in menus instead of pulling the trigger",
		read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	port_window_report_input_mode(0, 0);
	TEST_CHECK("map", "returning to play lets all three keys and the mouse go", read_pad(g_pad) && nothing_held());
}

/* Check a custom map from the file that HALO2_PORT_WINDOW_MAP_FILE names
   (MAP_FILE_LINES in test.py). */
static void mode_map_file()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key(KEY_A, true);
	TEST_CHECK("map", "a map file's keyboard line: A (the key) is X", read_pad(g_pad) &&
		analog_is(0, 0, 255, 0, 0, 0, 0, 0));
	push_key(KEY_A, false);
	push_key(KEY_E, true);
	TEST_CHECK("map", "the file's last keyboard line replaces its first and the default (E binds nothing)",
		read_pad(g_pad) && nothing_held());
}

/* Linux event types and button codes for the pipe that stands in for a gamepad. */
enum { EVDEV_SYNC = 0, EVDEV_KEY = 1, EVDEV_REPORT = 0, EVDEV_A = 0x130, EVDEV_B = 0x131 };

/* Write one input event for the event device backend. Only the timestamp
   fields grow when the host has eight-byte longs. */
static void send_pad_event(int fd, unsigned short type, unsigned short code, int value)
{
	struct { unsigned long seconds, microseconds; unsigned short type, code; int value; } event;
	test_fill(&event, 0, sizeof(event));
	event.type = type;
	event.code = code;
	event.value = value;
	host_write(fd, &event, sizeof(event));
}

/* Report a press of A to the Linux event device backend. */
static void send_pad_a_down(int fd)
{
	send_pad_event(fd, EVDEV_KEY, EVDEV_A, 1);
	send_pad_event(fd, EVDEV_SYNC, EVDEV_REPORT, 0);
}

/* Wait for the gamepad's A and the keyboard's B to appear on their shared port. */
static bool wait_for_both_buttons()
{
	for (int i = 0; i < 2000; i++)
	{
		if (read_pad(g_pad) && analog_is(255, 255, 0, 0, 0, 0, 0, 0))
			return true;
		Sleep(1);
	}
	return false;
}

/* Check that a key restores the keyboard's port after a fourth gamepad
   briefly shares it. Two more gamepads take the last free ports. The
   fourth connects and disconnects before the next key press, as a
   gamepad with a loose connection can do while a level loads. The test
   waits for the removal and reads the port again after a key press. */
static void beside_passing()
{
	int fds[3][2], taken = 0;
	DWORD insertions, removals = 0;
	for (int i = 0; i < 3; i++)
	{
		host_pipe(fds[i]);
		taken += port_evdev_attach(fds[i][0]) == (i + 2) % 4;
	}
	host_close(fds[2][1]);
	/* Other ports may change too. Wait for port 0. */
	for (int i = 0; i < 2000 && !(removals & 1); i++)
	{
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
		if (!(removals & 1))
			Sleep(1);
	}
	TEST_CHECK("beside", "a fourth gamepad comes into the keyboard's port and goes", taken == 3 && (removals & 1) != 0);
	push_key(KEY_Q, true);
	bool answered = false;
	for (int i = 0; i < 300 && !answered; i++)
	{
		present_test_frame();
		answered = read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0);
		Sleep(10);
	}
	TEST_CHECK("beside", "the next key brings the keyboard back", answered);
	push_key(KEY_Q, false);
}

static void mode_beside()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	/* the first press is the keyboard's, so it stays the first gamepad (port/runtime/input.c) */
	push_key(KEY_SPACE, true);
	read_pad(g_pad);
	push_key(KEY_SPACE, false);
	read_pad(g_pad);
	int fds[2];
	host_pipe(fds);
	int pad_port = port_evdev_attach(fds[0]);
	TEST_CHECK("beside", "a gamepad of the event-device backend takes the next port", pad_port == 1);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("beside", "the game sees it and opens it", (insertions & 2) != 0 && pad != 0);
	send_pad_a_down(fds[1]);
	bool seen = false;
	for (int i = 0; i < 2000 && !seen; i++)
	{
		seen = read_pad(pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_a] == 255;
		if (!seen)
			Sleep(1);
	}
	TEST_CHECK("beside", "the gamepad's A reaches its port", seen);
	TEST_CHECK("beside", "the keyboard's port does not see it", read_pad(g_pad) && nothing_held());
	push_key(KEY_Q, true);
	TEST_CHECK("beside", "the keyboard's Q reaches the keyboard's port", read_pad(g_pad) &&
		analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	TEST_CHECK("beside", "the gamepad's port keeps its own state", read_pad(pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_Q, false);
	read_pad(g_pad);
	beside_passing();
}

/* four gamepads that are on before the window opens: none of the four ports is left, and
   the keyboard plays beside the fourth gamepad, as when that one comes last */
static void mode_beside_four()
{
	int fds[4][2], taken = 0;
	start_input();
	for (int i = 0; i < 4; i++)
	{
		host_pipe(fds[i]);
		taken += port_evdev_attach(fds[i][0]) == i;
	}
	TEST_CHECK("beside-four", "four gamepads take the four ports", taken == 4);
	if (!open_window_and_pad(3))
		return;
	HANDLE first = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, 0);
	push_key(KEY_Q, true);
	TEST_CHECK("beside-four", "a key is the fourth player's", read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	TEST_CHECK("beside-four", "and nobody else's", first != 0 && read_pad(first) && nothing_held());
	send_pad_a_down(fds[3][1]);
	TEST_CHECK("beside-four", "the fourth gamepad's button is read beside the key", wait_for_both_buttons());
	push_key(KEY_Q, false);
	TEST_CHECK("beside-four", "and stays when the key is let go", read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
}

/* Check that HALO2_PORT_WINDOW_PLAYER=first lets the keyboard and the
   first gamepad control one player when the keyboard connects first.
   A wheel notch must last two reads even when the gamepad changes
   between reads. When the gamepad disconnects, a read fails.
   A key reconnects the port. Moving the mouse alone leaves it empty. */
static void mode_beside_first()
{
	window_test_clock_freeze();
	start_input();
	if (!open_window_and_pad(0))
		return;
	int fds[2];
	host_pipe(fds);
	TEST_CHECK("beside-first", "a gamepad that comes gets the keyboard's port", port_evdev_attach(fds[0]) == 0);
	push_key(KEY_Q, true);
	send_pad_a_down(fds[1]);
	TEST_CHECK("beside-first", "the game reads the gamepad's A and the keyboard's Q from the one port",
		wait_for_both_buttons());
	push_key(KEY_Q, false);
	TEST_CHECK("beside-first", "a key let go leaves the gamepad's button held", read_pad(g_pad) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	/* the gamepad says something new between any two reads: the window
	   still knows that the game has read what the window gave */
	push_wheel(1);
	bool notch[4];
	for (int i = 0; i < 4; i++)
	{
		notch[i] = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 255;
		send_pad_event(fds[1], EVDEV_KEY, EVDEV_B, 1 - i % 2); /* its B down, up */
		send_pad_event(fds[1], EVDEV_SYNC, EVDEV_REPORT, 0);
		/* Another game read would spend a wheel step. Wait for the
		   backend to publish an unread state instead. */
		for (int poll = 0; poll < 10000 && port_gamepad_state_read(0); poll++)
			Sleep(1);
		TEST_CHECK("beside-first", "the gamepad changed between reads", !port_gamepad_state_read(0));
	}
	TEST_CHECK("beside-first", "a notch of the wheel is Y for two reads, whatever the gamepad does between them",
		notch[0] && notch[1] && !notch[2] && !notch[3]);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	host_close(fds[1]);
	/* Here the first removal must be port 0 alone. Check it as soon as it arrives. */
	for (int i = 0; i < 2000 && removals == 0; i++)
	{
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
		if (removals == 0)
			Sleep(1);
	}
	TEST_CHECK("beside-first", "the gamepad pulled out empties the port, so the game asks for it",
		removals == 1 && !read_pad(g_pad));
	/* a desk that was bumped is no answer to the game's question */
	window_test_advance(30000);
	push_motion(-3, 0);
	present_test_frame();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("beside-first", "the mouse moved without a button leaves the port empty",
		insertions == 0 && !read_pad(g_pad));
	window_test_advance(30000);              /* (its speed is over at the next sample) */
	present_test_frame();
	XInputClose(g_pad);
	push_key(KEY_Q, true);
	present_test_frame();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("beside-first", "a key plugs the port in again, and the game reads it", insertions == 1 && g_pad != 0 &&
		read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	push_key(KEY_Q, false);
	TEST_CHECK("beside-first", "and reads it let go", read_pad(g_pad) && nothing_held());
}
