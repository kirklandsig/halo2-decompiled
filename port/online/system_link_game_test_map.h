/* port: the system link game test in the map: this copy's frames there, what its
   gamepad does in each, and what the host and a client check after them. Start
   at in_the_map at the end of the file. It calls pad_frame for the gamepad in
   each frame, and after_the_map and the other checks when the frames are over.
   Also here are the watch for betrayal boots (look_for_boot_requests), the walk
   that keeps off drops (safe_walk) and a frame of the seat tries
   (seat_try_frame), whose helpers are in system_link_game_test_seats.h.
   The gamepad in the vehicle fire and the turns of talk have their own headers.
   Part of system_link_game_test.cpp. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MAP_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_MAP_H

#include "player_datum.h"

/* The gamepads walk for WALK_TIME milliseconds in the map. Then they do what is
   asked of them. The other three values are in seconds from the start of the
   frames. A check runs only if the frames last longer than its value:
   - the check for new objects: 3 s after the walk, when the host's first burst
     of fire in pad_actions is over;
   - the seats: the end of the first cycle's seat tries;
   - the vehicle fire: the end of its first cycle */
enum
{
	WALK_TIME = 10000,
	OBJECT_CHECK_AFTER_SECONDS = WALK_TIME / 1000 + 3,
	FIRST_SEAT_END_SECONDS = (WALK_TIME + VARIED_SEAT_TO) / 1000,
	FIRST_FIRE_END_SECONDS = (WALK_TIME + FIRE_CYCLE) / 1000
};

/* PORT_TEST_ACTIONS selects the gamepad script after the walk. Other
   nonzero values also run the button cycle, but skip its object check. */
enum
{
	ACTION_BUTTONS = 1,
	ACTION_WALK = 2,
	ACTION_VARIED = 3,
	ACTION_VEHICLE_FIRE = 4
};

/* ---- the betrayal boot. A player whom a teammate killed may ask, by X while it
   is dead, that the killer's machine be thrown out. That can end a test's game,
   so the gamepads press X only while their own player is alive, and no copy may
   see such a request. Each copy looks at the first four players in every frame.
   It also counts how often a player had the choice: without that a run has shown
   nothing. The game sets both marks in players_update_spawns_and_actions
   0x14d3a0 */
static long boot_requests;
static long boot_windows;	/* how often a dead player could have asked */
static bool boot_flag_on[SAMPLED_PLAYERS];
static bool boot_window_on[SAMPLED_PLAYERS];

static void look_for_boot_requests(void)
{
	if (!g_player_records)
		return;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		const s_player_datum *player = (const s_player_datum *)datum_get_absolute_inlined(g_player_records, i);
		bool on = player && player->has_requested_boot, window = player && player->can_request_boot;
		if (on && !boot_flag_on[i])
		{
			boot_requests++;
			printf("%sa betrayal boot's request: player %ld's flag 0x200 went on (players_update_spawns_and_actions 0x14d3a0), game time %ld\n",
				who, i, game_ticks());
		}
		if (window && !boot_window_on[i])
		{
			boot_windows++;
			printf("%sa betrayal boot's window opened for player %ld, the X button up (flag 0x400), game time %ld\n",
				who, i, game_ticks());
		}
		boot_flag_on[i] = on;
		boot_window_on[i] = window;
	}
}

/* ---- the safe walk. safe_walk lets go of the stick in every frame in which the
   next step would end over a drop. The player then stands until the stick's next
   direction leads somewhere safe. The reason: the voice turns need every
   player's unit, the talk in the map needs the host's, and a walk straight on
   can take a player off a ledge to its death. safe_walk_released_frames
   counts the frames in which it let go (system_link_game_test_voice_map.h).
   The stick's directions must be known on the map:
   whenever the stick is pushed the player is made to face the world's x axis, so
   forward is the world's x and right its -y.
   The ground ahead is looked for from 1 above the player. Inside a wall or a step
   up that finds nothing, though either stops the player and does it no harm. So
   it is looked for once more from WALK_HIGH above, and ground that is then found
   1 or more above the player is no drop.
   The walk is checked too. A player that begins in a nook, and by WALK_GIVE_UP
   has gone less than WALK_LEAST, walks on without this care */
