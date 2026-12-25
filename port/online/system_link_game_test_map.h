/* port: the system link game test in the map (system_link_game_test.cpp):
   the walk that keeps off drops, the gamepad's hand, the frames, and what
   each copy checks after them */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MAP_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MAP_H

/* ---- the betrayal boot's requests: when a dead player's action has X (action flag 2) inside the
   boot window (game_engine_has_betrayal_prompt 0x162c50), players_update_spawns_and_actions 0x14d3a0 sets
   flag 0x200 in that player's flags word (+2) and asks to boot the
   betrayer (game_engine_boot_player 0x162d00, or player_betrayal_record_boot's
   request to the host). The gamepads press X only while their own player
   is alive, so no copy should see the flag go on: each frame in the map
   looks at the first four players' flags on every copy (the host also
   sees each client's player there) and counts the times it does. The
   same function sets flag 0x400 when the dead player's X is up inside
   the window (and only an X press there clears it), so that flag's first
   rise in a game shows the window opened for that player: counted too,
   to show whether a run tested the gate at all */
static long boot_requests;
static long boot_windows;
static bool boot_flag_on[SAMPLED_PLAYERS];
static bool boot_window_on[SAMPLED_PLAYERS];
static void look_for_boot_requests(void)
{
	if (!g_player_records)
		return;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		byte *player = datum_get_absolute_inlined(g_player_records, i);
		word flags = player ? *(word *)(player + 2) : 0;
		bool on = (flags & 0x200) != 0, window = (flags & 0x400) != 0;
		if (on && !boot_flag_on[i])
		{
			boot_requests++;
			printf("%sa betrayal boot's request: player %ld's flag 0x200 went on (players_update_spawns_and_actions 0x14d3a0), game time %ld\n",
				who, i, g_game_time_globals ? g_game_time_globals->game_time : -1L);
		}
		if (window && !boot_window_on[i])
		{
			boot_windows++;
			printf("%sa betrayal boot's window opened for player %ld, the X button up (flag 0x400), game time %ld\n",
				who, i, g_game_time_globals ? g_game_time_globals->game_time : -1L);
		}
		boot_flag_on[i] = on;
		boot_window_on[i] = window;
	}
}

/* The walk when the talk in the map is wanted. The talker must still have
   its unit when the talk begins, and a walk straight on can take a player
   off a ledge to its death. So in such a run the player faces the world's x axis
   from the walk's first push on (the game's call for a local player's
   facing, as the seat tries use it, made every frame, so a new unit
   faces it too), which makes the stick's directions known on the map:
   its forward the world's x, its right the world's -y. The stick is let
   go in every frame whose step would end more than WALK_DROP below the
   ground under the player, or over no ground; the player stands there
   until the stick's next direction leads somewhere safe.
   The voice turns (--voice, with no gamepad actions) need it
   on every copy: each player talks in its turn and is placed round the
   other talkers, and a player that died in the walk has no unit for a
   turn or more (a turn with a unit missing is counted neither inside the
   talker's reach nor outside it), so there every copy's walk, the
   host's and the clients', keeps off drops this way.
   Two more rules are for a host that begins in a nook, whose stick would
   be let go in most of its walk's frames: the ray from 1 above the player that
   looks for the ground ahead finds nothing when it starts inside a wall
   or a step up, which stops the player and does it no harm, so then a
   ray from WALK_HIGH above decides, and ground that it finds at 1 or
   more above the player's is a wall or a step, not a drop; and when the
   player has gone less than WALK_LEAST in all by WALK_GIVE_UP ms into
   the walk, the safe walk lets go of it for the rest of the walk, which
   goes on as before (a line says so), since the walk is checked too. */
#define WALK_AHEAD 1.2f
#define WALK_DROP 1.0f
#define WALK_HIGH 3.0f
#define WALK_LEAST 2.0f
#define WALK_GIVE_UP 7000u
static bool safe_walk_off;	/* it let go for the rest of the walk */
static bool safe_walk_begun;
static real safe_walk_last[3];	/* the player's place at the last frame */
static real safe_walk_path;	/* how far the player went in the walk */

