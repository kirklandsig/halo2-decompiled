/* port/window/window_test_library_player.h checks what input reaches the
   game through the simulated SDL 2 library of window_test_library.c.

   Start at part_tap() for short presses and updated_picture() for the
   game's reads and updates. part_late_mouse() begins the mouse capture
   tests. part_focus() checks input as focus changes. part_pads() begins
   the tests of gamepads sharing a port with the keyboard. part_script()
   checks scripted input without focus. */

/* ---- taps, as the game takes them in a level ---- */

/* Fake the game clock that window_room.c reads through the game's symbol.
   Byte 0 marks an active map, byte 1 a pause, and offset 8 holds the update count. */
static unsigned char time_record[16];
unsigned char *volatile level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A") = NULL;

static void updates_pass(int count)
{
	unsigned ticks;
	memcpy(&ticks, time_record + 8, sizeof(ticks));
	ticks += (unsigned)count;
	memcpy(time_record + 8, &ticks, sizeof(ticks));
}

/* Read the gamepad once per frame and run 30 updates per second.
   Updates use the previous read for the analog button (index 0) and the
   current read for the digital button (index 1). Count presses and updates
   held down for each. The fractional part of an update carries over in owed. */
static struct
{
	double owed;
	int analog_before, down[2], presses[2], updates[2];
} hands;