#define WALK_AHEAD 1.2f		/* how far ahead the step is judged */
#define WALK_DROP 1.0f		/* ground more than this much lower is a drop */
#define WALK_HIGH 3.0f
#define WALK_LEAST 2.0f
#define WALK_GIVE_UP 7000u	/* milliseconds into the walk */
static bool safe_walk_off;	/* it has given up for the rest of the walk */
static bool safe_walk_begun;
static real safe_walk_last[3];	/* the player's place in the frame before */
static real safe_walk_path;	/* how far the player went in the walk */

static void safe_walk(long own, long local_index, unsigned int milliseconds, s_pad_state *pad)
{
	/* how far the player has come */
	real at[3], here, there;
	if (safe_walk_off || own == NONE || local_index == NONE || player_unit_on_foot(own, at) == NONE)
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
			who, own, safe_walk_path, milliseconds, at[0], at[1], at[2], safe_walk_released_frames);
		return;
	}

	/* the ground under it, and a step ahead */
	vector3f forward;
	forward.i = 1.0f;
	forward.j = 0.0f;
	forward.k = 0.0f;
	player_control_point_view(local_index, &forward);
	real dx = pad->left_y > 0 ? 1.0f : pad->left_y < 0 ? -1.0f : 0.0f;
	real dy = pad->left_x > 0 ? -1.0f : pad->left_x < 0 ? 1.0f : 0.0f;
	real ax = at[0] + dx * WALK_AHEAD, ay = at[1] + dy * WALK_AHEAD, high = 0.0f;
	here = ground_or_height(at[0], at[1], at[2]);
	bool found = ground_at(ax, ay, at[2], &there);
	if (found && there >= here - WALK_DROP)
		return;
	if (!found && ground_at(ax, ay, at[2] + WALK_HIGH - 1.0f, &high) && high >= at[2] + 1.0f)
		return;	/* a wall or a step up */

	/* a drop: the stick is let go, which is told once */
	pad->left_x = 0;
	pad->left_y = 0;
	if (!safe_walk_released_frames)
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
	safe_walk_released_frames++;
}

/* counts a frame of a seat try. A try is counted at most once in each tally:
   as one that met every condition, taken back if lost; as one with no vehicle
   to ask; or as one with the player dead. faced: the vehicle that the player
   may ask, or NONE */
