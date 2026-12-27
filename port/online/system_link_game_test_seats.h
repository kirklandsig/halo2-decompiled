/* port: This file helps the system link game test check whether players
   can get into vehicles. Start with seat_try_frame in system_link_game_test_map.h.
   It calls the helpers here to choose vehicles, place players beside them,
   turn players toward them and count the tries.
   This file also finds the first local player and turns that player toward
   a vehicle during the vehicle fire test. full_house_test.cpp includes it too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_SEATS_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_SEATS_H

/* ---- the seat tries of the varied actions (PORT_TEST_ACTIONS 3) ----
   The check is that a player who asks for a seat gets one. It must not fail for
   what is no fault of the game's: a vehicle that somebody else took, one that
   lies on its back or stands too high to get into, or a player who died. So:
   - The host puts each living player who has no seat beside a vehicle of its
     own that a try may use (seat_vehicles), at a place where the game offers a
     seat (seat_test_at_place). Who is left over waits for the next try.
   - A copy holds X in a try only while its player lives, has no seat and stands
     within SEAT_NEAR of such a vehicle. That is a try that met every condition,
     and only a player who had one and never sat counts as a miss. (A dead
     player's X would ask the game to boot whoever killed it:
     docs/system_link_game.md, "What can stop a game or a player".)
   - When another player gets into the vehicle first, or it leaves its place, or
     the player dies before it sits, the try is lost: it is told of, and is no
     miss. */
enum
{
	SEAT_FIRST_PLACES = 64
};
#define SEAT_HOME 3.0f		/* how far a vehicle may be from its first place */
#define SEAT_RAISED 2.0f	/* how far above the lowest vehicle's first place a low one may start */
#define SEAT_NEAR 3.0f		/* how close the player must be to the vehicle */
#define SEAT_UPRIGHT 0.5f	/* how upright it must stand (vehicle_uprightness): one left on its back has -0.9 */
static long first_vehicles[SEAT_FIRST_PLACES];
static real first_places[SEAT_FIRST_PLACES][3];
static long first_count;
/* this copy's tries in one game, by what became of them (count_seat_try), and
   the last try counted as each */
static long seat_tries;		/* met every condition */
static long seat_try_last;
static long seat_waits;		/* the player lives and has no seat, and no such vehicle is near */
static long seat_wait_last;
static long seat_dead;		/* the player is dead: the X button stays up */
static long seat_dead_last;
static long seat_try_vehicle;	/* the vehicle of the try's first press, until the player sits */
static long seat_lost;		/* met every condition at first, and lost the vehicle, or the player died, before it sat */
static long seat_lost_to;	/* who rides the last vehicle lost so, or NONE */

/* how upright an object stands: the upward part of its up, 1 when it is level
   and -1 on its back */
static real vehicle_uprightness(const byte *object)
{
	return ((const s_object_common_datum *)object)->up.k;
}

/* notes where this copy first saw each vehicle */
static void note_vehicle_places(void)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles);
	for (long v = 0; v < count; v++)
	{
		bool known = false;
		for (long k = 0; k < first_count && !known; k++)
			known = first_vehicles[k] == vehicles[v];
		if (known || first_count >= SEAT_FIRST_PLACES)
			continue;
		point3f centre;
		object_get_world_position(vehicles[v], &centre);
		first_vehicles[first_count] = vehicles[v];
		first_places[first_count][0] = centre.x;
		first_places[first_count][1] = centre.y;
		first_places[first_count][2] = centre.z;
		first_count++;
	}
}

/* how high the lowest vehicle first stood */
static __forceinline real lowest_first_place(void)
{
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
	return lowest;
}

/* the vehicles a seat try may use, and how many. No player rides them, they
   stand upright and within SEAT_HOME of their first place, and that place was no
   more than SEAT_RAISED above the lowest vehicle's: a raised one is seldom
   entered from the ground */
static long seat_vehicles(long *out)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles), found = 0;
	if (count > vehicles_seen)
		vehicles_seen = count;
	real lowest = lowest_first_place();
	for (long v = 0; v < count; v++)
	{
		long k = 0;
		while (k < first_count && first_vehicles[k] != vehicles[v])
			k++;
		if (k == first_count || first_places[k][2] > lowest + SEAT_RAISED)
			continue;
		bool ridden = false;
		for (long i = 0; i < SAMPLED_PLAYERS && !ridden; i++)
		{
			long parent = NONE;
			ridden = player_unit(i, &parent) != NONE && parent == vehicles[v];
		}
		point3f centre;
		object_get_world_position(vehicles[v], &centre);
		real dx = centre.x - first_places[k][0], dy = centre.y - first_places[k][1], dz = centre.z - first_places[k][2];
		byte *object = object_data(vehicles[v]);
		if (ridden || dx * dx + dy * dy + dz * dz > SEAT_HOME * SEAT_HOME || !object ||
			vehicle_uprightness(object) < SEAT_UPRIGHT)
			continue;
		out[found++] = vehicles[v];
	}
	return found;
}