static void safe_walk(long own, long local_index, unsigned int milliseconds, s_pad_state *pad)
{
	real at[3], here, there;
	long parent = NONE;
	if (safe_walk_off || own == NONE || local_index == NONE || player_unit(own, &parent) == NONE || parent != NONE ||
		!player_unit_position(own, at))
		return;
	if (safe_walk_begun)
		safe_walk_path += separation(safe_walk_last, at);
	safe_walk_begun = true;
	memcpy(safe_walk_last, at, sizeof(safe_walk_last));
	if (pad->left_x == 0 && pad->left_y == 0)
		return;
	if (milliseconds >= WALK_GIVE_UP && safe_walk_path < WALK_LEAST)
	{
		safe_walk_off = true;
		printf("%sthe walk found no safe way on: player %ld went %.2f in %u ms, to (%.3f %.3f %.3f), the stick let go in %ld frames; it walks on as before\n",
			who, own, safe_walk_path, milliseconds, at[0], at[1], at[2], safe_walk_held);
		return;
	}
	vector3f forward;
	forward.i = 1.0f;
	forward.j = 0.0f;
	forward.k = 0.0f;
	player_control_point_view(local_index, &forward);
	real dx = pad->left_y > 0 ? 1.0f : pad->left_y < 0 ? -1.0f : 0.0f;
	real dy = pad->left_x > 0 ? -1.0f : pad->left_x < 0 ? 1.0f : 0.0f;
	real ax = at[0] + dx * WALK_AHEAD, ay = at[1] + dy * WALK_AHEAD, high = 0.0f;
	if (!ground_at(at[0], at[1], at[2], &here))
		here = at[2];
	bool found = ground_at(ax, ay, at[2], &there);
	if (found && there >= here - WALK_DROP)
		return;
	if (!found && ground_at(ax, ay, at[2] + WALK_HIGH - 1.0f, &high) && high >= at[2] + 1.0f)
		return;	/* a wall or a step up */
	pad->left_x = 0;
	pad->left_y = 0;
	if (!safe_walk_told)
	{
		char why[64];
		if (found)
			sprintf(why, "a drop of %.2f", here - there);
		else
			strcpy(why, "no ground within 4 below");
		printf("%sthe walk lets the stick go at a drop: player %ld at (%.3f %.3f %.3f), the step %s (%.1f %.1f): %s %s\n",
			who, own, at[0], at[1], at[2], dx > 0 ? "forward" : dx < 0 ? "back" : dy < 0 ? "right" : "left", dx, dy, why,
			voice_asked ? "(the voice turns need every player's unit)" : "(the talk in the map needs the talker's unit)");
	}
	safe_walk_told = true;
	safe_walk_held++;
}

/* what a frame of a seat try with X held counts as: a try, once; one that no
   longer meets every condition; a try with no vehicle to ask; or a dead player */
static void count_seat_try(long this_try, long faced, bool alive, bool seated, bool pressing)
{
	bool asks = faced != NONE;
	if (seated && seat_try_last == this_try)
		seat_try_vehicle = NONE;	/* it sat: the try stands */
	if (pressing && asks && seat_try_last != this_try)
	{
		seat_tries++;
		seat_try_last = this_try;
		seat_try_vehicle = faced;
		long k = first_place_of(faced);
		if (k != NONE)
			window_tries_at[k]++;
	}
	else if (pressing && seat_try_last == this_try && seat_try_vehicle != NONE && !seated &&
		(!alive || !seat_vehicle_free(seat_try_vehicle)))
	{
		/* the vehicle of the try's first press went to another
		   player (or left its place, or this copy's player died)
		   before this copy's player sat: the try no longer met
		   every condition */
		seat_tries--;
		seat_lost++;
		seat_lost_to = vehicle_rider(seat_try_vehicle);
		long k = first_place_of(seat_try_vehicle);
		if (k != NONE && window_tries_at[k] > 0)
			window_tries_at[k]--;
		seat_try_vehicle = NONE;
	}
	else if (pressing && alive && !seated && !asks && seat_wait_last != this_try && seat_try_last != this_try)
	{
		seat_waits++;
		seat_wait_last = this_try;
	}
	else if (pressing && !alive && seat_dead_last != this_try)
	{
		seat_dead++;
		seat_dead_last = this_try;
	}
}

/* a frame of the varied cycle's seat tries, c milliseconds into the cycle:
   whether this copy's player faces a vehicle and may ask for a seat */
static bool seat_try_frame(unsigned int c, bool hosting, long own, long local_index, bool alive, bool seated)
{
	/* which try this is, counted from the game's start: one a
	   VARIED_TRY */
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	long window = (ticks - 300) / (VARIED_CYCLE * 30 / 1000);
	long this_try = window * 16 + (long)((c - VARIED_SEAT_FROM) / VARIED_TRY) + 1;
	if (window != seat_window)
	{
		if (seat_window != NONE)
			close_seat_window();
		seat_window = window;
	}
	unsigned int t = (c - VARIED_SEAT_FROM) % VARIED_TRY;
	bool pressing = t >= VARIED_TRY_PRESS && t < VARIED_TRY_LET_GO;
	if (hosting && !places_surveyed)
		survey_places(false, port_link_test_setting_number("PORT_TEST_MEMBERS", 2) - 1);
	if (hosting)
		place_by_free_vehicles(this_try);
	count_vehicle_riders();
	long faced = NONE;
	if (alive && !seated)
		faced = face_seat_vehicle(own, local_index);
	bool asks = faced != NONE;
	seat_check_frame(own, this_try, pressing && asks && !seated, faced, seated);
	count_seat_try(this_try, faced, alive, seated, pressing);
	return asks;
}

