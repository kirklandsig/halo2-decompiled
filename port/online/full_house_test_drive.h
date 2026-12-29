/* port: players who drive about, in the full house (PORT_TEST_DRIVE 1).
   full_house_test.cpp and full_house_plans_test.cpp include this file.

   Start at drive_frame for the host's choice of players and vehicles.
   drive_pad controls each local player. drive_ends reports the results
   and checks that this copy saw a vehicle move.

   The host puts players on foot beside vehicles that nobody drives, one after
   another, and they get in with X as in full_house_test_board.h. Who drives
   heads for some other player at full speed, picks a target every few
   seconds, backs off when it stands against something, and fires what the
   vehicle has for its driver. In one that flies it holds A now and then and pulls
   the stick back or to a side, which is a loop or a roll. Whose vehicle lies on
   its roof gets out and turns it over. Everybody else runs and shoots as in every
   full house.

   The copies write who sits where (full_house_test_board.h) and which vehicles
   jump on their screens (full_house_test_jumps.h), and the results of the game
   have who killed whom: the script compares them. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_DRIVE_H
#define PORT_ONLINE_FULL_HOUSE_TEST_DRIVE_H

#include "full_house_test_pad.h"
#include "vehicle_tag_definition.h"

enum
{
	DRIVE_START_TICK = 5 * TICKS_A_SECOND,	/* wait five seconds of game time before placing drivers */
	/* milliseconds */
	DRIVE_FIRE_CYCLE_MS = 3000,
	DRIVE_FIRING_MS = 2200,
	DRIVE_TRICK_CYCLE_MS = 4000,
	DRIVE_TRICK_MS = 500,	/* time holding A for a roll or loop */
	DRIVE_PUTS = 700,	/* the host puts somebody beside a vehicle so often, */
	DRIVE_AGAIN = 9000,	/* the same player so long after the last time, */
	DRIVE_SAME = 6000,	/* and one beside the same vehicle */
	DRIVE_ASKS = 4500,	/* who was put there holds X for so long at most */
	DRIVE_HEADS = 7000,	/* a driver picks a target again after so long */
	DRIVE_STUCK = 1500,	/* it stood for so long: it backs off, */
	DRIVE_BACKS = 1200,	/* for so long */
	DRIVE_OUT = 1500	/* wait before leaving a passenger seat or an overturned vehicle */
};
static const real DRIVE_HOST_STEP = 2.0f;	/* a longer step on foot in one frame signals a move by the host */
static const real DRIVE_EYE_HEIGHT = 0.6f;
static const real DRIVE_MOVING_SPEED = 0.6f;	/* above this the driver is making progress */
static const real DRIVE_MAX_ENTRY_SPEED = 0.5f;
static const real DRIVE_FAR = 6.0f;	/* a driver heads for somebody farther away than this */

struct s_drive_local
{
	bool known;			/* the player was on foot last frame */
	real at[3];			/* position then */
	unsigned int asking_since;	/* start of the X attempts, or 0 when idle */
	long target;
	unsigned int target_since;	/* when the driver chose this target, or 0 to choose again */
	unsigned int stuck_since;	/* reset on entry, while moving and after backing off */
	unsigned int backing_since;	/* start of reverse, or 0 when driving forward */
	unsigned int exit_since;	/* start of the wait to get out, or 0 */
};
static s_drive_local drive_local[4];
static long drive_frames;		/* frames of a player here with a wheel in its hands */
static long drive_fires;		/* driving frames in which either barrel is in the firing state */
static long drive_flights;		/* and in which it was one that does tricks */
static long drive_puts;			/* how often the host put somebody beside a vehicle */

/* Returns true if the vehicle's control hint calls for tricks. The test
   uses this hint to decide which vehicles get roll and loop commands. */
static bool drive_flies(long vehicle)
{
	const s_unit_record *object = unit_data(vehicle);
	const s_unit_definition *definition = object ? unit_tag_record(object) : NULL;
	return definition && static_cast<const s_vehicle_tag_definition *>(definition)->hint_type == _vehicle_hint_tricks;
}

/* Return a living opponent outside the driver's vehicle and beyond
   minimum_distance, or NONE if there is none. Start with the nearest and
   advance up to skip times to the next strictly greater distance.
   Keep the last choice if nobody is farther away. */
