/* port/window/window_test_windows_input.h tests how Windows keyboard
   and mouse input reaches the game's gamepad in window_test_windows.c.

   Start at mode_input for the default bindings, taps, mouse and focus.
   See mode_walk for the walk key and mode_changes for custom bindings.
   mode_keys runs a keyboard and mouse script. mode_script checks how
   the window shares gamepad ports with a gamepad script. */

/* Give the test's window the keyboard focus if it lacks it. Then present a
   frame so the window processes the change before the next read. If note is
   not NULL, write it to the results before the focus changes. */
static void focus_test_window(const char *note)
{
	if (system_get_focus() == test_window)
		return;
	if (note)
		test_line("NOTE", "focus", note);
	system_set_focus(test_window);
	present_test_frame();
}

static void input_keys(void)
{
	/* keys, by their scan codes; each read sees the waiting messages handled */
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_D, 1, 0);
	read_pad();
	test_check("keyboard", "W and D: the left stick up and right, at the read (no frame between)",
		sticks_are(32767, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_S, 1, 0);
	post_key(SCAN_A, 1, 0);
	read_pad();
	test_check("keyboard", "S and A: down and left", sticks_are(-32768, -32768, 0, 0));
	post_key(SCAN_S, 0, 0);
	post_key(SCAN_A, 0, 0);
	read_pad();
	test_check("keyboard", "every key up: nothing held", nothing_held());
	post_key(SCAN_SPACE, 1, 1);
	read_pad();
	test_check("keyboard", "a key message marked as a repeat of a held key is left out", nothing_held());
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_E, 1, 0);
	post_key(SCAN_1, 1, 0);
	read_pad();
	test_check("keyboard", "space, Q, E, 1: A, B, X, Y at 255", analog_is(255, 255, 255, 255, 0, 0, 0, 0));
	post_key(SCAN_SPACE, 0, 0);
	post_key(SCAN_Q, 0, 0);
	post_key(SCAN_E, 0, 0);
	post_key(SCAN_1, 0, 0);
	post_key(SCAN_G, 1, 0);
	post_key(SCAN_F, 1, 0);
	read_pad();
	test_check("keyboard", "G and F: black and white", analog_is(0, 0, 0, 0, 255, 255, 0, 0));
	post_key(SCAN_G, 0, 0);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_UP, 1, 0);
	post_key(SCAN_LEFT, 1, 0);
	post_key(SCAN_ESCAPE, 1, 0);
	post_key(SCAN_TAB, 1, 0);
	post_key(SCAN_LEFT_CONTROL, 1, 0);
	read_pad();
	test_check("keyboard", "up and left arrows (extended codes), escape, tab, left control: the pad's up and left, "
		"start, back, the left stick's press",
		test_pad.buttons == (PAD_UP | PAD_LEFT | PAD_START | PAD_BACK | PAD_LEFT_STICK));
	post_key(SCAN_UP, 0, 0);
	post_key(SCAN_LEFT, 0, 0);
	post_key(SCAN_ESCAPE, 0, 0);
	post_key(SCAN_TAB, 0, 0);
	post_key(SCAN_LEFT_CONTROL, 0, 0);
	post_key(SCAN_DOWN, 1, 0);
	post_key(SCAN_RIGHT, 1, 0);
	read_pad();
	test_check("keyboard", "down and right arrows: the pad's down and right", test_pad.buttons == (PAD_DOWN | PAD_RIGHT));
	post_key(SCAN_DOWN, 0, 0);
	post_key(SCAN_RIGHT, 0, 0);
	read_pad();
	test_check("keyboard", "all up again", nothing_held());
}

static void input_taps(void)
{
	post_key_tap(SCAN_SPACE);
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, 0);
	read_pad();
	test_check("keyboard", "a key and a button tapped between two reads still read as held at the next one",
		analog_is(255, 0, 0, 0, 0, 0, 0, 255));
	read_pad();
	test_check("keyboard", "and as let go at the read after it", nothing_held());
	/* After half a second without a gamepad read, a frame also supplies
	   the gamepad state. The next read must still see the tap. */
	test_sleep(600);
	post_key_tap(SCAN_Q);
	present_test_frame();
	read_pad();
	test_check("keyboard", "a tap a frame's events handed over while the reads had paused is still held at the next "
		"read", analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	read_pad();
	test_check("keyboard", "and let go at the read after that", nothing_held());
}

