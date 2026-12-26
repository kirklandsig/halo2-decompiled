/* port/window/window_test_windows_input.h: a part of window_test_windows.c, the
   keys, the mouse and the wheel as the game reads them, a map of the player's,
   the walk key, and the scripts of keys and of a gamepad. */

static void input_keys(void)
{
	/* keys, by their scan codes; each read takes the waiting messages */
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
		"start, back, the left stick's press", test_pad.buttons == (0x01 | 0x04 | 0x10 | 0x20 | 0x40));
	post_key(SCAN_UP, 0, 0);
	post_key(SCAN_LEFT, 0, 0);
	post_key(SCAN_ESCAPE, 0, 0);
	post_key(SCAN_TAB, 0, 0);
	post_key(SCAN_LEFT_CONTROL, 0, 0);
	post_key(SCAN_DOWN, 1, 0);
	post_key(SCAN_RIGHT, 1, 0);
	read_pad();
	test_check("keyboard", "down and right arrows: the pad's down and right", test_pad.buttons == (0x02 | 0x08));
	post_key(SCAN_DOWN, 0, 0);
	post_key(SCAN_RIGHT, 0, 0);
	read_pad();
	test_check("keyboard", "all up again", nothing_held());
}

static void input_taps(void)
{
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_SPACE, 0, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	read_pad();
	test_check("keyboard", "a key and a button tapped between two reads still read as held at the next one",
		analog_is(255, 0, 0, 0, 0, 0, 0, 255));
	read_pad();
	test_check("keyboard", "and as let go at the read after it", nothing_held());
	/* the whole game on Windows reads through the window's call about once
	   a frame; with frames more than half a second apart a frame's events
	   hand the state over too, and the tap must outlast that */
	test_sleep(600);
	post_key(SCAN_Q, 1, 0);
	post_key(SCAN_Q, 0, 0);
	present_test_frame();
	read_pad();
	test_check("keyboard", "a tap a frame's events handed over while the reads had paused is still held at the next "
		"read", analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	read_pad();
	test_check("keyboard", "and let go at the read after that", nothing_held());
}

static void input_presses(void)
{
	char found[5];
	int i;
	/* two presses between two reads. A window with a
	   thread of its own knows how long a key was let go */
	for (i = 0; i < 2; i++)
	{
		post_key(SCAN_W, 1, 0);
		post_key(SCAN_W, 0, 0);
		post_key(SCAN_Q, 1, 0);
		post_key(SCAN_Q, 0, 0);
		system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
		system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
		test_sleep(80);
	}
	for (i = 0; i < 5; i++)
	{
		read_pad();
		found[i] = nothing_held() ? '.' : test_pad.left_y == 32767 && analog_is(0, 255, 0, 0, 0, 0, 0, 255) ? 'D' : '?';
	}
	test_check("keyboard", "a key of a stick, a key of a button and a mouse button tapped twice between two reads: two "
		"presses, with a read between them that has all three let go",
		found[0] == 'D' && found[1] == '.' && found[2] == 'D' && found[3] == '.' && found[4] == '.');
	/* a held key let go and pressed again: by a hand, and by a worn
	   contact, which takes no time (tried again when this program was
	   held up between the two messages) */
	post_key(SCAN_Q, 1, 0);
	read_pad();
	for (i = 0; i < 20; i++)
	{
		double began = test_now(), took;
		post_key(SCAN_Q, 0, 0);
		post_key(SCAN_Q, 1, 0);
		took = test_now() - began;
		read_pad();
		found[0] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : '.';
		read_pad();
		found[1] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : '.';
		if (took < 0.010)
			break;
	}
	test_check("keyboard", "a held key let go for no time (a worn contact) is held at every read",
		found[0] == 'D' && found[1] == 'D');
	post_key(SCAN_Q, 0, 0);
	test_sleep(80);
	post_key(SCAN_Q, 1, 0);
	for (i = 0; i < 3; i++)
	{
		read_pad();
		found[i] = analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : nothing_held() ? '.' : '?';
	}
	test_check("keyboard", "let go for 80 ms and pressed again between two reads it is let go for one read",
		found[0] == '.' && found[1] == 'D' && found[2] == 'D');
	post_key(SCAN_Q, 0, 0);
	read_pad();
}

static void input_mouse(void)
{
	int first, second, third, presses, previous, i;
	/* the mouse's buttons and wheel */
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	system_post(test_window, MESSAGE_MIDDLE_DOWN, 0, 0);
	read_pad();
	test_check("mouse", "left and right buttons: the right and left triggers; the middle: the right stick's press",
		analog_is(0, 0, 0, 0, 0, 0, 255, 255) && test_pad.buttons == 0x80);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	system_post(test_window, MESSAGE_MIDDLE_UP, 0, 0);
	read_pad();
	test_check("mouse", "the buttons up: nothing held", nothing_held());
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)120 << 16, 0);
	read_pad();
	first = test_pad.analog[3] == 255;
	read_pad();
	second = test_pad.analog[3] == 255;
	read_pad();
	third = test_pad.analog[3] == 0;
	test_check("mouse", "a wheel notch: Y held for two reads, then let go", first && second && third);
	system_post(test_window, MESSAGE_WHEEL, (uintptr_t)(uint16_t)-240 << 16, 0);
	presses = previous = 0;
	for (i = 0; i < 12; i++)
	{
		int now;
		read_pad();
		now = test_pad.analog[3] == 255;
		if (now && !previous)
			presses++;
		previous = now;
	}
	test_check("mouse", "two notches the other way: two presses of Y", presses == 2);
}

