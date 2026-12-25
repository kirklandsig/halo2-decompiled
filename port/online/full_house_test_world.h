/* port: the map's own things in the full house: the vehicles, the crates, the
   weapons and grenades that lie about, and the machines (a wheel that turns, a
   gate). full_house_test.cpp includes this file and nothing else does.

   A session gives each such object a number that every copy knows it by
   (s_object's network_entity_index, include/simulation_objects.h), so what
   two copies say of one can be laid side by side. Twice a second each copy
   writes down, for each that it has, where it is, or for a machine how far
   its two motions have come (0 to 1): DIR/NAME-world, a line each: the clock
   all copies share, the number, the object's type, three values, and 0
   for a crate on a rim, else 1; the last line is when it stopped looking, with
   -1 for the number. The players'
   grenades push vehicles and crates about, and nobody gets in: who drives is
   the game test's part.

   With PORT_TEST_SWITCH 1 a player also uses the map's switch (a control: one
   map has one, and it opens a gate, once in a round). The host puts one before
   it, in each game one of the next machine, the first client's in the first; the
   player's own copy turns to it and presses X, and the game does the rest: a
   client's press goes to the host as an event of its own (c_device_touch_event,
   0xa4540), and the host sends back how far the switch's group of machines is
   to go. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_WORLD_H
#define PORT_ONLINE_FULL_HOUSE_TEST_WORLD_H

#include "object_dispatch.h"

enum
{
	WORLD_NOTES = 250000,
	WORLD_EVERY = 500
};

static struct { unsigned int clock; long number; long type; real value[3]; bool on_ground; } world_notes[WORLD_NOTES];
static long world_note_count;
static unsigned int world_seen_until;	/* the shared clock when this copy last looked */

static void world_anew(void)
{
	world_note_count = 0;
	world_seen_until = 0;
}

/* ground within one under a crate's middle, which is its place, and under its
   sides: one on the rim of a pit may tip over */
static bool world_on_ground(long thing, const real *at)
{
	bool all = ground_under(thing, at[0], at[1], at[2], 1.0f);
	for (long side = 0; all && side < 4; side++)
		all = ground_under(thing, at[0] + (side == 0 ? 0.4f : side == 1 ? -0.4f : 0.0f), at[1] + (side == 2 ? 0.4f : side == 3 ? -0.4f : 0.0f), at[2], 1.0f);
	return all;
}

static void world_frame(void)
{
	unsigned int now = port_link_test_shared_milliseconds();
	if (!g_object_headers || (world_seen_until && now - world_seen_until < WORLD_EVERY))
		return;
	world_seen_until = now;
	for (long i = 0; i < g_object_headers->maximum_count && world_note_count < WORLD_NOTES; i++)
	{
		byte *header = g_object_headers->data + i * g_object_headers->size;
		byte *object = *(word *)header ? *(byte **)(header + 8) : NULL;
		if (!object)
			continue;
		long type = object[0xaa], number = *(long *)(object + 0xd4);
		bool machine = type == _object_kind_machine || type == _object_kind_control;
		bool item = type == _object_kind_weapon || type == _object_kind_equipment;
		/* one that hangs on another, or that the session does not know, is left out */
		if (number == NONE || *(long *)(object + 0x14) != NONE ||
			!(machine || item || type == _object_kind_vehicle || type == _object_kind_crate || type == _object_kind_scenery))
			continue;
		world_notes[world_note_count].clock = now;
		world_notes[world_note_count].number = number;
		world_notes[world_note_count].type = type;
		world_notes[world_note_count].on_ground = true;
		if (machine)
		{
			/* s_machine, machine_object_type.cpp */
			world_notes[world_note_count].value[0] = *(real *)(object + 0x134);
			world_notes[world_note_count].value[1] = *(real *)(object + 0x140);
			world_notes[world_note_count].value[2] = 0.0f;
		}
		else
			memcpy(world_notes[world_note_count].value, object + 0x64, sizeof(world_notes[0].value));
		if (type == _object_kind_crate)
			world_notes[world_note_count].on_ground = world_on_ground((long)(((dword)*(word *)header << 16) | (dword)i),
				world_notes[world_note_count].value);
		world_note_count++;
	}
}

