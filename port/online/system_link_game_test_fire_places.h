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
static const double EIGHTH_TURN = 0.7853982;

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

/* whether nothing stands between a vehicle's muzzle and the point that its
   shooter aims at over a place, which is that far along a way (x, y) and across
   to its side; what: the thing that does */
static bool shot_line_clear(long shooter, long vehicle, const point3f *centre, real distance, real x, real y, real across,
	real ground_z, s_ray_hit *what = NULL)
{
	point3f from;
	vector3f along;
	real px = centre->x + x * distance - y * across, py = centre->y + y * distance + x * across, z = ground_z;
	if (!ground_at(px, py, ground_z, &z))
		z = ground_z;
	from.x = centre->x;
	from.y = centre->y;
	from.z = centre->z + FIRE_MUZZLE;
	along.i = px - from.x;
	along.j = py - from.y;
	along.k = z + FIRE_AIM - from.z;
	return !collision_ray(SHOT_RAY, &from, &along, vehicle, player_unit(shooter, NULL), NULL, what);
}

/* Finds place t in a row of count players across a way out from the vehicle,
   with the row moved shift to the side. Uses the ground height there, or
   ground_z when it finds no ground */
static void front_place(const point3f *centre, real x, real y, real distance, real shift, long t, long count, real ground_z,
	real *place)
{
	real across = place_across(count, shift, t);
	place[0] = centre->x + x * distance - y * across;
	place[1] = centre->y + y * distance + x * across;
	if (!ground_at(place[0], place[1], ground_z, &place[2]))
		place[2] = ground_z;
}

/* whether all of a way's places keep the rules (place_refused): PLACE_TAKEN, or
   why the first that does not is refused, and where it is. (They are FIRE_APART
   from each other already) */
static int front_way_refused(const point3f *centre, real x, real y, real distance, real shift, long count, real ground_z,
	const bool *moving, real *where, long *volume)
{
	for (long t = 0; t < count; t++)
	{
		real place[3];
		front_place(centre, x, y, distance, shift, t, count, ground_z, place);
		int reason = place_refused(place, moving, NULL, 0, volume);
		if (reason != PLACE_TAKEN)
		{
			memcpy(where, place, sizeof(place));
			return reason;
		}
	}
	return PLACE_TAKEN;
}

/* the same for a party's way out: whether it keeps the rules. One that does not
   is noted in refused, when that is given */
static bool way_keeps_the_rules(const s_fire_party *party, const s_way_out *way, s_ways_refused *refused)
{
	real where[3];
	long volume = NONE;
	int reason = front_way_refused(&party->centre, way->x, way->y, way->distance, way->shift, party->count, way->ground_z,
		party->moving, where, &volume);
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
		if (!shot_line_clear(party->shooter, party->vehicle, &party->centre, way->distance, way->x, way->y,
			place_across(party->count, way->shift, t), way->ground_z))
			return false;
	return true;
}

/* the first way that has ground, whose places keep the rules and, when it is to
   be clear, that nothing stands in; false when there is none */
static bool find_way_out(const s_fire_party *party, bool clear, s_ways_refused *refused, s_way_out *found)
{
	const point3f &centre = party->centre;
	for (int a = 0; a < FIRE_DISTANCES; a++)
		for (int d = 0; d < WAY_TURNS; d++)
		{
			double angle = party->heading + (double)way_turns[d] * EIGHTH_TURN;
			s_way_out way = {(real)cos(angle), (real)sin(angle), FIRE_AHEAD[a], 0.0f, 0.0f, way_turns[d]};
			for (int m = 0; m < WAY_SHIFTS; m++)
			{
				way.shift = way_shifts[m];
				if (!ground_at(centre.x + way.x * way.distance - way.y * way.shift, centre.y + way.y * way.distance + way.x * way.shift,
					centre.z, &way.ground_z))
					continue;
				if ((clear && !way_is_clear(party, &way)) || !way_keeps_the_rules(party, &way, refused))
					continue;
				*found = way;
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
		real z = centre.z;
		if (!ground_at(centre.x + x * FIRE_AHEAD[a], centre.y + y * FIRE_AHEAD[a], centre.z, &z))
		{
			printf("%s  at %.0f ahead: no ground\n", who, FIRE_AHEAD[a]);
			continue;
		}
		for (long t = 0; t < party->count; t++)
		{
			s_ray_hit what;
			memset(&what, 0, sizeof(what));
			real across = place_across(party->count, 0.0f, t);
			if (shot_line_clear(party->shooter, party->vehicle, &centre, FIRE_AHEAD[a], x, y, across, z, &what))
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
		front_place(&centre, way->x, way->y, way->distance, way->shift, t, party->count, way->ground_z, ground);
		point3f place = {ground[0], ground[1], ground[2] + 0.3f};
		vector3f forward = {-way->x, -way->y, 0.0f};
		object_detach_by_type(unit_index);
		object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
		printf("%splayer %ld is put %.1f from vehicle 0x%lx (at %.3f %.3f %.3f), %.1f to the side, at %.3f %.3f %.3f, at game time %ld\n",
			who, party->others[t], way->distance, (unsigned long)party->vehicle, centre.x, centre.y, centre.z,
			place_across(party->count, way->shift, t), place.x, place.y, place.z, g_game_time_globals ? g_game_time_globals->game_time : -1L);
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
	double nose = asin(vehicle_forward.k < -1.0f ? -1.0 : vehicle_forward.k > 1.0f ? 1.0 : (double)vehicle_forward.k) * 57.29578;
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
