/* port: the system link game test: the gamepads' varied actions in the map.
   full_house_test.cpp includes it too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_ACTIONS_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_ACTIONS_H

/* ---- the varied actions (PORT_TEST_ACTIONS 3): the gamepads
   strafe, crouch, turn and fire on foot, then each player is put beside a
   vehicle, if the map has one, and its gamepad asks for a seat, drives and
   leaves again. The cycle is forty seconds and follows the game time, which
   every copy has alike, from tick 300 on (the walk's ten seconds):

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
     35 to 36 s  the X button again, to leave the seat
     36 to 40 s  a walk forward with a turn, and a jump ---- */

enum
{
	MAXIMUM_VEHICLES = 16,
	VARIED_CYCLE = 40000,	/* milliseconds of game time */
	VARIED_SEAT_FROM = 14000,
	VARIED_SEAT_TO = 23000,
	VARIED_TRY = 900,	/* one try for a seat: 27 ticks */
	VARIED_TRY_PRESS = 100,	/* the X button goes down this far into a try */
	VARIED_TRY_LET_GO = 700,	/* and up again here */
	VARIED_DRIVE_TO = 35000,
	VARIED_LEAVE_TO = 36000
};

/* where the varied cycle is, in milliseconds, by the game time; before
   tick 300 it is at its start */
static unsigned int varied_phase(void)
{
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	if (ticks < 300)
		return 0;
	return (unsigned int)((ticks - 300) % (VARIED_CYCLE * 30 / 1000)) * 1000 / 30;
}

/* a vehicle's seats, the seats whose flags make their rider a gunner,
   its first weapon and its gunner (units.cpp: the unit's tag has its seat
   count at 0x1c8 and its seats, 0xb0 bytes each, at 0x1cc; the unit
   object holds its weapons' objects at 0x218. vehicle_update_driver_and_gunner,
   0xcc810, unit_object_type.cpp: a seat's flags have the driver at bit 2 and
   the gunner at bit 3, and the vehicle keeps its driver's unit at 0x248 and its
   gunner's at 0x24c, the one that fires its weapon) */
static long vehicle_seats(const byte *object, long *gunner_seats = NULL)
{
	long definition_index = *(const long *)object;
	const byte *definition = g_tag_instances && definition_index != NONE ? g_tag_instances[definition_index & 0xffff].bytes : NULL;
	long count = definition ? *(const long *)(definition + 0x1c8) : 0;
	if (gunner_seats)
	{
		*gunner_seats = 0;
		const byte *seats = definition ? *(byte *const *)(definition + 0x1cc) : NULL;
		for (long i = 0; seats && i < count; i++)
			if ((*(const dword *)(seats + i * 0xb0) >> 3) & 1)
				++*gunner_seats;
	}
	return count;
}

static long vehicle_weapon(const byte *object)
{
	return *(const long *)(object + 0x218);
}

static long gunner_seat_occupant(long vehicle)
{
	const byte *object = object_data(vehicle);
	return object ? *(const long *)(object + 0x24c) : NONE;
}

/* whether a vehicle's weapon has a barrel firing now (weapons.cpp: the
   weapon object keeps its two barrels, 0x34 bytes each, from 0x1a4, a
   barrel's state in its second byte; the barrel update, 0xfdfb0, fires
   the barrel through 0x102fb0 while its state is 1). The object count
   does not show such a fire: a gunner's-seat-only vehicle's projectiles
   end in the tick that makes them */
static bool vehicle_barrel_firing(long vehicle)
{
	const byte *object = object_data(vehicle);
	const byte *weapon = object ? object_data(vehicle_weapon(object)) : NULL;
	return weapon && (weapon[0x1a4 + 1] == 1 || weapon[0x1a4 + 0x34 + 1] == 1);
}

/* whether a unit sits in a gunner's seat (its seat's index at 0x1fc,
   units.cpp, in its parent's seats) */
