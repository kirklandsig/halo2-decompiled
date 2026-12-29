/* port: Test the switch that opens a gate in a full house game.
   Start at switch_frame for the host's choice of player and switch_pad
   for that player's input. full_house_test.cpp includes this file after
   full_house_test_board.h (EYES, marked, reset_analog_controls) and
   full_house_test_objective.h (SEARCH_DIRECTIONS, objective_put_somebody),
   whose names it uses.

   With PORT_TEST_SWITCH 1 a player also uses the map's switch (a control: one
   map has one, and it opens a gate, once in a round). The host puts a player
   before it, of the first client in the first game and of the next machine in
   each later one. That player's own copy turns to the switch and presses X, and
   the game does the rest: a client's press goes to the host as an event of its
   own (c_device_touch_event, 0xa4540), and the host sends back how far the
   switch's group of machines is to go. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_SWITCH_H
#define PORT_ONLINE_FULL_HOUSE_TEST_SWITCH_H

#include "devices.h"
#include "full_house_test_world.h"	/* world_object_at */

enum
{
	CONTROL_GROUP = 0x13c,	/* offset of the machine group index in device_control.cpp */

	/* milliseconds */
	SWITCH_TURN = 700,	/* a player before it looks at it for so long, */
	SWITCH_PRESS = 400,	/* holds X for so long, */
	SWITCH_WAIT = 3000,	/* and stands there for so long more, while the group moves */
	SWITCH_VISIT_MS = SWITCH_TURN + SWITCH_PRESS + SWITCH_WAIT,
	SWITCH_RETRY_MS = SWITCH_VISIT_MS + 1000	/* one second beyond the visit time between attempts */
};
static const real SWITCH_VISIT_DISTANCE = 1.3f;	/* from the player's position to the center of the switch */
static const real SWITCH_GROUND_OFFSET = 0.4f;	/* look for ground this far below the center */
static const real SWITCH_MAX_HEIGHT = 1.2f;	/* above the ground at the player's feet */

static bool switch_asked;	/* PORT_TEST_SWITCH */
static long switch_presses;	/* by this copy's players since the last switch report or the start of the test, */
static long switch_answers;	/* and those after which the group moved here */
static long switch_moves;	/* how often it went the other way here, whoever pressed */
static struct
{
	unsigned int since;	/* when the player came before the switch, or 0 */
	bool pressed_this_visit;
	bool awaiting_response;	/* the group may move after the player leaves */
	bool before;		/* what switch_is_on gave when it pressed */
} switch_visit[k_local_player_limit];		/* for each local player */
static long switch_was = NONE;	/* switch_is_on in the last frame */

/* Return the device group the switch moves, or NONE if the switch has no group. */
static long switch_group(const s_object_common_datum *control)
{
	return *(const long *)((const byte *)control + CONTROL_GROUP);
}

/* Return the first switch with a group, or NULL if there is none.
   Store its handle in control_handle if requested. */
static const s_object_common_datum *switch_find(long *control_handle)
{
	for (long i = 0; g_object_headers && i < g_object_headers->maximum_count; i++)
	{
		long handle;
		const s_object_common_datum *object = world_object_at(i, &handle);
		if (!object || object->object_type != _object_kind_control || switch_group(object) == NONE)
			continue;
		if (control_handle)
			*control_handle = handle;
		return object;
	}
	return NULL;
}

/* Returns true when the switch's group has a target value above 0.5.
   The switch itself uses this rule (control_activate, 0x11ba50). */
static bool switch_is_on(const s_object_common_datum *control)
{
	return DEVICE_GROUP_GET(switch_group(control))->value > 0.5f;
}

/* Give the vector from the player's eyes to the switch, at its actual length. */
static vector3f switch_direction(const real *switch_center, const real *at)
{
	vector3f along;
	along.i = switch_center[0] - at[0];
	along.j = switch_center[1] - at[1];
	along.k = switch_center[2] - at[2] - EYES;
	return along;
}

/* Looks for a spot on the ground from which a player can use the switch.
   Returns true if it finds one and puts its coordinates in place.
   The place is on the side from which the switch can be used and outside any
   region that kills a player. To use the switch the player must also aim at it:
   a line of one unit from the eyes must reach its bounding sphere
   (player_interaction_consider_control, 0x1516c0). This function does not test
   that distance. It only tries places near the switch. */
