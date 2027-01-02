/* port/window/window_test_aim.cpp: the game's side of window_test.cpp's aim
   mode. aim_test_player sets up one player for mouse and phone aiming.
   aim_test_drag_frame runs the gamepad reader on foot and in a slow seat.
   aim_test_split adds another local player on a separate controller.
   aim_test_layouts checks action buttons on foot with one or two weapons.
   aim_test_seats checks driver and gunner roles and mounted weapons.
   The rules for the scripts are the game's own
   (player_control_update_action_flags, linked from
   src/players/player_control_view.cpp). A phone's tilt is made up too, since the
   runtime of a PC has none. */

#define port_gamepad_fire_both aim_test_fire_both
#define port_gamepad_drag aim_test_drag
#define port_gamepad_tilt aim_test_tilt
#include "mouse_look.cpp"

static s_player_datum g_test_players[2];
static s_player_datum &g_test_player = g_test_players[0];
static s_record_pool g_test_pool;
static s_player_control_globals_view g_test_control;
static s_game_time_globals g_test_time;
static real g_test_magnification;
static bool g_test_flies;
static bool g_test_in_menu;
/* the player's unit and the tag with the players' rules, as far as they are read */
static s_object_header_datum g_test_headers[5]; /* rider, vehicle, weapon, mount, second weapon */
static s_tag_instance g_test_tags[2];
static s_current_game g_test_game;
s_tag_instance *g_tag_instances = g_test_tags;
s_current_game *g_current_game = &g_test_game;
static s_record_pool g_test_objects;
static s_unit_record g_test_unit;
static s_tag_header_globals g_test_globals;
static s_unit_player_settings g_test_player_rules;

s_record_pool *g_player_records = &g_test_pool;
s_player_control_globals_view *g_player_control_globals = &g_test_control;
s_game_time_globals *g_game_time_globals = &g_test_time;
byte g_input_gamepad_globals[sizeof(s_player_gamepad_storage)];
s_record_pool *g_object_headers = &g_test_objects;
s_tag_header_globals *g_globals_tag = &g_test_globals;

/* The game supplies the hand test. Stand in for the slot, network and weapon tag. */
#include "../../src/characters/unit_dual_wielding.cpp"
static bool touch_both, guest, objective;
static int hands;

int aim_test_fire_both(int seat) { return touch_both && seat == 0; }
bool player_slot_is_guest(long controller) { return guest; }
bool game_is_distributed_client() { return g_test_game.simulation_mode == _simulation_distributed_client; }
short weapon_get_special_kind(long weapon) { return objective ? _weapon_objective_flag_or_bomb : 0; }

/* Every active zoom level in this test uses the same magnification. */
real unit_zoom_level_scale(long unit_index, short zoom_level)
{
	return zoom_level == NONE ? 1.0f : g_test_magnification;
}

/* All controllers in the fixture share the flight setting. */
bool input_is_using_flight_controls(long gamepad_index)
{
	return g_test_flies;
}

/* whether a menu has the player's input */
bool __stdcall window_manager_is_input_captured(long controller_index)
{
	return g_test_in_menu;
}

/* Opens or closes a menu over a game that goes on. */
void aim_test_menu(bool open)
{
	g_test_in_menu = open;
}

/* how stunned the player is, 0 to 1, and how much of the turn that takes at most */
void aim_test_stun(real amount, real most)
{
	g_test_unit.stun_strength = amount;
	g_test_player_rules.turn_and_jump_stun_penalty = most;
}

/* Resets the first player to use this gamepad and turn freely: a
   game that runs, no script, no zoom, not stunned, nothing turned round.
   A pending turn of the phone stays. */