/* Check which presses and releases between two reads reach the game. Two
   taps must give two presses. A key let go for no time must stay held.
   A key let go for 80 ms must read as let go once. */
static void input_presses(void)
{
	enum { DISTINCT_PRESS_MS = 80 };
	const double retry_after_seconds = 0.010;
	/* One letter for each read: D for held, a dot for nothing held and
	   ? for anything else. The bounce test writes a dot for both of the
	   last two. */
	char found[5];
	int i;
	/* Separate the taps by 80 ms so their message timestamps show two
	   distinct presses even if the window handles them together. The window
	   can ignore a release shorter than 33 ms as a worn contact
	   (PORT_WINDOW_GAP in window_player.c). */
	for (i = 0; i < 2; i++)
	{
		post_key_tap(SCAN_W);
		post_key_tap(SCAN_Q);
		system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
		system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, 0);
		test_sleep(DISTINCT_PRESS_MS);
	}
	for (i = 0; i < 5; i++)
	{
		read_pad();
		found[i] = nothing_held() ? '.' :
			test_pad.left_y == 32767 && analog_is(0, 255, 0, 0, 0, 0, 0, 255) ? 'D' : '?';
	}
	test_check("keyboard", "a key of a stick, a key of a button and a mouse button tapped twice between two reads: two "
		"presses, with a read between them that has all three let go",
		memcmp(found, "D.D..", 5) == 0);
	/* Simulate contact bounce by releasing and pressing Q immediately.
	   Retry if posting the two messages takes 10 ms or more. Then try
	   an 80 ms release, which must appear in one gamepad read. */
	post_key(SCAN_Q, 1, 0);
	read_pad();
	for (i = 0; i < 20; i++)
	{
		double began = test_now(), took;
		post_key(SCAN_Q, 0, 0);
		post_key(SCAN_Q, 1, 0);
		took = test_now() - began;
		for (int sample = 0; sample < 2; sample++)
		{
			read_pad();
			found[sample] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : '.';
		}
		if (took < retry_after_seconds)
			break;
	}
	test_check("keyboard", "a held key let go for no time (a worn contact) is held at every read",
		memcmp(found, "DD", 2) == 0);
	post_key(SCAN_Q, 0, 0);
	test_sleep(DISTINCT_PRESS_MS);
	post_key(SCAN_Q, 1, 0);
	for (i = 0; i < 3; i++)
	{
		read_pad();
		found[i] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : nothing_held() ? '.' : '?';
	}
	test_check("keyboard", "let go for 80 ms and pressed again between two reads it is let go for one read",
		memcmp(found, ".DD", 3) == 0);
	post_key(SCAN_Q, 0, 0);
	read_pad();
}

static void input_mouse(void)
{
	int first, second, third, presses, previous, i;
	/* the mouse's buttons and wheel */
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	system_post(test_window, PORT_SYSTEM_RIGHT_DOWN, 0, 0);
	system_post(test_window, PORT_SYSTEM_MIDDLE_DOWN, 0, 0);
	read_pad();
	test_check("mouse", "left and right buttons: the right and left triggers; the middle: the right stick's press",
		analog_is(0, 0, 0, 0, 0, 0, 255, 255) && test_pad.buttons == PAD_RIGHT_STICK);
	system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, 0);
	system_post(test_window, PORT_SYSTEM_RIGHT_UP, 0, 0);
	system_post(test_window, PORT_SYSTEM_MIDDLE_UP, 0, 0);
	read_pad();
	test_check("mouse", "the buttons up: nothing held", nothing_held());
	post_wheel(TEST_WHEEL_NOTCH);
	read_pad();
	first = test_pad.analog[PAD_Y] == 255;
	read_pad();
	second = test_pad.analog[PAD_Y] == 255;
	read_pad();
	third = test_pad.analog[PAD_Y] == 0;
	test_check("mouse", "a wheel notch: Y held for two reads, then let go", first && second && third);
	post_wheel(-2 * TEST_WHEEL_NOTCH);
	presses = previous = 0;
	for (i = 0; i < 12; i++)
	{
		int now;
		read_pad();
		now = test_pad.analog[PAD_Y] == 255;
		if (now && !previous)
			presses++;
		previous = now;
	}
	test_check("mouse", "two notches the other way: two presses of Y", presses == 2);
}

/* Return true when W pushes the left stick up and the left mouse button pulls the right trigger. */
static int w_and_left_held(void)
{
	return test_pad.left_y == 32767 && test_pad.analog[PAD_RIGHT_TRIGGER] == 255;
}