/* this copy's gamepad for a frame that many milliseconds into the map: the
   walk, and after ten seconds the actions when they are asked for (the
   client's half a second behind the host's; the varied ones by the game
   time on every copy) */
static void pad_frame(unsigned int milliseconds, bool hosting, long acting)
{
	s_pad_state pad;
	memset(&pad, 0, sizeof(pad));
	long local_index = NONE, parent = NONE;
	long own = own_player(&local_index);
	/* alive: the player has a unit (a dead one has none until it comes
	   back: players_update_spawns_and_actions takes X from such a player as its
	   betrayal boot's request) */
	bool alive = own != NONE && player_unit(own, &parent) != NONE;
	if (acting == 3)
		note_vehicle_places();
	if (acting == 3 && milliseconds >= 10000)
	{
		unsigned int c = varied_phase();
		bool seated = alive && parent != NONE;
		bool asks = c >= VARIED_SEAT_FROM && c < VARIED_SEAT_TO && seat_try_frame(c, hosting, own, local_index, alive, seated);
		pad_varied(c, seated, asks, &pad);
	}
	else if (acting == 4 && milliseconds >= 10000)
		pad_fire(hosting, &pad);
	else if (acting == 2 && milliseconds >= 10000)
	{
		/* one way without end: the host forward, the client to the right */
		if (hosting)
			pad.left_y = 32767;
		else
			pad.left_x = 32767;
	}
	else if (acting && milliseconds >= 10000)
		pad_actions(milliseconds - 10000 + (hosting ? 0 : 15500), &pad);
	else if ((voice_asked && milliseconds >= 10000) || (speak_map.wanted && milliseconds >= SPEAK_MAP_PLACE))
		;	/* the voice turns, and the talk in the map: the players stand where the host puts them */
	else if (hosting)
	{
		host_stick(milliseconds, &pad);
		if (speak_map.wanted || (voice_asked && !acting))
			safe_walk(own, local_index, milliseconds, &pad);
	}
	else
	{
		client_stick(milliseconds, &pad);
		if (voice_asked && !acting)
			safe_walk(own, local_index, milliseconds, &pad);
	}
	/* X only while this copy's own player is alive (a dead player's X asks for the betrayal boot) */
	if (!alive)
		pad.analog[2] = 0;
	if (voice_radio_down)
		pad.analog[5] = 255;	/* white */
	port_gamepad_set_state(0, pad.buttons, pad.analog, pad.left_x, pad.left_y, pad.right_x, pad.right_y);
}

static void pad_release(void)
{
	s_pad_state pad;
	memset(&pad, 0, sizeof(pad));
	port_gamepad_set_state(0, pad.buttons, pad.analog, 0, 0, 0, 0);
}

/* the player a second stick moves: the one that went farthest across among
   those that are not the walker, if it went more than 1; or NONE */
static long second_walker(const s_host_samples *samples, long walker)
{
	long second = NONE;
	real most = 1.0f;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real d = i == walker ? 0.0f : walked(samples, i, false);
		if (d > most)
		{
			most = d;
			second = i;
		}
	}
	return second;
}

/* the host: every other player with a unit must walk, by its own machine's
   stick, which reaches the host only through the game's own networking */
static void check_clients_walk(long acting)
{
	long with_unit = 0, walking = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long other_units = 0;
		real other_fell = fallen(&own_samples, i, &other_units);
		if (i == own_samples.walker || !other_units)
			continue;
		++with_unit;
		real across = walked(&own_samples, i, false);
		real other_ground = walked(&own_samples, i, true);
		printf("%sa client's player %ld went %.3f across on the host (%.3f of it on the ground), %ld unit(s), %ld step(s) of more than 0.5, fell %.3f\n",
			who, i, across, other_ground, units_had[i], other_units - 1, other_fell);
		if (across > 1.0f && other_ground > 1.0f && (units_had[i] == 1 || acting || voice_asked || speak_map.wanted))
		{
			++walking;
			if (own_samples.second == NONE)
			{
				own_samples.second = i;
				own_samples.second_on_ground = (long)(other_ground * 100.0f);
			}
		}
		else if (across <= 1.0f)
			printf("%sstop: a client's stick does not move its player on the host (player %ld did not go more than 1 across here)\n", who, i);
		else
			printf("%sstop: a client's player moves on the host but does not walk on the ground there, or its unit is replaced (player %ld)\n", who, i);
	}
	if (!with_unit)
		printf("%sstop: no other player has a unit on the host\n", who);
	check(with_unit > 0 && walking == with_unit,
		"the host sees every client's player walk with that client's stick (each other player goes more than 1 across on the ground, on its one unit)");
}

