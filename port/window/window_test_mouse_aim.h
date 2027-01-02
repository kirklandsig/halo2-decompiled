/* port/window/window_test_mouse_aim.h tests how mouse motion and phone
   tilt turn the view in window_test.cpp. Start at mode_aim for direct
   mouse aiming on or off. test.py turns it on or off with
   HALO2_PORT_WINDOW_MOUSE_AIM. The argument of mode_aim only says which
   checks to make. aim_dragging checks touch and aim assist. The last
   check in mode_aim combines both turns when direct mouse aiming is on.
   mode_aim_map checks sensitivity and a reversed vertical mouse axis.
   aim_menu_keys checks who gets the buttons during scripts and pauses.
   aim_test_layouts and aim_test_seats check weapon and vehicle actions.

   mode_aim_zoom checks both mouse modes with two local players.
   window_test_aim.cpp supplies the simulated players for mouse_look.cpp.
   Each test frame reads the gamepad before applying the player's turn. */

#include "window_test_clock.h"

bool port_mouse_aims(long player_index);
void port_mouse_look(long player_index, float *yaw_delta, float *pitch_delta);
void aim_test_player(long port);
void aim_test_far_player();
void aim_test_no_unit();
bool aim_test_layouts();
bool aim_test_seats();
void aim_test_update();
void aim_test_zoom(float magnification);
void aim_test_split();
void aim_test_change_weapon();
void aim_test_ride_zoomed();
void aim_test_grenade_seat(bool weapons, bool boarding, long marker, bool melee_on_trigger);
void aim_test_stun(float amount, float most);
void aim_test_pause(bool paused);
void aim_test_menu(bool open);
void aim_test_invert(long port, bool always, bool in_flight, bool flies);
void aim_test_script(bool holds_view, unsigned long locks);
unsigned long aim_test_locks();
void aim_test_drag_frame(bool riding, bool stick, bool tracking, float *yaw, float *pitch);
void aim_test_phone(float right, float down);
bool aim_test_phone_zoomed();
bool aim_test_phone_may_turn();
/* Return the actions recorded for scripts and clear them for the next check. */
unsigned long aim_test_seen();

/* Scripts record the view direction after inversion and the hand's original
   vertical motion. The four view bits also select directions a script can block. */
enum
{
	SEEN_UP = 1 << 10, SEEN_DOWN = 1 << 11, SEEN_LEFT = 1 << 12, SEEN_RIGHT = 1 << 13,
	SEEN_HAND_UP = 1 << 23, SEEN_HAND_DOWN = 1 << 24, WAITS_FOR_CONFIRM = 1 << 2
};

/* one pixel of motion at sensitivity 1, in radians */
static const double AIM_PIXEL = 0.05 * 3.14159265358979 / 180;

static double g_left, g_up; /* the turn so far */

static void aim_frame()
{
	float yaw = 0, pitch = 0;
	aim_test_update();
	read_pad(g_pad);
	port_mouse_look(0, &yaw, &pitch);
	g_left += yaw;
	g_up += pitch;
}

/* Checks the accumulated turn against the expected pixels right and down,
   allowing for rounding. The game counts left and up as positive.
   Clears both totals whether the comparison passes or fails. */
static bool aim_turned(double right, double down)
{
	const double horizontal_error = g_left / AIM_PIXEL + right;
	const double vertical_error = g_up / AIM_PIXEL + down;
	const double tolerance = 1e-5 * (1 + (right < 0 ? -right : right) + (down < 0 ? -down : down));
	const bool same = horizontal_error < tolerance && horizontal_error > -tolerance &&
		vertical_error < tolerance && vertical_error > -tolerance;
	if (!same)
		printf("NOTE aim: %.5f right and %.5f down in place of %.5f and %.5f\n", -g_left / AIM_PIXEL,
			-g_up / AIM_PIXEL, right, down);
	g_left = g_up = 0;
	return same;
}

/* Spreads mouse motion over the given number of frames with the same
   number of reports in each. It does not set the frame duration. */
