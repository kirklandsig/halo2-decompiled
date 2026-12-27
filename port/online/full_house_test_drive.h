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
	DRIVE_START_TICK = 5 * 30,	/* wait five seconds of game time before placing drivers */
	DRIVE_TRICKS = 4000,	/* one that flies does a trick so often, */
	DRIVE_TRICK = 500,	/* and A is held for so long */
	DRIVE_PUTS = 700,	/* the host puts somebody beside a vehicle so often, */
	DRIVE_AGAIN = 9000,	/* the same player so long after the last time, */
	DRIVE_SAME = 6000,	/* and one beside the same vehicle */
	DRIVE_ASKS = 4500,	/* who was put there holds X for so long at most */
	DRIVE_HEADS = 7000,	/* a driver picks a target again after so long */
	DRIVE_STUCK = 1500,	/* it stood for so long: it backs off, */
	DRIVE_BACKS = 1200,	/* for so long */
	DRIVE_OUT = 1500	/* on its roof for so long: its driver gets out */
};
static const real DRIVE_FAR = 6.0f;	/* a driver heads for somebody farther away than this */

static struct
{
	bool known;
	real at[3];
	unsigned int asked;	/* X since then, or 0 */
	unsigned int heads;	/* for this one since then */
	long target;
	unsigned int moved;	/* when the wait before backing off began */
	unsigned int backs;	/* it backs off since then, or 0 */
	unsigned int out;	/* waiting to get out since then, or 0 */
} drive_local[4];
static long drive_frames;		/* frames of a player here with a wheel in its hands */
static long drive_fires;		/* frames of these in which the vehicle's gun fired */
static long drive_flights;		/* and in which it was one that does tricks */
static long drive_puts;			/* how often the host put somebody beside a vehicle */

/* Returns true if the vehicle's control hint calls for tricks. The test
   uses this hint to decide which vehicles get roll and loop commands. */
static bool drive_flies(long vehicle)
{
	const s_unit_record *object = unit_data(vehicle);
	const s_unit_definition *definition = object ? unit_definition(object) : NULL;
	return definition && static_cast<const s_vehicle_tag_definition *>(definition)->hint_type == _vehicle_hint_tricks;
}

/* Returns a living opponent outside the driver's vehicle, or NONE if
   none is more than farther units away. Start with the nearest such
   opponent. Up to skip times, pick the next strictly greater distance.
   Keep the last choice if nobody is farther away. */
