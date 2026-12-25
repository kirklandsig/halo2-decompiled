/* port: what a game is about beside the fighting, in the full house: the
   ball, the hill, the flags, the bomb, the territories and the juggernaut
   (PORT_TEST_VARIANT, the types of the game's own default variants).
   full_house_test.cpp includes this file and nothing else does.

   Players who only run about never carry a flag home. So the host puts one
   of them where the game's kind wants a player, again and again: at a ball
   or a flag that lies free, and who carries one at the place it goes to; on
   the hill; in a territory; before the juggernaut. The rest is the game's:
   every copy's gamepads stand still there, hold X for something to take or
   turn to the juggernaut and fire, and the game's own rules say who has it,
   what it counts and when it goes home. A move of another machine's player
   holds only when it is longer than 3 (README.md), so who stands nearer is
   not taken.

   Every copy writes down what its own game says, each time it changes
   (DIR/NAME-objective, a line each: the clock all copies share, the game
   time, what it is, and its value; the last line is when it stopped looking,
   with -1 for what it is): the players' and the teams' scores, who
   carries each thing and what has become of it, which hill it is and who is
   on it, who holds each territory, and who the juggernauts are. The script
   lays the others' lists over the leader's (who writes NAME-leads). When
   somebody leaves or comes back, the lists begin anew after it: a copy that
   joins the running game has to know all of it too, and nobody may have
   lost points. DIR/NAME-lies has, twice a second, where each ball, flag or
   bomb lies that nobody carries (the clock, the thing, its place, and
   whether there is ground under it). */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_OBJECTIVE_H
#define PORT_ONLINE_FULL_HOUSE_TEST_OBJECTIVE_H

#include "game_engine_markers.h"
#include "engine_object_definition.h"

short game_engine_find_team_designator(long team);
long game_engine_round_ticks_remaining(bool flag);	/* the time left, in ticks */

enum
{
	KIND_SLAYER = 0,
	KIND_BALL = 1,
	KIND_JUGGERNAUT = 2,
	KIND_HILL = 3,
	KIND_FLAG = 4,
	KIND_BOMB = 5,
	KIND_TERRITORIES = 6,
	KINDS = 7,

	NOTES = 20000,
	NOTE_PLAYER_SCORE = 0,		/* and one for each player */
	NOTE_TEAM_SCORE = 16,		/* and one for each team */
	NOTE_CARRIER = 24,		/* and one for each thing: the player, -1 when it lies free, -2 when there is none */
	NOTE_THING = 33,		/* and one for each: 1 away from home, 2 planted */
	NOTE_HILL = 42,
	NOTE_ON_THE_HILL = 43,		/* a bit for each player */
	NOTE_JUGGERNAUTS = 44,		/* a bit for each player */
	NOTE_HOLDER = 45,		/* and one for each territory: the player, or -1 */
	NOTE_KEYS = 53,

	THINGS = 9,
	LIES = 8000,			/* places written down of things that nobody carries */
	OBJECTIVE_EVERY = 1500,		/* the host looks for somebody to put so often */
	OBJECTIVE_LIE = 5000,		/* every second thing that falls is left alone for so long */
	OBJECTIVE_REST = 8000,		/* and leaves who was put alone for so long */
	OBJECTIVE_STILL = 9000,		/* who stands still for the kind's sake does so for so long at most, */
	OBJECTIVE_RUN = 4000,		/* and runs for so long before the next time */
	OBJECTIVE_CARRY = 5000		/* who took a thing fires no shot for so long: a trigger lets it go */
};
static const real OBJECTIVE_REACH = 1.0f;	/* a thing so near is reached for */
static const real OBJECTIVE_FAR = 4.0f;		/* a move must be longer than 3 */
static const real OBJECTIVE_DUEL = 6.0f;	/* an opponent so near is fought */
static const real OBJECTIVE_AWAY = 1.0f;	/* once the time is up nobody stays so near to where a flag is fought for */

/* where these lie in the engine's globals (g_multiplayer_match_state): the list
   of things (include/game_engine_shared_rules.h), the state of the kind (+0xfc:
   hill_and_territories.cpp's s_hill_state and s_territories_state,
   juggernaut.cpp) and the teams' slots */
struct s_objective_thing
{
	long object;
	short slot;
	short unused;
	long carried_by;
	long carrier;
};