static bool switch_place(real *place)
{
	long control_handle;
	const s_object_common_datum *object = switch_find(&control_handle);
	if (!object || !device_can_be_operated(control_handle))
		return false;
	const real *switch_center = object->bounds_center.n;
	static const real radii[] = {0.6f, 0.45f, 0.8f};  /* try the usual reach, then nearer, then farther */
	for (real apart : radii)
	{
		for (long k = 0; k < SEARCH_DIRECTIONS; k++)
		{
			double angle = (double)k * SEARCH_ANGLE;
			place[0] = switch_center[0] + apart * (real)cos(angle);
			place[1] = switch_center[1] + apart * (real)sin(angle);
			if (!ground_at(place[0], place[1], switch_center[2] - SWITCH_GROUND_OFFSET, &place[2]) ||
				place[2] > switch_center[2] || switch_center[2] - place[2] > SWITCH_MAX_HEIGHT)
				continue;
			vector3f along = switch_direction(switch_center, place);
			if (control_is_usable_from_direction(control_handle, &along) && kill_volume_at(place) == NONE)
				return true;
		}
	}
	return false;
}

/* Sets the gamepad of a local player who stands before the switch: turns the
   view to it, holds X once a visit and stands still until the visit is over.
   Leaves the gamepad alone for any other player and after the visit.
   Also counts an answer when the group has moved since the player's press, even
   if the player has left. */
static void switch_pad(long local, s_pad_state *pad)
{
	auto &visit = switch_visit[local];
	long player = house_local_player(local);
	unsigned int now = port_link_test_milliseconds();
	real at[3];
	const s_object_common_datum *object = switch_asked ? switch_find(NULL) : NULL;
	bool here = object && player != NONE && player_unit_position(player, at) && voice_player_is_alive(player) &&
		separation(at, object->bounds_center.n) < SWITCH_VISIT_DISTANCE;
	if (visit.awaiting_response && object && switch_is_on(object) != visit.before)
	{
		switch_answers++;
		visit.awaiting_response = false;
	}
	if (!here)
	{
		visit.since = 0;
		visit.pressed_this_visit = false;
		return;
	}
	if (!visit.since)
		visit.since = marked(now);
	unsigned int elapsed = now - visit.since;
	if (elapsed > SWITCH_VISIT_MS)
		return;		/* and it runs on */
	vector3f along = switch_direction(object->bounds_center.n, at);
	/* Keep aiming even at distances below the cutoff in normalize_aim. */
	real length = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
	along.i /= length;
	along.j /= length;
	along.k /= length;
	player_control_point_view(local, &along);
	reset_analog_controls(pad);
	if (elapsed < SWITCH_TURN || elapsed >= SWITCH_TURN + SWITCH_PRESS)
		return;
	if (!visit.pressed_this_visit)
	{
		visit.pressed_this_visit = true;
		visit.awaiting_response = true;
		visit.before = switch_is_on(object);
		switch_presses++;
	}
	pad->analog[PAD_USE] = 255;
}

/* Returns true for a player of the machine whose turn it is: the one after the
   host in the first game, and the next one in each later game.
   objective_put_somebody calls it for each player it considers. */
static bool switch_takes(long player, long)
{
	s_network_session_player *players = (s_network_session_player *)voice_get_players();
	c_network_game_session *s = session();
	return players && s && s->member_count > 0 && players[player].member_index == (voice_get_host_member() + house_game) % s->member_count;
}

/* one frame in the map: whether the group went the other way, and on the host
   the next player before the switch */
static void switch_frame(void)
{
	const s_object_common_datum *object = switch_asked ? switch_find(NULL) : NULL;
	if (!object)
		return;
	long on = switch_is_on(object);
	switch_moves += switch_was != NONE && on != switch_was;
	switch_was = on;
	static unsigned int last;
	real place[3];
	if (!leads() || port_link_test_milliseconds() - last < SWITCH_RETRY_MS)
		return;
	last = port_link_test_milliseconds();
	if (switch_place(place))
		objective_put_somebody(place, switch_takes, 0);
}

static void switch_ends(void)
{
	if (!switch_asked)
		return;
	printf("%sthe switch: this copy's players pressed it %ld times, the group went the other way after %ld of them; here it did so %ld times in all\n",
		who, switch_presses, switch_answers, switch_moves);
	check(switch_moves > 0, "the machines of the map's switch went the other way here");
	check(switch_answers == switch_presses, "and did so after each press of a player of this copy");
	switch_presses = switch_answers = switch_moves = 0;
	switch_was = NONE;
	memset(switch_visit, 0, sizeof(switch_visit));
}

#endif