static void count_seat_try(long this_try, long faced, bool alive, bool seated, bool pressing)
{
	bool asks = faced != NONE;
	if (seated && seat_try_last == this_try)
		seat_try_vehicle = NONE;	/* it sat: the try is over, and stays counted */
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
		/* before the player sat, it died or the vehicle was no longer
		   one a seat try could use */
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
	/* which try this is: a number of its own for each of the game */
	long ticks = game_ticks();
	long window = (ticks - FIRST_CYCLE_TICK) / (VARIED_CYCLE * TICKS_A_SECOND / 1000);
	long this_try = window * TRY_NUMBERS_PER_WINDOW + (long)((c - VARIED_SEAT_FROM) / VARIED_TRY) + 1;
	if (window != seat_window)
	{
		if (seat_window != NONE)
			close_seat_window();
		seat_window = window;
	}
	unsigned int t = (c - VARIED_SEAT_FROM) % VARIED_TRY;
	bool pressing = seat_try_presses_x(t);

	/* the host puts the players beside the vehicles; each copy turns its own
	   player to one, and counts */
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
   walk, and after WALK_TIME what is asked for (actions: PORT_TEST_ACTIONS) */
static void pad_frame(unsigned int milliseconds, bool hosting, long actions)
{
	s_pad_state pad;
	memset(&pad, 0, sizeof(pad));
	long local_index = NONE, parent = NONE;
	long own = own_player(&local_index);
	/* a dead player has no unit until it comes back */
	bool alive = own != NONE && player_unit(own, &parent) != NONE;
	if (actions == ACTION_VARIED)
		note_vehicle_places();
	if (actions == ACTION_VARIED && milliseconds >= WALK_TIME)
	{
		unsigned int c = varied_phase();
		bool seated = alive && parent != NONE;
		bool asks = c >= VARIED_SEAT_FROM && c < VARIED_SEAT_TO && seat_try_frame(c, hosting, own, local_index, alive, seated);
		pad_varied(c, seated, asks, &pad);
	}
	else if (actions == ACTION_VEHICLE_FIRE && milliseconds >= WALK_TIME)
		pad_fire(hosting, &pad);
	else if (actions == ACTION_WALK && milliseconds >= WALK_TIME)
	{
		/* one way without end: the host forward, the client to the right */
		if (hosting)
			pad.left_y = 32767;
		else
			pad.left_x = 32767;
	}
	else if (actions && milliseconds >= WALK_TIME)
		/* a client's cycle of 16 seconds is half a second behind the host's */
		pad_actions(milliseconds - WALK_TIME + (hosting ? 0 : 15500), &pad);
	else if ((voice_asked && milliseconds >= WALK_TIME) || (speak_map.wanted && milliseconds >= SPEAK_MAP_PLACE))
		;	/* the voice turns, and the talk in the map: the players stand where the host puts them */
	else if (hosting)
	{
		host_stick(milliseconds, &pad);
		if (speak_map.wanted || (voice_asked && !actions))
			safe_walk(own, local_index, milliseconds, &pad);
	}
	else
	{
		client_stick(milliseconds, &pad);
		if (voice_asked && !actions)
			safe_walk(own, local_index, milliseconds, &pad);
	}
	/* a dead player's X could ask for the betrayal boot */
	if (!alive)
		pad.analog[_gamepad_button_x] = 0;
	if (voice_radio_down)
		pad.analog[_gamepad_button_white] = 255;
	port_gamepad_set_state(0, pad.buttons, pad.analog, pad.left_x, pad.left_y, pad.right_x, pad.right_y);
}

/* every button and stick let go */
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

/* For a plain walk, the client's player must have one counted unit on the
   host and one continuous run of samples on the client. Actions and voice
   tests can move players between samples or give them a new unit after a death. */
static bool walk_may_restart(long actions)
{
	return actions || voice_asked || speak_map.wanted;
}

/* the host: every other player with a unit must walk, by its own machine's
   stick, which reaches the host only through the game's own networking */
static void check_clients_walk(long actions)
{
	long with_unit = 0, walking = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long sample_runs = 0;
		real other_fell = fallen(&own_samples, i, &sample_runs);
		if (i == own_samples.walker || !sample_runs)
			continue;
		++with_unit;
		real across = walked(&own_samples, i, false);
		real other_ground = walked(&own_samples, i, true);
		printf("%sa client's player %ld went %.3f across on the host (%.3f of it on the ground), units %ld, sample runs %ld, fell %.3f\n",
			who, i, across, other_ground, units_had[i], sample_runs, other_fell);
		if (across > 1.0f && other_ground > 1.0f && (units_had[i] == 1 || walk_may_restart(actions)))
		{
			++walking;
			/* The sample file header records the first client that passed. */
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
		"the host sees each client's player walk more than 1 across on the ground (one unit for a plain walk)");
}

/* a client: its own player, walked with its own stick, must move here, and the
   host must have seen the same player walk */
static void check_own_walk(long walker, long own, long actions, long seconds)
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
		long sample_runs = 0;
		real my_ground = walked(&own_samples, mine, true);
		real my_fell = fallen(&own_samples, mine, &sample_runs);
		real host_has = walked(&host_samples, mine, true);
		printf("%sthe client's player %ld went %.3f across here (%.3f of it on the ground), sample runs %ld, fell %.3f; the host has it %.3f on the ground\n",
			who, mine, walked(&own_samples, mine, false), my_ground, sample_runs, my_fell, host_has);
		check(my_ground > 1.0f && (sample_runs == 1 || walk_may_restart(actions)),
			"the client's player walks more than 1 across on the ground here (one continuous sample run for a plain walk)");
		if (host_has <= 1.0f)
			printf("%sstop: the host did not see the client's player walk (%.3f on the ground there)\n", who, host_has);
		check(host_has > 1.0f && host_has * 4.0f >= my_ground * 3.0f,
			"the host has the walk the client made (the same player, on the ground there, at least three quarters of the client's)");
		if (actions == ACTION_VARIED && seconds > FIRST_SEAT_END_SECONDS)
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

/* Resets this copy's checks and counts for a new game in the map. The seat
   test keeps its measured heights and measurement count. Most of the variables
   belong to the headers of the single subjects. seconds and actions go to
   speak_map_begin, which decides whether there is a talk in the map */
static void map_anew(long seconds, long actions)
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
	kill_edge_done = false;
	kill_edge_vehicle = NONE;
	seat_given_try = NONE;
	seat_given_count = 0;
	memset(vehicle_puts, 0, sizeof(vehicle_puts));
	memset(vehicle_ridden, 0, sizeof(vehicle_ridden));
	memset(window_ridden, 0, sizeof(window_ridden));
	memset(window_tries_at, 0, sizeof(window_tries_at));
	seat_window = unentered_place = NONE;
	unentered_tries = unentered_windows = unentered_counted = 0;
	memset(counted_at, 0, sizeof(counted_at));
	reset_seat_check();
	checks_printed_sat = game_refused_tries = game_enterable_tries = 0;
	safe_walk_released_frames = 0;
	safe_walk_off = false;
	safe_walk_begun = false;
	safe_walk_path = 0.0f;
	seat_try_last = seat_wait_last = seat_dead_last = NONE;
	seat_try_vehicle = seat_lost_to = NONE;
	memset(voice_turns, 0, sizeof(voice_turns));
	voice_turn_count = 0;
	speak_map_begin(seconds, actions);
	memset(&own_fire, 0, sizeof(own_fire));
	fire_listed = false;
	harmless_count = 0;
	for (long k = 0; k < FIRE_CYCLES; k++)
		own_fire.cycles[k].shooter = NONE;
	own_samples.count = 0;
	own_samples.walker = NONE;
	own_samples.walker_on_ground = 0;
	own_samples.second = NONE;
	own_samples.second_on_ground = 0;
}