static long objective_kind;			/* PORT_TEST_VARIANT */
static const long objective_engines[KINDS] = {2, 3, 7, 4, 1, 9, 8};	/* and the engine's number for it */
static bool objective_teams;			/* a kind that is played by teams */
static bool objective_in_rounds;	/* the variant is played in rounds */
static bool objective_ready_made;		/* one of the menu's own variants: in slayer too players look for a fight */
static long objective_was[NOTE_KEYS];
static bool objective_known[NOTE_KEYS];
static struct { unsigned int clock; long game_time; long key; long value; } objective_notes[NOTES];
static long objective_note_count;
static long objective_rounds[8];		/* a team's points in the rounds before this one: each begins at 0 */
static struct { unsigned int clock; long slot; point3f at; bool on_ground; } objective_lies[LIES];
static long objective_lie_count;
static long objective_puts;			/* how often the host put somebody */
static long objective_taken;			/* how often somebody took a thing, by this copy's game */
static unsigned int objective_seen_until;	/* the shared clock at the last frame this copy looked at */
static long objective_engine;			/* the kind this copy's game played, */
static long objective_members[2];		/* and the players it had in the first two teams, in the last frame */
static unsigned int objective_put_at[PLAYERS];
static unsigned int objective_still_from[4];
static unsigned int objective_carries_from[4];

static byte *objective_state(void)
{
	return (byte *)g_multiplayer_match_state + 0xfc;
}

/* whether there is more to this game than to run about */
static bool objective_looks(void)
{
	return objective_kind != KIND_SLAYER || objective_ready_made;
}

static bool objective_carries_things(void)
{
	return objective_kind == KIND_BALL || objective_kind == KIND_FLAG || objective_kind == KIND_BOMB;
}

static long objective_things(s_objective_thing **things)
{
	*things = (s_objective_thing *)((byte *)g_multiplayer_match_state + 0xc1c);
	long count = *(long *)((byte *)g_multiplayer_match_state + 0xc18);
	return count < 0 ? 0 : count > 8 ? 8 : count;
}

static long objective_team(long player)
{
	byte *datum = datum_get_absolute_inlined(g_player_records, player);
	return datum ? *(char *)(datum + 0xc0) : NONE;
}

static bool objective_marker(long marker, real *place)
{
	if (marker < 0 || !g_scenario || marker >= g_scenario->marker_count)
		return false;
	place[0] = g_scenario->marker_entries[marker].position.x;
	place[1] = g_scenario->marker_entries[marker].position.y;
	place[2] = g_scenario->marker_entries[marker].position.z;
	return true;
}

/* whether a thing that somebody lost is left alone: every second one lies
   for a while, so that the copies can be compared about its place */
static struct { bool free; long falls; unsigned int since; } objective_fallen[THINGS];

static void objective_watch_falls(const s_objective_thing *things, long count)
{
	for (long i = 0; i < count; i++)
	{
		long slot = things[i].slot;
		if (slot < 0 || slot >= THINGS)
			continue;
		bool free = things[i].carrier == NONE && (objective_kind == KIND_BALL || g_ctf_objective_table->flags[slot] & 1);
		if (free && !objective_fallen[slot].free)
		{
			objective_fallen[slot].since = port_link_test_milliseconds();
			objective_fallen[slot].falls++;
		}
		objective_fallen[slot].free = free;
	}
}

static bool objective_left_alone(const s_objective_thing *thing)
{
	return thing->slot >= 0 && thing->slot < THINGS && objective_fallen[thing->slot].free && objective_fallen[thing->slot].falls % 2 &&
		port_link_test_milliseconds() - objective_fallen[thing->slot].since < OBJECTIVE_LIE;
}

/* in some variants a flag counts only while one's own is at home (0x2403b0).
   There one flag is in play at a time: with both on the way neither gets
   home, and nobody ever has a point. The others are let go and lie until the
   game takes them home */
static bool objective_waits(const s_objective_thing *things, long count, long which)
{
	static long in_play;
	if (objective_kind != KIND_FLAG || count < 2 || !(*(dword *)((byte *)g_current_game + 0x22c) & 8))
		return false;
	bool away[THINGS + 1] = {false};
	long first = NONE;
	for (long i = 0; i < count && i < THINGS; i++)
	{
		away[i] = things[i].carrier != NONE || things[i].slot >= 0 && things[i].slot < THINGS && g_ctf_objective_table->flags[things[i].slot] & 1;
		if (away[i] && first == NONE)
			first = i;
	}
	if (in_play >= count || !away[in_play])
		in_play = first != NONE ? first : (long)(port_link_test_shared_milliseconds() / 10000 % count);
	return which != in_play;
}

