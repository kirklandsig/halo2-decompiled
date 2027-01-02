/* port/window/window_test_library_player.h checks what input reaches the
   game through the simulated SDL 2 library of window_test_library.c.

   Start at part_tap() for short presses and updated_picture() for the
   game's reads and updates. part_late_mouse() begins the mouse capture
   tests. part_focus() checks input as focus changes. part_pads() begins
   the tests of gamepads sharing a port with the keyboard. part_script()
   checks scripted input without focus.

   part_menus() follows the keyboard across menus and player seats.
   part_actions() checks action bindings through weapon and vehicle
   changes. part_crouch() and part_mouse_crouch() compare movement
   from keys and the mouse on the first read of a crouch. */

#include "../../include/players/gamepad_buttons.h"

/* ---- taps, as the game takes them in a level ---- */

/* Fake the game clock that window_room.c reads through the game's symbol.
   Byte 0 marks an active map, byte 1 a pause, and offset 8 holds the update count. */
enum { MAP_ACTIVE = 0, MAP_PAUSED = 1, UPDATE_COUNT_OFFSET = 8 };
static unsigned char time_record[16];
unsigned char *volatile level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A") = NULL;

/* Let the window see the simulated clock of an active map. */
static void start_level_clock(void)
{
	level_time = time_record;
	time_record[MAP_ACTIVE] = 1;
}

static void updates_pass(int count)
{
	unsigned ticks;
	memcpy(&ticks, time_record + UPDATE_COUNT_OFFSET, sizeof(ticks));
	ticks += (unsigned)count;
	memcpy(time_record + UPDATE_COUNT_OFFSET, &ticks, sizeof(ticks));
}

/* What the game's updates have seen of two buttons: an analog one at index 0
   and a digital one at index 1. Each has its state at the last update, its
   presses and the number of updates that saw it down. analog_before is the
   analog button at the last read. owed is the fraction of an update that
   carries over. */
static struct
{
	double owed;
	int analog_before, down[2], presses[2], updates[2];
} seen_by_updates;