/* if this copy's own player had a seat try that counts, it must have sat in a vehicle */
static void check_own_seat(long own, long own_seated_samples)
{
	long counted_tries = seat_tries - unentered_tries;
	if (!vehicles_seen)
		return;
	if (!own_seated_samples && counted_tries)
	{
		printf("%sstop: this copy's player %ld got no seat in a vehicle in %ld tries that met every condition\n", who, own, counted_tries);
		for (long k = 0; k < first_count; k++)
			if (counted_at[k])
			{
				const s_unit_record *object = unit_data(first_vehicles[k]);
				printf("%s  %ld of them at vehicle 0x%lx (first at (%.3f %.3f %.3f), ridden in %ld frames of the tries, its up now %.2f)\n",
					who, counted_at[k], (unsigned long)first_vehicles[k], first_places[k][0], first_places[k][1],
					first_places[k][2], vehicle_ridden[k], object ? object->up.k : 0.0f);
			}
	}
	else if (!own_seated_samples)
		printf("%sthis copy's player %ld had no try that met every condition at a vehicle some player got into in that window: no miss is counted\n", who, own);
	check(own_seated_samples > 0 || counted_tries == 0,
		"this copy's own player takes a seat in a vehicle with its gamepad, if it had a try that met every condition (alive and seatless beside a free low vehicle near its first place, the X button held; tries at a vehicle no player got into in that window, while another was ridden in it, set apart)");
}

/* Reports which players sat in vehicles and checks that this copy's player
   got a seat if it had a try that counts. Runs after a test of more than
   33 seconds with the varied actions */
