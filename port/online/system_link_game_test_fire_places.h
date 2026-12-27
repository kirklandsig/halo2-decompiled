/* The system link game test places players where a shooter in a vehicle
   can fire at them. Start at place_before_vehicle to see how the host
   searches for a clear shot and what it tries if none is clear.
   Every place must meet the rules in system_link_game_test_places.h.
   system_link_game_test_fire.h describes the firing cycle.
   Part of system_link_game_test.cpp. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_PLACES_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_PLACES_H

/* the ways out from a vehicle, in the order they are tried: its forward and then
   each eighth of a turn to either side, and on each the players' places in the
   middle, then moved to the left, then to the right */
enum { WAY_TURNS = 8, WAY_SHIFTS = 3 };
static const int way_turns[WAY_TURNS] = {0, 1, -1, 2, -2, 3, -3, 4};
static const real way_shifts[WAY_SHIFTS] = {0.0f, FIRE_APART, -FIRE_APART};

/* a way out from a vehicle, and the players' places on it: side by side across
   the way (x, y), at a distance from the vehicle, moved shift to the side */
struct s_way_out
{
	real x, y, distance, shift, ground_z;
	int turn;                              /* eighths of a turn off the vehicle's forward */
};

/* a shooter's vehicle, and the players to be put before it */
struct s_fire_party
{
	long shooter, vehicle;
	point3f centre;                        /* the vehicle's origin */
	double heading;                        /* its forward, as an angle on the level */
	long others[SAMPLED_PLAYERS], count;
	bool moving[SAMPLED_PLAYERS];          /* by player: it is one of the others */
};

/* the ways that the place rules refused, and the first place in a kill volume */
struct s_ways_refused
{
	long count[PLACE_REASONS];
	long first_volume;
	real first_killing[3];
};

/* how far to the side of a way the place t of count is */
static real place_across(long count, real shift, long t)
{
	return shift + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
}

/* Finds the point at the given offset across the row. Returns true if
   the probe finds ground. Otherwise it keeps the row's reference height.
   next_grounded_way requires ground at the center of the row. The
   straight-ahead fallback can use the vehicle's height instead. */
static bool ground_on_way(const point3f *centre, const s_way_out *way, real across, real *place)
{
	place[0] = centre->x + way->x * way->distance - way->y * across;
	place[1] = centre->y + way->y * way->distance + way->x * across;
	place[2] = way->ground_z;
	return ground_at(place[0], place[1], way->ground_z, &place[2]);
}

/* Returns true if the shot reaches the aim point above this place.
   On a blocked shot, what receives the obstacle if requested. */
static bool shot_line_clear(const s_fire_party *party, const s_way_out *way, real across, s_ray_hit *what = NULL)
{
	real place[3];
	ground_on_way(&party->centre, way, across, place);
	point3f from = party->centre;
	from.z += FIRE_MUZZLE;
	vector3f along = {place[0] - from.x, place[1] - from.y, place[2] + FIRE_AIM - from.z};
	return !collision_ray(SHOT_RAY, &from, &along, party->vehicle, player_unit(party->shooter, NULL), NULL, what);
}

/* whether all of a way's places keep the rules (place_refused): PLACE_TAKEN, or
   why the first that does not is refused, and where it is. (They are FIRE_APART
   from each other already) */
static int front_way_refused(const s_fire_party *party, const s_way_out *way, real *where, long *volume)
{
	for (long t = 0; t < party->count; t++)
	{
		real place[3];
		ground_on_way(&party->centre, way, place_across(party->count, way->shift, t), place);
		int reason = place_refused(place, party->moving, NULL, 0, volume);
		if (reason != PLACE_TAKEN)
		{
			memcpy(where, place, sizeof(place));
			return reason;
		}
	}
	return PLACE_TAKEN;
}

/* Returns true if every place in the row meets the placement rules.
   If refused is supplied, records the first violation in the row and
   saves the location of the first kill volume found across rows. */
static bool way_keeps_the_rules(const s_fire_party *party, const s_way_out *way, s_ways_refused *refused)
{
	real where[3];
	long volume = NONE;
	int reason = front_way_refused(party, way, where, &volume);
	if (reason != PLACE_TAKEN && refused)
	{
		refused->count[reason]++;
		note_refused(front_ways_refused, reason, where, volume);
		if (reason == PLACE_KILL_VOLUME && refused->first_volume == NONE)
		{
			memcpy(refused->first_killing, where, sizeof(refused->first_killing));
			refused->first_volume = volume;
		}
	}
	return reason == PLACE_TAKEN;
}

