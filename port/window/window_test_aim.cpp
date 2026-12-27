/* port/window/window_test_aim.cpp: the game's side of window_test.cpp's aim
   mode: the made-up records of one player, and mouse_look.cpp at work on
   them. The rules for the scripts are the game's own
   (player_control_update_action_flags, linked from
   src/player_control_view.cpp). A phone's tilt is made up too, since the
   runtime of a PC has none. */

#define port_gamepad_tilt aim_test_tilt
#include "mouse_look.cpp"

static s_player_datum g_test_player;
static s_record_pool g_test_pool;
static s_player_control_globals_view g_test_control;
static s_game_time_globals g_test_time;
static real g_test_magnification;
static bool g_test_flies;
/* the player's unit and the tag with the players' rules, as far as they are read */
static s_object_header_datum g_test_object_header;
static s_record_pool g_test_objects;
static s_unit_record g_test_unit;
static s_tag_header_globals g_test_globals;
static s_mouse_look_player_rules g_test_player_rules;

s_record_pool *g_player_records = &g_test_pool;
s_player_control_globals_view *g_player_control_globals = &g_test_control;
s_game_time_globals *g_game_time_globals = &g_test_time;
byte g_input_gamepad_globals[sizeof(s_player_gamepad_storage)];
s_record_pool *g_object_headers = &g_test_objects;
s_tag_header_globals *g_globals_tag = &g_test_globals;

real unit_zoom_level_scale(long unit_index, short zoom_level)
{
	return zoom_level == 0 ? g_test_magnification : 1.0f;
}

bool input_is_using_flight_controls(long gamepad_index)
{
	return g_test_flies;
}

/* how stunned the player is, 0 to 1, and how much of the turn that takes at most */
void aim_test_stun(real amount, real most)
{
	g_test_unit.stun_strength = amount;
	g_test_player_rules.turn_slowdown = most;
}

/* the player of this gamepad, who may turn freely: a game that runs, no
   script, no zoom, not stunned, nothing turned round */
void aim_test_player(long port)
{
	memset(&g_test_player, 0, sizeof(g_test_player));
	g_test_player.controller_index = port;
	g_test_pool.data = (byte *)&g_test_player;
	memset(&g_test_control, 0, sizeof(g_test_control));
	g_test_control.entries[0].desired_zoom_level = NONE;
	memset(&g_test_time, 0, sizeof(g_test_time));
	g_test_time.active = true;
	memset(g_input_gamepad_globals, 0, sizeof(g_input_gamepad_globals));
	g_test_flies = false;
	g_test_object_header.object = &g_test_unit;
	g_test_objects.data = (byte *)&g_test_object_header;
	g_test_globals.player_information = (byte *)&g_test_player_rules;
	aim_test_stun(0, 0);
}

/* Advance the simulated game by one update. The window uses this count
   to keep a short key press long enough for an update to see it.
   The wait also depends on the number of reads and has a time limit
   (window_player.c, port_window_kept). */
void aim_test_update()
{
	g_test_time.game_time++;
}

void aim_test_zoom(real magnification)
{
	g_test_control.entries[0].desired_zoom_level = 0;
	g_test_magnification = magnification;
}

/* The turn of a phone that comes with the next picture, in radians, and whether the last picture was asked for while the
   player was zoomed in. */
static real g_test_tilt_right, g_test_tilt_down;
static bool g_test_tilt_zoomed;

/* Turns the phone by these angles before the next picture. */
void aim_test_phone(real right, real down)
{
	g_test_tilt_right = right;
	g_test_tilt_down = down;
}

/* Whether the game asked for the last picture's turn as that of a player who is zoomed in. */
bool aim_test_phone_zoomed()
{
	return g_test_tilt_zoomed;
}

/* Stand in for port_gamepad_tilt and consume the phone's pending turn.
   Return 1 and give the angles if the first gamepad's player may turn
   and either angle is nonzero. Otherwise return 0 and give two zeros.
   Even a call that returns 0 clears the pending turn. Record whether
   the player is zoomed in on every call. */
int aim_test_tilt(int port, int may_turn, int zoomed, float *right, float *down)
{
	bool turns = port == 0 && may_turn && (g_test_tilt_right != 0 || g_test_tilt_down != 0);
	*right = turns ? g_test_tilt_right : 0;
	*down = turns ? g_test_tilt_down : 0;
	g_test_tilt_right = g_test_tilt_down = 0;
	g_test_tilt_zoomed = zoomed != 0;
	return turns;
}

/* Marks the test player as a player on another PC by setting the local user index to NONE. */
void aim_test_far_player()
{
	g_test_player.user_index = NONE;
}

void aim_test_pause(bool paused)
{
	g_test_time.is_paused = paused;
}

/* the player's own setting: up and down turned round always, or in flight */
void aim_test_invert(long port, bool always, bool in_flight, bool flies)
{
	s_player_gamepad_storage *gamepads = (s_player_gamepad_storage *)g_input_gamepad_globals;
	gamepads->preferences[port].is_look_inverted = always;
	gamepads->preferences[port].is_flight_look_inverted = in_flight;
	g_test_flies = flies;
}

/* a script's part: the view held still; the ways it blocks and the buttons
   it waits for (input_lock_mask) */
void aim_test_script(bool holds_view, unsigned long locks)
{
	g_test_control.look_restrictions = holds_view;
	g_test_control.input_lock_mask = locks;
}

unsigned long aim_test_locks()
{
	return g_test_control.input_lock_mask;
}

/* Return the actions recorded for scripts since the last call or player
   reset, whichever comes later. Clear the record for the next check. */
unsigned long aim_test_seen()
{
	unsigned long seen = g_test_control.action_mask;
	g_test_control.action_mask = 0;
	return seen;
}