/* a client: its own player, walked with its own stick, must move here, and the
   host must have seen the same player walk */
static void check_own_walk(long walker, long own, long acting, long seconds)
{
	long mine = NONE;
	/* the client's own player, if it is not the host's and went more
	   than 1 across (without an own player, the second that moved) */
	if (own != NONE && own < SAMPLED_PLAYERS)
		mine = own != walker && walked(&own_samples, own, false) > 1.0f ? own : NONE;
	else
		mine = second_walker(&own_samples, walker);
	if (mine == NONE)
		printf("%sstop: the client's stick does not move its own player here (player %ld did not go more than 1 across, or it is the host's)\n", who, own);
	check(mine != NONE, "the client's player moves with the client's stick (its own player goes more than 1 across here)");
	if (mine != NONE)
	{
		long my_units = 0;
		real my_ground = walked(&own_samples, mine, true);
		real my_fell = fallen(&own_samples, mine, &my_units);
		real host_has = walked(&host_samples, mine, true);
		printf("%sthe client's player %ld went %.3f across here (%.3f of it on the ground), %ld units, fell %.3f; the host has it %.3f on the ground\n",
			who, mine, walked(&own_samples, mine, false), my_ground, my_units, my_fell, host_has);
		check(my_ground > 1.0f && (my_units == 1 || acting || voice_asked || speak_map.wanted),
			"the client's player walks on the client's ground (more than 1 across on steps that do not fall, on its one unit)");
		if (host_has <= 1.0f)
			printf("%sstop: the host did not see the client's player walk (%.3f on the ground there)\n", who, host_has);
		check(host_has > 1.0f && host_has * 4.0f >= my_ground * 3.0f,
			"the host has the walk the client made (the same player, on the ground there, at least three quarters of the client's)");
		if (acting == 3 && seconds > 33)
		{
			real rode_here = 0.0f, rode_there = 0.0f;
			long here = seated_samples(&own_samples, mine, &rode_here);
			long there = seated_samples(&host_samples, mine, &rode_there);
			printf("%sthe client's player %ld sat in a vehicle for %ld samples here (%.3f across) and %ld on the host (%.3f across)\n",
				who, mine, here, rode_here, there, rode_there);
			check((here > 0) == (there > 0), "the host has the client's player in a seat when the client has it there (and not when it has not)");
		}
	}
}

/* what the copy counts and keeps of one game in the map, from the start */
static void map_anew(long seconds, long acting)
{
	memset(placed_try, 0, sizeof(placed_try));
	memset(placed_count, 0, sizeof(placed_count));
	vehicles_seen = 0;
	first_count = 0;
	boot_requests = boot_windows = 0;
	memset(boot_flag_on, 0, sizeof(boot_flag_on));
	memset(boot_window_on, 0, sizeof(boot_window_on));
	seat_tries = seat_waits = seat_dead = seat_lost = 0;
	memset(beside_refused, 0, sizeof(beside_refused));
	memset(front_ways_refused, 0, sizeof(front_ways_refused));
	beside_unplaced = front_unplaced = 0;
	refused_volume = NONE;
	places_surveyed = false;
	survey_beside = survey_front = 0;
	kill_edge_done = false;
	kill_edge_vehicle = NONE;
	seat_given_try = NONE;
	seat_given_count = 0;
	memset(vehicle_puts, 0, sizeof(vehicle_puts));
	memset(vehicle_ridden, 0, sizeof(vehicle_ridden));
	memset(window_ridden, 0, sizeof(window_ridden));
	memset(window_tries_at, 0, sizeof(window_tries_at));
	seat_window = unentered_vehicle = NONE;
	unentered_tries = unentered_windows = unentered_counted = 0;
	memset(counted_at, 0, sizeof(counted_at));
	check_try = NONE;
	seat_check_end();
	checks_printed_sat = game_refused_tries = game_offered_tries = 0;
	safe_walk_held = 0;
	safe_walk_told = false;
	safe_walk_off = false;
	safe_walk_begun = false;
	safe_walk_path = 0.0f;
	seat_try_last = seat_wait_last = seat_dead_last = NONE;
	seat_try_vehicle = seat_lost_to = NONE;
	memset(voice_turns, 0, sizeof(voice_turns));
	voice_turn_count = 0;
	speak_map_begin(seconds, acting);
	memset(&own_fire, 0, sizeof(own_fire));
	fire_listed = false;
	silent_count = 0;
	for (long k = 0; k < FIRE_CYCLES; k++)
		own_fire.cycles[k].shooter = NONE;
	own_samples.count = 0;
	own_samples.walker = NONE;
	own_samples.walker_on_ground = 0;
	own_samples.second = NONE;
	own_samples.second_on_ground = 0;
}

