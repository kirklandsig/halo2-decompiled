/* port: the system link game test: players who get into vehicles.
   system_link_game_test.cpp includes this file and nothing else does. */

/* ---- the varied cycle's seat tries: a check of the game's
   seats, not of the schedule. Two things can spoil it. A player killed by a
   teammate who presses X while dead asks the game to boot the killer's
   machine (retail's own betrayal boot, game_engine_boot_player), and
   when the killer is the host's player the host boots itself. And a
   player can be put where no seat is to be had: some of a map's vehicles
   stand raised and are seldom entered from the places used, and in the
   second window the low ones may be ridden or driven off. So:
   - every copy presses X only while its own player is alive (pad_frame,
     in every action cycle);
   - the host puts each seatless living player beside a vehicle of its
     own (one player to a vehicle) that nobody rides, that stands within
     SEAT_HOME of its first place, and that is low (its first place no
     more than SEAT_RAISED above the lowest vehicle's); a player left
     over waits for the next try. The place is one the
     game's own seat-entry test accepts for that vehicle
     (seat_test_at_place);
   - a copy holds X in a try only while its player is alive, seatless and
     within SEAT_NEAR of such a vehicle, and the seat check counts a miss
     only when the player had such a try and never sat;
   - a try whose vehicle goes to another player (a placed player beside
     the same vehicle got in first), leaves its place, or whose player
     dies before it sits is a lost try, printed apart and not a miss. */
enum
{
	SEAT_FIRST_PLACES = 64
};
#define SEAT_HOME 3.0f		/* how far a vehicle may be from its first place */
#define SEAT_RAISED 2.0f	/* how much higher than the lowest vehicle's first place a raised one starts */
#define SEAT_NEAR 3.0f		/* how close the player must be to the vehicle */
#define SEAT_UPRIGHT 0.5f	/* the least upward part of a vehicle's up (at 0x7c) for a seat try: one left on its back has -0.9 */
static long first_vehicles[SEAT_FIRST_PLACES];
static real first_places[SEAT_FIRST_PLACES][3];
static long first_count;
static long seat_tries;		/* this copy's tries that met every condition */
static long seat_try_last;
static long seat_waits;		/* tries with the player alive and seatless, no such vehicle beside it */
static long seat_wait_last;
static long seat_dead;		/* tries with the player dead (no unit): the X button stays up */
static long seat_dead_last;
static long seat_try_vehicle;	/* the vehicle of the try's first press, until the player sits */
static long seat_lost;		/* tries that met every condition at their first press, then lost the vehicle before the player sat */
static long seat_lost_to;	/* the player riding the last lost vehicle, or NONE */

/* each vehicle's first place on this copy (the vehicles that ride in
   nothing, as the copy first sees them) */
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

/* the vehicles a seat try may use, in the order the copy finds them:
   ridden by no player, within SEAT_HOME of their first place, low, and
   upright (not on its side or back) */
static long seat_vehicles(long *out)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles), found = 0;
	if (count > vehicles_seen)
		vehicles_seen = count;
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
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
			((const real *)(object + 0x7c))[2] < SEAT_UPRIGHT)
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

/* the vehicles given to a player in the seat try under way: one player
   to a vehicle for the whole try. The host calls place_by_free_vehicles
   in every frame of a try, and without this a player left over in its
   first frame would be put beside a vehicle already given in the next one:
   four players beside one vehicle in four frames */
static long seat_given_try = NONE;
static long seat_given[MAXIMUM_VEHICLES];
static long seat_given_count;

/* each vehicle (by its first place) in the seat tries: the host's puts
   beside it, and on every copy the frames of the tries in which a player
   rode it (on map E one of three vehicles parked about 2 apart
   got puts in try after try and no rider), in the game and in the seat
   window under way (one a VARIED_CYCLE), and this copy's tries in that
   window that met every condition at it. When a window ends,
   this copy's tries in it at a vehicle that no player got into in that
   window are set apart, as the lost tries are, if some other vehicle was
   ridden in the window (on map E nobody got into the middle one of the
   three in any game's first window, while its neighbours stood beside
   it; in the second window, after one of them had been driven off,
   players did); when no vehicle was ridden in the window they count */
static long vehicle_puts[SEAT_FIRST_PLACES];
static long vehicle_ridden[SEAT_FIRST_PLACES];
static long window_ridden[SEAT_FIRST_PLACES];
static long window_tries_at[SEAT_FIRST_PLACES];
static long seat_window = NONE;		/* the window under way (its cycle from the game's start), or NONE */
static long unentered_tries;		/* tries set apart, in the game */
static long unentered_windows;		/* windows with such tries */
static long unentered_vehicle = NONE;	/* the first such vehicle's first place */
static long unentered_counted;		/* tries at a vehicle nobody got into, in windows with no vehicle ridden: counted */
static long counted_at[SEAT_FIRST_PLACES];	/* this copy's tries that count, at each vehicle, in the game */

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
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
	for (long k = 0; k < first_count; k++)
	{
		byte *object = object_data(first_vehicles[k]);
		long gunner_seats = 0, seats = object ? vehicle_seats(object, &gunner_seats) : 0;
		printf("%sseat vehicle 0x%lx (%ld seats, %ld of them a gunner's): first at (%.3f %.3f %.3f)%s, its up %.2f; put beside it %ld times in the seat tries, ridden in %ld frames of them\n",
			who, (unsigned long)first_vehicles[k], seats, gunner_seats, first_places[k][0], first_places[k][1],
			first_places[k][2], first_places[k][2] > lowest + SEAT_RAISED ? ", raised" : "",
			object ? ((const real *)(object + 0x7c))[2] : 0.0f, vehicle_puts[k], vehicle_ridden[k]);
	}
}

/* the host, in each frame of a seat try: each seatless living player not
   yet dealt with in the try (in an order that turns with the tries, so a
   player left over is another one each time) beside a vehicle of its own
   from seat_vehicles, one not given in this try; one whose vehicle has no
   place that keeps the rules is not put */
static void place_by_free_vehicles(long this_try)
{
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

/* every copy, in each frame of a seat try: the vehicles a player rides */
static void count_vehicle_riders(void)
{
	for (long k = 0; k < first_count; k++)
		if (vehicle_rider(first_vehicles[k]) != NONE)
		{
			vehicle_ridden[k]++;
			window_ridden[k]++;
		}
}

/* every copy, as a seat window ends (the next one begins, or the game's
   end): this copy's tries in it at a vehicle no player got into in it */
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

/* this copy's own player, alive and seatless in a seat try: turned
   towards the nearest vehicle of seat_vehicles within SEAT_NEAR; that
   vehicle, or NONE */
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

/* this copy's own player, as it asks for a seat: turned towards the
   nearest vehicle within 3 of its unit (the facing its machine keeps, as
   the game's teleporters set it for a local player) */
static void face_nearest_vehicle(long own, long local_index, bool armed = false)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	real position[3];
	if (count > vehicles_seen)
		vehicles_seen = count;
	if (own == NONE || local_index == NONE || !player_unit_position(own, position))
		return;
	real best = 3.0f;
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

/* this copy's own player: the first local player slot that holds one
   (g_local_player_assignments's entries, local_players.h: a player's index with its salt in
   the high half), as an index into the players; NONE while there is none.
   local_index, if given, gets the slot */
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