static bool in_gunner_seat(long unit_index)
{
	const byte *unit = object_data(unit_index);
	long parent = unit ? *(const long *)(unit + 0x14) : NONE;
	const byte *vehicle = object_data(parent);
	if (!vehicle)
		return false;
	short seat = *(const short *)(unit + 0x1fc);
	long definition_index = *(const long *)vehicle;
	const byte *definition = g_tag_instances && definition_index != NONE ? g_tag_instances[definition_index & 0xffff].bytes : NULL;
	if (!definition || seat < 0 || seat >= *(const long *)(definition + 0x1c8))
		return false;
	const byte *seats = *(byte *const *)(definition + 0x1cc);
	return seats && ((*(const dword *)(seats + seat * 0xb0) >> 3) & 1);
}

/* the vehicles whose gunner held the trigger through a whole fire of the
   vehicle fire and hurt nobody, on this copy (left out of its later
   cycles) */
static long silent_vehicles[MAXIMUM_VEHICLES];
static long silent_count;

/* the map's vehicles on this copy: the objects of type 1 (teleporters.h:
   units are types 0 and 1, and a biped is 0) that ride in nothing; each
   element of the object headers starts with its salt and holds the
   object's pointer at 8. armed (the vehicle fire) asks for those with a
   weapon and a gunner's seat, or, if the map has none, any with a weapon,
   less the ones whose gunner hurt nobody (silent_vehicles) */
static long find_vehicles(long *vehicles, bool armed = false)
{
	long count = 0;
	if (!g_object_headers)
		return 0;
	for (int pass = armed ? 0 : 1; pass < 2 && count == 0; pass++)
		for (long i = 0; i < g_object_headers->maximum_count && count < MAXIMUM_VEHICLES; i++)
		{
			byte *header = g_object_headers->data + i * g_object_headers->size;
			word salt = *(word *)header;
			byte *object = salt ? *(byte **)(header + 8) : NULL;
			long gunner_seats = 0;
			if (!object || object[0xaa] != 1 || *(long *)(object + 0x14) != NONE)
				continue;
			if (armed && vehicle_weapon(object) == NONE)
				continue;
			if (armed && pass == 0 && (vehicle_seats(object, &gunner_seats), gunner_seats == 0))
				continue;
			bool silent = false;
			for (long k = 0; armed && k < silent_count; k++)
				silent = silent || silent_vehicles[k] == (long)(((dword)salt << 16) | (dword)i);
			if (silent)
				continue;
			vehicles[count++] = (long)(((dword)salt << 16) | (dword)i);
		}
	return count;
}

/* what the varied cycle does with the gamepad, and when: a stick to a place, or a
   button down (the analog ones by their number, 0 to 7; the others by their bit) */
enum { STICK_LEFT_X = 8, STICK_LEFT_Y, STICK_RIGHT_X, STICK_RIGHT_Y, BUTTON };
struct s_pad_move
{
	unsigned int from, to;
	int control;
	int value;
};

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
	{0, 2000, STICK_LEFT_X, 32767}, {0, 4000, 7, 255},					/* to the sides, firing */
	{2000, 4000, STICK_LEFT_X, -32767}, {2000, 4000, STICK_RIGHT_X, 12000},
	{4000, 6000, BUTTON, 0x40}, {4000, 7000, STICK_LEFT_Y, 32767}, {4000, 6000, STICK_RIGHT_X, -16000},	/* crouched, turning */
	{6000, 6300, 0, 255},									/* a jump */
	{7000, 9000, STICK_LEFT_Y, -32767}, {7000, 9000, STICK_RIGHT_X, 32767}, {7000, 9000, 7, 255},	/* back, firing round about */
	{9000, 9500, STICK_RIGHT_Y, 32767}, {9500, 9800, 6, 255}, {10000, 10500, STICK_RIGHT_Y, -32767},	/* a grenade upwards */
	{10500, 11000, STICK_LEFT_Y, 32767}, {10500, 10800, 1, 255},				/* a blow */
	{11000, 11300, 3, 255}, {11500, 13000, STICK_LEFT_X, 32767}, {11500, 13000, 7, 255},	/* the other weapon */
	{12000, 12300, BUTTON, 0x80},								/* its scope */
	{VARIED_LEAVE_TO, ~0u, STICK_LEFT_Y, 32767}, {VARIED_LEAVE_TO, ~0u, STICK_RIGHT_X, -12000}, {37000, 37300, 0, 255}
};

