/* port: the system link game test: where the host may put a player, and
   where not, and the places beside a vehicle, from which a player can get into
   it. full_house_test.cpp includes it too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_PLACES_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_PLACES_H

/* ---- the rules for a place ----
   A place that the host gives a player, beside a vehicle or in front of one,
   lies in no kill volume, where a unit dies on the next tick, and at least
   PLACE_APART from every player that stays where it is and from every place
   given before it in the same go. */
static const real PLACE_APART = 2.0f;	/* as VOICE_APART */

/* what became of a place: taken, or why it was refused */
enum
{
	PLACE_TAKEN,
	PLACE_KILL_VOLUME,
	PLACE_NEAR_PLAYER,	/* within PLACE_APART of a player that stays */
	PLACE_NEAR_PLACE,	/* within PLACE_APART of a place given before it */
	PLACE_SEAT_TEST,	/* the seat tries only: the game would offer no seat of the vehicle there */
	PLACE_REASONS
};
static bool ground_at(real x, real y, real z, real *ground_z);

/* whether a place on the ground keeps the rules: PLACE_TAKEN, or why not.
   moving: by player, who is put somewhere in this go, and so does not count
   where it stands now. given, given_count: the places given before in this go.
   volume gets the kill volume, or NONE */
static int place_refused(const real *place, const bool *moving, real given[][3], long given_count, long *volume)
{
	*volume = kill_volume_at(place);
	if (*volume != NONE)
		return PLACE_KILL_VOLUME;
	for (long j = 0; j < SAMPLED_PLAYERS; j++)
	{
		real there[3];
		if (!moving[j] && player_unit_position(j, there) && separation(there, place) < PLACE_APART)
			return PLACE_NEAR_PLAYER;
	}
	for (long k = 0; k < given_count; k++)
		if (separation(given[k], place) < PLACE_APART)
			return PLACE_NEAR_PLACE;
	return PLACE_TAKEN;
}

/* the host's counts of one game: the places refused, by reason, and how often a
   player was left without one; beside a vehicle (the seat tries and the fire),
   and the ways out in front of one (the fire) */
static long beside_refused[PLACE_REASONS];
static long beside_unplaced;
static long front_ways_refused[PLACE_REASONS];
static long front_unplaced;
static real refused_first[3];		/* the game's first place refused for a kill volume, */
static long refused_volume = NONE;	/* and its trigger volume */

/* counts a refused place; refused: one of the two lists above */
static void note_refused(long *refused, int reason, const real *place, long volume)
{
	refused[reason]++;
	if (reason == PLACE_KILL_VOLUME && refused_volume == NONE)
	{
		memcpy(refused_first, place, sizeof(refused_first));
		refused_volume = volume;
	}
}

/* the host's totals of the game, at its end */
static void place_rules_report(void)
{
	printf("%sthe place rules: %ld places beside a vehicle refused (%ld in a kill volume, %ld within %.0f of a player that stays, %ld of a place given before it, %ld by the game's own seat-entry test), %ld times a player was not put; %ld ways in front of a vehicle refused (%ld in a kill volume, %ld near a player that stays), %ld fires with nobody put\n",
		who, beside_refused[PLACE_KILL_VOLUME] + beside_refused[PLACE_NEAR_PLAYER] + beside_refused[PLACE_NEAR_PLACE] +
		beside_refused[PLACE_SEAT_TEST],
		beside_refused[PLACE_KILL_VOLUME], beside_refused[PLACE_NEAR_PLAYER], PLACE_APART, beside_refused[PLACE_NEAR_PLACE],
		beside_refused[PLACE_SEAT_TEST], beside_unplaced, front_ways_refused[PLACE_KILL_VOLUME] + front_ways_refused[PLACE_NEAR_PLAYER],
		front_ways_refused[PLACE_KILL_VOLUME], front_ways_refused[PLACE_NEAR_PLAYER], front_unplaced);
	if (refused_volume != NONE)
		printf("%s  the first place refused for a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, refused_first[0],
			refused_first[1], refused_first[2], refused_volume);
}

/* the host, while the gamepads ask for a seat: at the start of each try
   every player whose unit rides in nothing is put beside a vehicle, facing
   it, the way the game's own teleporters move a unit (teleporters.cpp:
   0xb9a50, then 0xb75a0 with the world's up vector). A player's tries go
   round the map's vehicles, player i starting at vehicle i, and each time
   round takes the next place of the table: a side (eighths of a turn from
   the vehicle's left) and a distance from its origin, the places that got
   a seat most often first. A try at another vehicle is a long
   way off, which matters for a client's player: the host keeps no short move
   of one (docs/system_link_game.md, "The host's moves of a client's player").
   A place of the table that breaks the rules (place_refused) is passed
   over for the next one; when all 24 do, the player is not put in this
   try. placed_try is the last try that dealt with the player, put or not */