static void aim_second(int right, int down, int frames, int reports)
{
	int steps = frames * reports, x = 0, y = 0;
	for (int i = 1; i <= steps; i++)
	{
		int to_x = right * i / steps, to_y = down * i / steps;
		push_motion(to_x - x, to_y - y);
		x = to_x;
		y = to_y;
		if (i % reports == 0)
			aim_frame();
	}
}

/* Open the window and gamepad and return the keyboard player's port.
   Return -1 if opening fails. On success, give the window focus, assign
   the simulated player to that port and run one test frame. */
static int aim_begins()
{
	struct port_window_status status;
	start_input();
	if (!open_window_and_pad(0))
		return -1;
	push_window(LIBRARY_FOCUS_GAINED);
	port_window_read_status(&status);
	aim_test_player(status.port);
	aim_frame();
	return status.port;
}

/* Tilt the phone and run one test frame. The angles are given in pixels of
   mouse motion at sensitivity 1, the unit that aim_turned checks. */
static void aim_tilt(double right, double down)
{
	aim_test_phone((float)(right * AIM_PIXEL), (float)(down * AIM_PIXEL));
	aim_frame();
}

/* Check that W still drives the stick when a script holds the camera, even in
   a scene without a unit. Only a menu or pause takes the buttons. */
static void aim_menu_keys(int port)
{
	reported_screen = PORT_WINDOW_MENU;
	aim_test_script(true, 0);
	aim_frame();
	push_key(KEY_W, true);
	aim_frame();
	TEST_CHECK("aim", "a script stops the phone turning but W still pushes the stick",
		!aim_test_phone_may_turn() && sticks_are(0, 32767, 0, 0) && !g_state.Gamepad.wButtons);
	aim_test_no_unit();
	aim_frame();
	aim_frame();
	TEST_CHECK("aim", "the scene keeps W on the stick", sticks_are(0, 32767, 0, 0) && !g_state.Gamepad.wButtons);
	push_key(KEY_W, false);
	aim_test_player(port);
	aim_test_pause(true);
	aim_frame();
	push_key(KEY_W, true);
	aim_frame();
	TEST_CHECK("aim", "a pause takes W for Up and stops the phone turning",
		!aim_test_phone_may_turn() && g_state.Gamepad.wButtons == PAD_UP && !g_state.Gamepad.sThumbLY);
	push_key(KEY_W, false);
	aim_test_pause(false);
	aim_frame();
	reported_screen = PORT_WINDOW_PLAY;
}

/* Check how phone tilt turns the view and what scripts see.
   Zoom, pauses and script restrictions affect tilt as they affect
   mouse motion. The game's vertical inversion setting has no effect
   on tilt. aim_not_asked_for checks that a player who aims by tilt
   alone keeps aim assist. */
static void aim_tilting(int port)
{
	aim_tilt(200, 100);
	TEST_CHECK("aim", "a tilted phone turns the view by its angle, and a lesson sees the look", aim_turned(200, 100) &&
		aim_test_seen() == (SEEN_DOWN | SEEN_RIGHT | SEEN_HAND_DOWN) && !aim_test_phone_zoomed());
	aim_test_zoom(5);
	aim_tilt(200, -100);
	TEST_CHECK("aim", "zoomed five times, a fifth of the angle, and the phone's part is told of the zoom",
		aim_turned(40, -20) && aim_test_phone_zoomed());
	aim_test_player(port);
	aim_test_invert(port, true, true, true);
	aim_test_seen();
	aim_tilt(0, 30);
	TEST_CHECK("aim", "the game's own inversion leaves a tilted phone alone", aim_turned(0, 30) &&
		aim_test_seen() == (SEEN_DOWN | SEEN_HAND_DOWN));
	aim_test_player(port);
	aim_test_pause(true);
	aim_tilt(50, 50);
	aim_test_pause(false);
	aim_test_script(true, 0);
	aim_tilt(50, 50);
	aim_test_script(false, SEEN_LEFT);
	aim_tilt(-50, 50);
	aim_test_script(false, 0);
	aim_frame();
	TEST_CHECK("aim", "a pause and a script hold a tilted phone's turn, and a blocked direction it alone", aim_turned(0, 50));
	reported_screen = PORT_WINDOW_MENU;
	aim_test_menu(true);
	aim_tilt(50, 50);
	bool told_of_menu = !aim_test_phone_may_turn();
	push_key(KEY_W, true);
	aim_frame();
	bool moves_menu = g_state.Gamepad.wButtons == PAD_UP && g_state.Gamepad.sThumbLY == 0;
	aim_test_menu(false);
	aim_frame();
	TEST_CHECK("aim", "a menu over a game that goes on holds a tilted phone's turn, and the phone's part is told",
		aim_turned(0, 0) && told_of_menu && aim_test_phone_may_turn());
	aim_frame();
	TEST_CHECK("aim", "the same report changes W to Up and releases it on return to play",
		moves_menu && !g_state.Gamepad.wButtons && !g_state.Gamepad.sThumbLY);
	push_key(KEY_W, false);
	aim_frame();
	reported_screen = PORT_WINDOW_PLAY;
	aim_test_player(port);
}

