/* port: Records the map's objects for comparison across copies of a full
   house and tests the switch that opens a gate.
   Start at world_frame and world_ends for the records of vehicles, crates,
   loose weapons and grenades, scenery and machines such as a wheel or gate.
   For the switch, start at switch_frame and follow the player's input in
   switch_pad. full_house_test.cpp runs both parts. full_house_plans_test.cpp
   checks the ground under a crate in a made-up world.

   A session gives each such object a number that every copy knows it by
   (replication_entity_index, include/simulation_objects.h), so what two copies say
   of one can be laid side by side. Twice a second each copy writes down a line
   for each free one it knows by number (DIR/NAME-world, with -2, -3 and so on
   for later games): the shared clock, number, type, three values, and 0 for a
   crate without ground under its middle or a side, else 1.
   The values are its place, or a machine's power and position (0 to 1). The
   last line has -1 for the number, and the clock when the copy stopped looking.
   The players' grenades push vehicles and crates about. Nobody gets in here:
   who drives is the part of full_house_test_board.h and _drive.h.

   With PORT_TEST_SWITCH 1 a player also uses the map's switch (a control: one
   map has one, and it opens a gate, once in a round). The host puts a player
   before it, of the first client in the first game and of the next machine in
   each later one. That player's own copy turns to the switch and presses X, and
   the game does the rest: a client's press goes to the host as an event of its
   own (c_device_touch_event, 0xa4540), and the host sends back how far the
   switch's group of machines is to go. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_WORLD_H
#define PORT_ONLINE_FULL_HOUSE_TEST_WORLD_H

#include "devices.h"
#include "object_datum.h"
#include "object_dispatch.h"

enum
{
	WORLD_NOTES = 250000,	/* the room for lines */
	WORLD_BYTES_PER_LINE = 76,	/* space for the formatted fields and newline */
	WORLD_EVERY = 500	/* milliseconds */
};

/* Offsets in the device records defined in machine_object_type.cpp and device_control.cpp. */
enum
{
	MACHINE_POWER = 0x134,
	MACHINE_POSITION = 0x140,
	CONTROL_GROUP = 0x13c		/* the group of machines that a switch moves, or NONE */
};

static struct { unsigned int clock; long number; long type; real value[3]; bool on_ground; } world_notes[WORLD_NOTES];
static long world_note_count;
static unsigned int world_seen_until;	/* the shared clock when this copy last looked */

static void world_anew(void)
{
	world_note_count = 0;
	world_seen_until = 0;
}

/* Return true if the crate has ground within one unit below its centre
   and all four sides. A crate on the rim of a pit may tip over. */
static bool world_on_ground(long thing, const real *at)
{
	static const real offsets[][2] = {
		{0.0f, 0.0f}, {0.4f, 0.0f}, {-0.4f, 0.0f}, {0.0f, 0.4f}, {0.0f, -0.4f}
	};
	for (const auto &offset : offsets)
		if (!ground_below(thing, at[0] + offset[0], at[1] + offset[1], at[2], 1.0f))
			return false;
	return true;
}

/* Return the object and its handle for a live slot, or NULL for an empty slot. */
static const s_object_common_datum *world_object_at(long slot, long *handle)
{
	const s_object_header_datum *header = (const s_object_header_datum *)(g_object_headers->data + slot * g_object_headers->size);
	if (!header->identifier || !header->object)
		return NULL;
	*handle = (long)(((dword)(word)header->identifier << 16) | (dword)slot);
	return header->object;
}

/* one frame in the map: twice a second a line for each object */
static void world_frame(void)
{
	unsigned int now = port_link_test_shared_milliseconds();
	if (!g_object_headers || (world_seen_until && now - world_seen_until < WORLD_EVERY))
		return;
	world_seen_until = now;
	for (long i = 0; i < g_object_headers->maximum_count && world_note_count < WORLD_NOTES; i++)
	{
		long handle;
		const s_object_common_datum *object = world_object_at(i, &handle);
		if (!object)
			continue;
		long type = object->object_type, number = object->replication_entity_index;
		bool machine = type == _object_kind_machine || type == _object_kind_control;
		bool item = type == _object_kind_weapon || type == _object_kind_equipment;
		/* one that hangs on another, or that the session does not know, is left out */
		if (number == NONE || object->parent_index != NONE ||
			!(machine || item || type == _object_kind_vehicle || type == _object_kind_crate || type == _object_kind_scenery))
			continue;
		world_notes[world_note_count].clock = now;
		world_notes[world_note_count].number = number;
		world_notes[world_note_count].type = type;
		world_notes[world_note_count].on_ground = true;
		if (machine)
		{
			world_notes[world_note_count].value[0] = *(const real *)((const byte *)object + MACHINE_POWER);
			world_notes[world_note_count].value[1] = *(const real *)((const byte *)object + MACHINE_POSITION);
			world_notes[world_note_count].value[2] = 0.0f;
		}
		else
			memcpy(world_notes[world_note_count].value, object->position.n, sizeof(world_notes[0].value));
		if (type == _object_kind_crate)
			world_notes[world_note_count].on_ground = world_on_ground(handle, world_notes[world_note_count].value);
		world_note_count++;
	}
}