/* whether the kind's rules let the player take the thing (the flag game's
   can_pick_up_objective, 0x241520): any ball, another team's flag, its own
   team's bomb while it is not planted; the ninth slot's is everybody's */
static bool objective_may_take(long player, const s_objective_thing *thing)
{
	if (objective_kind == KIND_BALL || thing->slot == 8)
		return !(objective_kind == KIND_BOMB && g_ctf_objective_table->flags[8] & 2);
	if (thing->slot < 0 || thing->slot > 8)
		return false;
	bool own = thing->slot == objective_team(player);
	return objective_kind == KIND_FLAG ? !own : own && !(g_ctf_objective_table->flags[thing->slot] & 2);
}

/* where the player has to take what it carries: a flag to its own team's
   place, a bomb to another team's; for the one flag that is nobody's the
   host tries both */
static bool objective_goal(long player, real *place, bool another)
{
	long own = game_engine_find_team_designator(objective_team(player));
	if (objective_kind == KIND_FLAG && !another)
		return own >= 0 && own < THINGS && objective_marker(g_ctf_objective_table->b[own], place);
	if (objective_kind == KIND_BOMB || objective_kind == KIND_FLAG)
		for (long i = 0; i < 8; i++)
		{
			long team = (short)g_multiplayer_match_state->name.c[i];
			if (i != own && team != NONE && (g_multiplayer_match_state->playing_teams >> team & 1) && objective_marker(g_ctf_objective_table->b[i], place))
				return true;
		}
	return false;
}

/* the game's (or the round's) last seconds. A flag or a bomb that is
   carried, fought over or armed holds the clock at its last five seconds
   (ctf_update_overtime_eligibility 0x2431a0, get_round_ticks_remaining
   0x241320), and it is fought over while a player who could take it is near, at
   its home too (ctf_has_eligible_player_nearby 0x244300; how near is in the
   map's own table). So nobody takes one any more, who has one drops it, all
   stand still, and the host moves away who stands too near */
static bool objective_time_is_up(void)
{
	long limit = scene == SCENE_WHOLE ? port_link_test_setting_number("PORT_TEST_TIME_LIMIT", -1) : -1;
	return limit > 0 && g_game_time_globals && g_multiplayer_match_state && g_current_game && g_multiplayer_match_state->engine_index > 0 && game_engine_round_ticks_remaining(false) <= 5 * 30;
}

/* the thing a player at a place fights for, or NONE */
static long objective_fights(long player, const real *at, real margin, real *apart)
{
	s_objective_thing *things;
	long count = objective_things(&things);
	real radius = mp_globals_block()->constants->pickup_radius;
	for (long i = 0; i < count; i++)
	{
		if (things[i].carrier != NONE || !object_data(things[i].object) || !objective_may_take(player, &things[i]))
			continue;
		point3f place;
		object_get_world_position(things[i].object, &place);
		real there[3] = {place.x, place.y, place.z};
		if (separation(at, there) >= radius + margin)
			continue;
		if (apart)
			*apart = separation(at, there) / radius;
		return i;
	}
	return NONE;
}

/* what holds the clock, for the output */
static void objective_says_what_holds(void)
{
	s_objective_thing *things;
	long count = objective_carries_things() ? objective_things(&things) : 0;
	real at[3], apart;
	printf("%sthe last five seconds, %ld ticks left:", who, game_engine_round_ticks_remaining(false));
	for (long i = 0; i < count; i++)
		if (objective_kind != KIND_BALL && things[i].slot >= 0 && things[i].slot < THINGS)
			printf(" thing %d %s (%x), carried by %ld;", things[i].slot, g_ctf_objective_table->flags[things[i].slot] & 1 ? "away" : "at home",
				g_ctf_objective_table->flags[things[i].slot], things[i].carrier == NONE ? -1L : things[i].carrier & 15);
	for (long i = 0; count && objective_kind != KIND_BALL && i < PLAYERS; i++)
		if (player_unit_position(i, at) && objective_fights(i, at, 0.0f, &apart) != NONE)
			printf(" player %ld is at %.2f of the reach of thing %d;", i, apart, things[objective_fights(i, at, 0.0f, NULL)].slot);
	printf("\n");
}