/* on a map that has a vehicle this copy's own player must have sat in one */
static void check_own_seat(long own, long own_seat)
{
	long counted_tries = seat_tries - unentered_tries;
	if (!vehicles_seen)
		return;
	if (!own_seat && counted_tries)
	{
		printf("%sstop: this copy's player %ld got no seat in a vehicle in %ld tries that met every condition\n", who, own, counted_tries);
		for (long k = 0; k < first_count; k++)
			if (counted_at[k])
			{
				byte *object = object_data(first_vehicles[k]);
				printf("%s  %ld of them at vehicle 0x%lx (first at (%.3f %.3f %.3f), ridden in %ld frames of the tries, its up now %.2f)\n",
					who, counted_at[k], (unsigned long)first_vehicles[k], first_places[k][0], first_places[k][1],
					first_places[k][2], vehicle_ridden[k], object ? ((const real *)(object + 0x7c))[2] : 0.0f);
			}
	}
	else if (!own_seat)
		printf("%sthis copy's player %ld had no try that met every condition at a vehicle some player got into in that window: no miss is counted\n", who, own);
	check(own_seat > 0 || counted_tries == 0,
		"this copy's own player takes a seat in a vehicle with its gamepad, if it had a try that met every condition (alive and seatless beside a free low vehicle near its first place, the X button held; tries at a vehicle no player got into in that window, while another was ridden in it, set apart)");
}

/* what became of the seats, after the first seat window at the least (33 s
   into the map) */
static void check_seats(long own, bool hosting)
{
	long own_seat = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real rode = 0.0f;
		long sat = seated_samples(&own_samples, i, &rode);
		if (sat)
			printf("%splayer %ld sat in a vehicle for %ld samples and went %.3f across in it; it was put beside one %ld times\n",
				who, i, sat, rode, placed_count[i]);
		if (i == own)
			own_seat = sat;
	}
	printf("%sthe vehicles: %ld on this copy when the gamepads asked for a seat\n", who, vehicles_seen);
	printf("%sthe seat tries: %ld with this copy's player alive and seatless beside a vehicle nobody rode, near its first place and low, the X button down; %ld alive and seatless with no such vehicle beside it, and %ld dead, the X button up in both\n",
		who, seat_tries, seat_waits, seat_dead);
	if (seat_lost)
		printf("%sthe seat tries lost: %ld that met every condition at their first press, then the vehicle went to another player (the last to player %ld; -1: nobody, it left its place or this copy's player died) before this copy's player sat; not counted above\n",
			who, seat_lost, seat_lost_to);
	if (hosting)
	{
		place_rules_report();
		seat_vehicles_report();
		seat_entries_report();
	}
	/* the try under way when the seat windows ended, and the game's own
	   verdict on the tries with no seat (seat_check_frame) */
	seat_check_end();
	if (game_refused_tries || game_offered_tries)
		printf("%sthe seat-entry test on this copy's tries with no seat: in %ld the game's own test (vehicle_seat_is_in_reach and vehicle_seat_can_take_unit) let its player into no seat in any frame with X down, in %ld it did in some frame\n",
			who, game_refused_tries, game_offered_tries);
	/* the tries at a vehicle no player got into in its window, while
	   another was ridden in it: set apart (close_seat_window) */
	if (seat_window != NONE)
		close_seat_window();
	seat_window = NONE;
	if (unentered_tries)
	{
		byte *object = object_data(first_vehicles[unentered_vehicle]);
		printf("%sthe seat tries at a vehicle no player got into in that seat window, while another was ridden in it: %ld in %ld windows (the first at vehicle 0x%lx, first at (%.3f %.3f %.3f), its up now %.2f); not counted as misses\n",
			who, unentered_tries, unentered_windows, (unsigned long)first_vehicles[unentered_vehicle],
			first_places[unentered_vehicle][0], first_places[unentered_vehicle][1], first_places[unentered_vehicle][2],
			object ? ((const real *)(object + 0x7c))[2] : 0.0f);
	}
	if (unentered_counted)
		printf("%sthe seat tries at a vehicle no player got into in a seat window in which no vehicle was ridden: %ld, counted\n",
			who, unentered_counted);
	check_own_seat(own, own_seat);
}