static void input_focus(void)
{
	struct port_window_status status;
	char text[200];
	/* the focus lost lets go of everything; back, the capture again */
	post_key(SCAN_W, 1, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	read_pad();
	test_check("focus", "held: W and the left button", w_and_left_held());
	system_set_focus(NULL);
	read_pad();
	port_window_read_status(&status);
	test_check("focus", "the focus lost: nothing stays held, the capture let go", nothing_held() &&
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0);
	post_key(SCAN_W, 0, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, 0);
	system_set_focus(test_window);
	read_pad();
	port_window_read_status(&status);
	test_check("focus", "the focus back: the capture held again", status.focused == 1 && status.captured == 1);
	snprintf(text, sizeof(text), "events handled %lu, reads %lu, states given %lu", status.events, status.reads,
		test_pad.given);
	test_line("NOTE", "input", text);
}

/* keys, taps, the mouse, the wheel and the focus, in that order in one run */
static void mode_input(void)
{
	struct port_window_status status;
	if (!present_test_frame())
	{
		test_check("gamepad", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("gamepad", "the window plugs the keyboard and mouse into the port the runtime gives it, once",
		test_window != NULL && status.port == 0 && test_pad.claims == 1);
	test_check("gamepad", "the window gives the runtime its call before a read, for its own port alone",
		status.before_read == 1 && test_pad.before_read != NULL && test_pad.calls_elsewhere == 0);
	if (!test_window || !test_pad.before_read)
		return;
	read_pad();
	test_check("gamepad", "a new keyboard gamepad reads nothing held", test_pad.given > 0 && nothing_held());

	focus_test_window("the new window did not have the focus; the test gives it");
	port_window_read_status(&status);
	test_check("focus", "the focused window asks for the mouse's capture and the backend holds it",
		status.focused == 1 && status.capture_wanted == 1 && status.captured == 1);
	input_keys();
	input_taps();
	input_presses();
	input_mouse();
	input_focus();
}

/* Check that the gamepad script gets port 0 and the window sends
   its gamepad state only to port 1. wine_test.py sets
   HALO2_PORT_GAMEPAD_SCRIPT to the script's Windows path. */
static void mode_script(void)
{
	struct port_window_status status;
	int i;
	test_check("script", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	test_check("script", "the script's file is found by its Windows path: port 0 plugged in for the script, the "
		"window in port 1", status.port == 1 && status.script_port == 0 &&
		test_pad.plugged == ((1u << 0) | (1u << 1)) && test_pad.claims == 1 && test_pad.port == 1);
	for (i = 0; i < 10; i++)
	{
		present_test_frame();
		read_pad();
	}
	test_check("script", "the window gives its state to its own port after frames and before reads, never to the "
		"script's", test_pad.given >= 10 && test_pad.given_elsewhere == 0);
}

/* Run the same keyboard and mouse script as the Linux test. Write one
   STATE line per gamepad read. Stop once all steps have run and 40
   consecutive reads show nothing held, or after 1400 reads.
   When Linux results are available, wine_test.py compares the two
   runs through the last step timed by read count. It always checks
   the final press, timed in seconds, separately. The nine lines that the
   window must refuse are KEYS_REFUSED in test_tools.py. */
static void mode_keys(void)
{
	enum { EXPECTED_REFUSED_LINES = 9 };
	struct port_window_status status;
	int reads = 0, quiet = 0, held = 0;
	test_check("keys", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	test_check("keys", "the window read the key script by its Windows path: its steps, and the nine lines it "
		"cannot read left out", status.key_script_steps > 0 &&
		status.key_script_refused == EXPECTED_REFUSED_LINES && status.key_script_made == 0 && status.port == 0);
	if (!test_pad.before_read)
	{
		test_check("keys", "the runtime calls the window before each read of its port", 0);
		return;
	}
	while (reads < 1400)
	{
		present_test_frame();
		read_pad();
		reads++;
		fprintf(test_out, "STATE %d %04x %02x%02x%02x%02x%02x%02x%02x%02x %d %d %d %d\n", reads, test_pad.buttons,
			test_pad.analog[0], test_pad.analog[1], test_pad.analog[2], test_pad.analog[3], test_pad.analog[4],
			test_pad.analog[5], test_pad.analog[6], test_pad.analog[7], test_pad.left_x, test_pad.left_y,
			test_pad.right_x, test_pad.right_y);
		if (nothing_held())
			quiet++;
		else
			quiet = 0, held++;
		port_window_read_status(&status);
		if (status.key_script_made == (unsigned long)status.key_script_steps && quiet >= 40)
			break;
		test_sleep(10);
	}
	fflush(test_out);
	test_check("keys", "the script made every step it read, and the reads saw keys held", status.key_script_made ==
		(unsigned long)status.key_script_steps && held >= 100);
	test_check("keys", "every read went through the window's call before it", status.reads == (unsigned long)reads);
}

/* Check that the first frame opens the window for the walk test. */
static int walk_window_opens(void)
{
	if (!present_test_frame())
	{
		test_check("walk", "the window opens", 0);
		return 0;
	}
	return 1;
}

/* Check that the window claims port 0 and registers its call before a read. */
static void walk_window_registers_port_zero(void)
{
	struct port_window_status status;
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("walk", "the window opens with its keyboard and mouse in port 0 and its call before a read",
		test_window != NULL && status.port == 0 && test_pad.before_read != NULL);
}

/* Open and focus the window, then read the gamepad once before pressing any keys.
   Return 1 if the first frame is shown, the test finds the window and the
   window registers its call before a read. Otherwise return 0.
   Report high as the expected positive stick value while walking. */
static int prepare_walk(int high)
{
	char text[200];
	if (!walk_window_opens())
		return 0;
	walk_window_registers_port_zero();
	if (!test_window || !test_pad.before_read)
		return 0;
	focus_test_window(NULL);
	read_pad();
	snprintf(text, sizeof(text), "a held key of the left stick must give %d with the walk key down", high);
	test_line("NOTE", "walk", text);
	return 1;
}

/* Check that pressing left Shift alone leaves the gamepad idle. */
static void left_shift_alone_leaves_pad_idle(void)
{
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "left shift alone: nothing held", nothing_held());
}

/* Check how far W pushes the left stick with left Shift held. */
static void left_shift_with_w_walks_forward(int high)
{
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "left shift with W: the left stick up, part of the way", sticks_are(0, high, 0, 0));
}

/* Check that a repeat message for the held Shift key leaves the stick in place. */
static void repeated_shift_keeps_walking(int high)
{
	post_key(SCAN_LEFT_SHIFT, 1, 1);
	read_pad();
	test_check("walk", "the same at the next read, after the held shift's repeated key message",
		sticks_are(0, high, 0, 0));
}

/* Check that W and D each move their axis by the full walking distance. */
static void w_and_d_walk_up_right(int high)
{
	post_key(SCAN_D, 1, 0);
	read_pad();
	test_check("walk", "with W and D: up and right, each axis that part", sticks_are(high, high, 0, 0));
}

/* Check both negative axes with S and A held. */
static void s_and_a_walk_down_left(int low)
{
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_S, 1, 0);
	post_key(SCAN_A, 1, 0);
	read_pad();
	test_check("walk", "with S and A: down and left, each axis that part", sticks_are(low, low, 0, 0));
}

/* Check that releasing left Shift sends both axes to their ends with S and A still held. */
static void releasing_left_shift_restores_full_travel(void)
{
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "left shift up, S and A still down: the stick at its end again",
		sticks_are(-32768, -32768, 0, 0));
}

/* Check that right Shift leaves both axes at their ends. */
static void right_shift_keeps_full_travel(void)
{
	post_key(SCAN_RIGHT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "the right shift is not the walk key: the stick stays at its end",
		sticks_are(-32768, -32768, 0, 0));
}

/* Check that switching back to left Shift restores the walking distance. */
static void pressing_left_shift_again_resumes_walking(int low)
{
	post_key(SCAN_RIGHT_SHIFT, 0, 0);
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "left shift down again: part of the way again", sticks_are(low, low, 0, 0));
	post_key(SCAN_S, 0, 0);
	post_key(SCAN_A, 0, 0);
}