/* whether a vehicle is still one a seat try may use (seat_vehicles) */
static bool seat_vehicle_free(long vehicle)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles);
	for (long k = 0; k < count; k++)
		if (vehicles[k] == vehicle)
			return true;
	return false;
}

/* the player riding a vehicle, or NONE */
static long vehicle_rider(long vehicle)
{
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		if (player_unit(i, &parent) != NONE && parent == vehicle)
			return i;
	}
	return NONE;
}

/* the vehicles given to a player in the seat try under way. The host deals them
   out in every frame of a try, and one that is given stays so until the next
   try: two players beside one vehicle would be in each other's way */
static long seat_given_try = NONE;
static long seat_given[MAXIMUM_VEHICLES];
static long seat_given_count;

/* What became of each vehicle, by the number of its first place. The tries come
   in windows, one in each VARIED_CYCLE. When a window ends, this copy's tries at
   a vehicle that nobody got into are set apart as no misses, if another vehicle
   was ridden meanwhile: of three parked side by side nobody gets into the
   middle one until a neighbour has been driven off. When none was ridden, they
   count */
static long vehicle_puts[SEAT_FIRST_PLACES];	/* how often the host put a player beside it */
static long vehicle_ridden[SEAT_FIRST_PLACES];	/* the frames of the game's tries in which a player rode it */
static long window_ridden[SEAT_FIRST_PLACES];	/* and of this window's */
static long window_tries_at[SEAT_FIRST_PLACES];	/* this copy's tries at it in this window that met every condition */
static long counted_at[SEAT_FIRST_PLACES];	/* and those of the game that count */
static long seat_window = NONE;		/* the window under way, counted from FIRST_CYCLE_TICK, or NONE */
static long unentered_tries;		/* the tries set apart in this game, */
static long unentered_windows;		/* the windows that had some, */
static long unentered_vehicle = NONE;	/* and the first vehicle of such a try */
static long unentered_counted;		/* the tries at a vehicle nobody got into that count */

/* the number of a vehicle's first place, or NONE */
static long first_place_of(long vehicle)
{
	for (long k = 0; k < first_count; k++)
		if (first_vehicles[k] == vehicle)
			return k;
	return NONE;
}

/* the host's line for each vehicle at the end of a game's seat tries */
static void seat_vehicles_report(void)
{
	real lowest = lowest_first_place();
	for (long k = 0; k < first_count; k++)
	{
		byte *object = object_data(first_vehicles[k]);
		long gunner_seats = 0, seats = object ? vehicle_seats(object, &gunner_seats) : 0;
		printf("%sseat vehicle 0x%lx (%ld seats, %ld of them a gunner's): first at (%.3f %.3f %.3f)%s, its up %.2f; put beside it %ld times in the seat tries, ridden in %ld frames of them\n",
			who, (unsigned long)first_vehicles[k], seats, gunner_seats, first_places[k][0], first_places[k][1],
			first_places[k][2], first_places[k][2] > lowest + SEAT_RAISED ? ", raised" : "",
			object ? vehicle_uprightness(object) : 0.0f, vehicle_puts[k], vehicle_ridden[k]);
	}
}

/* the host, in each frame of a seat try: puts each living player that has no seat
   and was not dealt with in this try beside a vehicle of its own. The order of
   the players turns with the tries, so that it is another one each time who is
   left over */
static void place_by_free_vehicles(long this_try)
{
	/* the vehicles to be had: free, and not given in this try */
	long free_vehicles[MAXIMUM_VEHICLES], vehicles[MAXIMUM_VEHICLES];
	long free_count = seat_vehicles(free_vehicles), count = 0;
	measure_eye_height();
	if (seat_given_try != this_try)
	{
		seat_given_try = this_try;
		seat_given_count = 0;
	}
	for (long v = 0; v < free_count; v++)
	{
		bool given_before = false;
		for (long g = 0; g < seat_given_count && !given_before; g++)
			given_before = seat_given[g] == free_vehicles[v];
		if (!given_before)
			vehicles[count++] = free_vehicles[v];
	}

	/* the players who wait for one */
	long seatless[SAMPLED_PLAYERS], units[SAMPLED_PLAYERS], waiting = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		long unit_index = player_unit(i, &parent);
		if (unit_index == NONE || parent != NONE || placed_try[i] == this_try)
			continue;
		seatless[waiting] = i;
		units[waiting++] = unit_index;
	}

	/* one to a vehicle, as far as either goes */
	bool moving[SAMPLED_PLAYERS] = {false, false, false, false};
	real given[SAMPLED_PLAYERS][3];
	long given_count = 0;
	for (long j = 0; j < waiting && j < count; j++)
		moving[seatless[(j + this_try) % waiting]] = true;
	for (long j = 0; j < waiting && j < count; j++)
	{
		long w = (j + this_try) % waiting;
		long i = seatless[w];
		if (put_beside_vehicle(i, units[w], vehicles[j], placed_count[i], this_try, j, count, moving, given, &given_count, true))
		{
			long k = first_place_of(vehicles[j]);
			if (k != NONE)
				vehicle_puts[k]++;
			if (seat_given_count < MAXIMUM_VEHICLES)
				seat_given[seat_given_count++] = vehicles[j];
		}
	}
}