void aim_test_player(long port)
{
	memset(&g_test_player, 0, sizeof(g_test_player));
	g_test_player.controller_index = port;
	g_test_pool.data = (byte *)g_test_players;
	memset(&g_test_control, 0, sizeof(g_test_control));
	g_test_control.entries[0].desired_zoom_level = NONE;
	memset(&g_test_time, 0, sizeof(g_test_time));
	g_test_time.active = true;
	memset(g_input_gamepad_globals, 0, sizeof(g_input_gamepad_globals));
	g_test_flies = g_test_in_menu = false;
	g_test_headers[0].object = &g_test_unit;
	g_test_objects.data = (byte *)g_test_headers;
	g_test_unit.parent_index = g_test_unit.parent_seat_index = NONE;
	g_test_unit.primary_weapon_slot = 0;
	g_test_unit.secondary_weapon_slot = NONE;
	auto gamepads = (s_player_gamepad_storage *)g_input_gamepad_globals;
	auto buttons = gamepads->preferences[port].button_map;
	buttons[_gamepad_action_zoom] = _gamepad_button_right_stick;
	buttons[_gamepad_action_jump] = _gamepad_button_a;
	buttons[_gamepad_action_throw_grenade] = _gamepad_button_left_trigger;
	buttons[_gamepad_action_melee] = _gamepad_button_b;
	gamepads->mapped[port].dual_fire_action_index = _gamepad_action_throw_grenade;
	gamepads->mapped[port].b_button_action_index = _gamepad_action_melee;
	g_test_globals.player_settings = &g_test_player_rules;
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
	/* In split screen the other player zooms out as the mouse player zooms in. */
	if (g_test_player.user_index != 0)
		g_test_control.entries[0].desired_zoom_level = NONE;
	g_test_control.entries[g_test_player.user_index].desired_zoom_level = 0;
	g_test_magnification = magnification;
}

/* The mouse is on controller zero but belongs to local user one.
   Start with only the other player zoomed. */
void aim_test_split()
{
	g_test_players[1].controller_index = 1;
	g_test_players[1].user_index = 0;
	g_test_player.user_index = 1;
	g_test_control.entries[0].desired_zoom_level = 0;
	g_test_control.entries[1].desired_zoom_level = NONE;
	g_test_unit.current_zoom_level = NONE;
}

void aim_test_change_weapon()
{
	g_test_unit.primary_weapon_slot = 1;
	g_test_unit.current_zoom_level = 0;
	g_test_control.entries[g_test_player.user_index].desired_zoom_level = NONE;
}

/* Puts the player in a vehicle seat with fourfold magnification requested. */
void aim_test_ride_zoomed()
{
	g_test_unit.parent_index = 1;
	g_test_unit.parent_seat_index = 2;
	g_test_control.entries[g_test_player.user_index].desired_zoom_level = 1;
	g_test_magnification = 4;
}

void aim_test_grenade_seat(bool weapons, bool boarding, long marker, bool melee_on_trigger)
{
	static s_unit_record vehicle;
	static s_unit_definition definition;
	static s_unit_seat_definition seats[2];
	g_test_unit.parent_index = 1;
	g_test_unit.parent_seat_index = 1;
	g_test_headers[1].object = &vehicle;
	vehicle.object_type = _object_kind_vehicle;
	vehicle.driver_index = vehicle.gunner_index = NONE;
	g_test_tags[0].bytes = (byte *)&definition;
	definition.unit.seats = {2, seats};
	seats[1].flags.allows_weapons = weapons;
	seats[1].flags.is_boarding_seat = boarding;
	seats[1].grenade_marker_name = marker;

	auto pads = (s_player_gamepad_storage *)g_input_gamepad_globals;
	long port = g_test_player.controller_index;
	auto buttons = pads->preferences[port].button_map;
	buttons[_gamepad_action_throw_grenade] = melee_on_trigger ? _gamepad_button_b : _gamepad_button_left_trigger;
	buttons[_gamepad_action_melee] = melee_on_trigger ? _gamepad_button_left_trigger : _gamepad_button_b;
	pads->mapped[port].dual_fire_action_index = melee_on_trigger ? _gamepad_action_melee : _gamepad_action_throw_grenade;
	pads->mapped[port].b_button_action_index = melee_on_trigger ? _gamepad_action_throw_grenade : _gamepad_action_melee;
}

/* The phone's pending turn in radians and the zoom and turn flags from the last call to aim_test_tilt. */
static real g_test_tilt_right, g_test_tilt_down;
static bool g_test_tilt_zoomed, g_test_tilt_may_turn;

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

/* Whether the phone's part was told with the last picture that the player can look around. */
bool aim_test_phone_may_turn()
{
	return g_test_tilt_may_turn;
}