static void check_seats(long own, bool hosting)
{
	long own_seated_samples = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real rode = 0.0f;
		long sat = seated_samples(&own_samples, i, &rode);
		if (sat)
			printf("%splayer %ld sat in a vehicle for %ld samples and went %.3f across in it; it was put beside one %ld times\n",
				who, i, sat, rode, placed_count[i]);
		if (i == own)
			own_seated_samples = sat;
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
	if (game_refused_tries || game_enterable_tries)
		printf("%sthe seat-entry test on this copy's tries with no seat: in %ld the game's own test (vehicle_seat_is_in_reach and vehicle_seat_can_take_unit) let its player into no seat in any frame with X down, in %ld it did in some frame\n",
			who, game_refused_tries, game_enterable_tries);
	/* the tries at a vehicle no player got into in its window, while
	   another was ridden in it: set apart (close_seat_window) */
	if (seat_window != NONE)
		close_seat_window();
	seat_window = NONE;
	if (unentered_tries)
	{
		const s_unit_record *object = unit_data(first_vehicles[unentered_place]);
		printf("%sthe seat tries at a vehicle no player got into in that seat window, while another was ridden in it: %ld in %ld windows (the first at vehicle 0x%lx, first at (%.3f %.3f %.3f), its up now %.2f); not counted as misses\n",
			who, unentered_tries, unentered_windows, (unsigned long)first_vehicles[unentered_place],
			first_places[unentered_place][0], first_places[unentered_place][1], first_places[unentered_place][2],
			object ? object->up.k : 0.0f);
	}
	if (unentered_counted)
		printf("%sthe seat tries at a vehicle no player got into in a seat window in which no vehicle was ridden: %ld, counted\n",
			who, unentered_counted);
	check_own_seat(own, own_seated_samples);
}

/* The host checks that its player walks on the ground with its stick, and then
   that every client's player walks too (check_clients_walk). It stores its
   player in own_samples.walker, which the clients get with the file host-samples.
   The player its stick moves is its own, if it went more than 1 across, on the
   ground or in the air (without an own player, the one that went farthest) */
static void check_host_walk(long own, long actions)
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
		long sample_runs = 0;
		real ground = walked(&own_samples, own_samples.walker, true);
		real fell = fallen(&own_samples, own_samples.walker, &sample_runs);
		own_samples.walker_on_ground = (long)(ground * 100.0f);
		if (ground <= 2.0f)
			printf("%sstop: the host's player moves with the stick but does not walk on the ground: %.3f of its %.3f "
				"across is on the ground, total fall %.3f, sample runs %ld\n",
				who, ground, most, fell, sample_runs);
		check(ground > 2.0f, "the host's player walks on the ground with its stick (more than 2 across on steps that do not fall)");
		check_clients_walk(actions);
	}
}

/* The host checks that a player fires from a vehicle and that another player
   takes damage when it finds an eligible armed vehicle. It counts cycles in which the shooter
   has a seat when the fire begins and for at least one frame of the fire.
   Of those cycles it counts separately how many have a barrel firing and how
   many have another player hurt.
   If the host moves a vehicle to a kill volume's edge, it also checks
   that the host refuses at least one place in a kill volume during the
   game. A recorded refusal beside or in front of any vehicle counts.
   The final search for a row without a clear shot records no refusals.
   At the end it writes its cycles to the file host-fire for check_client_fire. */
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
		if (fire_hurt_anybody(cycle))
			++hurt;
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

/* The client checks that it sees the same player hurt in the same cycle as
   the host. It compares only the cycles both copies record. The damage
   reaches the client through the game's own networking.
   Call it only after read_host_samples has found the file host-samples. The
   host writes host-fire before that file, and this function does not wait. */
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

/* Reports each player's path beside the host's and totals the matching
   samples. Returns the number of players seen on both copies. */