/* One quarter second at full stick or a 20 mm drag on each axis. */
static bool drag_turns(bool riding, bool stick, double right, double up, bool tracking = false)
{
	float yaw, pitch;
	read_pad(g_pad);
	aim_test_drag_frame(riding, stick, tracking, &yaw, &pitch);
	g_left += yaw;
	g_up += pitch;
	return aim_turned(right / .05, -up / .05);
}

static void aim_dragging()
{
	aim_test_player(0);
	TEST_CHECK("aim", "the slow seat replaces the stick rates on both axes",
		drag_turns(false, true, 30, 15) && drag_turns(true, true, 6, 3));
	TEST_CHECK("aim", "20 mm turns 30 degrees on foot and in the slow seat, with shot correction",
		drag_turns(false, false, 30, 30) && drag_turns(true, false, 30, 30) && !port_mouse_aims(0));
	TEST_CHECK("aim", "a target halves the drag and adds half its own motion",
		drag_turns(true, false, 15 - .125 / (20 * AIM_PIXEL), 15, true));
	aim_test_player(0);
	aim_test_invert(0, false, true, true);
	aim_test_zoom(2);
	aim_test_stun(.5f, .8f);
	aim_test_phone(0, (float)(-10 * 20 * AIM_PIXEL));
	TEST_CHECK("aim", "zoom and stun scale both turns, flight inversion reverses only the drag",
		drag_turns(true, false, 9, -6));
	aim_test_player(0);
	aim_test_script(false, SEEN_RIGHT);
	TEST_CHECK("aim", "a script sees a drag and blocks one direction",
		drag_turns(false, false, 0, 30) && aim_test_seen() == (SEEN_HAND_UP | SEEN_UP | SEEN_RIGHT));
	aim_test_script(false, 0);
	aim_test_menu(true);
	TEST_CHECK("aim", "the menu takes the drag", drag_turns(false, false, 0, 0));
	aim_test_player(0);
}

/* Check that with direct mouse aiming off, the mouse moves the right
   stick and sends no separate turn to the game or its scripts.
   Phone tilt still turns the view and the player keeps aim assist. */
static void aim_not_asked_for()
{
	TEST_CHECK("aim", "not asked for: nobody aims with the mouse", !port_mouse_aims(0));
	present_test_frame();
	window_test_advance(30000);
	push_motion(30, 15);
	aim_frame();
	TEST_CHECK("aim", "not asked for: the mouse is the right stick and turns nothing beside it",
		aim_turned(0, 0) && g_state.Gamepad.sThumbRX > STICK_DEAD_ZONE &&
		g_state.Gamepad.sThumbRY < -STICK_DEAD_ZONE);
	TEST_CHECK("aim", "not asked for: the scripts have seen no look of the mouse's own", aim_test_seen() == 0);
	/* The stick keeps the mouse's last speed until the next sample. Let the mouse come to rest. */
	present_test_frame();
	window_test_advance(30000);
	aim_frame();
	aim_menu_keys(0);
	aim_tilting(0);
	aim_dragging();
	TEST_CHECK("aim", "a player who tilts a phone keeps the help with the aim", !port_mouse_aims(0));
}

