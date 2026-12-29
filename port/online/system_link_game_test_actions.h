/* The system link game test drives the gamepads on foot and in a vehicle.
   Start at pad_varied for the varied cycle. For the vehicle tests, start at
   find_vehicles. The helpers above it read the seats, weapon and gunner.
   For safe placement, kill_volume_at checks for regions that kill a player
   standing in them (kill volumes).
   full_house_test.cpp includes this file too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_ACTIONS_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_ACTIONS_H

#include "data_array.h"
#include "input_gamepads.h"
#include "object_kinds.h"
#include "object_tag_definitions.h"
#include "tag_links.h"
#include "trigger_volumes.h"
#include "unit_record.h"
#include "units.h"
#include "weapons.h"

/* ---- the varied cycle (PORT_TEST_ACTIONS 3): the gamepads strafe, crouch,
   turn and fire on foot. Then the host tries to put each player beside an
   eligible vehicle. Its gamepad asks for a seat, drives and leaves again. A cycle is
   forty seconds of game time, which every copy has alike, and the first begins
   at FIRST_CYCLE_TICK:

     0 to 14 s   on foot: a strafe right with fire; a strafe left with fire
                 and a slow turn; a crouched walk forward with a turn; a
                 running jump; a walk back with fire and a fast turn; the aim
                 raised, a grenade, the aim lowered; a melee on the move; the
                 other weapon, a strafe with fire and the zoom
     14 to 23 s  the seat: ten tries of 0.9 s, each the X button held for
                 0.6 s, until the player's unit rides in something
     23 to 35 s  the drive (a player with no seat strafes and jumps): the
                 left stick forward, the right stick to one side and the
                 other, the right trigger, the A button
     35 to 36 s  hold X while seated during the first 700 ms to leave the seat
     36 to 40 s  a walk forward with a turn, and a jump ---- */

enum
{
	FIRST_CYCLE_TICK = 300,	/* after the walk's ten seconds, at 30 ticks a second */
	MAXIMUM_VEHICLES = 16,
	VARIED_CYCLE = 40000,	/* milliseconds of game time */
	VARIED_SEAT_FROM = 14000,
	VARIED_SEAT_TO = 23000,
	VARIED_TRY = 900,	/* one try for a seat: 27 ticks */
	VARIED_TRY_PRESS = 100,	/* the X button goes down this far into a try */
	VARIED_TRY_LET_GO = 700,	/* and up again here */
	VARIED_DRIVE_TO = 35000,
	VARIED_LEAVE_TO = 36000,
	LEAVE_SEAT_PRESS_MS = 700	/* X after driving or firing from a vehicle */
};

/* Returns true if t milliseconds into a seat try falls within the time
   set aside for pressing X. The caller decides whether to press it. */
static bool seat_try_presses_x(unsigned int t)
{
	return t >= VARIED_TRY_PRESS && t < VARIED_TRY_LET_GO;
}

/* where the varied cycle is, in milliseconds, by the game time; at its start
   until the first cycle begins */
static unsigned int varied_phase(void)
{
	long ticks = game_ticks();
	if (ticks < FIRST_CYCLE_TICK)
		return 0;
	return (unsigned int)((ticks - FIRST_CYCLE_TICK) % (VARIED_CYCLE * TICKS_A_SECOND / 1000)) * 1000 / TICKS_A_SECOND;
}

/* the data of a unit: a player's body, or a vehicle; NULL when there is none */
static const s_unit_record *unit_data(long unit_index)
{
	return (const s_unit_record *)object_data(unit_index);
}

/* Returns the unit's tag (its definition in the map), or NULL if it has none. */
static const s_unit_definition *unit_tag_record(const s_unit_record *unit)
{
	long index = unit->definition_index;
	return (const s_unit_definition *)(g_tag_instances && index != NONE ? g_tag_instances[index & k_tag_index_mask].bytes : NULL);
}