/* Stand in for port_gamepad_tilt and consume the phone's pending turn.
   Return 1 and give the angles if the first gamepad's player may turn
   and either angle is nonzero. Otherwise return 0 and give two zeros.
   Even a call that returns 0 clears the pending turn. Every call records
   whether the player is zoomed in and whether the player may turn. */
int aim_test_tilt(int port, int may_turn, int zoomed, float *right, float *down)
{
	bool turns = port == 0 && may_turn && (g_test_tilt_right != 0 || g_test_tilt_down != 0);
	*right = turns ? g_test_tilt_right : 0;
	*down = turns ? g_test_tilt_down : 0;
	g_test_tilt_right = g_test_tilt_down = 0;
	g_test_tilt_zoomed = zoomed != 0;
	hands = may_turn;
	g_test_tilt_may_turn = may_turn != 0;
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

/* Sets the player's own look inversion: up and down turned round always, or
   in flight alone. flies says whether the player is flying now. */
void aim_test_invert(long port, bool always, bool in_flight, bool flies)
{
	s_player_gamepad_storage *gamepads = (s_player_gamepad_storage *)g_input_gamepad_globals;
	gamepads->preferences[port].is_look_inverted = always;
	gamepads->preferences[port].is_flight_look_inverted = in_flight;
	g_test_flies = flies;
}

/* A script can hold the view still. input_lock_mask blocks directions
   and buttons. action_mask records what the script can see. */
void aim_test_script(bool holds_view, unsigned long locks)
{
	g_test_control.look_restrictions = holds_view ? k_restrict_look : 0;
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

/* A scene can take the player's body away without opening a menu. */
void aim_test_no_unit()
{
	g_test_player.unit_index = NONE;
}

/* Compare every action, including those that should have no button. */
static bool action_buttons(const signed char expected[PORT_WINDOW_ACTION_COUNT])
{
	port_window_actions actions = play_actions(&g_test_player);
	return memcmp(actions.button, expected, sizeof(actions.button)) == 0;
}

/* Play one sample exactly where the action builder adds the turn. No automatic
   shot may set the grenade bit, even on the first Fire sample after a drop. */
static bool touch_shot(int expected, bool fire = true, bool left = false)
{
	s_player_input_sample sample = {};
	if (fire)
	{
		sample.main_fire_pressure = 1;
		sample.action_buttons = 1 << _input_primary_fire_held_bit;
	}
	const dword other = (1 << _input_offhand_primary_fire_bit) | (1 << _input_secondary_fire_held_bit) |
		(1 << _input_boost_bit) | (1 << _input_offhand_trigger_14_bit);
	if (left)
	{
		sample.offhand_fire_pressure = 1;
		sample.action_buttons |= other;
	}
	bool second = left || (fire && expected == 2);
	dword buttons = sample.action_buttons | (second ? other : 0);
	hands = -1;
	port_mouse_look(0, &sample.yaw_delta, &sample.pitch_delta);
	return hands == expected && sample.action_buttons == buttons &&
		sample.main_fire_pressure == (fire ? 1 : 0) && sample.offhand_fire_pressure == (second ? 1 : 0);
}

/* Follow the first player through a pickup and loss of either weapon, then
   take away control of the same weapons without changing the slots. */
static bool touch_weapons()
{
	aim_test_player(0);
	g_test_game.is_running = true;
	g_test_game.simulation_mode = _simulation_local;
	g_test_unit.weapon_object_indices[0] = 2;
	g_test_unit.weapon_object_indices[1] = 4;
	touch_both = true;
	bool ok = touch_shot(1);
	g_test_unit.secondary_weapon_slot = 1;
	ok &= touch_shot(2) && touch_shot(2, false, true) && touch_shot(2, false);
	/* Pressures come from this read, the button counts from the previous one.
	   Drop the second weapon between those two parts of the very first press. */
	s_player_input_sample press = {};
	press.main_fire_pressure = 1;
	port_mouse_look(0, &press.yaw_delta, &press.pitch_delta);
	ok &= press.offhand_fire_pressure == 1 && !press.action_buttons;
	g_test_unit.secondary_weapon_slot = NONE;
	ok &= touch_shot(1);
	g_test_unit.secondary_weapon_slot = 1;
	ok &= touch_shot(2, true, true);
	for (int hand = 0; hand < 2; hand++)
	{
		g_test_unit.weapon_slots[hand] = NONE;
		ok &= touch_shot(1);
		g_test_unit.weapon_slots[hand] = hand;
		ok &= touch_shot(2);
	}
	g_test_unit.weapon_object_indices[0] = NONE;
	ok &= touch_shot(1);
	g_test_unit.weapon_object_indices[0] = 2;
	g_test_unit.weapon_object_indices[1] = NONE;
	ok &= touch_shot(1);
	g_test_unit.weapon_object_indices[1] = 4;
	g_test_unit.parent_index = 1;
	ok &= touch_shot(1);
	g_test_unit.parent_index = NONE;
	g_test_unit.vitality_flags = k_hud_vitality_body_depleted_flag;
	ok &= touch_shot(1);
	g_test_unit.vitality_flags = 0;
	guest = true;
	ok &= touch_shot(1);
	guest = false;
	objective = true;
	ok &= touch_shot(1);
	objective = false;
	g_test_game.simulation_mode = _simulation_distributed_client;
	ok &= touch_shot(1);
	g_test_game.simulation_mode = _simulation_synchronous_client;
	ok &= touch_shot(1);
	g_test_game.simulation_mode = _simulation_distributed_authority;
	ok &= touch_shot(2);
	aim_test_menu(true);
	ok &= touch_shot(0);
	aim_test_menu(false);
	aim_test_pause(true);
	ok &= touch_shot(0);
	aim_test_pause(false);
	aim_test_script(true, 0);
	ok &= touch_shot(0);
	aim_test_script(false, 0);
	g_test_player.controller_index = 1;
	ok &= touch_shot(1);
	g_test_player.controller_index = 0;
	touch_both = false;
	ok &= touch_shot(1);
	touch_both = true;
	g_test_game.is_running = false;
	ok &= touch_shot(1);
	g_test_game.is_running = true;
	aim_test_no_unit();
	ok &= touch_shot(1);
	touch_both = false;
	g_test_game = {};
	return ok;
}

bool aim_test_layouts()
{
	if (!touch_weapons())
		return false;
	enum { lt = _gamepad_button_left_trigger, rt = _gamepad_button_right_trigger, b = _gamepad_button_b,
		zoom = _gamepad_button_right_stick };
	aim_test_player(1);
	auto gamepads = (s_player_gamepad_storage *)g_input_gamepad_globals;
	auto buttons = gamepads->preferences[1].button_map;
	signed char expected[PORT_WINDOW_ACTION_COUNT];
	memset(expected, NONE, sizeof(expected));
	expected[PORT_WINDOW_ZOOM] = zoom;
	expected[PORT_WINDOW_GRENADE] = lt;
	bool ok = action_buttons(expected);

	buttons[_gamepad_action_zoom] = b;
	expected[PORT_WINDOW_ZOOM] = b;
	ok &= action_buttons(expected);

	buttons[_gamepad_action_zoom] = zoom;
	buttons[_gamepad_action_throw_grenade] = rt;
	buttons[_gamepad_action_fire] = lt;
	expected[PORT_WINDOW_ZOOM] = zoom;
	expected[PORT_WINDOW_GRENADE] = rt;
	ok &= action_buttons(expected);

	g_test_unit.secondary_weapon_slot = 1;
	memset(expected, NONE, sizeof(expected));
	expected[PORT_WINDOW_LEFT_WEAPON] = rt;
	ok &= action_buttons(expected);

	/* Melee on the left trigger leaves grenades on B. */
	buttons[_gamepad_action_throw_grenade] = b;
	buttons[_gamepad_action_fire] = rt;
	buttons[_gamepad_action_melee] = lt;
	gamepads->mapped[1].dual_fire_action_index = _gamepad_action_melee;
	expected[PORT_WINDOW_LEFT_WEAPON] = lt;
	ok &= action_buttons(expected);

	g_test_unit.primary_weapon_slot = NONE;
	memset(expected, NONE, sizeof(expected));
	expected[PORT_WINDOW_ZOOM] = zoom;
	expected[PORT_WINDOW_GRENADE] = b;
	ok &= action_buttons(expected);

	aim_test_no_unit();
	memset(expected, NONE, sizeof(expected));
	return ok && action_buttons(expected);
}

/* Return the primary weapon index and write the vehicle or mount index
   to holder. Try the first child if the vehicle has no primary slot.
   If neither has one, return NONE and leave holder alone. */
long __stdcall unit_find_usable_weapon(long vehicle_index, long *holder)
{
	auto vehicle = UNIT_RECORD_AT(vehicle_index);
	long index = vehicle->primary_weapon_slot == NONE ? vehicle->first_child_index : vehicle_index;
	if (index == NONE || UNIT_RECORD_AT(index)->primary_weapon_slot == NONE)
		return NONE;
	*holder = index;
	auto unit = UNIT_RECORD_AT(index);
	return unit->weapon_object_indices[unit->primary_weapon_slot];
}

bool aim_test_seats()
{
	static s_unit_record vehicle, mount;
	static s_vehicle_tag_definition drive;
	static s_object_common_datum gun, second_gun;
	static s_weapon_definition weapon;
	static s_weapon_trigger_definition triggers[2];
	enum { primary_input = 0, secondary_input = 1, third_input = 2 };
	enum { boost_mask = 1 << 28, handbrake_mask = 1 << 17 };
	signed char expected[PORT_WINDOW_ACTION_COUNT];
	aim_test_player(0);
	g_test_unit.parent_index = 1;
	g_test_unit.parent_seat_index = 2;
	g_test_headers[1].object = &vehicle;
	g_test_headers[2].object = &gun;
	vehicle.object_type = _object_kind_vehicle;
	vehicle.first_child_index = NONE;
	vehicle.definition_index = 0;
	gun.definition_index = 1;
	g_test_tags[0].bytes = (byte *)&drive;
	g_test_tags[1].bytes = (byte *)&weapon;
	vehicle.primary_weapon_slot = 0;
	vehicle.secondary_weapon_slot = NONE;
	vehicle.weapon_object_indices[0] = 2;
	weapon.trigger_count = 1;
	weapon.triggers = triggers;
	triggers[0].input_index = secondary_input;

	enum { lt = _gamepad_button_left_trigger, jump = _gamepad_button_a };
	bool ok = true;
	int const types[] = {_vehicle_differential_drive, _vehicle_wheel_drive, _vehicle_kind_hover,
		_vehicle_skating, _vehicle_flight, _vehicle_no_drive};
	for (int type : types)
	{
		drive.type = type;
		drive.unit.flags = type == _vehicle_skating || type == _vehicle_flight ? boost_mask : 0;
		drive.flags = type == _vehicle_wheel_drive ? handbrake_mask : 0;
		for (int roles = 0; roles < 4; roles++)
		{
			bool driver = roles & 1, gunner = roles & 2;
			vehicle.driver_index = driver ? 0 : NONE;
			vehicle.gunner_index = gunner ? 0 : NONE;
			bool ground = type == _vehicle_differential_drive || type == _vehicle_wheel_drive || type == _vehicle_skating;
			memset(expected, NONE, sizeof(expected));
			if (driver && (type == _vehicle_skating || type == _vehicle_flight))
				expected[PORT_WINDOW_BOOST] = lt;
			if (driver && ground)
				expected[PORT_WINDOW_BRAKE] = jump;
			if (driver && type == _vehicle_wheel_drive)
				expected[PORT_WINDOW_HANDBRAKE] = lt;
			if (gunner)
				expected[PORT_WINDOW_SECONDARY] = lt;
			if (driver && type == _vehicle_flight)
				expected[PORT_WINDOW_TRICK] = jump;
			ok &= action_buttons(expected);
		}
	}
	/* A fixed gun with just a primary trigger, then two such guns on a mount. */
	triggers[0].input_index = primary_input;
	memset(expected, NONE, sizeof(expected));
	ok &= action_buttons(expected);
	vehicle.primary_weapon_slot = NONE;
	vehicle.first_child_index = 3;
	g_test_headers[3].object = &mount;
	g_test_headers[4].object = &second_gun;
	second_gun.definition_index = 1;
	mount.primary_weapon_slot = 0;
	mount.secondary_weapon_slot = 1;
	mount.weapon_object_indices[0] = 2;
	mount.weapon_object_indices[1] = 4;
	expected[PORT_WINDOW_SECONDARY] = lt;
	ok &= action_buttons(expected);

	/* The third input works outside multiplayer. A secondary input
	   takes priority even if the third input comes first in the tag. */
	mount.secondary_weapon_slot = NONE;
	triggers[0].input_index = third_input;
	g_test_game.game_mode = _game_mode_campaign_level;
	expected[PORT_WINDOW_SECONDARY] = _gamepad_button_b;
	ok &= action_buttons(expected);
	weapon.trigger_count = 2;
	triggers[1].input_index = secondary_input;
	expected[PORT_WINDOW_SECONDARY] = lt;
	ok &= action_buttons(expected);
	weapon.trigger_count = 1;
	g_test_game.game_mode = _game_mode_multiplayer;
	expected[PORT_WINDOW_SECONDARY] = NONE;
	return ok && action_buttons(expected);
}

/* Run the game's stick, seat and aim calculations. No carrier, jumping or weapon change. */
#include "../../src/players/player_control_gamepad_input.cpp"
s_input_globals g_input_globals;
s_cutscene_globals *g_cutscene_globals;
s_record_pool *g_physlib_components;
bool biped_is_airborne(long) { return false; }
bool weapon_can_zoom(long) { return false; }
real magnitude3d(vector3f const *) { return 0; }
short physlib_component_main_body_index(s_physlib_component const *) { return NONE; }
void s_physlib_component::rigid_body_matrix_get(long, transform4x3f *) {}
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *) { return angles; }

static real drag_right, drag_down;
static bool target;

int aim_test_drag(int seat, float *right, float *down)
{
	if (seat != 0)
		return 0;
	*right = drag_right;
	*down = drag_down;
	drag_right = drag_down = 0;
	return *right || *down;
}

void __stdcall player_find_aim_target(long, s_aim_target *, vector3f *rates)
{
	rates->i = target ? 1 : 0;
	rates->j = 0;
	rates->k = target ? 1 : 0;
}

/* One picture of a drag or a full push, on foot or in a seat that replaces both rates. */
void aim_test_drag_frame(bool riding, bool stick, bool tracking, float *yaw, float *pitch)
{
	static s_unit_record vehicle;
	static s_unit_definition definition;
	static s_unit_seat_definition seat;
	static s_player_look_settings settings;
	static real curve[] = {0, 1};
	g_test_headers[0].type = _object_kind_vehicle; /* no biped carrier */
	g_test_headers[1].object = &vehicle;
	g_test_tags[0].bytes = (byte *)&definition;
	definition.unit.seats.address = &seat;
	seat.blend_yaw_lower = 24;
	seat.blend_pitch_lower = 12;
	g_test_unit.parent_index = riding ? 1 : NONE;
	g_test_unit.parent_seat_index = riding ? 0 : NONE;
	g_test_globals.player_control_settings = &settings;
	settings.ramp_threshold = 1;
	settings.yaw_ramp.seconds = settings.pitch_ramp.seconds = 1;
	settings.yaw_ramp.multiplier = settings.pitch_ramp.multiplier = 1;
	settings.response_curve_count = 2;
	settings.response_curve = curve;
	settings.aim_slowdown = settings.aim_tracking = .5f;
	target = tracking;
	g_input_globals.gamepads[0] = &g_test_unit;
	auto pads = (s_player_gamepad_storage *)g_input_gamepad_globals;
	pads->preferences[0].look_sensitivity_horizontal = 120;
	pads->preferences[0].look_sensitivity_vertical = 60;
	pads->mapped[0].look_yaw = stick ? -1 : 0;
	pads->mapped[0].look_pitch = stick ? 1 : 0;
	drag_right = stick ? 0 : 30 * k_radians_per_degree;
	drag_down = -drag_right;
	s_player_control_input_context context = {};
	s_player_input_sample sample;
	player_control_read_gamepad(0, 0, .25f, .25f, &context, &sample);
	port_mouse_look(0, &sample.yaw_delta, &sample.pitch_delta);
	*yaw = sample.yaw_delta;
	*pitch = sample.pitch_delta;
}