/* Check that the same total motion gives the same turn over 30 and 60
   frames. Fivefold zoom reduces the turn to one fifth. A player who is
   half stunned, where a full stun takes four fifths, turns by three fifths.
   Check that the right stick is centered on the last read. */
static void aim_angles(int port)
{
	static const int paces[2] = { 30, 60 };
	for (int i = 0; i < 2; i++)
	{
		int frames = paces[i];
		char what[160];
		aim_second(37, -11, frames, 1);
		host_snprintf(what, sizeof(what), "%d pictures a second: a slow hand's 37 right and 11 up turn just that", frames);
		TEST_CHECK("aim", what, aim_turned(37, -11));
		aim_second(-12007, 3001, frames, 8);
		host_snprintf(what, sizeof(what),
			"%d pictures a second: a quick hand's 12,007 left and 3,001 down too, in 8 reports a picture",
			frames);
		TEST_CHECK("aim", what, aim_turned(-12007, 3001));
		aim_test_zoom(5);
		aim_second(1000, 500, frames, 2);
		host_snprintf(what, sizeof(what), "%d pictures a second: zoomed five times, a fifth of the angle", frames);
		TEST_CHECK("aim", what, aim_turned(200, 100));
		aim_test_player(port);
	}
	aim_test_stun(0.5f, 0.8f);
	aim_second(1000, 500, 30, 2);
	TEST_CHECK("aim", "half stunned, where that takes four fifths at most: three fifths of the angle, as with the stick",
		aim_turned(600, 300));
	aim_test_player(port);
	TEST_CHECK("aim", "and the right stick stands still all the while", sticks_are(0, 0, 0, 0));
}

/* A turn consumes the motion from one gamepad read. The next read
   discards any unused motion, as does losing focus. */
static void aim_given_once()
{
	push_motion(40, 0);
	aim_frame();
	float yaw = 0, pitch = 0;
	port_mouse_look(0, &yaw, &pitch);
	TEST_CHECK("aim", "a picture's motion is given once", yaw == 0 && pitch == 0 && aim_turned(40, 0));
	push_motion(900, 0);
	read_pad(g_pad);
	push_motion(7, 0);
	aim_frame();
	TEST_CHECK("aim", "the motion of a read that turned no view (a menu, a loading) is gone at the next",
		aim_turned(7, 0));
	push_motion(300, 0);
	push_window(LIBRARY_FOCUS_LOST);
	push_motion(300, 0);
	push_window(LIBRARY_FOCUS_GAINED);
	aim_frame();
	TEST_CHECK("aim", "motion before the focus was lost, and at another program's window, turns nothing",
		aim_turned(0, 0));
}

/* Check that a pause discards mouse motion and a script can block
   all turns or just selected directions. Check that the script keeps
   its button lock and can detect a turn once the locks are clear. */
static void aim_not_allowed()
{
	aim_test_pause(true);
	push_motion(50, 50);
	aim_frame();
	aim_test_pause(false);
	aim_frame();
	TEST_CHECK("aim", "a pause: no turn, and none of it afterwards", aim_turned(0, 0));
	aim_test_script(true, 0);
	aim_test_seen();
	push_motion(50, 50);
	aim_frame();
	aim_test_script(false, 0);
	TEST_CHECK("aim", "a script that holds the view still: no turn", aim_turned(0, 0) && aim_test_seen() == 0);
	aim_test_script(false, SEEN_LEFT | SEEN_DOWN | WAITS_FOR_CONFIRM);
	push_motion(-20, 20);
	aim_frame();
	bool blocked = aim_turned(0, 0);
	push_motion(20, -20);
	aim_frame();
	TEST_CHECK("aim", "a script that blocks left and down: neither, but right and up", blocked && aim_turned(20, -20));
	TEST_CHECK("aim", "and the button it waits to be let go of is still waited for",
		aim_test_locks() == (SEEN_LEFT | SEEN_DOWN | WAITS_FOR_CONFIRM));
	aim_test_script(false, 0);
	aim_test_seen();
	push_motion(5, -5);
	aim_frame();
	TEST_CHECK("aim", "a lesson that waits for a look sees one up and right", aim_turned(5, -5) &&
		aim_test_seen() == (SEEN_UP | SEEN_RIGHT | SEEN_HAND_UP));
}