static long drive_target(long player, const real *at, real minimum_distance, long skip)
{
	long mine = NONE, best = NONE;
	player_unit(player, &mine);
	for (; skip >= 0; skip--)
	{
		real least = best == NONE ? minimum_distance : 0.0f, there[3];
		if (best != NONE && player_unit_position(best, there))
			least = separation(at, there);
		long next = NONE;
		real nearest = 1000000.0f;
		for (long i = 0; i < PLAYERS; i++)
		{
			long parent = NONE;
			if (i == player || player_unit(i, &parent) == NONE || (parent != NONE && parent == mine) || !voice_player_is_alive(i) ||
				voice_players_on_same_side(i, player) || !player_unit_position(i, there))
				continue;
			real apart = separation(at, there);
			if (apart > least && apart < nearest)
			{
				nearest = apart;
				next = i;
			}
		}
		if (next == NONE)
			break;
		best = next;
	}
	return best;
}

/* Aim the driver's view toward the target to steer the vehicle.
   Return true when the view is set. Return false if there is no target,
   its position is unavailable or the aim vector is shorter than 0.05. */
static bool drive_looks_at(long local, const real *at, long target)
{
	real there[3];
	if (target == NONE || !player_unit_position(target, there))
		return false;
	vector3f along = aim_at_chest(at, there, DRIVE_EYE_HEIGHT);
	if (!normalize_aim(along))
		return false;
	player_control_point_view(local, &along);
	return true;
}

/* Steer and fire at the target, back off if stuck and try rolls or loops in aircraft. */
static void drive_steers(long local, long vehicle, const real *at, unsigned int now, s_pad_state *pad)
{
	s_drive_local &rider = drive_local[local];
	bool aims = drive_looks_at(local, at, rider.target);
	if (!aims)
		rider.target_since = 0;
	pad->analog[PAD_FIRE] = aims && now % DRIVE_FIRE_CYCLE_MS < DRIVE_FIRING_MS ? 255 : 0;
	/* it backs off for a while when it stands against something */
	real along[2];
	if (board_speed(vehicle, along) > DRIVE_MOVING_SPEED)
		rider.stuck_since = now;
	if (now - rider.stuck_since >= DRIVE_STUCK && !rider.backing_since)
		rider.backing_since = marked(now);
	if (rider.backing_since && now - rider.backing_since >= DRIVE_BACKS)
	{
		rider.backing_since = 0;
		rider.stuck_since = now;
		rider.target_since = 0;
	}
	pad->left_y = rider.backing_since ? -32767 : 32767;
	bool flies = drive_flies(vehicle);
	drive_flights += flies;
	if (flies && now % DRIVE_TRICK_CYCLE_MS < DRIVE_TRICK_MS)
	{
		pad->analog[PAD_JUMP] = 255;
		pad->left_y = now / DRIVE_TRICK_CYCLE_MS % 2 ? -32767 : 0;
		pad->left_x = now / DRIVE_TRICK_CYCLE_MS % 2 ? 0 : 32767;
	}
}

/* Choose a target for the driver and ask passengers and overturned drivers to get out. */
static void drive_rides(long local, long player, long vehicle, const real *at, unsigned int now, s_pad_state *pad)
{
	s_drive_local &rider = drive_local[local];
	bool wheel = driven_by(player) == vehicle;
	reset_analog_controls(pad);
	if (rider.known)
		rider.stuck_since = now;		/* it has just got in */
	rider.known = false;
	rider.asking_since = 0;
	drive_frames += wheel;
	drive_fires += wheel && vehicle_barrel_firing(vehicle);
	if (!rider.target_since || now - rider.target_since >= DRIVE_HEADS)
	{
		rider.target_since = marked(now);
		rider.target = drive_target(player, at, DRIVE_FAR, (now / 1000 + local) % 3);
	}
	if (!vehicle_is_overturned(vehicle) && wheel)
	{
		rider.exit_since = 0;
		drive_steers(local, vehicle, at, now, pad);
		return;
	}
	/* out of one on its roof, or of another seat than the driver's */
	if (!rider.exit_since)
		rider.exit_since = marked(now);
	if (now - rider.exit_since >= DRIVE_OUT && board_presses(now - rider.exit_since))
		pad->analog[PAD_USE] = 255;
}