/* whether a shot from the vehicle reaches every place of a way */
static bool way_is_clear(const s_fire_party *party, const s_way_out *way)
{
	for (long t = 0; t < party->count; t++)
		if (!shot_line_clear(party, way, place_across(party->count, way->shift, t)))
			return false;
	return true;
}

/* Start at zero and keep the direction for all three shifts of the row. */
struct s_way_search
{
	int next;
	s_way_out way;
};

/* Advances to the next row with ground under its centre, in order of
   distance, turn and shift. Returns false after the last candidate. */
static bool next_grounded_way(const point3f *centre, double heading, s_way_search *search)
{
	s_way_out &way = search->way;
	while (search->next < FIRE_DISTANCES * WAY_TURNS * WAY_SHIFTS)
	{
		int direction = search->next / WAY_SHIFTS;
		int shift = search->next % WAY_SHIFTS;
		search->next++;
		if (shift == 0)
		{
			way.distance = FIRE_AHEAD[direction / WAY_TURNS];
			way.turn = way_turns[direction % WAY_TURNS];
			double angle = heading + (double)way.turn * EIGHTH_TURN;
			way.x = (real)cos(angle);
			way.y = (real)sin(angle);
		}
		way.shift = way_shifts[shift];
		way.ground_z = centre->z;
		real middle[3];
		if (ground_on_way(centre, &way, way.shift, middle))
		{
			way.ground_z = middle[2];
			return true;
		}
	}
	return false;
}

/* the first way that has ground, whose places keep the rules and, when it is to
   be clear, that nothing stands in; false when there is none */
static bool find_way_out(const s_fire_party *party, bool clear, s_ways_refused *refused, s_way_out *found)
{
	s_way_search search = {};
	while (next_grounded_way(&party->centre, party->heading, &search))
	{
		if (clear && !way_is_clear(party, &search.way))
			continue;
		if (way_keeps_the_rules(party, &search.way, refused))
		{
			*found = search.way;
			return true;
		}
	}
	return false;
}

/* no clear way keeps the rules: says what stops the shots to the vehicle's
   forward, at each distance: the level, or an object (one is a body, or a
   weapon that a killed player left there) */