static long objective_territories(void)
{
	long count = *(short *)(objective_state() + 0x114);
	return count < 0 ? 0 : count > 8 ? 8 : count;
}

static long objective_holder(long territory)
{
	long holder = ((long *)(objective_state() + 0x70))[territory];
	return holder == NONE ? NONE : holder & 15;
}

/* a clear line from one player's eyes to another's body */
static bool objective_sees(const real *at, const real *there, vector3f *along)
{
	point3f eyes;
	eyes.x = at[0];
	eyes.y = at[1];
	eyes.z = at[2] + 0.62f;
	along->i = there[0] - eyes.x;
	along->j = there[1] - eyes.y;
	along->k = there[2] + 0.4f - eyes.z;
	s_ray_hit what;
	return !collision_ray(SHOT_RAY, &eyes, along, NONE, NONE, NULL, &what) || what.type != 1;
}

/* whether two players are to fight: in slayer all, but for one's own team;
   else the juggernaut and everybody */
static bool objective_opponents(long player, long other)
{
	if (objective_kind == KIND_SLAYER)
		return player != other && !(objective_teams && objective_team(player) == objective_team(other));
	dword juggernauts = *(word *)objective_state();
	return player != other && ((juggernauts >> player | juggernauts >> other) & 1);
}

/* these kinds go by kills, and players who shoot as they run hit nobody: a
   player turns to the nearest opponent in sight, and they fire until one is
   dead. True while it does */
static bool objective_duel(long local, long player, const real *at, unsigned int now, s_pad_state *pad)
{
	real there[3], best = OBJECTIVE_DUEL;
	vector3f along, facing;
	for (long i = 0; i < PLAYERS; i++)
	{
		if (!objective_opponents(player, i) || !player_unit_position(i, there))
			continue;
		real apart = separation(at, there);
		if (apart >= best || apart < 0.05f || !objective_sees(at, there, &along))
			continue;
		best = apart;
		facing = along;
	}
	if (best >= OBJECTIVE_DUEL)
		return false;
	real length = sqrtf(facing.i * facing.i + facing.j * facing.j + facing.k * facing.k);
	facing.i /= length;
	facing.j /= length;
	facing.k /= length;
	player_control_point_view(local, &facing);
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	memset(pad->analog, 0, sizeof(pad->analog));
	if (now % 1000 < 800)
		pad->analog[best < 0.9f ? 1 : 7] = 255;	/* a blow, or fire */
	return true;
}

/* ---- the gamepads: who has something to do at its place stands still ---- */

static void objective_pad(long local, unsigned int now, s_pad_state *pad)
{
	long player = g_local_player_assignments ? g_local_player_assignments->entries[local] : NONE;
	real at[3], there[3];
	if (!objective_looks() || player == NONE || !player_unit_position(player & 15, at))
	{
		objective_still_from[local] = 0;
		return;
	}
	player &= 15;
	if (objective_kind == KIND_JUGGERNAUT || objective_kind == KIND_SLAYER)
	{
		objective_duel(local, player, at, now, pad);
		return;
	}
	bool still = false, take = false;
	if (objective_carries_things())
	{
		s_objective_thing *things;
		long count = objective_things(&things), carried = NONE;
		for (long i = 0; i < count; i++)
			if (things[i].carrier != NONE && (things[i].carrier & 15) == player)
				carried = i;
		if (objective_kind != KIND_BALL && objective_time_is_up())
		{
			pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
			memset(pad->analog, 0, sizeof(pad->analog));
			/* two who each have the other's flag wait for ever: it is let go,
			   which a trigger does (0x14f820), not Y */
			if (carried != NONE && now % 1000 < 300)
				pad->analog[7] = 255;
			return;
		}
		if (carried == NONE)
			objective_carries_from[local] = 0;
		else if (!objective_carries_from[local])
			objective_carries_from[local] = marked(now);
		if (carried == NONE)
		{
			for (long i = 0; i < count; i++)
			{
				if (things[i].carrier != NONE || !object_data(things[i].object) || !objective_may_take(player, &things[i]) ||
					objective_left_alone(&things[i]) || objective_waits(things, count, i))
					continue;
				point3f place;
				object_get_world_position(things[i].object, &place);
				there[0] = place.x;
				there[1] = place.y;
				there[2] = place.z;
				take = take || separation(at, there) < OBJECTIVE_REACH;
			}
			still = take;
		}
		else if (objective_waits(things, count, carried))
		{
			pad->analog[7] = now % 1000 < 300 ? 255 : 0;	/* a trigger lets it go */
			return;
		}
		else if (objective_kind == KIND_BOMB)
			still = objective_goal(player, there, false) && separation(at, there) < OBJECTIVE_REACH;
		if (carried != NONE && now - objective_carries_from[local] < OBJECTIVE_CARRY)
			pad->analog[1] = pad->analog[6] = pad->analog[7] = 0;
	}
	else if (objective_kind == KIND_HILL)
		still = (*(word *)(objective_state() + 0x1a8) >> player & 1) != 0;
	else
	{
		long territory = *(char *)(objective_state() + 0x90 + player * 8 + 5);
		still = territory >= 0 && territory < objective_territories() && objective_holder(territory) != player;
	}
	if (still && !objective_still_from[local])
		objective_still_from[local] = marked(now);
	unsigned int since = objective_still_from[local] ? now - objective_still_from[local] : 0;
	if (since >= OBJECTIVE_STILL + OBJECTIVE_RUN || (!still && since < OBJECTIVE_STILL))
		objective_still_from[local] = 0;
	if (!still || since >= OBJECTIVE_STILL)
		return;
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	memset(pad->analog, 0, sizeof(pad->analog));
	if (take && now % 1700 < 1500)
		pad->analog[2] = 255;			/* X, by a player that lives */
}