/* how many seats a vehicle has, and how many have the controls_weapon flag */
static long vehicle_seats(const byte *object, long *gunner_seats = NULL)
{
	const s_unit_definition *definition = unit_tag_record((const s_unit_record *)object);
	long count = definition ? definition->unit.seats.count : 0;
	if (gunner_seats)
	{
		*gunner_seats = 0;
		const s_unit_seat_definition *seats = definition ? (const s_unit_seat_definition *)definition->unit.seats.address : NULL;
		for (long i = 0; seats && i < count; i++)
			if (seats[i].flags.controls_weapon)
				++*gunner_seats;
	}
	return count;
}

/* the weapon in a vehicle's first slot, or NONE */
static long vehicle_weapon(const byte *object)
{
	return ((const s_unit_record *)object)->weapon_object_indices[0];
}

/* the unit that fires a vehicle's weapon, or NONE.
   vehicle_update_driver_and_gunner (0xcc810) chooses the gunner from the
   riders, unseated children or the parent, depending on seat and unit flags */
static long gunner_seat_occupant(long vehicle)
{
	const s_unit_record *object = unit_data(vehicle);
	return object ? object->gunner_index : NONE;
}

/* whether a vehicle's weapon has a barrel firing now. (A count of the map's
   objects does not show it: the shots of a turret end in the tick that makes
   them) In the _barrel_firing state, weapon_tick (0xfdfb0) calls
   weapon_barrel_take_shot (0x102fb0) when a shot is due and allowed */
static bool vehicle_barrel_firing(long vehicle)
{
	const byte *object = object_data(vehicle);
	const s_weapon_firing_view *weapon = object ? (const s_weapon_firing_view *)object_data(vehicle_weapon(object)) : NULL;
	return weapon && (weapon->barrels[0].state == _barrel_firing || weapon->barrels[1].state == _barrel_firing);
}

/* Returns the vehicle's seat definition, or NULL for a missing or out-of-range seat. */
static const s_unit_seat_definition *seat_definition(const byte *object, long seat)
{
	const s_unit_definition *definition = unit_tag_record((const s_unit_record *)object);
	if (!definition || seat < 0 || seat >= definition->unit.seats.count)
		return NULL;
	const s_unit_seat_definition *seats = (const s_unit_seat_definition *)definition->unit.seats.address;
	return seats ? &seats[seat] : NULL;
}

/* whether a unit sits in a seat with the controls_weapon flag */
static bool in_gunner_seat(long unit_index)
{
	const s_unit_record *unit = unit_data(unit_index);
	const s_unit_record *vehicle = unit_data(unit ? unit->parent_index : NONE);
	if (!vehicle)
		return false;
	const s_unit_seat_definition *seat = seat_definition((const byte *)vehicle, unit->parent_seat_index);
	return seat && seat->flags.controls_weapon;
}

/* The vehicles this copy leaves out after a fire that hurts nobody.
   The shooter must be the gunner at the start and sit in a seat in every
   firing frame. judge_the_fire adds one only when there is another
   to choose. Later fire cycles leave it out for the rest of the game. */
static long harmless_vehicles[MAXIMUM_VEHICLES];
static long harmless_count;

/* Lists up to MAXIMUM_VEHICLES vehicles on this copy that ride in nothing.
   Returns the number listed. For vehicle fire, armed excludes vehicles
   without a weapon and those in harmless_vehicles whose gunner hurt nobody.
   It first lists vehicles with a gunner's seat. If none qualify, it tries
   again without the seat requirement. */
static long find_vehicles(long *vehicles, bool armed = false)
{
	long count = 0;
	if (!g_object_headers)
		return 0;
	for (int pass = armed ? 0 : 1; pass < 2 && count == 0; pass++)
	{
		bool needs_gunner_seat = pass == 0;
		for (long i = 0; i < g_object_headers->maximum_count && count < MAXIMUM_VEHICLES; i++)
		{
			/* an object's index has its header's identifier in the high half */
			const s_object_header_datum *header = (const s_object_header_datum *)(g_object_headers->data + i * g_object_headers->size);
			word identifier = (word)header->identifier;
			const s_object_common_datum *object = identifier ? header->object : NULL;
			if (!object || object->object_type != _object_kind_vehicle || object->parent_index != NONE)
				continue;
			if (armed && vehicle_weapon((const byte *)object) == NONE)
				continue;
			if (needs_gunner_seat)
			{
				long gunner_seats;
				vehicle_seats((const byte *)object, &gunner_seats);
				if (!gunner_seats)
					continue;
			}
			const long index = (long)(((dword)identifier << k_record_pool_salt_shift) | (dword)i);
			bool harmless = false;
			for (long k = 0; armed && k < harmless_count; k++)
				harmless = harmless || harmless_vehicles[k] == index;
			if (harmless)
				continue;
			vehicles[count++] = index;
		}
	}
	return count;
}