static long drive_target(long player, const real *at, real farther, long skip)
{
	long mine = NONE, best = NONE;
	player_unit(player, &mine);
	for (; skip >= 0; skip--)
	{
		real least = best == NONE ? farther : 0.0f, there[3];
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
	vector3f along;
	along.i = there[0] - at[0];
	along.j = there[1] - at[1];
	along.k = there[2] + FIRE_AIM - at[2] - 0.6f;
	real length = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
	if (length < 0.05f)
		return false;
	along.i /= length;
	along.j /= length;
	along.k /= length;
	player_control_point_view(local, &along);
	return true;
}

/* the gamepad of a player at the wheel of a vehicle that stands on its wheels */
static void drive_steers(long local, long vehicle, const real *at, unsigned int now, s_pad_state *pad)
{
	bool aims = drive_looks_at(local, at, drive_local[local].target);
	if (!aims)
		drive_local[local].heads = 0;
	pad->analog[PAD_FIRE] = aims && now % 3000 < 2200 ? 255 : 0;
	/* it backs off for a while when it stands against something */
	real along[2];
	if (board_speed(vehicle, along) > 0.6f)
		drive_local[local].moved = now;
	if (now - drive_local[local].moved >= DRIVE_STUCK && !drive_local[local].backs)
		drive_local[local].backs = marked(now);
	if (drive_local[local].backs && now - drive_local[local].backs >= DRIVE_BACKS)
	{
		drive_local[local].backs = 0;
		drive_local[local].moved = now;
		drive_local[local].heads = 0;
	}
	pad->left_y = drive_local[local].backs ? -32767 : 32767;
	bool flies = drive_flies(vehicle);
	drive_flights += flies;
	if (flies && now % DRIVE_TRICKS < DRIVE_TRICK)
	{
		pad->analog[PAD_JUMP] = 255;
		pad->left_y = now / DRIVE_TRICKS % 2 ? -32767 : 0;
		pad->left_x = now / DRIVE_TRICKS % 2 ? 0 : 32767;
	}
}

/* the gamepad of a player who sits in a vehicle */
static void drive_rides(long local, long player, long vehicle, const real *at, unsigned int now, s_pad_state *pad)
{
	bool wheel = driven_by(player) == vehicle;
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	memset(pad->analog, 0, sizeof(pad->analog));
	if (drive_local[local].known)
		drive_local[local].moved = now;		/* it has just got in */
	drive_local[local].known = false;
	drive_local[local].asked = 0;
	drive_frames += wheel;
	drive_fires += wheel && vehicle_barrel_firing(vehicle);
	if (!drive_local[local].heads || now - drive_local[local].heads >= DRIVE_HEADS)
	{
		drive_local[local].heads = marked(now);
		drive_local[local].target = drive_target(player, at, DRIVE_FAR, (now / 1000 + local) % 3);
	}
	if (!vehicle_is_overturned(vehicle) && wheel)
	{
		drive_local[local].out = 0;
		drive_steers(local, vehicle, at, now, pad);
		return;
	}
	/* out of one on its roof, or of another seat than the driver's */
	if (!drive_local[local].out)
		drive_local[local].out = marked(now);
	if (now - drive_local[local].out >= DRIVE_OUT && board_presses(now - drive_local[local].out))
		pad->analog[PAD_USE] = 255;
}

/* the gamepad of a player who drives, or who gets into a vehicle beside it */
static void drive_pad(long local, s_pad_state *pad)
{
	if (!drive_asked)
		return;
	unsigned int now = port_link_test_milliseconds();
	long player = g_local_player_assignments ? g_local_player_assignments->entries[local] : NONE, parent = NONE;
	real at[3];
	long unit = player == NONE ? NONE : player_unit(player & 15, &parent);
	if (unit == NONE || !player_unit_position(player & 15, at) || !voice_player_is_alive(player & 15))
	{
		memset(&drive_local[local], 0, sizeof(drive_local[local]));
		return;
	}
	if (parent != NONE)
	{
		drive_rides(local, player & 15, parent, at, now, pad);
		return;
	}
	drive_local[local].heads = drive_local[local].backs = drive_local[local].out = 0;
	long best = board_nearest(unit, at);
	/* the host has put it there, or a vehicle lies on its roof beside it */
	if ((drive_local[local].known && separation(at, drive_local[local].at) > 2.0f) ||
		(!drive_local[local].asked && best != NONE && vehicle_is_overturned(best)))
		drive_local[local].asked = marked(now);
	drive_local[local].known = true;
	memcpy(drive_local[local].at, at, sizeof(at));
	if (!drive_local[local].asked || now - drive_local[local].asked > DRIVE_ASKS || best == NONE)
	{
		drive_local[local].asked = 0;
		return;
	}
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	memset(pad->analog, 0, sizeof(pad->analog));
	unsigned int asks = now - drive_local[local].asked;
	const byte *object = object_data(best);
	real marker;
	if (vehicle_is_overturned(best))
		board_turns_over(player, asks, pad);
	else if (board_vehicle_is_free(best, object))
		board_takes_seat(local, player, unit, best, board_seat_definition(object, board_seat_of(object, true)), asks, pad, &marker);
	else
		drive_local[local].asked = 0;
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
			real place[3], along[2];
			long slot = drive_vehicle_slot(vehicle, filled, filled_at);
			const byte *object = object_data(vehicle);
			if (!board_vehicle_is_free(vehicle, object) || (filled[slot] == vehicle && now - filled_at[slot] < DRIVE_SAME) ||
				board_speed(vehicle, along) > 0.5f || !board_place(vehicle, board_seat_of(object, true), place) || !objective_put(player, place))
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
		"drove went %.0f, the others' %.0f, the fastest at %.1f a second\n", who, drive_frames / 30, drive_flights / 30, drive_fires / 30,
		jump_way[0], jump_way[1], jump_fastest * 30.0f);
	check(jump_way[0] + jump_way[1] > 0.0f, "this copy saw somebody drive");
	if (leads())
		printf("%sthe host put somebody beside a vehicle %ld times\n", who, drive_puts);
	drive_frames = drive_flights = drive_fires = drive_puts = 0;
	memset(drive_local, 0, sizeof(drive_local));
}

#endif