/* ---- the host puts somebody where the kind wants a player ---- */

static bool objective_put(long player, const real *target)
{
	long parent = NONE, unit = player_unit(player, &parent);
	real at[3], ground = target[2];
	if (unit == NONE || parent != NONE || !player_unit_position(player, at) || separation(at, target) < OBJECTIVE_FAR)
		return false;
	point3f place;
	place.x = target[0];
	place.y = target[1];
	place.z = (ground_at(target[0], target[1], target[2] + 0.7f, &ground) && fabsf(ground - target[2]) < 1.5f ? ground : target[2]) + 0.1f;
	vector3f forward;
	real across = sqrtf((target[0] - at[0]) * (target[0] - at[0]) + (target[1] - at[1]) * (target[1] - at[1]));
	forward.i = across > 0.1f ? (target[0] - at[0]) / across : 1.0f;
	forward.j = across > 0.1f ? (target[1] - at[1]) / across : 0.0f;
	forward.k = 0.0f;
	object_detach_by_type(unit);
	object_set_position_and_axes(unit, &place, &forward, g_real_math_up3d, NULL, false);
	objective_put_at[player] = marked(port_link_test_milliseconds());
	objective_puts++;
	return true;
}

static bool objective_takes_duel(long player, long what)
{
	return objective_opponents(player, what);
}

/* the next player, after the one before, whom the test takes; the turn goes
   round, so every machine's players get theirs */
static void objective_put_somebody(const real *target, bool (*takes)(long player, long what), long what)
{
	static long last;
	unsigned int now = port_link_test_milliseconds();
	for (long k = 1; k <= PLAYERS; k++)
	{
		long player = (last + k) % PLAYERS;
		if (objective_put_at[player] && now - objective_put_at[player] < (takes == objective_takes_duel ? OBJECTIVE_REST / 2 : OBJECTIVE_REST))
			continue;
		if (takes && !takes(player, what))
			continue;
		if (objective_put(player, target))
		{
			last = player;
			return;
		}
	}
}

static bool objective_takes_thing(long player, long what)
{
	s_objective_thing *things;
	long count = objective_things(&things);
	for (long i = 0; i < count; i++)
		if (things[i].carrier != NONE && (things[i].carrier & 15) == player)
			return false;
	return what < count && objective_may_take(player, &things[what]);
}

/* a place on the ground so far from another, and not much higher or lower, in
   sight of it and not in a place that kills */
static bool objective_in_sight(const real *middle, long turn, real apart, real height, real *place)
{
	for (long k = 0; k < 16; k++)
	{
		double angle = (double)((turn * 5 + k) % 16) * 0.3926991;
		vector3f along;
		place[0] = middle[0] + apart * (real)cos(angle);
		place[1] = middle[1] + apart * (real)sin(angle);
		if (ground_at(place[0], place[1], middle[2] + height, &place[2]) && fabsf(place[2] - middle[2]) < height &&
			kill_volume_at(place) == NONE && objective_sees(place, middle, &along))
			return true;
	}
	return false;
}