/* a move of the gamepad and when it is made: a stick to a place, or a button
   down. control is one of the eight buttons that measure how hard they are
   pressed (e_gamepad_button, value 255), a stick's axis, or BUTTON for the others
   (value: the button's bit) */
enum { STICK_LEFT_X = k_gamepad_analog_button_count, STICK_LEFT_Y, STICK_RIGHT_X, STICK_RIGHT_Y, BUTTON };
struct s_pad_move
{
	unsigned int from, to;	/* milliseconds into the cycle, or into the drive */
	int control;
	int value;
};

/* Sets on pad every move of the list that is due c milliseconds in. Buttons
   add up. For a stick's axis or a pressure button the last move in the list
   wins. */
static void pad_moves(unsigned int c, const s_pad_move *moves, long count, s_pad_state *pad)
{
	for (long i = 0; i < count; i++)
	{
		const s_pad_move *move = &moves[i];
		if (c < move->from || c >= move->to)
			continue;
		switch (move->control)
		{
		case STICK_LEFT_X: pad->left_x = (short)move->value; break;
		case STICK_LEFT_Y: pad->left_y = (short)move->value; break;
		case STICK_RIGHT_X: pad->right_x = (short)move->value; break;
		case STICK_RIGHT_Y: pad->right_y = (short)move->value; break;
		case BUTTON: pad->buttons |= move->value; break;
		default: pad->analog[move->control] = (unsigned char)move->value; break;
		}
	}
}

/* a player on foot, before the seat tries and after them */
static const s_pad_move ON_FOOT[] =
{
	/* to the right and then to the left, firing; a slow turn */
	{0, 2000, STICK_LEFT_X, 32767},
	{0, 4000, _gamepad_button_right_trigger, 255},
	{2000, 4000, STICK_LEFT_X, -32767},
	{2000, 4000, STICK_RIGHT_X, 12000},
	/* forward, crouched and turning; then upright, with a jump */
	{4000, 6000, BUTTON, LEFT_STICK_IN},
	{4000, 7000, STICK_LEFT_Y, 32767},
	{4000, 6000, STICK_RIGHT_X, -16000},
	{6000, 6300, _gamepad_button_a, 255},
	/* back, firing round about */
	{7000, 9000, STICK_LEFT_Y, -32767},
	{7000, 9000, STICK_RIGHT_X, 32767},
	{7000, 9000, _gamepad_button_right_trigger, 255},
	/* the aim up, a grenade, the aim down */
	{9000, 9500, STICK_RIGHT_Y, 32767},
	{9500, 9800, _gamepad_button_left_trigger, 255},
	{10000, 10500, STICK_RIGHT_Y, -32767},
	/* forward with a blow */
	{10500, 11000, STICK_LEFT_Y, 32767},
	{10500, 10800, _gamepad_button_b, 255},
	/* the other weapon, fired to the side, and its scope */
	{11000, 11300, _gamepad_button_y, 255},
	{11500, 13000, STICK_LEFT_X, 32767},
	{11500, 13000, _gamepad_button_right_trigger, 255},
	{12000, 12300, BUTTON, RIGHT_STICK_IN},
	/* after the drive: forward with a turn, and a jump */
	{VARIED_LEAVE_TO, ~0u, STICK_LEFT_Y, 32767},
	{VARIED_LEAVE_TO, ~0u, STICK_RIGHT_X, -12000},
	{37000, 37300, _gamepad_button_a, 255}
};

/* and the drive after the tries, from its start: in a seat, or on foot for who
   got none */
