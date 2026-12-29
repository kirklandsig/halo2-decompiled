/* port: The system link game test uses these rules to find safe places for
   players beside vehicles and in front of them. Start at put_beside_vehicle
   to see how the host looks for a place from which a player can get in.
   place_by_free_vehicles in system_link_game_test_seats.h chooses vehicles
   for seat tries. place_by_vehicles here chooses them for vehicle fire.
   full_house_test.cpp includes this file too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_PLACES_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_PLACES_H

/* ---- the rules for a place ----
   The host rejects places where a kill volume can kill the player's unit.
   The game checks one volume per tick. The test checks every active volume
   before it accepts a place beside or in front of a vehicle.
   The place must also be at least PLACE_APART from every player outside
   the group selected to move and from every place already assigned in
   this pass. The search ignores the current positions of all players
   selected to move, even if one of them fails to get a place. */
static const real PLACE_APART = 2.0f;

enum
{
	PLACE_ACCEPTED,
	PLACE_KILL_VOLUME,
	PLACE_NEAR_PLAYER,	/* within PLACE_APART of a player that stays */
	PLACE_NEAR_PLACE,	/* within PLACE_APART of a place given before it */
	PLACE_SEAT_TEST,	/* the seat tries only: the host predicts no seat entry there */
	PLACE_REASONS
};

/* Return PLACE_ACCEPTED unless a player or a previously assigned place is too close. */
static int check_place_spacing(const real *place, const bool *exempt, real given[][3], long given_count)
{
	for (long j = 0; j < SAMPLED_PLAYERS; j++)
	{
		real there[3];
		if (!exempt[j] && player_unit_position(j, there) && separation(there, place) < PLACE_APART)
			return PLACE_NEAR_PLAYER;
	}
	for (long k = 0; k < given_count; k++)
		if (separation(given[k], place) < PLACE_APART)
			return PLACE_NEAR_PLACE;
	return PLACE_ACCEPTED;
}

/* Return the first rule a vehicle placement breaks, or PLACE_ACCEPTED.
   Check kill volumes first so a nearby player cannot hide a kill volume.
   Voice placement checks spacing first and counts only otherwise usable places. */
static int place_refused(const real *place, const bool *moving, real given[][3], long given_count, long *volume)
{
	*volume = kill_volume_at(place);
	if (*volume != NONE)
		return PLACE_KILL_VOLUME;
	return check_place_spacing(place, moving, given, given_count);
}

/* the host's counts of one game: the places refused, by reason, and how often a
   player was left without one; beside a vehicle (the seat tries and the fire),
   and the ways out in front of one (the fire). The final search for a way
   without a clear shot does not count refusals. */
static long beside_refused[PLACE_REASONS];
static long beside_unplaced;
static long front_ways_refused[PLACE_REASONS];
static long front_unplaced;
static real refused_first[3];		/* the game's first place refused for a kill volume, */
static long refused_volume = NONE;	/* and its trigger volume */

/* One search counts either individual places beside a vehicle or whole
   rows in front of it. A row counts only its first refusal. */
struct s_place_refusals
{
	long count[PLACE_REASONS];
	long first_volume;
	real first_killing[3];
};

/* Count the refusal in this search and in the corresponding game totals.
   Both kinds of search contribute to the game's first kill volume. */
static void note_refused(s_place_refusals *search, long *totals, int reason, const real *place, long volume)
{
	search->count[reason]++;
	totals[reason]++;
	if (reason != PLACE_KILL_VOLUME || search->first_volume != NONE)
		return;
	memcpy(search->first_killing, place, sizeof(search->first_killing));
	search->first_volume = volume;
	if (refused_volume == NONE)
	{
		memcpy(refused_first, place, sizeof(refused_first));
		refused_volume = volume;
	}
}