/* Read the gamepad before presenting the next frame, as the game does. */
static void read_and_present(double seconds)
{
	advance_test_clock(seconds);
	read_pad();
	port_window_present(frame, WIDTH, HEIGHT, WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

/* These tests send only 0 and 255, so a fixed threshold suffices in
   place of the game's threshold that follows the button pressure. */
enum { ANALOG_PRESS_THRESHOLD = 30, UPDATES_PER_SECOND = 30 };

/* Let the time pass, read the gamepad, present a frame and run the updates
   that are due, 30 a second. analog is the index of the analog button to
   watch and button is the bit of the digital one. Updates use the previous
   read for the analog button and the current read for the digital one. */
static void updated_picture(double seconds, int analog, unsigned button)
{
	int updates, now[2], i;
	read_and_present(seconds);
	now[0] = seen_by_updates.analog_before > ANALOG_PRESS_THRESHOLD;
	seen_by_updates.analog_before = pad.analog[analog];
	now[1] = (pad.buttons & button) != 0;
	seen_by_updates.owed += seconds * UPDATES_PER_SECOND;
	updates = (int)seen_by_updates.owed;
	seen_by_updates.owed -= updates;
	updates_pass(updates);
	for (i = 0; i < 2 && updates; i++)
	{
		seen_by_updates.presses[i] += now[i] && !seen_by_updates.down[i];
		seen_by_updates.updates[i] += now[i] ? updates : 0;
		seen_by_updates.down[i] = now[i];
	}
}

/* USB key numbers used by the simulated library. */
enum
{
	KEY_A = 4, KEY_C = 6, KEY_F = 9, KEY_G = 10, KEY_Q = 20, KEY_R = 21, KEY_V = 25, KEY_W = 26,
	KEY_ESCAPE = 41, KEY_LCTRL = 224, KEY_LSHIFT = 225
};
#define LEFT_STICK_IN 0x40u

/* Check that the game sees each tap once at every tested frame rate. */
static void check_tap_rates(void)
{
	static const double tap_rates[] = {20, 30, 45, 60, 75, 144, 240};
	unsigned r;
	for (r = 0; r < sizeof(tap_rates) / sizeof(tap_rates[0]); r++)
	{
		const double rate = tap_rates[r];
		char line[200];
		int i, k;
		memset(&seen_by_updates, 0, sizeof(seen_by_updates));
		for (i = 0; i < 100; i++)
		{
			/* Press and release both keys within one frame. Vary the number
			   of frames before the next pair of taps. */
			tap(KEY_SPACE);
			tap(KEY_LCTRL);
			for (k = 0; k < (int)(rate / 4) + i % 7; k++)
				updated_picture(1.0 / rate, _gamepad_button_a, LEFT_STICK_IN);
		}
		snprintf(line, sizeof(line), "100 taps shorter than a picture at %.0f pictures a second: an update sees each "
			"of them, once (%d jumps, %d crouches)", rate, seen_by_updates.presses[0], seen_by_updates.presses[1]);
		check("tap", line, seen_by_updates.presses[0] == 100 && seen_by_updates.presses[1] == 100);
		snprintf(line, sizeof(line), "none is made long by it (%.1f updates a tap)", seen_by_updates.updates[0] / 100.0);
		check("tap", line, seen_by_updates.updates[0] <= 100 * (rate < UPDATES_PER_SECOND ? 4 : 3));
	}
}

/* Two quick taps must still leave an update with the key released. */
static void check_close_taps(void)
{
	int r, k;
	memset(&seen_by_updates, 0, sizeof(seen_by_updates));
	for (r = 0; r < 50; r++)
	{
		tap(KEY_SPACE);
		for (k = 0; k < 8; k++)
			updated_picture(1.0 / 144, _gamepad_button_a, LEFT_STICK_IN);
		tap(KEY_SPACE);
		for (k = 0; k < 50 + r % 5; k++)
			updated_picture(1.0 / 144, _gamepad_button_a, LEFT_STICK_IN);
	}
	check("tap", "50 times two taps 56 ms apart: 100 presses, the up between them seen too",
		seen_by_updates.presses[0] == 100);
}

/* Check how many presses remain when the wheel reverses direction. */
static void check_wheel_notches(void)
{
	int r, k;
	memset(&seen_by_updates, 0, sizeof(seen_by_updates));
	for (r = 0; r < 20; r++)
	{
		push_wheel(1);
		push_wheel(1);
		push_wheel(-1);
		push_wheel(1);
		for (k = 0; k < 80 + r % 5; k++)
			updated_picture(1.0 / 144, _gamepad_button_y, LEFT_STICK_IN);
	}
	check("tap", "the wheel's notches (two that count of four, there and back again) are a press each",
		seen_by_updates.presses[0] == 40);
}

/* Check the length and number of presses for one second with Space held. */
static void check_held_key(void)
{
	int k;
	memset(&seen_by_updates, 0, sizeof(seen_by_updates));
	push_key(KEY_SPACE, 1);
	for (k = 0; k < 144; k++)
		updated_picture(1.0 / 144, _gamepad_button_a, LEFT_STICK_IN);
	push_key(KEY_SPACE, 0);
	for (k = 0; k < 30; k++)
		updated_picture(1.0 / 144, _gamepad_button_a, LEFT_STICK_IN);
	check("tap", "a key held for a second is one press of a second",
		seen_by_updates.presses[0] == 1 && seen_by_updates.updates[0] >= 29 && seen_by_updates.updates[0] <= 32);
}

/* Count the frames that report a single tap while no game updates run. */
static int frames_with_tap(int count)
{
	int shown = 0;
	tap(KEY_SPACE);
	while (count-- > 0)
	{
		read_and_present(1.0 / 144);
		shown += pad.analog[_gamepad_button_a] != 0;
	}
	return shown;
}

/* Check that a tap expires even without updates and lasts one read in a paused menu. */
static void check_tap_without_updates(void)
{
	int shown = frames_with_tap(144);
	check("tap", "in a game whose time goes on without an update a tap lasts a tenth of a second",
		shown >= 13 && shown <= 16);
	time_record[MAP_PAUSED] = 1;
	check("tap", "in a pause, where the menus take each picture's read, it lasts one", frames_with_tap(20) == 1);
}

/* Start a level and compare the game's updates with the player's presses. */
static void part_tap(void)
{
	start_level_clock();
	read_and_present(1.0 / 60);
	read_and_present(1.0 / 60);
	check_tap_rates();
	check_close_taps();
	check_wheel_notches();
	check_held_key();
	check_tap_without_updates();
}

/* In play the game reads the gamepad first and reports play after that, once a frame. Hold W
   and the trigger through frames of a given length. Before player one is chosen a frame can
   read twice. */
static void check_slow_frames(void)
{
	static const double seconds[] = {0.6, 0.6, 3, 1.0 / 60, 0.51, 20};
	unsigned i;
	int held = 1;
	push_button(1, 1);
	read_pad();
	for (i = 0; i < sizeof(seconds) / sizeof(seconds[0]); i++)
	{
		port_window_report_input_mode(1, 0);
		advance_test_clock(seconds[i]);
		read_pad();
		held &= pad.left_y == 32767 && pad.analog[_gamepad_button_right_trigger] == 255;
		read_pad();
		held &= pad.left_y == 32767 && pad.analog[_gamepad_button_right_trigger] == 255;
	}
	check("menus", "frames that take long in play leave the held keys and the mouse button down", held);
	push_button(1, 0);
	port_window_report_input_mode(1, 0);
	read_pad();
}

/* Follow the keyboard through a simulated change of player seat.
   A menu for one player need not stop play for the other. */
static void part_menus(void)
{
	enum { start = 0x10, up = 1 };
	const double play_report_timeout = 0.5, ten_milliseconds = 0.01;
	int i;
	reported_screen = PORT_WINDOW_TITLE_SCREEN;
	present();
	tap(KEY_ESCAPE);
	read_pad();
	check("menus", "Escape still starts at the title", pad.buttons == start && !pad.analog[_gamepad_button_b]);
	reported_screen = PORT_WINDOW_TYPING;
	read_pad();
	tap(KEY_ESCAPE);
	port_window_report_input_mode(0, 1);
	push_button(1, 1);
	read_pad();
	check("menus", "the name editor keeps Start for Done and the trigger for the cursor",
		pad.buttons == start && pad.analog[_gamepad_button_right_trigger] == 255);
	push_button(1, 0);
	reported_screen = PORT_WINDOW_MENU;
	read_pad();
	keyboard_seat = 1;
	port_window_report_input_mode(0, 0);
	push_key(KEY_W, 1);
	read_pad();
	check("menus", "another player's return to play leaves W on the direction pad", pad.buttons == up && !pad.left_y);
	port_window_report_input_mode(1, 0);
	read_pad();
	check("menus", "holding W as play begins does not move the player", nothing_held());
	push_key(KEY_W, 0);
	push_key(KEY_W, 1);
	push_key(KEY_ESCAPE, 1);
	push_button(1, 1);
	port_window_report_input_mode(0, 1);
	read_pad();
	check("menus", "the other player's menu leaves W running, Escape on Start and a click on fire",
		pad.left_y == 32767 && pad.buttons == start && pad.analog[_gamepad_button_right_trigger] == 255);
	port_window_report_input_mode(1, 1);
	read_pad();
	check("menus", "opening pause releases W, Escape and the mouse button", nothing_held());
	push_key(KEY_W, 1);
	read_pad();
	check("menus", "a repeated key down cannot move the menu", nothing_held());
	push_key(KEY_W, 0);
	push_key(KEY_ESCAPE, 0);
	push_button(1, 0);
	read_pad();
	push_key(KEY_ESCAPE, 1);
	read_pad();
	check("menus", "a fresh Escape goes back", pad.analog[_gamepad_button_b] == 255 && !pad.buttons);
	port_window_report_input_mode(1, 0);
	read_pad();
	check("menus", "holding Escape on return does not reopen pause", nothing_held());
	push_key(KEY_ESCAPE, 0);
	push_key(KEY_W, 1);
	read_pad();
	check_slow_frames();
	advance_test_clock(play_report_timeout + ten_milliseconds);
	for (i = 0; i < 3; i++)
		read_pad();
	check("menus", "loading without a report lets go of the running key", nothing_held());
	push_key(KEY_W, 0);
	tap(KEY_W);
	read_pad();
	check("menus", "a fresh W moves through the menu after loading", pad.buttons == up && !pad.left_y);
}

/* Keep the right button down while picking up the second weapon. */
static void check_weapon_changes(const struct port_window_actions *foot)
{
	enum { right = 3, zoom = 0x80, lt = _gamepad_button_left_trigger };
	struct port_window_actions dual;
	memset(&dual, -1, sizeof(dual));
	dual.button[PORT_WINDOW_LEFT_WEAPON] = lt;

	push_button(right, 1);
	read_pad();
	check("actions", "a right click zooms without firing or throwing", pad.buttons == zoom && !pad.analog[lt]);
	port_window_set_actions(&dual);
	read_pad();
	check("actions", "picking up a weapon releases zoom and W stays down",
		!pad.buttons && !pad.analog[lt] && pad.left_y == 32767);
	push_button(right, 0);
	push_button(right, 1);
	push_key(KEY_G, 1);
	read_pad();
	check("actions", "a fresh click fires the left weapon without zoom", !pad.buttons && pad.analog[lt] == 255);
	push_wheel(3);
	read_pad();
	port_window_set_actions(foot);
	read_pad();
	check("actions", "dropping the weapon releases the trigger, including G held while inactive",
		!pad.buttons && !pad.analog[lt] && pad.left_y == 32767);
	port_window_set_actions(&dual);
	read_pad();
	check("actions", "neither the held click nor the rest of the wheel fires on return", !pad.analog[lt]);
	push_button(right, 0);
	push_key(KEY_G, 0);
	port_window_set_actions(foot);
	read_pad();
	push_key(KEY_G, 1);
	read_pad();
	check("actions", "G alone throws", pad.analog[lt] == 255 && !pad.buttons);
}

/* F can boost or do a trick. The first available action on F wins. */
static void check_vehicle_priority(void)
{
	enum { lt = _gamepad_button_left_trigger, rt = _gamepad_button_right_trigger };
	struct port_window_actions flight;
	memset(&flight, -1, sizeof(flight));
	flight.seat = 0;
	flight.button[PORT_WINDOW_BOOST] = rt;
	flight.button[PORT_WINDOW_TRICK] = _gamepad_button_a;

	port_window_set_actions(&flight);
	read_pad();
	check("actions", "entering the seat stops the grenade and keeps movement", !pad.analog[lt] && pad.left_y == 32767);
	tap(KEY_F);
	tap(KEY_R);
	tap(KEY_V);
	read_pad();
	check("actions", "boost before trick takes the swapped trigger, brake and secondary do nothing",
		pad.analog[rt] == 255 && !pad.analog[lt] && !pad.analog[_gamepad_button_a]);
	tap(KEY_Q);
	read_pad();
	check("actions", "trick presses jump alone", pad.analog[_gamepad_button_a] == 255 && !pad.analog[rt]);
}

/* Move between two seats with identical controls, then get out. */
static void check_seat_changes(const struct port_window_actions *foot)
{
	enum { lt = _gamepad_button_left_trigger };
	struct port_window_actions driver;
	memset(&driver, -1, sizeof(driver));
	driver.seat = 0;
	driver.button[PORT_WINDOW_BRAKE] = _gamepad_button_a;
	driver.button[PORT_WINDOW_HANDBRAKE] = lt;
	driver.button[PORT_WINDOW_SECONDARY] = _gamepad_button_b;
	port_window_set_actions(&driver);
	push_key(KEY_R, 1);
	tap(KEY_V);
	push_wheel(1);
	read_pad();
	check("actions", "brake, handbrake and secondary reach their own buttons",
		pad.analog[_gamepad_button_a] && pad.analog[lt] && pad.analog[_gamepad_button_b]);
	driver.seat++;
	port_window_set_actions(&driver);
	read_pad();
	check("actions", "changing seats releases the actions but keeps W down",
		!pad.analog[_gamepad_button_a] && !pad.analog[lt] && !pad.analog[_gamepad_button_b] && pad.left_y == 32767);
	push_wheel(-1);
	read_pad();
	port_window_set_actions(foot);
	read_pad();
	check("actions", "a weapon switch on the other wheel direction finishes", pad.analog[_gamepad_button_y] == 255);
}

/* Start on foot and keep W down throughout the changes. */
static void part_actions(void)
{
	struct port_window_actions foot;
	memset(&foot, -1, sizeof(foot));
	foot.button[PORT_WINDOW_ZOOM] = _gamepad_button_right_stick;
	foot.button[PORT_WINDOW_GRENADE] = _gamepad_button_left_trigger;

	setenv("HALO2_PORT_WINDOW_MAP", "leftweapon:mouseright, zoom:mouseright, grenade:g,"
		"boost:f,trick:f,trick:q,brake:r,secondary:v,handbrake:wheelup,leftweapon:wheelup", 1);
	present();
	check("actions", "only the keyboard player reports actions in play",
		!port_window_report_input_mode(1, 0) && port_window_report_input_mode(0, 0));
	port_window_set_actions(&foot);
	push_key(KEY_W, 1);
	check_weapon_changes(&foot);
	check_vehicle_priority();
	check_seat_changes(&foot);
}

static void part_crouch(void)
{
	setenv("HALO2_PORT_WINDOW_PLAYER", "first", 1);
	setenv("HALO2_PORT_WINDOW_WALK", "0.2", 1);
	setenv("HALO2_PORT_WINDOW_MAP", "leftstick:c,leftstick:v", 1);
	present();
	push_key(KEY_W, 1);
	read_pad();
	push_key(KEY_C, 1);
	advance_test_clock(.6);
	present();
	read_pad();
	check("crouch", "a frame without a read leaves the first push for the game",
		pad.buttons == LEFT_STICK_IN && pad.left_y == 20883);
	read_pad();
	check("crouch", "the next read has a full run", pad.buttons == LEFT_STICK_IN && pad.left_y == 32767);
	push_key(KEY_V, 1); /* The second key for the same button. */
	push_key(KEY_C, 0);
	read_pad();
	check("crouch", "the other key keeps the button down without a second dip", pad.left_y == 32767);
	push_key(KEY_V, 0);
	read_pad();
	push_key(KEY_A, 1);
	push_key(KEY_V, 1);
	read_pad();
	check("crouch", "both diagonal axes ease on a new press of the remapped button",
		pad.buttons == LEFT_STICK_IN && pad.left_x == -14941 && pad.left_y == 14941);
	read_pad();
	check("crouch", "both ends return while held", pad.left_x == -32768 && pad.left_y == 32767);
	push_key(KEY_V, 0);
	read_pad();
	push_key(KEY_LSHIFT, 1);
	tap(KEY_C);
	read_pad();
	check("crouch", "a slow walk stays slow", pad.buttons == LEFT_STICK_IN && pad.left_x == -13753 && pad.left_y == 13753);
}

static void part_mouse_crouch(void)
{
	setenv("HALO2_PORT_WINDOW_MAP", "leftx:mousex", 1);
	present();
	push_motion(100, 0);
	tap(KEY_C);
	present();
	read_pad();
	check("crouch", "a mouse alone on the left stick keeps its speed",
		pad.buttons == LEFT_STICK_IN && pad.left_x == 32767);
}

/* Map the same motion to walking and looking. Reuse one speed sample
   across a seat change so the two readings can be compared exactly. */
static void part_mouse_zoom(void)
{
	float right, down;
	setenv("HALO2_PORT_WINDOW_MOUSE_ZOOM", "2", 1);
	setenv("HALO2_PORT_WINDOW_MAP", "leftx:mousex,rightx:mousex", 1);
	present();
	keyboard_seat = 1;
	port_window_report_input_mode(1, 0);
	port_window_mouse_turn(1, 1, &right, &down);
	port_window_mouse_turn(0, 0, &right, &down);
	push_motion(5, 0);
	present();
	read_pad();
	check("zoom", "only the look axis speeds up for the keyboard's new controller",
		pad.left_x > 0 && pad.left_x < pad.right_x && pad.right_x < 32767);
	keyboard_seat = 0;
	read_pad();
	check("zoom", "the next controller does not inherit zoom", pad.left_x > 0 && pad.left_x == pad.right_x);
}

/* ---- the mouse's capture, the pointer's place and the click that returns ---- */

/* Present a frame and return 1 if the next gamepad read would turn the view. */
static int present_and_check_turn(void)
{
	present();
	read_pad();
	return pad.right_x != 0 || pad.right_y != 0;
}

/* Moves the hand and returns whether the right stick turns after it. */
static int view_turns(int across)
{
	push_motion(across, 0);
	return present_and_check_turn();
}

/* Check when the window captures the mouse again: after a capture, a change
   of focus or an input device that came or went, and never while the hand
   rests. A Wayland desktop holds the pointer only for a mouse that is
   present when the window captures it. */
static void part_late_mouse(void)
{
	unsigned long taken, again;
	int i, turned;
	driver_name = "wayland";
	present();
	frames(5);
	taken = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "the first motion of all takes the captured mouse again, once", library.taken == taken + 1 &&
		library.let_go >= 1);
	frames(90);
	check("late-mouse", "while the hand rests it is not: unplugged just then, the mouse could take the desktop with it",
		library.taken == taken + 1);
	push_motion(3, 0);
	present();
	check("late-mouse", "nor at the motion after the rest: none of the hand's motions is lost", library.taken == taken + 1);
	devices_changes++;
	frames(1);
	again = library.taken;
	turned = view_turns(-349);
	check("late-mouse", "a mouse that is plugged in again: its first motion takes it, and not the plugging in",
		again == taken + 1 && library.taken == taken + 2);
	check("late-mouse", "that motion is the way to the pointer's new place, and does not turn the view", !turned);
	check("late-mouse", "the next one does", view_turns(40) && library.taken == taken + 2);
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

/* Switch to full screen or back and return true if the view turns.
   Simulate the order of events on Wayland. The new size arrives first.
   With the next mouse movement, the library reports the captured
   pointer's new position in the window as if the mouse moved that far. */
static int switch_and_leap(const char *driver, double pause)
{
	int leapt;
	driver_name = driver;
	tap(KEY_F11);
	present();
	push_window(SIZE_CHANGED);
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
		/* The window waits for motion after at least 0.3 seconds and two frames.
		   Try a motion long after those limits and one just after them. */
		leapt |= switch_and_leap("wayland", i < 2 ? 3 : 0.4);
		turns &= view_turns(40);
		frames(0.5);
	}
	check("placed-pointer", "Wayland, full screen and back, twice: the pointer's new place in the window, which the library "
		"tells as a motion of 376 pixels, does not turn the view", !leapt);
	check("placed-pointer", "and the hand's next motion does", turns);
	queue_event(DISPLAY_EVENT);
	frames(0.5);
	push_motion(-388, -148);
	leapt = view_turns(1);
	check("placed-pointer", "Wayland, a display came or went, and the window's size stayed: the same",
		!leapt && view_turns(40));
	check("placed-pointer", "on X11 nothing is left out", switch_and_leap("x11", 3));
}

/* Return true if the first mouse motion after focus returns turns the view.
   Simulate a switch that moves the keyboard and mouse between two PCs.
   The window loses and regains focus. The first motion reports the
   pointer's new position. */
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

/* Switches to full screen or back and returns whether the view turned.
   library.held_changes and loose_changes then tell whether the window held the mouse during the switch. */
static int full_screen_with_mouse(void)
{
	library.held_changes = library.loose_changes = 0;
	tap(KEY_F11);
	return present_and_check_turn();
}

/* Ask for the X server on a Wayland desktop. */
static void set_up_xwayland(void)
{
	setenv("WAYLAND_DISPLAY", "wayland-0", 1);
	setenv("HALO2_PORT_WINDOW_DRIVER", "x11", 1);
}

/* Check that a window of a Wayland desktop's X server lets the mouse go while it changes to full screen and back. */
static void part_freed_pointer(void)
{
	int turned;
	set_up_xwayland();
	library.x = 100;
	library.y = 60;
	present();
	frames(1);
	turned = full_screen_with_mouse();
	check("freed-pointer", "a Wayland desktop's X server, to full screen: the mouse is let go before the change and held "
		"again after it", library.loose_changes == 1 && library.held_changes == 0 && library.captured);
	check("freed-pointer", "its pointer is put in the middle of the window",
		library.put_x == library.old_width / 2 && library.put_y == library.old_height / 2);
	frames(1);
	turned |= full_screen_with_mouse();
	check("freed-pointer", "and back: let go again, with the pointer where the window's middle will be",
		library.loose_changes == 1 && library.held_changes == 0 && library.captured &&
		library.put_x == 100 + library.old_width / 2 && library.put_y == 60 + library.old_height / 2);
	check("freed-pointer", "the pointer's way there does not turn the view", !turned);
	frames(3);
	check("freed-pointer", "the hand's next motion does", view_turns(40));
	push_focus(0);
	present();
	full_screen_with_mouse();
	check("freed-pointer", "without the focus the mouse is not taken", !library.captured);
}

/* Check that a window of an X desktop holds the mouse during the change. */
static void part_freed_pointer_not(void)
{
	setenv("HALO2_PORT_WINDOW_DRIVER", "x11", 1);
	present();
	full_screen_with_mouse();
	check("freed-pointer", "on an X desktop the mouse stays held", library.held_changes == 1);
}

/* Check that the mouse stays held during the change if the library has no call to put the pointer at a place. */
static void part_freed_pointer_without(void)
{
	set_up_xwayland();
	library.lacks = "SDL_WarpMouseInWindow";
	present();
	full_screen_with_mouse();
	check("freed-pointer", "and with a library that cannot put the pointer anywhere", library.held_changes == 1);
}

/* Move the pointer without sending a mouse motion event, then present a frame.
   On Wayland, SDL 2 running on SDL 3 reports a change in pointer position
   when a mouse is plugged in again. It sends no motion event until the
   window captures the mouse again. */
static void loose_mouse_moves(void)
{
	library.mouse_x += 40;
	present();
}

enum { SDL_2_ON_3_PATCH = 70 };

/* Check when the window takes the mouse again with an SDL 2 made on SDL 3.
   The window knows such a library by a patch number of 50 or more. */
static void part_mouse_plugged_in(void)
{
	unsigned long taken;
	driver_name = "wayland";
	library.patch = SDL_2_ON_3_PATCH;
	library.mouse_x = 300;
	present();
	check("late-mouse", "a library made on version 3: a pointer somewhere in the window as it opens is taken once",
		library.taken == 1);
	view_turns(3);
	taken = library.taken;
	frames(90);
	view_turns(3);
	check("late-mouse", "a mouse that rests or is held is not let go and taken again",
		library.taken == taken);
	loose_mouse_moves();
	check("late-mouse", "a mouse that is plugged in again: its first motion, which is not told, takes it",
		library.taken == taken + 1 && library.captured);
	loose_mouse_moves();
	check("late-mouse", "and not each one after that", library.taken == taken + 1);
	frames(0.3);
	loose_mouse_moves();
	check("late-mouse", "but the next one a quarter of a second later, where that was too early", library.taken == taken + 2);
	push_focus(0);
	present();
	loose_mouse_moves();
	check("late-mouse", "without the focus the mouse is left alone", library.taken == taken + 2);
	frames(0.3);
	library.mouse_x += 40;
	push_focus(1);
	present();
	check("late-mouse", "the focus back, with the pointer elsewhere: the mouse is taken once", library.taken == taken + 3);
}

/* Let SDL capture and release the mouse, then fail the first attempt to take it again. */
static void fail_first_recapture(void)
{
	library.fails = "SDL_SetRelativeMouseMode";
	library.fails_after = 2;
	library.fails_for = 1;
}

/* After a failed recapture, wait past the retry interval. Send a motion
   event and change the pointer position. Check that capture returns. */
static void part_mouse_plugged_in_fails_once(void)
{
	driver_name = "wayland";
	library.patch = SDL_2_ON_3_PATCH;
	fail_first_recapture();
	present();
	loose_mouse_moves();
	frames(0.3);
	push_motion(3, 0);
	library.mouse_x += 3;
	present();
	check("late-mouse", "a mouse plugged in again that could not be taken, once: its next motion takes it", library.captured);
}

/* Checks that the mouse is captured again after one failed attempt,
   further motion and a click. */
static void part_capture_fails_once(void)
{
	fail_first_recapture();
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
	check("late-mouse", "the mouse could not be taken again at its first motion, once: the next motion or a click takes it",
		library.captured);
}

/* Set the SDL timestamp of the event just queued, in milliseconds. */
static void set_event_time(unsigned milliseconds)
{
	library.events[(library.next_event - 1) % EVENT_CAPACITY][EVENT_TIME] = milliseconds;
}

/* Checks that the click that brings the player back to the window fires no shot,
   but the next click does. Losing and regaining focus in the same batch of
   opening events must still let the first click through. */
static void part_return_click(void)
{
	const unsigned focus_at_start = 60000, regained_focus = 70000;
	present();
	push_focus(1);
	push_focus(0);
	push_focus(1);
	set_event_time(focus_at_start);
	push_button(1, 1);
	set_event_time(focus_at_start + 2);
	present();
	read_pad();
	check("return-click",
		"a press with the window's first focus is the player's own, though the library made the window twice",
		pad.analog[_gamepad_button_right_trigger] == 255);

	push_button(1, 0);
	present();
	push_focus(0);
	present();
	push_focus(1);
	set_event_time(regained_focus);
	push_button(1, 1);
	set_event_time(regained_focus + 4);
	present();
	read_pad();
	check("return-click", "the click that brings the player back to the window fires no shot", nothing_held());
	push_button(1, 0);
	set_event_time(regained_focus + 90);
	push_button(1, 1);
	set_event_time(regained_focus + 300);
	present();
	read_pad();
	check("return-click", "the next one does", pad.analog[_gamepad_button_right_trigger] == 255);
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
		pad.analog[_gamepad_button_y] == 255 && pad.analog[_gamepad_button_right_trigger] == 255);
	push_button(1, 0);
	tap(KEY_SPACE);
	push_wheel(1);
	push_focus(0);
	present();
	/* A wheel notch finishes without the focus. It is down for two reads and up for one. */
	read_pad();
	check("focus", "only the notch in progress finishes after focus is lost, the waiting tap is dropped",
		pad.analog[3] == 255 && !pad.analog[0]);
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
	check("focus", "and the mouse counts again", pad.right_x < 0 && pad.analog[_gamepad_button_right_trigger] == 255);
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

/* port_gamepad_claim gives the keyboard port zero in these tests. */
enum { ALL_PORTS = 0xf, PORTS_EXCEPT_KEYBOARD = ALL_PORTS & ~1u };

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
		"are let go", pads_away == PORTS_EXCEPT_KEYBOARD && nothing_held());
	push_focus(1);
	present();
	check("pads", "in front again: they are the game's again", pads_away == 0);
	port_window_end();
	check("pads", "closed: none is, until the run has ended", pads_away == PORTS_EXCEPT_KEYBOARD);
	port_window_on_key(KEY_SPACE, 1);
	read_pad();
	check("pads", "a key pressed after the close never reaches the gamepad", nothing_held());
}

static void part_pads_beside(void)
{
	setenv("HALO2_PORT_WINDOW_PLAYER", "first", 1);
	present();
	push_focus(0);
	present();
	check("pads", "the keyboard beside the first gamepad: the player is away from that one too", pads_away == ALL_PORTS);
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
	check("pads", "from then on the player is away from that gamepad too", pads_away == ALL_PORTS && lent == before);
}

static void part_pads_fourth_away(void)
{
	present();
	push_focus(0);
	present();
	pad_joined = 1;
	present();
	check("pads", "a fourth gamepad plugged in while another program is in front is silent too", pads_away == ALL_PORTS);
	push_focus(1);
	present();
	check("pads", "and is the game's with the focus", pads_away == 0);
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
	check("pads", "and from its first focus on it counts", pads_away == PORTS_EXCEPT_KEYBOARD);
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
		pressed += pad.analog[_gamepad_button_right_trigger] == 255;
		notch += pad.analog[_gamepad_button_y] == 255;
	}
	unlink(name);
	check("focus", "a scripted mouse still turns, presses and gives a notch in a window without the focus",
		turned >= 8 && pressed >= 4 && notch >= 1);
}