/* Check vertical inversion for all movement and for flight alone.
   Scripts still see which way the hand moved. */
static void aim_inverted(int port)
{
	aim_test_invert(port, true, false, false);
	push_motion(0, 30);
	aim_frame();
	TEST_CHECK("aim", "the game's own setting turns up and down round, and a lesson still sees the hand's way",
		aim_turned(0, -30) && aim_test_seen() == (SEEN_UP | SEEN_HAND_DOWN));
	aim_test_invert(port, false, true, false);
	push_motion(0, 30);
	aim_frame();
	bool on_foot = aim_turned(0, 30);
	aim_test_invert(port, false, true, true);
	push_motion(0, 30);
	aim_frame();
	TEST_CHECK("aim", "turned round for flight alone: on foot not, in flight yes", on_foot && aim_turned(0, -30));
}

/* Check that a right stick key still pushes the stick beside the mouse's
   turn. Check that the mouse does not turn a player at another gamepad
   and does not aim for a player on another PC or for no player. */
static void aim_other_players(int port)
{
	push_key(KEY_L, true);
	push_motion(10, 0);
	aim_frame();
	TEST_CHECK("aim", "a key of the right stick still pushes it, beside the mouse's turn", aim_turned(10, 0) &&
		sticks_are(0, 0, 32767, 0));
	push_key(KEY_L, false);
	aim_test_player(port + 1);
	push_motion(10, 0);
	aim_frame();
	TEST_CHECK("aim", "a player at another gamepad is not turned by the mouse", !port_mouse_aims(0) &&
		aim_turned(0, 0));
	aim_test_player(port);
	aim_test_far_player();
	TEST_CHECK("aim", "nor is a player of another PC, or none", !port_mouse_aims(0) && !port_mouse_aims(-1));
}

static void mode_aim(bool on)
{
	window_test_clock_freeze();
	const int port = aim_begins();
	if (port < 0)
		return;
	if (!on)
	{
		aim_not_asked_for();
		return;
	}
	TEST_CHECK("aim", "the player of the window's port aims with the mouse", port_mouse_aims(0));
	TEST_CHECK("aim", "one weapon and two follow the controller's zoom, grenade and trigger layouts", aim_test_layouts());
	TEST_CHECK("aim", "each drive covers driver, gunner, both and neither, then the gun tests cover secondary fire",
		aim_test_seats());
	aim_test_player(port);
	aim_angles(port);
	aim_given_once();
	aim_not_allowed();
	aim_inverted(port);
	aim_other_players(port);
	aim_test_player(port);
	push_motion(10, 0);
	aim_tilt(5, 7);
	TEST_CHECK("aim", "the mouse's turn and a phone's add up", aim_turned(15, 7));
}

/* The same turn but for its last binary digit: the compiler may round a product once or twice. */
static bool turned(float turn, double expected)
{
	const double off = turn - expected;
	return expected * expected * 1e-12 >= off * off;
}

/* The game takes the stick before it asks for the mouse's own turn.
   Report both players first, with the other controller last. Then move
   7 counts right and 4 up in an eighth of a second at sensitivity 1.5.
   Compare turns exactly in direct mode and stick counts otherwise,
   including with the factor unset or 1. */
static bool aim_zoom_motion(bool direct, double factor, float magnification)
{
	aim_frame();
	float yaw = 0, pitch = 0;
	port_mouse_look(1, &yaw, &pitch);
	window_test_advance(125000);
	push_motion(7, -4);
	read_pad(g_pad);
	port_mouse_look(1, &yaw, &pitch);
	if (yaw || pitch)
		return false;
	port_mouse_look(0, &yaw, &pitch);
	const double speed = 1.5 * factor;
	if (direct)
	{
		const float scale = 1.0f / magnification;
		return sticks_are(0, 0, 0, 0) && turned(yaw, -7 * speed * AIM_PIXEL * scale) &&
			turned(pitch, 4 * speed * AIM_PIXEL * scale);
	}
	const double travel = speed * (32767 - STICK_DEAD_ZONE) / 125;
	return yaw == 0 && pitch == 0 && sticks_are(0, 0, STICK_DEAD_ZONE + (int)(7 * travel),
		STICK_DEAD_ZONE + (int)(4 * travel));
}