/* Report the first place this search rejected for a kill volume, if any. */
static void print_first_kill_volume(const s_place_refusals &refused)
{
	if (refused.first_volume != NONE)
		printf("%s  the first place in a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, refused.first_killing[0],
			refused.first_killing[1], refused.first_killing[2], refused.first_volume);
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

/* The host puts players beside vehicles and turns them to face the vehicles.
   It moves a unit as the game's teleporters do (teleporters.cpp, 0xb9a50,
   then 0xb75a0 with the world's up vector).

   For seat tries, place_by_free_vehicles rotates the order of the waiting
   players and assigns one player per available vehicle. Each player's search
   starts one place farther along the table after each successful move.
   For vehicle fire, player i starts at vehicle i, wrapping around the list
   if necessary. Each successful placement advances to the next vehicle.
   Each full trip around the list advances the starting place in the table.
   A failed search advances neither. Changing vehicles makes a long move
   possible. This matters because the host keeps no short move of a client's
   player (docs/system_link_game.md, "The host's moves of a client's player").

   The table gives a side in eighths of a turn from the vehicle's left and
   a distance from its origin. The places that get a seat most often come
   first. The search skips places that fail place_refused or the requested
   seat test. If all 24 fail, the player stays put for this try.
   placed_try records the last try that deals with the player, whether the
   player moves or stays put. */
static long placed_try[SAMPLED_PLAYERS];	/* by player: the last try that dealt with it, put or not */
static long placed_count[SAMPLED_PLAYERS];	/* how often it was put */
static real placed_where[SAMPLED_PLAYERS][3];	/* and where the last time */
static long vehicles_seen;		/* the most vehicles found at once in this game */

static const double EIGHTH_TURN = 0.7853982;
static const double QUARTER_TURN = 1.5707963;  /* from forward to the vehicle's left */
static const struct { byte side; real distance; } BESIDE_PLACES[] =
{
	{0, 0.9f}, {1, 1.3f}, {4, 0.9f}, {2, 1.3f}, {0, 1.3f}, {7, 1.3f}, {3, 1.3f}, {4, 1.3f},
	{2, 0.9f}, {0, 1.8f}, {1, 0.9f}, {5, 1.3f}, {6, 1.3f}, {2, 1.8f}, {4, 1.8f}, {1, 1.8f},
	{7, 0.9f}, {3, 0.9f}, {5, 0.9f}, {6, 0.9f}, {3, 1.8f}, {5, 1.8f}, {6, 1.8f}, {7, 1.8f}
};
enum { BESIDE_PLACE_COUNT = sizeof(BESIDE_PLACES) / sizeof(BESIDE_PLACES[0]) };

/* Return the ground height under the point, or the starting height if the ray misses. */
static real ground_or_height(real x, real y, real height)
{
	real z;
	return ground_at(x, y, height, &z) ? z : height;
}

/* place n of the table beside a vehicle whose origin is centre. It is on the
   ground, which is looked for from 1 above the origin to 4 below, or else at
   the origin's height. Returns the angle of its side */
static double beside_place(const point3f *centre, const real *vehicle_forward, long n, real *ground)
{
	double angle = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]) + QUARTER_TURN +
		(double)BESIDE_PLACES[n].side * EIGHTH_TURN;
	ground[0] = centre->x + BESIDE_PLACES[n].distance * (real)cos(angle);
	ground[1] = centre->y + BESIDE_PLACES[n].distance * (real)sin(angle);
	ground[2] = ground_or_height(ground[0], ground[1], centre->z);
	return angle;
}

/* Room for the facing description followed by the marker's measurements. */
typedef char seat_reason_text[512];

/* Returns true if the test predicts that the player can enter a seat
   from this place or cannot judge. Returns false if the test rules out
   entry and writes the reason in why. See system_link_game_test_seat_entry.h. */
static bool seat_test_at_place(long vehicle, long unit_index, const real *ground, seat_reason_text &why);
static void measure_eye_height(void);

/* a search for a place beside a vehicle: the place it found, and what it
   passed over */
struct s_beside_search
{
	bool found;
	long side;
	real distance, ground[3];
	double angle;
	long skipped;
	s_place_refusals refused;
	long first_seat_side;		/* the first that the seat-entry test refused, or NONE; how far away, and why */
	real first_seat_distance;
	seat_reason_text first_seat_why;
};

/* Search from first_entry until a place passes and count refusals in the game totals too. */
static void search_beside(long unit_index, long vehicle, const point3f *centre, const real *vehicle_forward, long first_entry,
	const bool *moving, real given[][3], long given_count, bool seat_test, s_beside_search *search)
{
	memset(search, 0, sizeof(*search));
	search->refused.first_volume = search->first_seat_side = NONE;
	for (long n = 0; n < BESIDE_PLACE_COUNT; n++)
	{
		long at = (first_entry + n) % BESIDE_PLACE_COUNT, volume = NONE;
		seat_reason_text why = "";
		search->side = BESIDE_PLACES[at].side;
		search->distance = BESIDE_PLACES[at].distance;
		search->angle = beside_place(centre, vehicle_forward, at, search->ground);
		int reason = place_refused(search->ground, moving, given, given_count, &volume);
		if (reason == PLACE_ACCEPTED && seat_test && !seat_test_at_place(vehicle, unit_index, search->ground, why))
			reason = PLACE_SEAT_TEST;
		if (reason == PLACE_ACCEPTED)
		{
			search->found = true;
			return;
		}
		if (reason == PLACE_SEAT_TEST && search->first_seat_side == NONE)
		{
			search->first_seat_side = search->side;
			search->first_seat_distance = search->distance;
			memcpy(search->first_seat_why, why, sizeof(why));
		}
		search->skipped++;
		note_refused(&search->refused, beside_refused, reason, search->ground, volume);
	}
}

/* Returns true if the test prints a line about player i's next place. It does so
   for the player's first six places, and then for one in eight */
static bool placing_is_told(long i)
{
	return placed_count[i] < 6 || placed_count[i] % 8 == 0;
}

/* Report the search totals and the first kill volume refusal. Report the first
   seat refusal if the search fails or placing_is_told returns true. */