/* the host: the player its stick moves is its own, if it went more than 1
   across, on the ground or in the air (without an own player, the one that went
   farthest) */
static void check_host_walk(long own, long acting)
{
	real most = 1.0f;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real d = walked(&own_samples, i, false);
		if (d > most && (own == NONE || own >= SAMPLED_PLAYERS || i == own))
		{
			most = d;
			own_samples.walker = i;
		}
	}
	if (own_samples.walker == NONE)
		printf("%sstop: the host's player does not move with the host's stick (it did not go more than 1 across)\n", who);
	check(own_samples.walker != NONE, "the host's player moves with its gamepad's stick (it goes more than 1 across)");
	if (own_samples.walker != NONE)
	{
		long units = 0;
		real ground = walked(&own_samples, own_samples.walker, true);
		real fell = fallen(&own_samples, own_samples.walker, &units);
		own_samples.walker_on_ground = (long)(ground * 100.0f);
		if (ground <= 2.0f)
			printf("%sstop: the host's player moves with the stick but does not walk on the ground: %.3f of its %.3f "
				"across is on the ground, and its %ld units fell %.3f in all (they fall through the ground)\n",
				who, ground, most, units, fell);
		check(ground > 2.0f, "the host's player walks on the ground with its stick (more than 2 across on steps that do not fall)");
		check_clients_walk(acting);
	}
}

/* the host: the fire from the vehicles. A cycle counts when its shooter sat in
   a vehicle when the fire began and for some of it, and fired when the
   vehicle's weapon had a barrel firing */
static void check_host_fire(const char *directory)
{
	long sat = 0, fired = 0, hurt = 0;
	for (long k = 0; k < own_fire.count; k++)
	{
		const s_fire_cycle *cycle = &own_fire.cycles[k];
		if (cycle->shooter == NONE || cycle->vehicle == NONE || !cycle->sat_frames)
			continue;
		++sat;
		if (cycle->shot_frames)
			++fired;
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
			if (fire_hurt(cycle, i))
			{
				++hurt;
				break;
			}
	}
	printf("%sthe vehicle fire: %ld cycles, %ld with the shooter in a seat, %ld of those fired, %ld hurt another player; "
		"%ld vehicles on this copy\n", who, own_fire.count, sat, fired, hurt, vehicles_seen);
	place_rules_report();
	if (vehicles_seen > 0)
	{
		check(sat > 0 && fired > 0, "a cycle's shooter takes a seat in a vehicle with its gamepad and fires from it (a barrel of its weapon fires)");
		check(hurt > 0, "a player who fires from a vehicle's seat hurts another player (a shield or body goes down, or it is killed)");
	}
	if (kill_edge_vehicle != NONE)
		check(beside_refused[PLACE_KILL_VOLUME] + front_ways_refused[PLACE_KILL_VOLUME] > 0,
			"with a vehicle moved to a kill volume's edge, the host refuses a place in the kill volume (beside the vehicle or in front of it)");
	char fire_file[1024];
	path(fire_file, directory, numbered("host-fire"));
	check(port_link_test_write(fire_file, &own_fire, (int)sizeof(own_fire)) == 0, "the host's fire cycles are written for the client");
}

/* a client: the hurt the host saw from the vehicles' fire, here: the same player
   hurt in the same cycle (the host's damage reaches this copy through the
   game's own networking) */
static void check_client_fire(const char *directory)
{
	char fire_file[1024];
	path(fire_file, directory, numbered("host-fire"));
	int fire_size = port_link_test_read(fire_file, &host_fire, sizeof(host_fire));
	bool fire_have = fire_size == (int)sizeof(host_fire) && host_fire.count >= 0 && host_fire.count <= FIRE_CYCLES;
	check(fire_have, "the host's fire cycles arrive (host-fire)");
	long host_hurt = 0, seen_hurt = 0, own = own_player();
	for (long k = 0; fire_have && k < host_fire.count && k < own_fire.count; k++)
	{
		const s_fire_cycle *here = &own_fire.cycles[k], *there = &host_fire.cycles[k];
		if (there->shooter == own && here->shot && here->hurt && there->hurt)
			printf("%scycle %ld: this copy's player hurt somebody %d ms after its first shot on the host, and here %d ms after it\n",
				who, k, (int)(there->hurt - here->shot), (int)(here->hurt - here->shot));
	}
	for (long k = 0; fire_have && k < host_fire.count && k < own_fire.count; k++)
		for (long i = 0; i < SAMPLED_PLAYERS; i++)
		{
			if (!fire_hurt(&host_fire.cycles[k], i))
				continue;
			++host_hurt;
			bool here = fire_hurt(&own_fire.cycles[k], i);
			if (here)
				++seen_hurt;
			printf("%scycle %ld: the host saw player %ld hurt (shield %.2f to %.2f, body %.2f to %.2f%s); here %s\n", who, k, i,
				host_fire.cycles[k].shield_start[i], host_fire.cycles[k].shield_least[i],
				host_fire.cycles[k].body_start[i], host_fire.cycles[k].body_least[i],
				host_fire.cycles[k].killed[i] ? ", killed" : "", here ? "too" : "not");
		}
	printf("%sthe vehicle fire: the host saw %ld hurts, this copy %ld of them\n", who, host_hurt, seen_hurt);
	check(seen_hurt == host_hurt, "the client sees every hurt the host saw from the vehicles' fire (the same player, the same cycle)");
}