/* Check that the walk key affects only the left stick. */
static void walking_leaves_other_controls_unchanged(void)
{
	post_key(SCAN_I, 1, 0);
	post_key(SCAN_L, 1, 0);
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_UP, 1, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	read_pad();
	test_check("walk", "with left shift down the right stick's keys keep its end, and the buttons, the pad's "
		"directions and the triggers are as without it", sticks_are(0, 0, 32767, 32767) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 255) && test_pad.buttons == PAD_UP);
}

/* Check that releasing the keys and mouse button clears the gamepad. */
static void releasing_all_controls_leaves_pad_idle(void)
{
	post_key(SCAN_I, 0, 0);
	post_key(SCAN_L, 0, 0);
	post_key(SCAN_SPACE, 0, 0);
	post_key(SCAN_UP, 0, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, 0);
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "every key up: nothing held", nothing_held());
}

/* Check that a tap of left Shift between reads counts at the next read, as any key tap does. */
static void shift_tap_walks_on_next_read(int high)
{
	post_key(SCAN_W, 1, 0);
	post_key_tap(SCAN_LEFT_SHIFT);
	read_pad();
	test_check("walk", "left shift tapped between two reads while W is down: that read has the stick part of the "
		"way", sticks_are(0, high, 0, 0));
}

/* Check that W pushes the stick to its end again one read after the tap. */
static void second_read_after_tap_has_full_travel(void)
{
	read_pad();
	test_check("walk", "and the read after it at its end", sticks_are(0, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	read_pad();
}

/* Check that the player is walking just before the window loses focus. */
static void held_shift_and_w_walk_before_focus_loss(int high)
{
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "held: left shift and W", sticks_are(0, high, 0, 0));
}

/* Check that losing focus releases the held controls. */
static void losing_focus_releases_all_controls(void)
{
	system_set_focus(NULL);
	read_pad();
	test_check("walk", "the focus lost: nothing stays held", nothing_held());
}

/* Check that the walk key has cleared by pressing W alone after focus returns. */
static void w_has_full_travel_after_focus_returns(void)
{
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	post_key(SCAN_W, 0, 0);
	system_set_focus(test_window);
	read_pad();
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "the focus back and W alone: the stick at its end (the walk key did not stay down)",
		sticks_are(0, 32767, 0, 0));
}