/* every copy, in each frame of a seat try: counts the vehicles that are ridden */
static void count_vehicle_riders(void)
{
	for (long k = 0; k < first_count; k++)
		if (vehicle_rider(first_vehicles[k]) != NONE)
		{
			vehicle_ridden[k]++;
			window_ridden[k]++;
		}
}

/* Counts this copy's seat tries as the window ends. Sets aside tries at a
   vehicle nobody rode if a player rode another vehicle in the same window.
   When nobody rode any vehicle, all the tries count */
static void close_seat_window(void)
{
	long ridden = 0, apart = 0;
	for (long k = 0; k < first_count; k++)
		if (window_ridden[k] > 0)
			ridden++;
	for (long k = 0; k < first_count; k++)
	{
		if (window_ridden[k] > 0 || !ridden)
			counted_at[k] += window_tries_at[k];
		if (window_ridden[k] > 0 || window_tries_at[k] == 0)
			continue;
		if (!ridden)
		{
			unentered_counted += window_tries_at[k];
			continue;
		}
		apart += window_tries_at[k];
		if (unentered_vehicle == NONE)
			unentered_vehicle = k;
	}
	if (apart)
	{
		unentered_tries += apart;
		unentered_windows++;
	}
	memset(window_ridden, 0, sizeof(window_ridden));
	memset(window_tries_at, 0, sizeof(window_tries_at));
}

/* in a seat try: turns this copy's own player towards the nearest vehicle that
   a try may use, within SEAT_NEAR of it; that vehicle, or NONE */
static long face_seat_vehicle(long own, long local_index)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles), chosen = NONE;
	real position[3];
	if (own == NONE || local_index == NONE || !player_unit_position(own, position))
		return NONE;
	real best = SEAT_NEAR;
	vector3f forward;
	for (long k = 0; k < count; k++)
	{
		point3f centre;
		object_get_world_position(vehicles[k], &centre);
		real dx = centre.x - position[0], dy = centre.y - position[1];
		real d = (real)sqrt((double)(dx * dx + dy * dy));
		if (d < best && d > 0.01f)
		{
			best = d;
			forward.i = dx / d;
			forward.j = dy / d;
			forward.k = 0.0f;
			chosen = vehicles[k];
		}
	}
	if (chosen != NONE)
		player_control_point_view(local_index, &forward);
	return chosen;
}

/* in the vehicle fire: turns this copy's own player towards the nearest vehicle
   within SEAT_NEAR; armed: of those the fire uses (find_vehicles) */
static void face_nearest_vehicle(long own, long local_index, bool armed)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	real position[3];
	if (count > vehicles_seen)
		vehicles_seen = count;
	if (own == NONE || local_index == NONE || !player_unit_position(own, position))
		return;
	real best = SEAT_NEAR;
	vector3f forward;
	bool found = false;
	for (long k = 0; k < count; k++)
	{
		point3f centre;
		object_get_world_position(vehicles[k], &centre);
		real dx = centre.x - position[0], dy = centre.y - position[1];
		real d = (real)sqrt((double)(dx * dx + dy * dy));
		if (d < best && d > 0.01f)
		{
			best = d;
			forward.i = dx / d;
			forward.j = dy / d;
			forward.k = 0.0f;
			found = true;
		}
	}
	if (found)
		player_control_point_view(local_index, &forward);
}

/* Returns the index of this copy's first local player, or NONE if it has none.
   If given, local_index gets the player's local slot, or NONE.
   The game stores a check number in the high half of the index. This function
   discards that half and returns the low half. */
static long own_player(long *local_index = NULL)
{
	if (local_index)
		*local_index = NONE;
	if (!g_local_player_assignments)
		return NONE;
	for (long i = 0; i < 4; i++)
		if (g_local_player_assignments->entries[i] != NONE)
		{
			if (local_index)
				*local_index = i;
			return g_local_player_assignments->entries[i] & 0xffff;
		}
	return NONE;
}

#endif