/* a place beside another; where it is narrow, nearer */
static bool objective_beside(const real *middle, long turn, real *place)
{
	return objective_in_sight(middle, turn, 2.5f, 0.6f, place) || objective_in_sight(middle, turn, 1.2f, 0.6f, place);
}

/* the time is up: who is so near that the flag is fought for goes to one of
   the map's marked places where nothing is */
static void objective_nobody_fights(void)
{
	real at[3], place[3], other[3];
	for (long player = 0; player < PLAYERS; player++)
	{
		if (!player_unit_position(player, at) || objective_fights(player, at, OBJECTIVE_AWAY, NULL) == NONE)
			continue;
		for (long k = 0; k < g_scenario->marker_count; k++)
		{
			bool free = objective_marker((player * 7 + k) % g_scenario->marker_count, place) &&
				ground_at(place[0], place[1], place[2] + 0.7f, &place[2]) && kill_volume_at(place) == NONE &&
				objective_fights(player, place, 2.0f * OBJECTIVE_AWAY, NULL) == NONE;
			for (long i = 0; free && i < PLAYERS; i++)
				free = i == player || !player_unit_position(i, other) || separation(place, other) > 1.0f;
			if (free && objective_put(player, place))
				break;
		}
	}
}

static bool objective_takes_territory(long player, long what)
{
	return objective_holder(what) == NONE || objective_team(objective_holder(what)) != objective_team(player);
}

static void objective_host_frame(void)
{
	static unsigned int last;
	static long turn;
	unsigned int now = port_link_test_milliseconds();
	real place[3];
	if (now - last < OBJECTIVE_EVERY || !objective_looks())
		return;
	last = now;
	turn++;
	if (objective_carries_things() && objective_kind != KIND_BALL && objective_time_is_up())
		objective_nobody_fights();
	else if (objective_carries_things())
	{
		s_objective_thing *things;
		long count = objective_things(&things);
		for (long i = 0; i < count; i++)
		{
			if (things[i].carrier != NONE)
			{
				/* not at once: every copy is to see it carried */
				long player = things[i].carrier & 15;
				if (now - objective_put_at[player] >= 2500 && objective_goal(player, place, objective_kind == KIND_FLAG && things[i].slot == 8 && turn % 4 >= 2))
					objective_put(player, place);
			}
			else if (object_data(things[i].object) && !objective_left_alone(&things[i]) && !objective_waits(things, count, i))
			{
				point3f at;
				object_get_world_position(things[i].object, &at);
				place[0] = at.x;
				place[1] = at.y;
				place[2] = at.z;
				objective_put_somebody(place, objective_takes_thing, i);
			}
		}
	}
	else if (objective_kind == KIND_JUGGERNAUT)
	{
		real middle[3];
		for (long i = 0; turn % 2 == 0 && i < PLAYERS; i++)
			if ((*(word *)objective_state() >> i & 1) && player_unit_position(i, middle) && objective_beside(middle, turn, place))
				objective_put_somebody(place, objective_takes_duel, i);
	}
	else if (objective_kind == KIND_SLAYER)
	{
		real middle[3];
		if (turn % 2 == 0 && player_unit_position(turn / 2 % PLAYERS, middle) && objective_beside(middle, turn, place))
			objective_put_somebody(place, objective_takes_duel, turn / 2 % PLAYERS);
	}
	else if (objective_kind == KIND_HILL)
	{
		/* its middle (s_hill_polygon); one at a time, or it is contested without end */
		const real *middle = (const real *)(objective_state() + 0x164);
		if (turn % 4 == 0)
			objective_put_somebody(middle, NULL, 0);
	}
	else
	{
		long count = objective_territories(), territory = count ? turn % count : 0;
		if (count && objective_marker(((short *)(objective_state() + 0x60))[territory], place))
			objective_put_somebody(place, objective_takes_territory, territory);
	}
}

/* ---- what this copy's game says ---- */