/* Check that releasing W clears the gamepad again. */
static void releasing_w_leaves_pad_idle(void)
{
	post_key(SCAN_W, 0, 0);
	read_pad();
	test_check("walk", "all up again", nothing_held());
}

/* Check that only left Shift activates walking and that it affects only
   the left stick. Each check continues with the keys held by the previous one.
   value_text is the expected positive axis value in decimal. wine_test.py
   uses walk_value in test_tools.py to calculate it from the fraction of
   travel beyond the dead zone (half by default). */
static void mode_walk(const char *value_text)
{
	int high = 0, low;
	for (; *value_text >= '0' && *value_text <= '9'; value_text++)
		high = high * 10 + (*value_text - '0');
	low = high == 32767 ? -32768 : -high;
	if (!prepare_walk(high))
		return;

	left_shift_alone_leaves_pad_idle();
	left_shift_with_w_walks_forward(high);
	repeated_shift_keeps_walking(high);
	w_and_d_walk_up_right(high);
	s_and_a_walk_down_left(low);
	releasing_left_shift_restores_full_travel();
	right_shift_keeps_full_travel();
	pressing_left_shift_again_resumes_walking(low);

	walking_leaves_other_controls_unchanged();
	releasing_all_controls_leaves_pad_idle();

	shift_tap_walks_on_next_read(high);
	second_read_after_tap_has_full_travel();

	held_shift_and_w_walk_before_focus_loss(high);
	losing_focus_releases_all_controls();
	w_has_full_travel_after_focus_returns();
	releasing_w_leaves_pad_idle();
}

/* Check that the custom bindings take effect and that Space and W
   keep their default bindings. CHANGES in test_tools.py binds F to
   the left trigger, V to White and the right mouse button to the
   right stick press. */
static void mode_changes(void)
{
	if (!present_test_frame() || !(test_window = find_test_window()))
	{
		test_check("changes", "the window opens", 0);
		return;
	}
	focus_test_window(NULL);
	read_pad();
	post_key(SCAN_F, 1, 0);
	post_key(SCAN_V, 1, 0);
	system_post(test_window, PORT_SYSTEM_RIGHT_DOWN, 0, 0);
	read_pad();
	test_check("changes", "the two keys and the mouse button do what the line says, and not what they did",
		analog_is(0, 0, 0, 0, 0, 255, 255, 0) && test_pad.buttons == PAD_RIGHT_STICK);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_V, 0, 0);
	system_post(test_window, PORT_SYSTEM_RIGHT_UP, 0, 0);
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("changes", "what the line does not name is as it was", analog_is(255, 0, 0, 0, 0, 0, 0, 0) &&
		test_pad.buttons == 0 && sticks_are(0, 32767, 0, 0));
}