/* a client: the game state the host sends, every player's unit where the host
   has it */
static void check_places(void)
{
	long all_common = 0, all_near = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long common = 0, near = 0;
		real worst = 0.0f;
		compare_with_host(i, &common, &near, &worst);
		if (common)
			printf("%splayer %ld against the host: %ld samples with a unit on both, %ld within 0.25 of the host's path, the farthest %.3f\n",
				who, i, common, near, worst);
		all_common += common;
		all_near += near;
	}
	check(all_common > 0, "the players' units are here as on the host (samples with a unit on both)");
	check(all_near * 10 >= all_common * 9,
		"the client has the players where the host has them (within 0.25 of the host's path, a quarter second either side, at nine in ten samples)");
}

/* a client: the host's player walks here as it does on the host; the player, or
   NONE */
static long check_seen_walk(void)
{
	long walker = host_samples.walker;
	if (walker == NONE)
	{
		printf("%sstop: the host's player did not move (the host says why), so the client cannot see it move\n", who);
		check(false, "the client sees the host's player move with the stick");
		return NONE;
	}
	real seen = walked(&own_samples, walker, false);
	printf("%sthe host's player %ld went %.3f across on the host and %.3f here (%.2f and %.3f of it on the ground)\n",
		who, walker, walked(&host_samples, walker, false), seen, host_samples.walker_on_ground / 100.0f,
		walked(&own_samples, walker, true));
	check(seen > 1.0f, "the client sees the host's player move with the stick (more than 1 across here too)");
	/* and walk: on the ground here as on the host, and as far */
	real seen_ground = walked(&own_samples, walker, true);
	real host_ground = host_samples.walker_on_ground / 100.0f;
	if (seen_ground <= 2.0f)
	{
		long units = 0;
		real fell = fallen(&own_samples, walker, &units);
		printf("%sstop: the client sees the host's player move but not walk on the ground: %.3f of its %.3f across "
			"is on the ground here (%.2f on the host), and its %ld units fell %.3f in all\n",
			who, seen_ground, seen, host_ground, units, fell);
	}
	check(seen_ground > 2.0f, "the client sees the host's player walk on the ground (more than 2 across on steps that do not fall, here too)");
	check(host_ground > 2.0f && seen_ground * 4.0f >= host_ground * 3.0f,
		"the client has the walk the host made (on the ground here, at least three quarters of the host's)");
	return walker;
}

/* how many bytes of samples there are, for a file between the copies */
static int samples_size(const s_host_samples *samples)
{
	return (int)(sizeof(*samples) - sizeof(samples->samples) + samples->count * sizeof(samples->samples[0]));
}

static bool write_samples(const char *directory, const char *name)
{
	char file[1024];
	path(file, directory, numbered(name));
	return port_link_test_write(file, &own_samples, samples_size(&own_samples)) == 0;
}

/* the client: the host's samples, written once its frames in the map are done
   (30 s at most) */
static bool read_host_samples(const char *directory)
{
	unsigned int wait = port_link_test_milliseconds();
	while (!file_there(directory, numbered("host-samples")) && port_link_test_milliseconds() - wait < 30000)
		frames(200, NULL);
	char file[1024];
	path(file, directory, numbered("host-samples"));
	int size = port_link_test_read(file, &host_samples, sizeof(host_samples));
	bool have = size >= (int)(sizeof(host_samples) - sizeof(host_samples.samples)) &&
		host_samples.count >= 0 && host_samples.count <= MAXIMUM_SAMPLES && size >= samples_size(&host_samples);
	check(have, "the host's samples arrive (host-samples)");
	return have;
}

/* what every copy says and checks after its frames in the map; the game time
   before them, and the objects when the actions began and at most after */