static long compare_player_paths(long *all_common, long *all_near)
{
	long together = 0;
	*all_common = *all_near = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long common = 0, near = 0;
		real worst = 0.0f;
		compare_with_host(i, &common, &near, &worst);
		if (common)
		{
			together++;
			printf("%splayer %ld against the host: %ld samples with a unit on both, %ld within 0.25 of the host's path, the farthest %.3f\n",
				who, i, common, near, worst);
		}
		*all_common += common;
		*all_near += near;
	}
	return together;
}

/* a client: the game state the host sends, the players' units near the host's
   paths in nine samples out of ten overall */
static void check_places(void)
{
	long all_common, all_near;
	compare_player_paths(&all_common, &all_near);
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
	real seen_ground = walked(&own_samples, walker, true);
	real host_ground = host_samples.walker_on_ground / 100.0f;
	printf("%sthe host's player %ld went %.3f across on the host and %.3f here (%.2f and %.3f of it on the ground)\n",
		who, walker, walked(&host_samples, walker, false), seen, host_ground, seen_ground);
	check(seen > 1.0f, "the client sees the host's player move with the stick (more than 1 across here too)");
	/* and walk: on the ground here as on the host, and at least three quarters as far */
	if (seen_ground <= 2.0f)
	{
		long sample_runs = 0;
		real fell = fallen(&own_samples, walker, &sample_runs);
		printf("%sstop: the client sees the host's player move but not walk on the ground: %.3f of its %.3f across "
			"is on the ground here (%.2f on the host), total fall %.3f, sample runs %ld\n",
			who, seen_ground, seen, host_ground, fell, sample_runs);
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

/* a client: the host's samples from a file of that name, running frames while
   it waits about 30 s at most; whether they came whole */
static bool read_host_samples(const char *directory, const char *name)
{
	unsigned int wait = port_link_test_milliseconds();
	while (!file_there(directory, numbered(name)) && port_link_test_milliseconds() - wait < 30000)
		frames(200, NULL);
	char file[1024];
	path(file, directory, numbered(name));
	int size = port_link_test_read(file, &host_samples, sizeof(host_samples));
	return size >= (int)(sizeof(host_samples) - sizeof(host_samples.samples)) &&
		host_samples.count >= 0 && host_samples.count <= MAXIMUM_SAMPLES && size >= samples_size(&host_samples);
}

/* Reports and checks what this copy saw during its frames in the map.
   before is the game time at the start of those frames.
   objects_fewest is the lowest object count since the actions began.
   objects_more is the largest rise from any earlier low during that time. */
static void after_the_map(long own, bool hosting, long actions, long seconds, long before, long objects_fewest, long objects_more)
{
	world_status("in the map, at the end");
	long after = game_ticks();
	printf("%sin the map: game time %ld ticks, then %ld after %ld s of frames\n", who, before, after, seconds);
	check(after > before, "the game runs in the map (the game time advances, g_game_time_globals)");
	check_streams();
	printf("%sthe betrayal boot's requests seen on this copy: %ld (its windows seen opening: %ld)\n", who, boot_requests,
		boot_windows);
	check(boot_requests == 0,
		"no player asks for the game's betrayal boot (players_update_spawns_and_actions 0x14d3a0, flag 0x200): the gamepads press X only while their own player is alive");
	none_hangs();
	printf("%sthis copy's own player is %ld (g_local_player_assignments)\n", who, own);
	if (voice_asked && seconds > (WALK_TIME + 2 * VOICE_TURN) / 1000)
	{
		if (!actions)
			printf("%sthe walk before the voice turns let the stick go in %ld frames at a drop\n", who, safe_walk_released_frames);
		voice_report(own, !actions);
	}
	speak_map_report(own, hosting);
	if ((actions == ACTION_BUTTONS || actions == ACTION_VARIED || actions == ACTION_VEHICLE_FIRE) && seconds > OBJECT_CHECK_AFTER_SECONDS)
	{
		printf("%sthe actions: %ld objects at the fewest, and up to %ld more after that\n", who, objects_fewest, objects_more);
		check(objects_more > 0, "the game makes objects while the gamepad acts (more at some frame than at an earlier one: shots, a grenade)");
	}
	if (actions == ACTION_VARIED && seconds > FIRST_SEAT_END_SECONDS)
		check_seats(own, hosting);
	if (actions == ACTION_VEHICLE_FIRE)
		for (long k = 0; k < own_fire.count; k++)
			if (own_fire.cycles[k].shooter != NONE)
				fire_report(k, &own_fire.cycles[k]);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long sample_runs = 0;
		real fell = fallen(&own_samples, i, &sample_runs);
		if (sample_runs)
			printf("%splayer %ld: sample runs %ld, went %.3f across (%.3f of it on the ground), fell %.3f\n", who, i, sample_runs,
				walked(&own_samples, i, false), walked(&own_samples, i, true), fell);
	}
}

/* Runs the loaded map for the requested number of seconds and checks
   what this copy sees. A script controls this copy's gamepad.
   Each copy records the players' positions for the first MAXIMUM_SAMPLES
   frames or until the run ends. The checks that use these samples cover
   only the beginning of a longer run.
   The host checks that its player walks. If it cannot identify that player
   among the sampled slots, it checks the one that went farthest across.
   At least one other player must have a sampled unit. Every such player
   must walk. Each client's stick input
   reaches the host only through the game's networking. The host sends
   the game state to the clients. Each client compares its recorded
   positions with the host's samples to check that it sees the players
   where the host does. */
static void in_the_map(const char *directory)
{
	bool hosting = this_is_the_host();
	long actions = port_link_test_setting_number("PORT_TEST_ACTIONS", 0);
	long own = own_player();
	long objects_fewest = -1, objects_more = 0;
	long seconds = port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 10);
	if (seconds < 1)
		seconds = 1;

	/* the frames */
	port_gamepad_connect(0);
	map_anew(seconds, actions);
	long before = game_ticks();
	world_status("in the map");
	unsigned int start = port_link_test_milliseconds(), shown = start;
	while (port_link_test_milliseconds() - start < (unsigned int)seconds * 1000)
	{
		pad_frame(port_link_test_milliseconds() - start, hosting, actions);
		frame();
		sample_players();
		look_for_boot_requests();
		pace();
		if (own == NONE)
			own = own_player();
		if (voice_asked)
			voice_frame(own, hosting && !actions);
		speak_map_frame(own, hosting, port_link_test_milliseconds() - start);
		if (actions && g_object_headers && port_link_test_milliseconds() - start >= WALK_TIME)
		{
			long count = g_object_headers->actual_count;
			if (objects_fewest < 0 || count < objects_fewest)
				objects_fewest = count;
			if (count - objects_fewest > objects_more)
				objects_more = count - objects_fewest;
		}
		if (port_link_test_milliseconds() - shown >= (actions ? 1000u : 5000u))
		{
			shown = port_link_test_milliseconds();
			world_status("in the map");
		}
	}
	pad_release();
	if (voice_asked || speak_map.wanted)
		port_voice_talk(0, 0);

	/* the checks: every copy's, the host's, and a client's */
	after_the_map(own, hosting, actions, seconds, before, objects_fewest, objects_more);
	if (hosting)
	{
		check_host_walk(own, actions);
		if (actions == ACTION_VEHICLE_FIRE && seconds > FIRST_FIRE_END_SECONDS)
			check_host_fire(directory);
		check(write_samples(directory, "host-samples"), "the host's samples are written for the client");
		return;
	}
	/* for a script that measures how far apart two copies have the players */
	if (port_link_test_setting_number("PORT_TEST_KEEP_SAMPLES", 0) != 0)
		check(write_samples(directory, client_file("samples")), "this copy's samples are written");
	bool have = read_host_samples(directory, "host-samples");
	check(have, "the host's samples arrive (host-samples)");
	if (!have)
		return;
	if (actions == ACTION_VEHICLE_FIRE && seconds > FIRST_FIRE_END_SECONDS)
		check_client_fire(directory);
	check_places();
	long walker = check_seen_walk();
	if (walker != NONE)
		check_own_walk(walker, own, actions, seconds);
}

#endif