static void mode_aim_zoom(bool direct, double factor)
{
	window_test_clock_freeze();
	if (aim_begins() < 0)
		return;
	aim_test_split();
	push_button(2, true);
	TEST_CHECK("aim", "a zoom press and the other player's zoom leave the mouse alone",
		aim_zoom_motion(direct, 1, 1) && g_state.Gamepad.wButtons == PAD_RIGHT_STICK);
	push_button(2, false);
	aim_test_zoom(5);
	TEST_CHECK("aim", "the mouse player's desired level counts before the unit catches up",
		aim_zoom_motion(direct, factor, 5));
	aim_test_change_weapon();
	TEST_CHECK("aim", "changing weapon clears the level and restores normal speed", aim_zoom_motion(direct, 1, 1));
	aim_test_ride_zoomed();
	TEST_CHECK("aim", "a rider at the second zoom level keeps the factor", aim_zoom_motion(direct, factor, 4));
	window_test_advance(125000);
	aim_tilt(24, -12);
	TEST_CHECK("aim", "only magnification slows the phone", aim_test_phone_zoomed() && aim_turned(6, -3));
	if (!direct && factor > 1)
	{
		window_test_advance(125000);
		push_motion(-50, -50);
		aim_frame();
		TEST_CHECK("aim", "the factor takes both axes to the stick's edge", sticks_are(0, 0, -32767, 32767));
	}
	aim_test_no_unit();
	TEST_CHECK("aim", "after death a level left in the controls no longer counts", aim_zoom_motion(direct, 1, 1));
	if (!direct)
	{
		window_test_advance(125000);
		push_motion(-100, -100);
		aim_frame();
		TEST_CHECK("aim", "a fast mouse reaches the same edge without zoom", sticks_are(0, 0, -32767, 32767));
	}
}

/* Check the mouse's sensitivity and a map that reverses its vertical axis.
   test.py sets HALO2_PORT_WINDOW_MOUSE=2.5 and a HALO2_PORT_WINDOW_MAP
   with righty:mousey~. */
static void mode_aim_map()
{
	if (aim_begins() < 0)
		return;
	push_motion(100, 40);
	aim_frame();
	TEST_CHECK("aim", "the mouse's speed is the measure, and mousey~ in a map turns up and down round",
		aim_turned(250, -100));
	/* The game reports the situation even with no mouse motion. */
	push_button(3, true);
	aim_frame();
	aim_frame();
	TEST_CHECK("aim", "the right click in the play map presses zoom alone",
		g_state.Gamepad.wButtons == PAD_RIGHT_STICK && !g_state.Gamepad.bAnalogButtons[_gamepad_button_left_trigger]);
	push_button(3, false);

	static const struct
	{
		bool weapons, boarding;
		long marker;
		bool melee_on_trigger;
		int b, trigger;
		const char *what;
	} cases[] = {
		{true, false, 0, false, 0, 255, "G presses the grenade trigger in an armed passenger seat"},
		{false, true, 7, true, 255, 0, "G presses B to plant when melee is on the trigger"},
		{false, true, 0, false, 0, 0, "G does nothing while boarding without a grenade marker"},
		{true, true, 0, false, 0, 0, "boarding still needs a marker when the seat allows weapons"},
		{false, false, 7, false, 0, 0, "a marker alone does not enable G in a seat without weapons"}
	};
	for (auto const &seat : cases)
	{
		aim_test_grenade_seat(seat.weapons, seat.boarding, seat.marker, seat.melee_on_trigger);
		aim_frame();
		push_key(KEY_G, true);
		aim_frame();
		aim_frame();
		TEST_CHECK("aim", seat.what, !g_state.Gamepad.wButtons && analog_is(0, seat.b, 0, 0, 0, 0, seat.trigger, 0));
		push_key(KEY_G, false);
		aim_frame();
	}
}