static void after_the_map(long own, bool hosting, long acting, long seconds, long before, long objects_before, long objects_most)
{
	world_status("in the map, at the end");
	long after = g_game_time_globals ? g_game_time_globals->game_time : -1;
	printf("%sin the map: game time %ld ticks, then %ld after %ld s of frames\n", who, before, after, seconds);
	check(after > before, "the game runs in the map (the game time advances, g_game_time_globals)");
	check_streams();
	printf("%sthe betrayal boot's requests seen on this copy: %ld (its windows seen opening: %ld)\n", who, boot_requests,
		boot_windows);
	check(boot_requests == 0,
		"no player asks for the game's betrayal boot (players_update_spawns_and_actions 0x14d3a0, flag 0x200): the gamepads press X only while their own player is alive");
	none_hangs();
	printf("%sthis copy's own player is %ld (g_local_player_assignments)\n", who, own);
	if (voice_asked && seconds > 10 + 2 * VOICE_TURN / 1000)
	{
		if (!acting)
			printf("%sthe walk before the voice turns let the stick go in %ld frames at a drop\n", who, safe_walk_held);
		voice_report(own, !acting);
	}
	speak_map_report(own, hosting);
	if ((acting == 1 || acting == 3 || acting == 4) && seconds > 13)
	{
		printf("%sthe actions: %ld objects when they began, %ld at most after\n", who, objects_before, objects_most);
		check(objects_before >= 0 && objects_most > objects_before,
			"the game makes objects while the gamepad acts (more at some frame than when the actions began: shots, a grenade)");
	}
	if (acting == 3 && seconds > 33)
		check_seats(own, hosting);
	if (acting == 4)
		for (long k = 0; k < own_fire.count; k++)
			if (own_fire.cycles[k].shooter != NONE)
				fire_report(k, &own_fire.cycles[k]);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long units = 0;
		real fell = fallen(&own_samples, i, &units);
		if (units)
			printf("%splayer %ld: %ld units, went %.3f across (%.3f of it on the ground), fell %.3f\n", who, i, units,
				walked(&own_samples, i, false), walked(&own_samples, i, true), fell);
	}
}

/* both copies, once the map is loaded: frames for the seconds asked for
   (PORT_TEST_MAP_SECONDS, 10 by default), in which the game time must
   advance; the host walks its player on the ground, and the client must
   see it walk there where the host has it; the client walks its own player
   with its own stick, and the host must see that one walk too */
static void in_the_map(const char *directory)
{
	bool hosting = who[1] == 'h';
	long acting = port_link_test_setting_number("PORT_TEST_ACTIONS", 0);
	long own = own_player();
	long objects_before = -1, objects_most = -1;
	long seconds = port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 10);
	if (seconds < 1)
		seconds = 1;
	port_gamepad_connect(0);
	map_anew(seconds, acting);
	long before = g_game_time_globals ? g_game_time_globals->game_time : -1;
	world_status("in the map");
	unsigned int start = port_link_test_milliseconds(), shown = start;
	while (port_link_test_milliseconds() - start < (unsigned int)seconds * 1000)
	{
		pad_frame(port_link_test_milliseconds() - start, hosting, acting);
		frame();
		sample_players();
		look_for_boot_requests();
		pace();
		if (own == NONE)
			own = own_player();
		if (voice_asked)
			voice_frame(own, hosting && !acting);
		speak_map_frame(own, hosting, port_link_test_milliseconds() - start);
		if (acting && g_object_headers && port_link_test_milliseconds() - start >= 10000)
		{
			/* the objects when the actions begin, and the most at any
			   frame after */
			if (objects_before < 0)
				objects_before = g_object_headers->actual_count;
			if (g_object_headers->actual_count > objects_most)
				objects_most = g_object_headers->actual_count;
		}
		if (port_link_test_milliseconds() - shown >= (acting ? 1000u : 5000u))
		{
			shown = port_link_test_milliseconds();
			world_status("in the map");
		}
	}
	pad_release();
	if (voice_asked || speak_map.wanted)
		port_voice_talk(0, 0);
	after_the_map(own, hosting, acting, seconds, before, objects_before, objects_most);
	if (hosting)
	{
		check_host_walk(own, acting);
		if (acting == 4 && seconds > 40)
			check_host_fire(directory);
		check(write_samples(directory, "host-samples"), "the host's samples are written for the client");
		return;
	}
	/* this copy's own, for a script that measures how far apart the two
	   copies have the players (PORT_TEST_KEEP_SAMPLES, poor_network_test.py) */
	if (port_link_test_setting_number("PORT_TEST_KEEP_SAMPLES", 0) != 0)
		check(write_samples(directory, client_file("samples")), "this copy's samples are written");
	if (!read_host_samples(directory))
		return;
	if (acting == 4 && seconds > 40)
		check_client_fire(directory);
	check_places();
	long walker = check_seen_walk();
	if (walker != NONE)
		check_own_walk(walker, own, acting, seconds);
}

#endif
