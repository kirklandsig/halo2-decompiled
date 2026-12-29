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
   - The host tries to put each living player without a seat beside a separate
     vehicle that a try may use (seat_vehicles). It skips places where
     seat_test_at_place predicts that entry will fail. It accepts places that
     the test cannot judge. Players left over wait for another chance.
   - A copy holds X only while its player lives, has no seat and stands within
     SEAT_NEAR of such a vehicle. A dead player who may boot a betrayer
     can hold X to ask the game to do so (docs/system_link_game.md, "What can stop a game or
     a player").
   - Once the copy counts a try, it reports the try as lost and drops it
     from the count if the player dies or the vehicle becomes unavailable
     before the player sits and while the time for pressing X lasts.
   - At the start of the next seat window or in the final seat checks,
     close_seat_window sets aside tries at vehicles nobody rode if someone
     rode another vehicle in that window.
     A player counts as a miss only if at least one try still counts and
     the player never gets a seat during the game. */
enum
{
	SEAT_FIRST_PLACES = 64,
	TRY_NUMBERS_PER_WINDOW = 16	/* ten tries per seat window or fire cycle, with six numbers unused */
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
/* The first vehicle asked for in the last counted try. A seat or a loss
   clears it during that try. The next counted try replaces it. */
static long seat_try_vehicle;
static long seat_lost;		/* met every condition at first, and lost the vehicle, or the player died, before it sat */
static long seat_lost_to;	/* who rides the last vehicle lost so, or NONE */

/* how upright an object stands: the upward part of its up, 1 when it is level
   and -1 on its back */
static real vehicle_uprightness(const byte *object)
{
	return ((const s_object_common_datum *)object)->up.k;
}

/* the number of a vehicle's first place, or NONE */
static long first_place_of(long vehicle)
{
	for (long k = 0; k < first_count; k++)
		if (first_vehicles[k] == vehicle)
			return k;
	return NONE;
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

/* notes where this copy first saw each vehicle */
static void note_vehicle_places(void)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles);
	for (long v = 0; v < count; v++)
	{
		if (first_place_of(vehicles[v]) != NONE || first_count >= SEAT_FIRST_PLACES)
			continue;
		copy_world_position(vehicles[v], first_places[first_count]);
		first_vehicles[first_count] = vehicles[v];
		first_count++;
	}
}

/* how high the lowest vehicle first stood */
static real lowest_first_place(void)
{
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
	return lowest;
}

/* Lists the vehicles a seat try may use in out, which needs room for
   MAXIMUM_VEHICLES, and returns how many. Also raises vehicles_seen to the most
   vehicles found at once, usable or not. No player rides the listed ones, they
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
		long k = first_place_of(vehicles[v]);
		if (k == NONE || first_places[k][2] > lowest + SEAT_RAISED)
			continue;
		bool ridden = vehicle_rider(vehicles[v]) != NONE;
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
static long unentered_place = NONE;	/* and the first vehicle of such a try, by the number of its first place */
static long unentered_counted;		/* the tries at a vehicle nobody got into that count */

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

/* the host, in each frame of a seat try: tries to put each living player that
   has no seat and was not dealt with in this try beside a vehicle of its own.
   The starting position in the list of waiting players turns with the tries.
   A failed search for a place also leaves the player out for the rest of the try */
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
	bool moving[SAMPLED_PLAYERS] = {};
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
	bool any_ridden = false;
	for (long k = 0; k < first_count && !any_ridden; k++)
		any_ridden = window_ridden[k] > 0;

	long apart = 0;
	for (long k = 0; k < first_count; k++)
	{
		long tries = window_tries_at[k];
		if (window_ridden[k] > 0)
			counted_at[k] += tries;
		else if (!any_ridden)
		{
			counted_at[k] += tries;
			unentered_counted += tries;
		}
		else if (tries)
		{
			apart += tries;
			if (unentered_place == NONE)
				unentered_place = k;
		}
	}
	if (apart)
	{
		unentered_tries += apart;
		unentered_windows++;
	}
	memset(window_ridden, 0, sizeof(window_ridden));
	memset(window_tries_at, 0, sizeof(window_tries_at));
}

struct s_vehicle_facing
{
	long vehicle;
	real distance;
	vector3f forward;
};

/* Finds the listed vehicle nearest to position. Returns it with its distance
   and the direction to it, both on the horizontal plane. The vehicle is NONE if
   none is strictly within SEAT_NEAR. On a tie the first in the list is kept.
   One at 0.01 or less is skipped as too close to face. */
static s_vehicle_facing nearest_vehicle_from(const real *position, const long *vehicles, long count)
{
	s_vehicle_facing best = {NONE, SEAT_NEAR, {}};
	for (long k = 0; k < count; k++)
	{
		point3f centre;
		object_get_world_position(vehicles[k], &centre);
		real d = horizontal_step(centre.n, position);
		if (d < best.distance && d > 0.01f)
		{
			best.distance = d;
			best.forward.i = (centre.x - position[0]) / d;
			best.forward.j = (centre.y - position[1]) / d;
			best.vehicle = vehicles[k];
		}
	}
	return best;
}

/* Turns the local player toward the nearest candidate and returns its index,
   or NONE if the player cannot face one. */
static long face_nearest_vehicle(long own, long local_index, const long *vehicles, long count)
{
	real position[3];
	if (own == NONE || local_index == NONE || !player_unit_position(own, position))
		return NONE;
	s_vehicle_facing best = nearest_vehicle_from(position, vehicles, count);
	if (best.vehicle != NONE)
		player_control_point_view(local_index, &best.forward);
	return best.vehicle;
}

/* Turns the local player toward the nearest vehicle eligible for a seat try.
   Returns that vehicle's index, or NONE if the player cannot face one. */
static long face_seat_vehicle(long own, long local_index)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles);
	return face_nearest_vehicle(own, local_index, vehicles, count);
}

/* Returns the index of this copy's first local player, or NONE if it has none.
   If given, local_index gets the player's local slot, or NONE.
   The game stores a check number in the high half of the index. This function
   discards that half and returns the low half. */
static long own_player(long *local_index = NULL)
{
	long slot = g_local_player_assignments ? local_player_next_inline(NONE) : NONE;
	if (local_index)
		*local_index = slot;
	return slot == NONE ? NONE : g_local_player_assignments->players_by_user[slot] & k_record_pool_index_mask;
}

#endif