static void input_focus(void)
{
	struct port_window_status status;
	char text[200];
	/* the focus lost lets go of everything; back, the capture again */
	post_key(SCAN_W, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	read_pad();
	test_check("focus", "held: W and the left button", test_pad.left_y == 32767 && test_pad.analog[7] == 255);
	system_set_focus(NULL);
	read_pad();
	port_window_read_status(&status);
	test_check("focus", "the focus lost: nothing stays held, the capture let go", nothing_held() &&
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0);
	post_key(SCAN_W, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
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

	/* the focus: the system gives a new shown window the keyboard */
	if (system_get_focus() != test_window)
	{
		test_line("NOTE", "focus", "the new window did not have the focus; the test gives it");
		system_set_focus(test_window);
		present_test_frame();
	}
	port_window_read_status(&status);
	test_check("focus", "the focused window asks for the mouse's capture and the backend holds it",
		status.focused == 1 && status.capture_wanted == 1 && status.captured == 1);
	input_keys();
	input_taps();
	input_presses();
	input_mouse();
	input_focus();
}

/* a gamepad script beside the window (test.py sets HALO2_PORT_GAMEPAD_SCRIPT
   to a file by its Windows path, as port/link.py's Windows runs do): the
   window leaves the first port to the script and takes the next, and no
   state of the window's ever goes to the script's port */
static void mode_script(void)
{
	struct port_window_status status;
	int i;
	test_check("script", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	test_check("script", "the script's file is found by its Windows path: port 0 plugged in for the script, the "
		"window in port 1", status.port == 1 && status.script_port == 0 && test_pad.plugged == 3u &&
		test_pad.claims == 1 && test_pad.port == 1);
	for (i = 0; i < 10; i++)
	{
		present_test_frame();
		read_pad();
	}
	test_check("script", "the window gives its state to its own port after frames and before reads, never to the "
		"script's", test_pad.given >= 10 && test_pad.given_elsewhere == 0);
}

/* The scripted keyboard and mouse (HALO2_PORT_WINDOW_KEY_SCRIPT,
   README.md "A scripted keyboard and mouse") through the system's own
   calls: test.py gives the script it gives the Linux test, by its Windows
   path. A frame and then a read, as the game makes them, until the script
   has made its last step; each read's state is written as a line, which
   test.py compares with the Linux program's reads of the same script (there
   equal, read for read, to the runtime's scripted gamepad). */
static void mode_keys(void)
{
	struct port_window_status status;
	int reads = 0, quiet = 0, held = 0;
	test_check("keys", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	test_check("keys", "the window read the key script by its Windows path: its steps, and the eight lines it "
		"cannot read left out", status.key_script_steps > 0 && status.key_script_refused == 8 &&
		status.key_script_made == 0 && status.port == 0);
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

/* The walk key (README.md "Your own keys") through the system's own
   calls: the default map's left shift, by its scan code in the key
   messages (the right shift has another and is no walk key). While it is
   down the left stick's keys push the stick part of the way: the value
   test.py gives (9000 + HALO2_PORT_WINDOW_WALK x 23767, cut to a whole
   number; half by default), the same value the Linux program checks. */
static void mode_walk(const char *value_text)
{
	struct port_window_status status;
	char text[200];
	int high = 0, low;
	for (; *value_text >= '0' && *value_text <= '9'; value_text++)
		high = high * 10 + (*value_text - '0');
	low = high == 32767 ? -32768 : -high;
	if (!present_test_frame())
	{
		test_check("walk", "the window opens", 0);
		return;
	}
	test_window = find_test_window();
	port_window_read_status(&status);
	test_check("walk", "the window opens with its keyboard and mouse in port 0 and its call before a read",
		test_window != NULL && status.port == 0 && test_pad.before_read != NULL);
	if (!test_window || !test_pad.before_read)
		return;
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	read_pad();
	snprintf(text, sizeof(text), "a held key of the left stick must give %d with the walk key down", high);
	test_line("NOTE", "walk", text);

	post_key(SCAN_LEFT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "left shift alone: nothing held", nothing_held());
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "left shift with W: the left stick up, part of the way", sticks_are(0, high, 0, 0));
	post_key(SCAN_LEFT_SHIFT, 1, 1);
	read_pad();
	test_check("walk", "the same at the next read, after the held shift's repeated key message",
		sticks_are(0, high, 0, 0));
	post_key(SCAN_D, 1, 0);
	read_pad();
	test_check("walk", "with W and D: up and right, each axis that part", sticks_are(high, high, 0, 0));
	post_key(SCAN_W, 0, 0);
	post_key(SCAN_D, 0, 0);
	post_key(SCAN_S, 1, 0);
	post_key(SCAN_A, 1, 0);
	read_pad();
	test_check("walk", "with S and A: down and left, each axis that part", sticks_are(low, low, 0, 0));
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "left shift up, S and A still down: the stick at its end again",
		sticks_are(-32768, -32768, 0, 0));
	post_key(SCAN_RIGHT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "the right shift is not the walk key: the stick stays at its end",
		sticks_are(-32768, -32768, 0, 0));
	post_key(SCAN_RIGHT_SHIFT, 0, 0);
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	read_pad();
	test_check("walk", "left shift down again: part of the way again", sticks_are(low, low, 0, 0));
	post_key(SCAN_S, 0, 0);
	post_key(SCAN_A, 0, 0);

	/* the walk key is the left stick's alone */
	post_key(SCAN_I, 1, 0);
	post_key(SCAN_L, 1, 0);
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_UP, 1, 0);
	system_post(test_window, MESSAGE_LEFT_DOWN, 0, 0);
	read_pad();
	test_check("walk", "with left shift down the right stick's keys keep its end, and the buttons, the pad's "
		"directions and the triggers are as without it", sticks_are(0, 0, 32767, 32767) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 255) && test_pad.buttons == 0x01);
	post_key(SCAN_I, 0, 0);
	post_key(SCAN_L, 0, 0);
	post_key(SCAN_SPACE, 0, 0);
	post_key(SCAN_UP, 0, 0);
	system_post(test_window, MESSAGE_LEFT_UP, 0, 0);
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "every key up: nothing held", nothing_held());

	/* tapped between two reads it counts at the next one, as any key does */
	post_key(SCAN_W, 1, 0);
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	read_pad();
	test_check("walk", "left shift tapped between two reads while W is down: that read has the stick part of the "
		"way", sticks_are(0, high, 0, 0));
	read_pad();
	test_check("walk", "and the read after it at its end", sticks_are(0, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	read_pad();

	/* the focus lost with the walk key down lets go of it too */
	post_key(SCAN_LEFT_SHIFT, 1, 0);
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "held: left shift and W", sticks_are(0, high, 0, 0));
	system_set_focus(NULL);
	read_pad();
	test_check("walk", "the focus lost: nothing stays held", nothing_held());
	post_key(SCAN_LEFT_SHIFT, 0, 0);
	post_key(SCAN_W, 0, 0);
	system_set_focus(test_window);
	read_pad();
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("walk", "the focus back and W alone: the stick at its end (the walk key did not stay down)",
		sticks_are(0, 32767, 0, 0));
	post_key(SCAN_W, 0, 0);
	read_pad();
	test_check("walk", "all up again", nothing_held());
}

/* a line of changes to the port's own map (CHANGES in test.py): F is the left
   trigger, V white and the right mouse button the right stick pressed */
static void mode_changes(void)
{
	if (!present_test_frame() || !(test_window = find_test_window()))
	{
		test_check("changes", "the window opens", 0);
		return;
	}
	if (system_get_focus() != test_window)
	{
		system_set_focus(test_window);
		present_test_frame();
	}
	read_pad();
	post_key(SCAN_F, 1, 0);
	post_key(SCAN_V, 1, 0);
	system_post(test_window, MESSAGE_RIGHT_DOWN, 0, 0);
	read_pad();
	test_check("changes", "the two keys and the mouse button do what the line says, and not what they did",
		analog_is(0, 0, 0, 0, 0, 255, 255, 0) && test_pad.buttons == 0x80);
	post_key(SCAN_F, 0, 0);
	post_key(SCAN_V, 0, 0);
	system_post(test_window, MESSAGE_RIGHT_UP, 0, 0);
	post_key(SCAN_SPACE, 1, 0);
	post_key(SCAN_W, 1, 0);
	read_pad();
	test_check("changes", "what the line does not name is as it was", analog_is(255, 0, 0, 0, 0, 0, 0, 0) &&
		test_pad.buttons == 0 && sticks_are(0, 32767, 0, 0));
}