/* the gamepad of a player who drives, or who gets into a vehicle beside it */
static void drive_pad(long local, s_pad_state *pad)
{
	if (!drive_asked)
		return;
	s_drive_local &rider = drive_local[local];
	unsigned int now = port_link_test_milliseconds();
	long player, parent = NONE;
	real at[3];
	long unit = board_local_unit(local, &player, &parent, at);
	if (unit == NONE)
	{
		memset(&rider, 0, sizeof(rider));
		return;
	}
	if (parent != NONE)
	{
		drive_rides(local, player & (PLAYERS - 1), parent, at, now, pad);
		return;
	}
	rider.target_since = rider.backing_since = rider.exit_since = 0;
	long best = board_nearest(unit, at);
	/* the host has put it there, or a vehicle lies on its roof beside it */
	if ((rider.known && separation(at, rider.at) > DRIVE_HOST_STEP) ||
		(!rider.asking_since && best != NONE && vehicle_is_overturned(best)))
		rider.asking_since = marked(now);
	rider.known = true;
	memcpy(rider.at, at, sizeof(at));
	if (!rider.asking_since || now - rider.asking_since > DRIVE_ASKS || best == NONE)
	{
		rider.asking_since = 0;
		return;
	}
	reset_analog_controls(pad);
	unsigned int asks = now - rider.asking_since;
	const byte *object = object_data(best);
	real marker;
	if (vehicle_is_overturned(best))
		board_flips_vehicle(player, asks, pad);
	else if (board_vehicle_is_free(best, object))
		board_takes_seat(local, player, unit, best, seat_definition(object, board_seat_of(object, true)), asks, pad, &marker);
	else
		rider.asking_since = 0;
}

/* Reuse the vehicle's slot if present, otherwise take the first of the oldest slots. */
static long drive_vehicle_slot(long vehicle, const long *filled, const unsigned int *filled_at)
{
	long oldest = 0;
	for (long i = 0; i < MAXIMUM_VEHICLES; i++)
	{
		if (filled[i] == vehicle)
			return i;
		if (filled_at[i] < filled_at[oldest])
			oldest = i;
	}
	return oldest;
}

/* The host tries to put the next player on foot beside an empty, upright
   vehicle that moves slowly enough to enter. It tries flying vehicles
   first because there are few of them and some have no suitable place
   for a player to stand beside them. */
static void drive_host_frame(void)
{
	static unsigned int last, put_at[PLAYERS], filled_at[MAXIMUM_VEHICLES];
	static long turn, filled[MAXIMUM_VEHICLES];
	unsigned int now = port_link_test_milliseconds();
	if (now - last < DRIVE_PUTS || !g_game_time_globals || g_game_time_globals->game_time < DRIVE_START_TICK)
		return;
	last = now;
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles);
	for (long i = 0; i < PLAYERS; i++)
	{
		long player = (turn + i) % PLAYERS, parent = NONE;
		if (player_unit(player, &parent) == NONE || parent != NONE || !voice_player_is_alive(player) ||
			(put_at[player] && now - put_at[player] < DRIVE_AGAIN))
			continue;
		for (long k = 0; k < 2 * count; k++)
		{
			long vehicle = vehicles[(turn + k) % count];
			if (drive_flies(vehicle) != (k < count))
				continue;
			real along[2];
			long slot = drive_vehicle_slot(vehicle, filled, filled_at);
			const byte *object = object_data(vehicle);
			if (!board_vehicle_is_free(vehicle, object) || (filled[slot] == vehicle && now - filled_at[slot] < DRIVE_SAME) ||
				board_speed(vehicle, along) > DRIVE_MAX_ENTRY_SPEED || !board_puts(player, vehicle, board_seat_of(object, true)))
				continue;
			filled[slot] = vehicle;
			filled_at[slot] = now;
			put_at[player] = marked(now);
			turn = player + 1;
			drive_puts++;
			return;
		}
	}
	turn++;
}

static void drive_frame(void)
{
	if (drive_asked && leads())
		drive_host_frame();
}

static void drive_ends(void)
{
	if (!drive_asked)
		return;
	printf("%sdriving: this copy's players had a wheel for %ld s, for %ld of them in one that flies, and fired for %ld; the vehicles they "
		"drove went %.0f, the others' %.0f, the fastest at %.1f a second\n", who,
		drive_frames / TICKS_A_SECOND, drive_flights / TICKS_A_SECOND, drive_fires / TICKS_A_SECOND,
		jump_way_own, jump_way_others, jump_fastest * TICKS_A_SECOND);
	check(jump_way_own + jump_way_others > 0.0f, "this copy saw somebody drive");
	if (leads())
		printf("%sthe host put somebody beside a vehicle %ld times\n", who, drive_puts);
	drive_frames = drive_flights = drive_fires = drive_puts = 0;
	memset(drive_local, 0, sizeof(drive_local));
}

#endif
