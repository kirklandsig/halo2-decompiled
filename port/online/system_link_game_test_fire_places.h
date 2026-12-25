/* port: the system link game test: where the players that a shooter in a
   vehicle fires at are put (the fire: system_link_game_test_fire.h) */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_PLACES_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_PLACES_H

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
	point3f centre;
	double heading;
	long others[SAMPLED_PLAYERS], count;
	bool moving[SAMPLED_PLAYERS];          /* by player: the others */
};

/* the ways that the place rules refused, and the first place in a kill volume */
struct s_ways_refused
{
	long count[PLACE_REASONS];
	long first_volume;
	real first_killing[3];
};

/* whether nothing stands between the vehicle's muzzle and the point the
   shooter aims at over a place, across to the side of a way (x, y); what:
   the thing that does */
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

/* the fire's place t of count in front of a vehicle: FIRE_APART apart
   across the way (x, y) at a distance from the vehicle's origin, moved
   shift to the side; on the ground under it, or at ground_z when there is
   none within 4 */
static void front_place(const point3f *centre, real x, real y, real distance, real shift, long t, long count, real ground_z,
	real *place)
{
	real across = shift + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
	place[0] = centre->x + x * distance - y * across;
	place[1] = centre->y + y * distance + x * across;
	if (!ground_at(place[0], place[1], ground_z, &place[2]))
		place[2] = ground_z;
}

/* whether all of a way's places keep the rules (place_refused; they are
   FIRE_APART from each other already): PLACE_TAKEN, or why the first that
   does not is refused, and where it is */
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

/* the same for a way out, which is noted when it is refused (refused not
   NULL) */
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

/* how far to the side place t of a way is */
static real place_across(const s_fire_party *party, real shift, long t)
{
	return shift + ((real)t - (real)(party->count - 1) * 0.5f) * FIRE_APART;
}

static bool way_is_clear(const s_fire_party *party, const s_way_out *way)
{
	for (long t = 0; t < party->count; t++)
		if (!shot_line_clear(party->shooter, party->vehicle, &party->centre, way->distance, way->x, way->y,
			place_across(party, way->shift, t), way->ground_z))
			return false;
	return true;
}

/* the first way with the ground there whose places keep the rules, and, when
   it is to be clear, with nothing on its lines; false when there is none */
static bool find_way_out(const s_fire_party *party, bool clear, s_ways_refused *refused, s_way_out *found)
{
	static const int turns[8] = {0, 1, -1, 2, -2, 3, -3, 4};
	static const real shifts[3] = {0.0f, FIRE_APART, -FIRE_APART};
	const point3f &centre = party->centre;
	for (int a = 0; a < FIRE_DISTANCES; a++)
		for (int d = 0; d < 8; d++)
		{
			double angle = party->heading + (double)turns[d] * 0.7853982;
			s_way_out way = {(real)cos(angle), (real)sin(angle), FIRE_AHEAD[a], 0.0f, 0.0f, turns[d]};
			for (int m = 0; m < 3; m++)
			{
				way.shift = shifts[m];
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

/* no way is clear: what stops the forward lines, at each distance: the level,
   or an object (a body or a weapon a killed player left there is one) */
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
			real across = place_across(party, 0.0f, t);
			if (shot_line_clear(party->shooter, party->vehicle, &centre, FIRE_AHEAD[a], x, y, across, z, &what))
				printf("%s  at %.0f ahead, %.1f to the side: clear\n", who, FIRE_AHEAD[a], across);
			else if (what.object_index != NONE)
			{
				byte *object = object_data(what.object_index);
				printf("%s  at %.0f ahead, %.1f to the side: object 0x%lx (type %d) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, (unsigned long)what.object_index, object ? (int)object[0xaa] : -1, what.t * 100.0f,
					what.point[0], what.point[1], what.point[2]);
			}
			else
				printf("%s  at %.0f ahead, %.1f to the side: the level (hit %ld) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, what.type, what.t * 100.0f, what.point[0], what.point[1], what.point[2]);
		}
	}
}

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
			place_across(party, way->shift, t), place.x, place.y, place.z, g_game_time_globals ? g_game_time_globals->game_time : -1L);
	}
}

/* the host, once a cycle, when the shooter sits: every other player whose
   unit rides in nothing is put FIRE_AHEAD[0] from the shooter's vehicle,
   FIRE_APART from each other, facing it, with the calls the seat tries
   use. The way out from the vehicle is the first of its forward and then
   each eighth of a turn either side of it, then behind it, that has the
   ground under the place and, for each of the others' places, nothing
   between FIRE_MUZZLE above the vehicle's origin and FIRE_AIM above the
   ground there (the point the shooter aims at) for the game's ray with
   the projectile's flags. A wall or a building on the way stops the
   shots; so does the edge of the platform a turret stands on, which a line
   from higher up, or to the middle between two places, would pass over. Each
   way is tried with the others side by side across it, then moved FIRE_APART
   to its left and then to its right. When no way out is clear at that distance,
   the same ways are tried at each farther one of FIRE_AHEAD; when none is clear
   at any, the others stand at the first distance in the vehicle's forward.
   Every place also keeps the place rules (place_refused): a way with a place in
   a kill volume or within PLACE_APART of a player that stays is passed over
   like one that is not clear; when no way is clear, the forward is taken only
   if its places keep the rules, or else the first way with the ground there
   whose places do, and when none does nobody is put (the cycle's placed is -1) */
static long place_before_vehicle(long shooter, long vehicle)
{
	byte *object = object_data(vehicle);
	if (!object)
		return 0;
	const real *vehicle_forward = (const real *)(object + 0x70);
	s_fire_party party;
	memset(&party, 0, sizeof(party));
	party.shooter = shooter;
	party.vehicle = vehicle;
	object_get_world_position(vehicle, &party.centre);
	party.heading = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		if (i != shooter && player_unit(i, &parent) != NONE && parent == NONE)
		{
			party.moving[i] = true;
			party.others[party.count++] = i;
		}
	}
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
	if (refused.count[PLACE_KILL_VOLUME] + refused.count[PLACE_NEAR_PLAYER])
		printf("%sthe ways out from vehicle 0x%lx refused by the place rules: %ld with a place in a kill volume, %ld with one within %.0f of a player that stays\n",
			who, (unsigned long)vehicle, refused.count[PLACE_KILL_VOLUME], refused.count[PLACE_NEAR_PLAYER], PLACE_APART);
	if (refused.first_volume != NONE)
		printf("%s  the first place in a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, refused.first_killing[0],
			refused.first_killing[1], refused.first_killing[2], refused.first_volume);
	/* the vehicle's nose up (or down, below 0) in degrees: a weapon its
	   driver fires points where the vehicle points */
	double nose = asin(vehicle_forward[2] < -1.0f ? -1.0 : vehicle_forward[2] > 1.0f ? 1.0 : (double)vehicle_forward[2]) * 57.29578;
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