static void read_picture(double seconds)
{
	pass(seconds);
	read_pad();
	port_window_present(frame, WIDTH, HEIGHT, WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static void updated_picture(double seconds, int analog, unsigned button)
{
	int updates, now[2], i;
	read_picture(seconds);
	now[0] = hands.analog_before > 30;
	hands.analog_before = pad.analog[analog];
	now[1] = (pad.buttons & button) != 0;
	hands.owed += seconds * 30;
	updates = (int)hands.owed;
	hands.owed -= updates;
	updates_pass(updates);
	for (i = 0; i < 2 && updates; i++)
	{
		hands.presses[i] += now[i] && !hands.down[i];
		hands.updates[i] += now[i] ? updates : 0;
		hands.down[i] = now[i];
	}
}

#define KEY_LCTRL 224
#define LEFT_STICK_IN 0x40u

static void tap(unsigned key)
{
	push_key(key, 1);
	push_key(key, 0);
}

static void part_tap(void)
{
	static const double tap_rates[] = {20, 30, 45, 60, 75, 144, 240};
	unsigned r;
	level_time = time_record;
	time_record[0] = 1;
	read_picture(1.0 / 60);
	read_picture(1.0 / 60);
	for (r = 0; r < sizeof(tap_rates) / sizeof(tap_rates[0]); r++)
	{
		const double rate = tap_rates[r];
		char line[200];
		int i, k;
		memset(&hands, 0, sizeof(hands));
		for (i = 0; i < 100; i++)
		{
			/* Press and release both keys within one frame. Vary the number
			   of frames before the next pair of taps. */
			tap(KEY_SPACE);
			tap(KEY_LCTRL);
			for (k = 0; k < (int)(rate / 4) + i % 7; k++)
				updated_picture(1.0 / rate, 0, LEFT_STICK_IN);
		}
		snprintf(line, sizeof(line), "100 taps shorter than a picture at %.0f pictures a second: an update sees each "
			"of them, once (%d jumps, %d crouches)", rate, hands.presses[0], hands.presses[1]);
		check("tap", line, hands.presses[0] == 100 && hands.presses[1] == 100);
		snprintf(line, sizeof(line), "none is made long by it (%.1f updates a tap)", hands.updates[0] / 100.0);
		check("tap", line, hands.updates[0] <= 100 * (rate < 30 ? 4 : 3));
	}
	memset(&hands, 0, sizeof(hands));
	for (r = 0; r < 50; r++)
	{
		int k;
		tap(KEY_SPACE);
		for (k = 0; k < 8; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
		tap(KEY_SPACE);
		for (k = 0; k < 50 + (int)r % 5; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
	}
	check("tap", "50 times two taps 56 ms apart: 100 presses, the up between them seen too", hands.presses[0] == 100);
	memset(&hands, 0, sizeof(hands));
	for (r = 0; r < 20; r++)
	{
		int k;
		push_wheel(1);
		push_wheel(1);
		push_wheel(-1);
		push_wheel(1);
		for (k = 0; k < 80 + (int)r % 5; k++)
			updated_picture(1.0 / 144, 3, LEFT_STICK_IN);
	}
	check("tap", "the wheel's notches (two that count of four, there and back again) are a press each",
		hands.presses[0] == 40);
	memset(&hands, 0, sizeof(hands));
	{
		int k;
		push_key(KEY_SPACE, 1);
		for (k = 0; k < 144; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
		push_key(KEY_SPACE, 0);
		for (k = 0; k < 30; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
		check("tap", "a key held for a second is one press of a second", hands.presses[0] == 1 && hands.updates[0] >= 29 &&
			hands.updates[0] <= 32);
	}
	{
		/* no update comes: the tap ends all the same */
		int k, shown = 0;
		tap(KEY_SPACE);
		for (k = 0; k < 144; k++)
		{
			read_picture(1.0 / 144);
			shown += pad.analog[0] != 0;
		}
		check("tap", "in a game whose time goes on without an update a tap lasts a tenth of a second",
			shown >= 13 && shown <= 16);

		time_record[1] = 1;
		shown = 0;
		tap(KEY_SPACE);
		for (k = 0; k < 20; k++)
		{
			read_picture(1.0 / 144);
			shown += pad.analog[0] != 0;
		}
		check("tap", "in a pause, where the menus take each picture's read, it lasts one", shown == 1);
	}
}

/* Check when the window captures the mouse again after a period of rest
   or a change of focus. A Wayland desktop holds the pointer only for a
   mouse that is present when the window captures it. */
static void part_late_mouse(void)
{
	unsigned long taken, again;
	int i;
	present();
	frames(5);
	taken = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "the first motion of all takes the captured mouse again, once", library.taken == taken + 1 &&
		library.let_go >= 1);
	frames(1.5);
	push_motion(3, 0);
	present();
	check("late-mouse", "the first after a short rest does not: none of the hand's motions is lost",
		library.taken == taken + 1);
	frames(20);
	again = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "in a longer rest it is taken again, once, and not at the motion that ends it",
		again == taken + 2 && library.taken == again);
	frames(90);
	again = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "after a minute and a half without a motion the next one takes it, as the mouse may have been away",
		library.taken == again + 1);
	again = library.taken;
	for (i = 0; i < 200; i++)
	{
		push_motion(1, 0);
		present();
	}
	check("late-mouse", "a mouse that goes on moving is left alone", library.taken == again);
	push_focus(0);
	present();
	frames(3);
	taken = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "a motion without the focus takes nothing", library.taken == taken);
	push_focus(1);
	present();
	taken = library.taken;
	frames(1);
	push_motion(3, 0);
	present();
	push_motion(3, 0);
	present();
	check("late-mouse", "back at the window, the first motion takes it again, once", library.taken == taken + 1);
}

/* whether the right stick turns after a motion of the hand's */
static int view_turns(int across)
{
	push_motion(across, 0);
	present();
	read_pad();
	return pad.right_x != 0 || pad.right_y != 0;
}

/* Switch to full screen or back and return true if the view turns.
   Simulate the order of events on Wayland. The new size arrives first.
   With the next mouse movement, the library reports the captured
   pointer's new position in the window as if the mouse moved that far. */
static int switch_and_leap(const char *driver, double pause)
{
	int leapt;
	driver_name = driver;
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	present();
	push_window(6);
	frames(pause);
	push_motion(376, 209);
	leapt = view_turns(1);
	frames(0.5);
	return leapt;
}
static void part_placed_pointer(void)
{
	int i, leapt = 0, turns = 1;
	driver_name = "wayland";
	present();
	frames(2);
	for (i = 0; i < 4; i++)
	{
		leapt |= switch_and_leap("wayland", i < 2 ? 3 : 0.4);
		turns &= view_turns(40);
		frames(0.5);
	}
	check("placed-pointer", "Wayland, full screen and back, twice: the pointer's new place in the window, which the library "
		"tells as a motion of 376 pixels, does not turn the view", !leapt);
	check("placed-pointer", "and the hand's next motion does", turns);
	check("placed-pointer", "on X11 nothing is left out", switch_and_leap("x11", 3));
}

/* keyboard and mouse gone and back together, as behind a switch for two PCs: the focus goes and comes, and the first motion
   is the pointer's new place. Whether that turns the view */
static int away_and_leap(const char *driver)
{
	driver_name = driver;
	push_focus(0);
	present();
	frames(1);
	push_focus(1);
	present();
	frames(0.5);
	return view_turns(-244);
}
static void part_pointer_back(void)
{
	int leapt, turns;
	driver_name = "wayland";
	present();
	frames(2);
	leapt = away_and_leap("wayland");
	turns = view_turns(40);
	check("placed-pointer", "Wayland, keyboard and mouse back after a while: the pointer's place, told as a motion of 244 "
		"pixels, does not turn the view", !leapt);
	check("placed-pointer", "and the hand's next motion does", turns);
	check("placed-pointer", "on X11 the first motion counts", away_and_leap("x11"));
}

/* Checks that motion or a click can recapture the mouse after one failed
   attempt. SDL_SetRelativeMouseMode succeeds at startup and on release,
   then fails on the first attempt to recapture the mouse. */
static void part_capture_fails_once(void)
{
	library.fails = "SDL_SetRelativeMouseMode";
	library.fails_after = 2;
	library.fails_for = 1;
	present();
	check("late-mouse", "the window opens with the mouse captured", library.captured);
	frames(5);
	push_motion(3, 0);
	present();
	push_motion(3, 0);
	present();
	push_button(1, 1);
	push_button(1, 0);
	present();
	frames(5);
	push_motion(3, 0);
	present();
	check("late-mouse", "the mouse could not be taken again after a rest, once: a motion or a click after that takes it",
		library.captured);
}

/* Checks that the click that brings the player back to the window fires no shot,
   but the next click does. Losing and regaining focus in the same batch of
   opening events must still let the first click through. */
static void part_return_click(void)
{
	present();
	push_focus(1);
	push_focus(0);
	push_focus(1);
	library.events[(library.next_event - 1) % 64][1] = 60000;
	push_button(1, 1);
	library.events[(library.next_event - 1) % 64][1] = 60002;
	present();
	read_pad();
	check("return-click",
		"a press with the window's first focus is the player's own, though the library made the window twice",
		pad.analog[7] == 255);

	push_button(1, 0);
	present();
	push_focus(0);
	present();
	push_focus(1);
	library.events[(library.next_event - 1) % 64][1] = 70000;
	push_button(1, 1);
	library.events[(library.next_event - 1) % 64][1] = 70004;
	present();
	read_pad();
	check("return-click", "the click that brings the player back to the window fires no shot", nothing_held());
	push_button(1, 0);
	library.events[(library.next_event - 1) % 64][1] = 70090;
	push_button(1, 1);
	library.events[(library.next_event - 1) % 64][1] = 70300;
	present();
	read_pad();
	check("return-click", "the next one does", pad.analog[7] == 255);
}

/* ---- the mouse and the focus ---- */

static void part_focus(void)
{
	struct port_window_status status;
	present();
	port_window_read_status(&status);
	check("focus", "the window opens with the focus", status.state == PORT_WINDOW_OPEN && status.focused);
	push_motion(40, 0);
	present();
	read_pad();
	check("focus", "with the focus the mouse's motion turns the right stick", pad.right_x > 0);
	push_wheel(1);
	push_button(1, 1);
	read_pad();
	check("focus", "and a notch of the wheel and the left button are held (Y and the right trigger)",
		pad.analog[3] == 255 && pad.analog[7] == 255);
	push_button(1, 0);
	push_focus(0);
	present();
	read_pad();
	read_pad();
	read_pad();
	present();
	check("focus", "the focus lost: nothing held", nothing_held());
	push_motion(40, 25);
	present();
	read_pad();
	check("focus", "without the focus the motion of a pointer that crosses the window turns nothing", nothing_held());
	push_wheel(1);
	read_pad();
	check("focus", "nor does the wheel press anything", nothing_held());
	push_button(1, 1);
	push_button(3, 1);
	read_pad();
	check("focus", "nor a button pressed there", nothing_held());
	push_focus(1);
	present();
	read_pad();
	check("focus", "the focus back: none of it was kept", nothing_held());
	push_button(3, 0);
	push_button(1, 0);
	push_button(1, 1);
	push_motion(-40, 0);
	present();
	read_pad();
	check("focus", "and the mouse counts again", pad.right_x < 0 && pad.analog[7] == 255);
}

/* Write a temporary script and return its path in a static buffer.
   The caller removes the file when the test finishes. */
static const char *file_of(const char *text)
{
	static char name[64];
	int file;
	snprintf(name, sizeof(name), "/tmp/window-test-file-XXXXXX");
	file = mkstemp(name);
	if (file < 0 || write(file, text, strlen(text)) != (ssize_t)strlen(text))
		check("run", "a file for the part is written", 0);
	close(file);
	return name;
}

/* Checks which gamepads the window tells the runtime to ignore as it loses
   and regains focus and closes. Each bit in pads_away marks an ignored port.
   The keyboard's own port is exempt here. */
static void part_pads(void)
{
	present();
	check("pads", "in front: every gamepad is the game's", pads_away == 0);
	push_focus(0);
	present();
	check("pads", "another program in front: the player is away from every gamepad but the window's own port, whose keys "
		"are let go", pads_away == 14 && nothing_held());
	push_focus(1);
	present();
	check("pads", "in front again: they are the game's again", pads_away == 0);
	port_window_end();
	check("pads", "closed: none is, until the run has ended", pads_away == 14);
}

static void part_pads_beside(void)
{
	setenv("HALO2_PORT_WINDOW_PLAYER", "first", 1);
	present();
	push_focus(0);
	present();
	check("pads", "the keyboard beside the first gamepad: the player is away from that one too", pads_away == 15);
}

static void part_pads_fourth(void)
{
	int before;
	present();
	pad_joined = 1;
	before = said("the keyboard are one player's");
	present();
	check("pads", "a fourth gamepad comes into the keyboard's port: said once, and the keyboard's state goes beside it",
		before == 0 && said("the keyboard are one player's") == 1);
	before = lent;
	present();
	push_focus(0);
	present();
	check("pads", "from then on the player is away from that gamepad too", pads_away == 15 && lent == before);
}

static void part_pads_no_focus(void)
{
	library.no_focus = 1;
	present();
	push_focus(0);
	present();
	check("pads", "where no window ever got the focus, as on a desktop with no keyboard, the gamepads play",
		pads_away == 0);
	push_focus(1);
	present();
	push_focus(0);
	present();
	check("pads", "and from its first focus on it counts", pads_away == 14);
}

static void part_script(void)
{
	const char *name = file_of(".1 mouse 600 0\n0.3 mouse 0 0\n0.5 down mouseleft\n0.6 up mouseleft\n0.8 wheel up\n");
	int i, turned = 0, pressed = 0, notch = 0;
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT", name, 1);
	library.no_focus = 1;
	for (i = 0; i < 90; i++)
	{
		present();
		read_pad();
		turned += pad.right_x > 0;
		pressed += pad.analog[7] == 255;
		notch += pad.analog[3] == 255;
	}
	unlink(name);
	check("focus", "a scripted mouse still turns, presses and gives a notch in a window without the focus",
		turned >= 8 && pressed >= 4 && notch >= 1);
}