/* and the drive after the tries, from its begin: in a seat, or on foot for who got none */
static const s_pad_move DRIVES[] =
{
	{0, ~0u, STICK_LEFT_Y, 32767}, {6000, 8000, 7, 255}, {9000, 9300, 0, 255}
};
static const s_pad_move RUNS[] =
{
	{0, ~0u, STICK_RIGHT_X, 10000}, {6000, 8000, 7, 255}
};

/* the gamepad in the varied cycle; seated is whether this copy's own
   player rides in something, and asks whether it holds X in a seat try
   (alive, seatless, beside a vehicle a try may use: face_seat_vehicle) */
static void pad_varied(unsigned int c, bool seated, bool asks, s_pad_state *pad)
{
	pad_moves(c, ON_FOOT, sizeof(ON_FOOT) / sizeof(ON_FOOT[0]), pad);
	if (c >= VARIED_SEAT_FROM && c < VARIED_SEAT_TO)
	{
		unsigned int t = (c - VARIED_SEAT_FROM) % VARIED_TRY;
		if (asks && t >= VARIED_TRY_PRESS && t < VARIED_TRY_LET_GO)
			pad->analog[2] = 255;
	}
	else if (c >= VARIED_SEAT_TO && c < VARIED_DRIVE_TO)
	{
		unsigned int d = c - VARIED_SEAT_TO;
		if (seated)
		{
			pad_moves(d, DRIVES, sizeof(DRIVES) / sizeof(DRIVES[0]), pad);
			pad->right_x = (d / 3000) % 2 ? -20000 : 20000;		/* one way round and then the other */
		}
		else
		{
			pad_moves(d, RUNS, sizeof(RUNS) / sizeof(RUNS[0]), pad);
			pad->left_x = (d / 1500) % 2 ? -32767 : 32767;
			if (d % 3000 < 300)
				pad->analog[0] = 255;
		}
	}
	else if (c >= VARIED_DRIVE_TO && c < VARIED_DRIVE_TO + 700 && c < VARIED_LEAVE_TO && seated)
		pad->analog[2] = 255;					/* out of the seat */
}

bool trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* the kill volume a unit put on the ground at a place would stand in, or
   NONE. Level ground can lie in one, and a player put there dies on the next
   tick. The game tests a unit's centre against the scenario's list of
   kill volumes (kill_volume_is_object_inside 0x1ec500: the list's count at 0x230 of
   the scenario and its trigger volume indices at 0x234; a volume whose
   bit is set in g_kill_volume_globals is off), one volume a tick; the test asks the
   game's own test of a point in a trigger volume (trigger_volume_contains_point
   0x11c470) for every volume that is on, at heights up to 1 above the
   ground */
static long kill_volume_at(const real *ground)
{
	if (!g_scenario || !g_kill_volume_globals)
		return NONE;
	byte *scenario = (byte *)g_scenario;
	long count = *(long *)(scenario + 0x230);
	short *volumes = *(short **)(scenario + 0x234);
	long trigger_volumes = *(long *)(scenario + 0x108);
	for (long index = 0; volumes && index < count && index < 256; index++)
	{
		short volume = volumes[index];
		if ((g_kill_volume_globals->bits[index >> 5] & (1u << (index & 31))) || volume < 0 || volume >= trigger_volumes)
			continue;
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