static void objective_note(long key, long value)
{
	if (objective_known[key] && objective_was[key] == value)
		return;
	if (key >= NOTE_CARRIER && key < NOTE_THING && value >= 0)
		objective_taken++;
	/* a new round begins at 0; without rounds a team is at 0 again when one of its own kills itself */
	if (key >= NOTE_TEAM_SCORE && key < NOTE_CARRIER && value == 0 && objective_known[key] && objective_in_rounds)
		objective_rounds[key - NOTE_TEAM_SCORE] += objective_was[key];
	objective_known[key] = true;
	objective_was[key] = value;
	if (objective_note_count >= NOTES)
		return;
	objective_notes[objective_note_count].clock = port_link_test_shared_milliseconds();
	objective_notes[objective_note_count].game_time = g_game_time_globals ? g_game_time_globals->game_time : NONE;
	objective_notes[objective_note_count].key = key;
	objective_notes[objective_note_count++].value = value;
}

/* whether there is ground so far under a thing, which is not in its own way:
   from the thing itself down, since a ledge that it falls past is above it
   (ground_at looks from one above) */
static bool ground_under(long thing, real x, real y, real z, real depth)
{
	point3f from;
	vector3f down;
	from.x = x;
	from.y = y;
	from.z = z + 0.1f;
	down.i = down.j = 0.0f;
	down.k = -(depth + 0.1f);
	return collision_ray(FOOTSTEP_RAY, &from, &down, thing, NONE, NULL);
}

static void objective_frame(void)
{
	if (!g_multiplayer_match_state || !g_player_records || g_multiplayer_match_state->engine_index <= 0)
		return;
	/* a duel would take somebody away from beside a vehicle */
	if (leads() && !(drive_asked && objective_kind == KIND_SLAYER))
		objective_host_frame();
	objective_seen_until = port_link_test_shared_milliseconds();
	objective_engine = g_multiplayer_match_state->engine_index;
	objective_members[0] = objective_members[1] = 0;
	for (long i = 0; i < PLAYERS; i++)
		if (objective_team(i) == 0 || objective_team(i) == 1)
			objective_members[objective_team(i)]++;
	for (long i = 0; i < PLAYERS; i++)
		if (datum_get_absolute_inlined(g_player_records, i))
			objective_note(NOTE_PLAYER_SCORE + i, g_multiplayer_match_state->score_view.players[i].round_score);
	for (long i = 0; objective_teams && i < 8; i++)
		if (g_multiplayer_match_state->playing_teams >> i & 1)
			objective_note(NOTE_TEAM_SCORE + i, g_multiplayer_match_state->score_view.teams[i].round_score);
	if (objective_carries_things())
	{
		s_objective_thing *things;
		long count = objective_things(&things), carrier[THINGS];
		objective_watch_falls(things, count);
		for (long i = 0; i < THINGS; i++)
			carrier[i] = -2;
		for (long i = 0; i < count; i++)
			if (things[i].slot >= 0 && things[i].slot < THINGS)
				carrier[things[i].slot] = things[i].carrier == NONE ? NONE : things[i].carrier & 15;
		for (long i = 0; i < THINGS; i++)
			if (carrier[i] != -2 || objective_known[NOTE_CARRIER + i])
				objective_note(NOTE_CARRIER + i, carrier[i]);
		if (objective_kind != KIND_BALL)
			for (long i = 0; i < THINGS; i++)
				if (objective_known[NOTE_CARRIER + i])
					objective_note(NOTE_THING + i, g_ctf_objective_table->flags[i] & 3);
		/* and twice a second where each lies that nobody carries */
		static unsigned int looked;
		if (objective_seen_until - looked < 500)
			return;
		looked = objective_seen_until;
		for (long i = 0; i < count; i++)
			if (things[i].carrier == NONE && things[i].slot >= 0 && object_data(things[i].object) && objective_lie_count < LIES)
			{
				objective_lies[objective_lie_count].clock = looked;
				objective_lies[objective_lie_count].slot = things[i].slot;
				point3f *at = &objective_lies[objective_lie_count].at;
				object_get_world_position(things[i].object, at);
				objective_lies[objective_lie_count++].on_ground = ground_under(things[i].object, at->x, at->y, at->z, 1.0f);
			}
	}
	else if (objective_kind == KIND_HILL)
	{
		objective_note(NOTE_HILL, *(long *)(objective_state() + 0x1a0));
		objective_note(NOTE_ON_THE_HILL, *(word *)(objective_state() + 0x1a8));
	}
	else if (objective_kind == KIND_JUGGERNAUT)
		objective_note(NOTE_JUGGERNAUTS, *(word *)objective_state());
	else if (objective_kind == KIND_TERRITORIES)
		for (long i = 0; i < objective_territories(); i++)
			if (((short *)(objective_state() + 0x60))[i] != NONE)
				objective_note(NOTE_HOLDER + i, objective_holder(i));
}