static const s_pad_move DRIVES[] =
{
	{0, ~0u, STICK_LEFT_Y, 32767},
	{6000, 8000, _gamepad_button_right_trigger, 255},
	{9000, 9300, _gamepad_button_a, 255}
};
static const s_pad_move RUNS[] =
{
	{0, ~0u, STICK_RIGHT_X, 10000},
	{6000, 8000, _gamepad_button_right_trigger, 255}
};

/* the gamepad c milliseconds into the varied cycle. seated: this copy's own
   player rides in something. asks: it may hold X in a seat try, being alive,
   seatless and beside a vehicle that a try may use (face_seat_vehicle) */
static void pad_varied(unsigned int c, bool seated, bool asks, s_pad_state *pad)
{
	pad_moves(c, ON_FOOT, NUMBEROF(ON_FOOT), pad);
	if (c >= VARIED_SEAT_FROM && c < VARIED_SEAT_TO)
	{
		unsigned int t = (c - VARIED_SEAT_FROM) % VARIED_TRY;
		if (asks && seat_try_presses_x(t))
			pad->analog[_gamepad_button_x] = 255;
	}
	else if (c >= VARIED_SEAT_TO && c < VARIED_DRIVE_TO)
	{
		unsigned int d = c - VARIED_SEAT_TO;
		if (seated)
		{
			pad_moves(d, DRIVES, NUMBEROF(DRIVES), pad);
			pad->right_x = (d / 3000) % 2 ? -20000 : 20000;		/* one way round and then the other */
		}
		else
		{
			pad_moves(d, RUNS, NUMBEROF(RUNS), pad);
			pad->left_x = (d / 1500) % 2 ? -32767 : 32767;
			if (d % 3000 < 300)
				pad->analog[_gamepad_button_a] = 255;
		}
	}
	else if (c >= VARIED_DRIVE_TO && c < VARIED_DRIVE_TO + LEAVE_SEAT_PRESS_MS && seated)
		pad->analog[_gamepad_button_x] = 255;	/* out of the seat */
}

/* the scenario's kill volumes, each the index of a trigger volume */
struct s_kill_volume_list
{
	long count;
	const short *volumes;	/* NULL when the scenario has none */
	long trigger_volume_count;	/* of the scenario */
};
enum { KILL_VOLUMES_MOST = k_kill_volume_word_count << k_kill_volume_word_shift };	/* as many as the game has a switch for */

static s_kill_volume_list kill_volume_list(void)
{
	s_kill_volume_list list;
	list.count = g_scenario->kill_volume_count;
	list.volumes = g_scenario->kill_volume_triggers;
	list.trigger_volume_count = *(const long *)g_scenario->trigger_volume_count;
	return list;
}

/* Finds the next kill volume that is on and has a valid trigger volume.
   Returns true and sets index (its place in the list) and volume (its trigger
   volume). Returns false after the last one. Start with index = NONE. */
static bool next_active_kill_volume(const s_kill_volume_list &list, long &index, short &volume)
{
	while (list.volumes && ++index < list.count && index < KILL_VOLUMES_MOST)
	{
		volume = list.volumes[index];
		dword disabled = g_kill_volume_globals->disabled_bits[index >> k_kill_volume_word_shift];
		if (!(disabled & (1u << (index & k_kill_volume_bit_mask))) && volume >= 0 && volume < list.trigger_volume_count)
			return true;
	}
	return false;
}

/* the kill volume (its trigger volume) that a unit put on the ground at a place
   would stand in, or NONE. Level ground can lie in one, and a player put there
   dies. The game tests a unit's center, against one volume a tick
   (kill_volume_is_object_inside 0x1ec500); this looks at heights up to 1 above
   the ground, in every volume that is on */
static long kill_volume_at(const real *ground)
{
	if (!g_scenario || !g_kill_volume_globals)
		return NONE;
	s_kill_volume_list list = kill_volume_list();
	long index = NONE;
	short volume;
	while (next_active_kill_volume(list, index, volume))
	{
		for (int step = 0; step < 4; step++)
		{
			point3f point;
			point.x = ground[0];
			point.y = ground[1];
			point.z = ground[2] + 0.1f + 0.3f * (real)step;
			if (trigger_volume_contains_point(volume, &point))
				return volume;
		}
	}
	return NONE;
}

#endif