static void tell_beside_search(long i, long vehicle, long this_try, const s_beside_search *search)
{
	const s_place_refusals &refused = search->refused;
	if (search->skipped)
		printf("%splayer %ld: %ld places beside vehicle 0x%lx were refused in try %ld: %ld in a kill volume, %ld within %.0f of a player "
			"that stays, %ld within it of a place given before it, %ld by the game's own seat-entry test%s\n",
			who, i, search->skipped, (unsigned long)vehicle, this_try, refused.count[PLACE_KILL_VOLUME], refused.count[PLACE_NEAR_PLAYER],
			PLACE_APART, refused.count[PLACE_NEAR_PLACE], refused.count[PLACE_SEAT_TEST],
			search->found ? "" : "; none was left, it is not put in this try");
	if (search->first_seat_side != NONE && (placing_is_told(i) || !search->found))
		printf("%s  the first place the seat-entry test refused: side %ld, %.1f away: %s\n", who, search->first_seat_side,
			search->first_seat_distance, search->first_seat_why);
	print_first_kill_volume(refused);
}

/* Beside a vehicle the lift starts at its origin's height. In front of
   the vehicle it starts at the ground under the target. If the probe
   misses, it starts at the row's reference height. */
static const real UNIT_CLEARANCE = 0.3f;

/* Detach the object before setting its position and turning it upright. */
static void put_upright(long object_index, const point3f &place, const vector3f &forward)
{
	object_detach_by_type(object_index);
	object_set_position_and_axes(object_index, &place, &forward, g_real_math_up3d, NULL, false);
}

/* Moves player i's unit beside a vehicle and turns it to face the vehicle
   as the game's teleporters do. Returns true if it finds a place and
   requests the move. It does not check whether the game accepts the position.
   The search starts at table entry first_entry and takes the first place that passes
   the rules. If seat_test is true, the place must also pass seat_test_at_place.
   moving identifies the players whose current positions the search ignores.
   On success the function appends the ground point to given and increments
   *given_count. It puts the unit at that point's x and y, 0.3 above the
   vehicle's origin. slot and count give the vehicle's number and the total
   number of vehicles for the printed report. this_try is the number of the
   try. placed_try keeps it whether or not the search finds a place. */
static bool put_beside_vehicle(long i, long unit_index, long vehicle, long first_entry, long this_try, long slot, long count,
	const bool *moving, real given[][3], long *given_count, bool seat_test = false)
{
	byte *object = object_data(vehicle);
	if (!object)
		return false;
	real now[3], off = 0.0f;	/* how far it had come from its last place */
	if (placed_count[i] && placed_try[i] == this_try - 1 && player_unit_position(i, now))
		off = horizontal_step(now, placed_where[i]);
	placed_try[i] = this_try;
	point3f centre;
	s_beside_search search;
	object_get_world_position(vehicle, &centre);
	search_beside(unit_index, vehicle, &centre, (const real *)&((s_object_common_datum *)object)->forward, first_entry,
		moving, given, *given_count, seat_test, &search);
	tell_beside_search(i, vehicle, this_try, &search);
	if (!search.found)
	{
		beside_unplaced++;
		return false;
	}
	memcpy(given[(*given_count)++], search.ground, sizeof(search.ground));
	point3f place = {{search.ground[0], search.ground[1], centre.z + UNIT_CLEARANCE}};
	vector3f forward = {{-(real)cos(search.angle), -(real)sin(search.angle), 0.0f}};
	put_upright(unit_index, place, forward);
	if (placing_is_told(i))
		printf("%splayer %ld is put beside vehicle 0x%lx (%ld of %ld here, at %.3f %.3f %.3f): side %ld, %.1f away, at game time %ld (try %ld; "
			"it stood %.2f from its last place)\n", who, i, (unsigned long)vehicle, slot, count, centre.x, centre.y, centre.z, search.side,
			search.distance, game_ticks(), this_try, off);
	placed_where[i][0] = place.x;
	placed_where[i][1] = place.y;
	placed_where[i][2] = place.z;
	placed_count[i]++;
	return true;
}

/* Lists the shooter's vehicles and records the largest choice seen this game. */
static long armed_vehicles_for_fire(long *vehicles)
{
	long count = find_vehicles(vehicles, true);
	if (count > vehicles_seen)
		vehicles_seen = count;
	return count;
}

/* Once per try the host puts the shooter beside an armed vehicle if still
   on foot. Each trip around the vehicles advances one place in the table. */
static void place_by_vehicles(long this_try, long shooter)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = armed_vehicles_for_fire(vehicles);
	if (!count)
		return;
	long parent = NONE;
	long unit = player_unit(shooter, &parent);
	if (unit == NONE || parent != NONE || placed_try[shooter] == this_try)
		return;

	bool moving[SAMPLED_PLAYERS] = {};
	moving[shooter] = true;
	real given[1][3];
	long given_count = 0;
	long successful_moves = placed_count[shooter];
	long slot = (shooter + successful_moves) % count;
	put_beside_vehicle(shooter, unit, vehicles[slot], successful_moves / count, this_try, slot, count, moving, given, &given_count);
}

#endif