static void world_ends(const char *directory)
{
	static char text[(WORLD_NOTES + 1) * 76];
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

bool control_is_usable_from_direction(long control_index, vector3f const *direction);
bool device_can_be_operated(long device_index);
bool voice_player_is_alive(long player_index);

enum
{
	SWITCH_TURN = 700,	/* a player before it looks at it for so long, */
	SWITCH_PRESS = 400,	/* holds X for so long, */
	SWITCH_WAIT = 3000	/* and so long after the press the group has moved */
};
static bool switch_asked;	/* PORT_TEST_SWITCH */
static long switch_presses;	/* by this copy's players in this game, */
static long switch_answers;	/* and those after which the group moved here */
static long switch_moves;	/* how often it went the other way here, whoever pressed */
static struct { unsigned int since; unsigned int pressed; bool pressing; bool done; bool before; } switch_visit[4];
static long switch_was = NONE;

static byte *switch_find(long *control)
{
	for (long i = 0; g_object_headers && i < g_object_headers->maximum_count; i++)
	{
		byte *header = g_object_headers->data + i * g_object_headers->size;
		byte *object = *(word *)header ? *(byte **)(header + 8) : NULL;
		if (!object || object[0xaa] != _object_kind_control || *(long *)(object + 0x13c) == NONE)
			continue;
		*control = (long)(((dword)*(word *)header << 16) | (dword)i);
		return object;
	}
	return NULL;
}

/* which way the switch's group is, by the rule of the switch itself
   (control_activate, 0x11ba50) */
static bool switch_is_on(const byte *control)
{
	return *(real *)(g_device_groups.groups->data + (*(long *)(control + 0x13c) & 0xffff) * 12 + 4) > 0.5f;
}

/* a place on the ground from which a player who looks at the switch can use
   it (player_interaction_consider_control, 0x1516c0: it is within one of the
   eyes, seen from the usable side) */
static bool switch_place(real *place)
{
	long control;
	byte *object = switch_find(&control);
	if (!object || !device_can_be_operated(control))
		return false;
	const real *centre = (const real *)(object + 0x30);
	for (long k = 0; k < 48; k++)
	{
		double angle = (double)(k % 16) * 0.3926991;
		real apart = k < 16 ? 0.6f : k < 32 ? 0.45f : 0.8f;
		vector3f along;
		place[0] = centre[0] + apart * (real)cos(angle);
		place[1] = centre[1] + apart * (real)sin(angle);
		if (!ground_at(place[0], place[1], centre[2] - 0.4f, &place[2]) || place[2] > centre[2] || centre[2] - place[2] > 1.2f)
			continue;
		along.i = centre[0] - place[0];
		along.j = centre[1] - place[1];
		along.k = centre[2] - place[2] - 0.62f;
		if (control_is_usable_from_direction(control, &along) && kill_volume_at(place) == NONE)
			return true;
	}
	return false;
}

/* the gamepad of a player who stands before the switch */
static void switch_pad(long local, s_pad_state *pad)
{
	long player = g_local_player_assignments ? g_local_player_assignments->entries[local] : NONE, control;
	unsigned int now = port_link_test_milliseconds();
	real at[3];
	byte *object = switch_asked ? switch_find(&control) : NULL;
	bool here = object && player != NONE && player_unit_position(player & 15, at) && voice_player_is_alive(player & 15) &&
		separation(at, (const real *)(object + 0x30)) < 1.3f;
	if (switch_visit[local].pressed && object && switch_is_on(object) != switch_visit[local].before)
	{
		switch_answers++;
		switch_visit[local].pressed = 0;
	}
	if (!here)
	{
		switch_visit[local].since = 0;
		switch_visit[local].done = switch_visit[local].pressing = false;
		return;
	}
	if (!switch_visit[local].since)
		switch_visit[local].since = marked(now);
	unsigned int since = now - switch_visit[local].since;
	if (since > SWITCH_TURN + SWITCH_PRESS + SWITCH_WAIT)
		return;		/* and it runs on */
	const real *centre = (const real *)(object + 0x30);
	vector3f along;
	along.i = centre[0] - at[0];
	along.j = centre[1] - at[1];
	along.k = centre[2] - at[2] - 0.62f;
	real length = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
	along.i /= length;
	along.j /= length;
	along.k /= length;
	player_control_point_view(local, &along);
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	memset(pad->analog, 0, sizeof(pad->analog));
	if (since < SWITCH_TURN || since >= SWITCH_TURN + SWITCH_PRESS)
		return;
	if (!switch_visit[local].done)
	{
		switch_visit[local].done = true;
		switch_visit[local].pressed = marked(now);
		switch_visit[local].before = switch_is_on(object);
		switch_presses++;
	}
	pad->analog[2] = 255;		/* X */
}

/* a player of the machine whose turn it is */
static bool switch_takes(long player, long)
{
	s_network_session_player *players = (s_network_session_player *)voice_get_players();
	c_network_game_session *s = session();
	return players && s && s->member_count > 0 && players[player].member_index == (voice_get_member_index() + house_game) % s->member_count;
}

static void switch_frame(void)
{
	long control;
	byte *object = switch_asked ? switch_find(&control) : NULL;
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
