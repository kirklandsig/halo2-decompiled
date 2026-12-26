/* port/window/window_test_library_player.h: a part of window_test_library.c,
   the player's hands: taps against the game's updates, the mouse and its hold,
   the focus, the gamepads beside the keyboard, and the script of keys. */

/* ---- taps, as the game takes them in a level ---- */

/* The game's time: a level is there, it stands still, and at +8 its updates.
   The game's name for it, as window_room.c looks for it */
static unsigned char time_record[16];
unsigned char *volatile level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A") = NULL;

static void updates_pass(int count)
{
	unsigned ticks;
	memcpy(&ticks, time_record + 8, sizeof(ticks));
	ticks += (unsigned)count;
	memcpy(time_record + 8, &ticks, sizeof(ticks));
}

/* a picture of the game's: the gamepad read, and then the updates that are
   due, 30 a second. An update takes an analog button's press at the read
   after the one that brought it, and a button of two states at once. What
   the updates saw of an analog button (0) and of the other (1): the
   presses, and the updates they were down in */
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
			/* down and up within one picture, at another moment between two
			   updates each time */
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
	check("tap", "the wheel's notches (two that count of four, there and back again) are a press each", hands.presses[0] == 40);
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
		check("tap", "in a game whose time goes on without an update a tap lasts a tenth of a second", shown >= 13 && shown <= 16);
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

/* a Wayland desktop holds the pointer only for a mouse that is there when
   the capture is made */
static void part_late_mouse(void)
{
	unsigned long taken, again;
	int i;
	present();
	frames(5);
	taken = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "the first motion after a while without one takes the captured mouse again, once",
		library.taken == taken + 1 && library.let_go >= 1);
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
}

/* the mouse taken again fails once (the third use of the call:
   the opening's capture, then this one's letting go and taking) */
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

/* the click that brings the player back to the window */
static void part_return_click(void)
{
	present();
	push_focus(1);
	push_focus(0);
	push_focus(1);
	library.events[(library.last - 1) % 64][1] = 60000;
	push_button(1, 1);
	library.events[(library.last - 1) % 64][1] = 60002;
	present();
	read_pad();
	check("return-click", "a press with the window's first focus is the player's own, though the library made the window twice", pad.analog[7] == 255);
	push_button(1, 0);
	present();
	push_focus(0);
	present();
	push_focus(1);
	library.events[(library.last - 1) % 64][1] = 70000;
	push_button(1, 1);
	library.events[(library.last - 1) % 64][1] = 70004;
	present();
	read_pad();
	check("return-click", "the click that brings the player back to the window fires no shot", nothing_held());
	push_button(1, 0);
	library.events[(library.last - 1) % 64][1] = 70090;
	push_button(1, 1);
	library.events[(library.last - 1) % 64][1] = 70300;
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

/* a file for a part, gone once it is read (the window reads it at its
   opening) */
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

/* the gamepads, which no window takes for itself: the runtime is told when
   the player is away */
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
	check("pads", "where no window ever got the focus, as on a desktop with no keyboard, the gamepads play", pads_away == 0);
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