static void world_ends(const char *directory)
{
	static char text[(WORLD_NOTES + 1) * WORLD_BYTES_PER_LINE];
	int at = 0;
	for (long i = 0; i < world_note_count; i++)
		at += sprintf(text + at, "%u %ld %ld %.3f %.3f %.3f %d\n", world_notes[i].clock, world_notes[i].number, world_notes[i].type,
			world_notes[i].value[0], world_notes[i].value[1], world_notes[i].value[2], world_notes[i].on_ground);
	at += sprintf(text + at, "%u -1 0 0 0 0 0\n", world_seen_until);
	char file[1024];
	path(file, directory, house_file("world"));
	check(world_note_count < WORLD_NOTES && port_link_test_write(file, text, at) == 0, "and where this copy had the map's own things");
}

/* ---- the switch ---- */

enum
{
	/* milliseconds */
	SWITCH_TURN = 700,	/* a player before it looks at it for so long, */
	SWITCH_PRESS = 400,	/* holds X for so long, */
	SWITCH_WAIT = 3000	/* and stands there for so long more, while the group moves */
};
static bool switch_asked;	/* PORT_TEST_SWITCH */
static long switch_presses;	/* by this copy's players in this game, */
static long switch_answers;	/* and those after which the group moved here */
static long switch_moves;	/* how often it went the other way here, whoever pressed */
static struct
{
	unsigned int since;	/* when the player came before the switch, or 0 */
	bool done;		/* it has pressed X since then */
	bool pressed;		/* and the group has not moved yet, */
	bool before;		/* which was so when it pressed (switch_is_on) */
} switch_visit[4];		/* for each local player */
static long switch_was = NONE;	/* switch_is_on in the last frame */

/* Return the device group the switch moves, or NONE if the switch has no group. */
static long switch_group(const s_object_common_datum *control)
{
	return *(const long *)((const byte *)control + CONTROL_GROUP);
}

/* the map's switch: its object's data, and in control its handle; or NULL */
static const s_object_common_datum *switch_find(long *control)
{
	for (long i = 0; g_object_headers && i < g_object_headers->maximum_count; i++)
	{
		long handle;
		const s_object_common_datum *object = world_object_at(i, &handle);
		if (!object || object->object_type != _object_kind_control || switch_group(object) == NONE)
			continue;
		*control = handle;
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
static vector3f switch_direction(const real *centre, const real *at)
{
	vector3f along;
	along.i = centre[0] - at[0];
	along.j = centre[1] - at[1];
	along.k = centre[2] - at[2] - EYES;
	return along;
}

/* Looks for a spot on the ground from which a player can use the switch.
   Returns true if it finds one and puts its coordinates in place.
   The player must face the usable side with the switch within one unit
   of the player's eyes (player_interaction_consider_control, 0x1516c0). */
static bool switch_place(real *place)
{
	long control;
	const s_object_common_datum *object = switch_find(&control);
	if (!object || !device_can_be_operated(control))
		return false;
	const real *centre = object->bounds_center.n;
	static const real radii[] = {0.6f, 0.45f, 0.8f};  /* try the usual reach, then nearer, then farther */
	for (real apart : radii)
	{
		for (long k = 0; k < SEARCH_DIRECTIONS; k++)
		{
			double angle = (double)k * SEARCH_ANGLE;
			place[0] = centre[0] + apart * (real)cos(angle);
			place[1] = centre[1] + apart * (real)sin(angle);
			if (!ground_at(place[0], place[1], centre[2] - 0.4f, &place[2]) || place[2] > centre[2] || centre[2] - place[2] > 1.2f)
				continue;
			vector3f along = switch_direction(centre, place);
			if (control_is_usable_from_direction(control, &along) && kill_volume_at(place) == NONE)
				return true;
		}
	}
	return false;
}

/* the gamepad of a player who stands before the switch */
static void switch_pad(long local, s_pad_state *pad)
{
	long player = house_local_player(local), control;
	unsigned int now = port_link_test_milliseconds();
	real at[3];
	const s_object_common_datum *object = switch_asked ? switch_find(&control) : NULL;
	bool here = object && player != NONE && player_unit_position(player, at) && voice_player_is_alive(player) &&
		separation(at, object->bounds_center.n) < 1.3f;
	if (switch_visit[local].pressed && object && switch_is_on(object) != switch_visit[local].before)
	{
		switch_answers++;
		switch_visit[local].pressed = false;
	}
	if (!here)
	{
		switch_visit[local].since = 0;
		switch_visit[local].done = false;
		return;
	}
	if (!switch_visit[local].since)
		switch_visit[local].since = marked(now);
	unsigned int since = now - switch_visit[local].since;
	if (since > SWITCH_TURN + SWITCH_PRESS + SWITCH_WAIT)
		return;		/* and it runs on */
	vector3f along = switch_direction(object->bounds_center.n, at);
	real length = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
	along.i /= length;
	along.j /= length;
	along.k /= length;
	player_control_point_view(local, &along);
	reset_analog_controls(pad);
	if (since < SWITCH_TURN || since >= SWITCH_TURN + SWITCH_PRESS)
		return;
	if (!switch_visit[local].done)
	{
		switch_visit[local].done = true;
		switch_visit[local].pressed = true;
		switch_visit[local].before = switch_is_on(object);
		switch_presses++;
	}
	pad->analog[PAD_USE] = 255;
}

/* for objective_put_somebody: a player of the machine whose turn it is */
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
	long control;
	const s_object_common_datum *object = switch_asked ? switch_find(&control) : NULL;
	if (!object)
		return;
	long on = switch_is_on(object);
	switch_moves += switch_was != NONE && on != switch_was;
	switch_was = on;
	static unsigned int last;
	real place[3];
	if (!leads() || port_link_test_milliseconds() - last < SWITCH_TURN + SWITCH_PRESS + SWITCH_WAIT + 1000)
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