static long placed_try[SAMPLED_PLAYERS];	/* by player: the last try that dealt with it, put or not */
static long placed_count[SAMPLED_PLAYERS];	/* how often it was put */
static real placed_where[SAMPLED_PLAYERS][3];	/* and where the last time */
static long vehicles_seen;		/* the most vehicles found at once in this game */

/* a side, in eighths of a turn from the vehicle's left, and a distance from its
   origin; the places that get a seat most often come first */
static const struct { byte side; real distance; } BESIDE_PLACES[] =
{
	{0, 0.9f}, {1, 1.3f}, {4, 0.9f}, {2, 1.3f}, {0, 1.3f}, {7, 1.3f}, {3, 1.3f}, {4, 1.3f},
	{2, 0.9f}, {0, 1.8f}, {1, 0.9f}, {5, 1.3f}, {6, 1.3f}, {2, 1.8f}, {4, 1.8f}, {1, 1.8f},
	{7, 0.9f}, {3, 0.9f}, {5, 0.9f}, {6, 0.9f}, {3, 1.8f}, {5, 1.8f}, {6, 1.8f}, {7, 1.8f}
};
enum { BESIDE_PLACE_COUNT = sizeof(BESIDE_PLACES) / sizeof(BESIDE_PLACES[0]) };

/* place n of the table beside a vehicle whose origin is centre. It is on the
   ground, which is looked for from 1 above the origin to 4 below, or else at
   the origin's height. Returns the angle of its side */
static double beside_place(const point3f *centre, const real *vehicle_forward, long n, real *ground)
{
	double angle = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]) + 1.5707963 +
		(double)BESIDE_PLACES[n].side * 0.7853982;
	ground[0] = centre->x + BESIDE_PLACES[n].distance * (real)cos(angle);
	ground[1] = centre->y + BESIDE_PLACES[n].distance * (real)sin(angle);
	if (!ground_at(ground[0], ground[1], centre->z, &ground[2]))
		ground[2] = centre->z;
	return angle;
}

/* whether the game's own test would offer a player who stands at a place a seat
   of the vehicle; why gets the reason in words when it would not
   (system_link_game_test_seat_entry.h) */
static bool seat_test_at_place(long vehicle, long unit_index, const real *ground, char *why, size_t why_size);
static void measure_eye_height(void);

/* which of a player's puts are told of: the first six, and then every eighth */
static bool tells_of_put(long count)
{
	return count < 6 || count % 8 == 0;
}

/* puts player i's unit beside a vehicle, facing it, at place k of the table or
   the first after it that keeps the rules, as the game's teleporters move a
   unit. Returns whether it was put.
   moving, given, given_count: as for place_refused; the place is added to them.
   seat_test: the game must also offer a seat there (seat_test_at_place).
   slot, count: which of how many vehicles it is, for the line it prints */