static void tell_what_stops_the_forward(const s_fire_party *party)
{
	const point3f &centre = party->centre;
	real x = (real)cos(party->heading), y = (real)sin(party->heading);
	for (int a = 0; a < FIRE_DISTANCES; a++)
	{
		s_way_out way = {x, y, FIRE_AHEAD[a], 0.0f, centre.z, 0};
		if (!ground_at(centre.x + x * FIRE_AHEAD[a], centre.y + y * FIRE_AHEAD[a], centre.z, &way.ground_z))
		{
			printf("%s  at %.0f ahead: no ground\n", who, FIRE_AHEAD[a]);
			continue;
		}
		for (long t = 0; t < party->count; t++)
		{
			s_ray_hit what;
			memset(&what, 0, sizeof(what));
			real across = place_across(party->count, 0.0f, t);
			if (shot_line_clear(party, &way, across, &what))
				printf("%s  at %.0f ahead, %.1f to the side: clear\n", who, FIRE_AHEAD[a], across);
			else if (what.object_index != NONE)
			{
				const s_unit_record *object = unit_data(what.object_index);
				printf("%s  at %.0f ahead, %.1f to the side: object 0x%lx (type %d) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, (unsigned long)what.object_index, object ? (int)object->object_type : -1, what.t * 100.0f,
					what.point[0], what.point[1], what.point[2]);
			}
			else
				printf("%s  at %.0f ahead, %.1f to the side: the level (hit %ld) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, what.type, what.t * 100.0f, what.point[0], what.point[1], what.point[2]);
		}
	}
}

/* the others to their places on a way, facing the vehicle */
static void put_on_the_way(const s_fire_party *party, const s_way_out *way)
{
	const point3f &centre = party->centre;
	for (long t = 0; t < party->count; t++)
	{
		long unit_index = player_unit(party->others[t], NULL);
		real ground[3];
		real across = place_across(party->count, way->shift, t);
		ground_on_way(&centre, way, across, ground);
		point3f place = {ground[0], ground[1], ground[2] + 0.3f};
		vector3f forward = {-way->x, -way->y, 0.0f};
		object_detach_by_type(unit_index);
		object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
		printf("%splayer %ld is put %.1f from vehicle 0x%lx (at %.3f %.3f %.3f), %.1f to the side, at %.3f %.3f %.3f, at game time %ld\n",
			who, party->others[t], way->distance, (unsigned long)party->vehicle, centre.x, centre.y, centre.z,
			across, place.x, place.y, place.z, g_game_time_globals ? g_game_time_globals->game_time : -1L);
	}
}

/* the host, when the shooter sits: puts every other player whose
   unit rides in nothing on a way out from the shooter's vehicle, side by side and
   facing it. It takes the first of these that there is, nearer ways before
   farther ones (FIRE_AHEAD), and only ways whose places keep the place rules:
   - a clear way: a shot from the vehicle reaches the point the shooter aims at
     over each place. Each place has a line of its own, from the height of the
     muzzle: one from higher up, or to the middle between two places, would pass
     over the edge of the platform that a turret stands on;
   - the vehicle's forward at the first distance, though it is not clear;
   - any way that has ground.
   Returns 0 if the vehicle is gone. Returns -1 if no way meets the rules.
   Otherwise it returns the number of players it places, which is 0 if
   nobody is on foot. */
static long place_before_vehicle(long shooter, long vehicle)
{
	const s_unit_record *object = unit_data(vehicle);
	if (!object)
		return 0;
	/* the vehicle, and the players on foot */
	const vector3f &vehicle_forward = object->forward;
	s_fire_party party;
	memset(&party, 0, sizeof(party));
	party.shooter = shooter;
	party.vehicle = vehicle;
	object_get_world_position(vehicle, &party.centre);
	party.heading = atan2((double)vehicle_forward.j, (double)vehicle_forward.i);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		if (i != shooter && player_unit(i, &parent) != NONE && parent == NONE)
		{
			party.moving[i] = true;
			party.others[party.count++] = i;
		}
	}

	/* the way */
	s_ways_refused refused;
	memset(&refused, 0, sizeof(refused));
	refused.first_volume = NONE;
	s_way_out way = {(real)cos(party.heading), (real)sin(party.heading), FIRE_AHEAD[0], 0.0f, party.centre.z, 0};
	const char *which;
	bool clear = find_way_out(&party, true, &refused, &way), put = true;
	if (clear)
		which = way.turn == 0 ? "its forward, clear" : "an eighth of a turn or more off its forward, clear";
	else if (way_keeps_the_rules(&party, &way, &refused))
		which = "none is clear, its forward";
	else
	{
		put = find_way_out(&party, false, NULL, &way);
		which = put ? "none is clear, and its forward breaks the place rules: the first way that keeps them, not clear" :
			"none is clear and none keeps the place rules: nobody is put";
	}

	/* what is said of it: the ways the rules refused, the one taken, and what
	   stands in the forward when none is clear. nose: how far the vehicle points
	   up, in degrees, since a weapon its driver fires points where it does */
	if (refused.count[PLACE_KILL_VOLUME] + refused.count[PLACE_NEAR_PLAYER])
		printf("%sthe ways out from vehicle 0x%lx refused by the place rules: %ld with a place in a kill volume, %ld with one within %.0f of a player that stays\n",
			who, (unsigned long)vehicle, refused.count[PLACE_KILL_VOLUME], refused.count[PLACE_NEAR_PLAYER], PLACE_APART);
	if (refused.first_volume != NONE)
		printf("%s  the first place in a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, refused.first_killing[0],
			refused.first_killing[1], refused.first_killing[2], refused.first_volume);
	const double DEGREES_PER_RADIAN = 57.29578;
	double vertical = vehicle_forward.k < -1.0f ? -1.0 : vehicle_forward.k > 1.0f ? 1.0 : vehicle_forward.k;
	double nose = asin(vertical) * DEGREES_PER_RADIAN;
	printf("%sthe way out from vehicle 0x%lx: %s, at %.0f, %.0f to the side (its nose %.1f degrees up)\n", who, (unsigned long)vehicle,
		which, way.distance, way.shift, nose);
	if (!clear)
		tell_what_stops_the_forward(&party);

	if (!put)
	{
		front_unplaced++;
		return -1;
	}
	put_on_the_way(&party, &way);
	return party.count;
}

#endif