/* ---- the teams ---- */

/* this copy's players share themselves out over two teams, as a left or
   right on the lobby's screen does it (set_team_choice_open 0x250cda), once the
   session has teams */
static void objective_take_teams(void)
{
	static bool done;
	byte *data = network_session_interface_get_game_variant();
	if (done || !objective_teams || !data || !(data[0x48] & 1))
		return;
	done = true;
	long machine = who[1] == 'h' ? 0 : port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	for (long i = 0; i < locals; i++)
	{
		*(long *)((byte *)&g_player_slots[i] + 0x1fc) = (machine * locals + i) % 2;
		player_slot_send_session_record(i);
	}
	step("this copy's players take their teams");
}

/* ---- the game begins, and it is over ---- */

/* somebody left, or this copy joined again: the list begins anew. Nobody
   who stayed may have lost a point by it, which the first frames show */
static long objective_before[NOTE_CARRIER];
static dword objective_stayed = ~0u;	/* the players who were here all the time: one that comes back begins at 0 (0x157be0) */

static void objective_anew(bool stayed)
{
	for (long i = 0; i < NOTE_CARRIER; i++)
		objective_before[i] = stayed && objective_known[i] ? objective_was[i] : 0;
	memset(objective_known, 0, sizeof(objective_known));
	if (!stayed)
		memset(objective_rounds, 0, sizeof(objective_rounds));
	memset(objective_still_from, 0, sizeof(objective_still_from));
	memset(objective_carries_from, 0, sizeof(objective_carries_from));
	objective_note_count = objective_taken = objective_puts = objective_lie_count = 0;
}

static void objective_ends(const char *directory)
{
	if (!objective_looks())
		return;
	printf("%sthe kind of game: type %ld, engine %ld; players of the first two teams: %ld and %ld\n", who, objective_kind, objective_engine,
		objective_members[0], objective_members[1]);
	check(objective_engine == objective_engines[objective_kind], "the game is of the kind the leader chose");
	check(!objective_teams || (objective_members[0] > 0 && objective_members[1] > 0), "both teams have players");
	long best = 0;
	for (long i = 0; i < NOTE_CARRIER; i++)
		if (objective_known[i] && objective_was[i] > best)
			best = objective_was[i];
	printf("%sthe objective: %ld changes seen, %ld times somebody took a thing, %ld points at the most; the host put players %ld times\n", who,
		objective_note_count, objective_taken, best, objective_puts);
	check(best > 0, "somebody has points for it");
	long lost = 0;
	for (long i = 0; i < NOTE_CARRIER; i++)
		lost += (i >= NOTE_TEAM_SCORE || objective_stayed >> i & 1) && objective_before[i] > 0 && objective_known[i] && objective_was[i] < objective_before[i];	/* a suicide may cost a point */
	check(lost == 0, "and nobody who was here all the time has fewer than before");
	check(!objective_carries_things() || objective_taken > 0, "somebody took the thing");
	static char text[(NOTES + 1) * 40];
	int at = 0;
	for (long i = 0; i < objective_note_count; i++)
		at += sprintf(text + at, "%u %ld %ld %ld\n", objective_notes[i].clock, objective_notes[i].game_time, objective_notes[i].key,
			objective_notes[i].value);
	at += sprintf(text + at, "%u 0 -1 0\n", objective_seen_until);
	char file[1024];
	path(file, directory, house_file("objective"));
	check(objective_note_count < NOTES && port_link_test_write(file, text, at) == 0, "and what this copy saw of it is written");
	if (!objective_carries_things())
		return;
	at = 0;
	for (long i = 0; i < objective_lie_count; i++)
		at += sprintf(text + at, "%u %ld %.3f %.3f %.3f %d\n", objective_lies[i].clock, objective_lies[i].slot, objective_lies[i].at.x,
			objective_lies[i].at.y, objective_lies[i].at.z, objective_lies[i].on_ground);
	at += sprintf(text + at, "%u -1 0 0 0 0\n", objective_seen_until);
	path(file, directory, house_file("lies"));
	check(objective_lie_count > 0 && port_link_test_write(file, text, at) == 0, "and where the things lay");
}

#endif