static bool put_beside_vehicle(long i, long unit_index, long vehicle, long k, long this_try, long slot, long count,
	const bool *moving, real given[][3], long *given_count, bool seat_test = false)
{
	byte *object = object_data(vehicle);
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	if (!object)
		return false;
	point3f centre, place;
	vector3f forward;
	/* how far the player went since it was put for the try before this one */
	real now[3] = {0.0f, 0.0f, 0.0f}, off = 0.0f;
	if (placed_count[i] && placed_try[i] == this_try - 1 && player_unit_position(i, now))
		off = (real)sqrt((double)((now[0] - placed_where[i][0]) * (now[0] - placed_where[i][0]) +
			(now[1] - placed_where[i][1]) * (now[1] - placed_where[i][1])));

	/* the first place of the table, from k on, that keeps the rules */
	object_get_world_position(vehicle, &centre);
	const real *vehicle_forward = (const real *)&((s_object_common_datum *)object)->forward;
	long side = 0, refused[PLACE_REASONS] = {0, 0, 0, 0, 0};
	real distance = 0.0f, ground[3] = {0.0f, 0.0f, 0.0f}, first_killing[3] = {0.0f, 0.0f, 0.0f};
	double angle = 0.0;
	long first_volume = NONE, skipped = 0, first_refused_side = NONE;
	real first_refused_distance = 0.0f;
	char first_seat_why[512] = "";
	bool found = false;
	placed_try[i] = this_try;
	for (long n = 0; n < BESIDE_PLACE_COUNT && !found; n++)
	{
		side = BESIDE_PLACES[(k + n) % BESIDE_PLACE_COUNT].side;
		distance = BESIDE_PLACES[(k + n) % BESIDE_PLACE_COUNT].distance;
		angle = beside_place(&centre, vehicle_forward, (k + n) % BESIDE_PLACE_COUNT, ground);
		long volume = NONE;
		int reason = place_refused(ground, moving, given, *given_count, &volume);
		char why[512] = "";
		if (reason == PLACE_TAKEN && seat_test && !seat_test_at_place(vehicle, unit_index, ground, why, sizeof(why)))
		{
			reason = PLACE_SEAT_TEST;
			if (first_refused_side == NONE)
			{
				first_refused_side = side;
				first_refused_distance = distance;
				memcpy(first_seat_why, why, sizeof(first_seat_why));
			}
		}
		if (reason == PLACE_TAKEN)
		{
			found = true;
			break;
		}
		if (reason == PLACE_KILL_VOLUME && first_volume == NONE)
		{
			memcpy(first_killing, ground, sizeof(first_killing));
			first_volume = volume;
		}
		refused[reason]++;
		skipped++;
		note_refused(beside_refused, reason, ground, volume);
	}

	/* what was refused, and why */
	if (skipped)
		printf("%splayer %ld: %ld places beside vehicle 0x%lx were refused in try %ld: %ld in a kill volume, %ld within %.0f of a player that stays, %ld within it of a place given before it, %ld by the game's own seat-entry test%s\n",
			who, i, skipped, (unsigned long)vehicle, this_try, refused[PLACE_KILL_VOLUME], refused[PLACE_NEAR_PLAYER],
			PLACE_APART, refused[PLACE_NEAR_PLACE], refused[PLACE_SEAT_TEST], found ? "" : "; none was left, it is not put in this try");
	if (first_refused_side != NONE && (tells_of_put(placed_count[i]) || !found))
		printf("%s  the first place the seat-entry test refused: side %ld, %.1f away: %s\n", who, first_refused_side,
			first_refused_distance, first_seat_why);
	if (first_volume != NONE)
		printf("%s  the first place in a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, first_killing[0],
			first_killing[1], first_killing[2], first_volume);
	if (!found)
	{
		beside_unplaced++;
		return false;
	}

	/* the unit goes there */
	memcpy(given[*given_count], ground, sizeof(ground));
	(*given_count)++;
	place.x = ground[0];
	place.y = ground[1];
	place.z = centre.z + 0.3f;
	forward.i = -(real)cos(angle);
	forward.j = -(real)sin(angle);
	forward.k = 0.0f;
	object_detach_by_type(unit_index);
	object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
	if (tells_of_put(placed_count[i]))
		printf("%splayer %ld is put beside vehicle 0x%lx (%ld of %ld here, at %.3f %.3f %.3f): side %ld, %.1f away, at game time %ld (try %ld; it stood %.2f from its last place)\n",
			who, i, (unsigned long)vehicle, slot, count, centre.x, centre.y, centre.z, side,
			distance, ticks, placed_count[i], off);
	placed_where[i][0] = place.x;
	placed_where[i][1] = place.y;
	placed_where[i][2] = place.z;
	placed_count[i]++;
	return true;
}

/* the host, in the vehicle fire: the player "only" (or everybody, with NONE)
   whose unit sits in nothing is put beside a vehicle, once a try. Its tries go
   round the map's vehicles, player i beginning at vehicle i, and each time round
   takes the next place of the table. So each move of it is a long one, which a
   client's player needs: the host keeps no short move of it (README.md, "The
   host's moves of a client's player") */
static void place_by_vehicles(long this_try, long only, bool armed)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	if (count > vehicles_seen)
		vehicles_seen = count;
	if (!count)
		return;
	bool moving[SAMPLED_PLAYERS];
	long units[SAMPLED_PLAYERS];
	real given[SAMPLED_PLAYERS][3];
	long given_count = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		units[i] = player_unit(i, &parent);
		moving[i] = units[i] != NONE && parent == NONE && placed_try[i] != this_try && (only == NONE || i == only);
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (!moving[i])
			continue;
		long k = placed_count[i];
		put_beside_vehicle(i, units[i], vehicles[(i + k) % count], k / count, this_try, (i + k) % count, count, moving, given,
			&given_count);
	}
}

#endif
