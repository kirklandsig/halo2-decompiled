/* port: what a game is about beside the fighting, in the full house: the
   ball, the hill, the flags, the bomb, the territories and the juggernaut
   (PORT_TEST_VARIANT, the types of the game's own default variants). The host
   helps the players to it, and every copy writes down what its own game says
   of it. full_house_test.cpp includes this file and nothing else does.

   Start at objective_frame for what each copy records. It calls
   objective_host_frame on the host to move players. objective_pad controls
   each local player. In the lobby, objective_take_teams assigns the local
   players to teams.

   The help. Players who only run about never carry a flag home. So the host
   puts one of them where the kind of game wants a player, again and again: at
   a ball or a flag that lies free; who carries one, at the place it goes to; on
   the hill; in a territory; before the juggernaut. The rest is the game's. The
   player's gamepad stands still there, holds X to take a thing, or turns to
   the juggernaut and fires, and the game's own rules say who has it, what it
   counts and when it goes home. The host's move of another machine's player
   holds only when it is longer than 3 (docs/system_link_game.md, "The host's moves of a
   client's player"), so one who stands nearer is passed over.

   The lists. DIR/NAME-objective has a line for each change that the copy saw:
   the clock all copies share, the game time, what changed (NOTE_* below) and
   its value. The last line has -1 for what changed, and the clock when the copy
   stopped looking. The script compares each list with the leader's (who writes
   NAME-leads). The lists begin anew for the second stretch of play: a copy
   that joins the running game has to learn all of it too, and whoever stayed
   must keep the points it had above zero.
   DIR/NAME-lies has, twice a second, where each ball, flag or bomb lies that
   nobody carries: the clock, the thing's slot, its place, and whether there is
   ground under it. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_OBJECTIVE_H
#define PORT_ONLINE_FULL_HOUSE_TEST_OBJECTIVE_H

#include "ctf_assault.h"
#include "engine_object_definition.h"
#include "full_house_test_pad.h"
#include "ctf_assault_engine.h"
#include "game_engine_shared_rules.h"
#include "player_slots.h"
#include "saved_game_variant_types.h"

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

	/* what a line of the list tells of: the first of a row, where there are several */
	NOTE_PLAYER_SCORE = 0,		/* one for each player */
	NOTE_TEAM_SCORE = 16,		/* one for each team */
	NOTE_CARRIER = 24,		/* one for each thing: the player, -1 when it lies free, -2 when there is none */
	NOTE_THING = 33,		/* one for each thing: 1 away from home, 2 planted */
	NOTE_HILL = 42,
	NOTE_ON_THE_HILL = 43,		/* a bit for each player */
	NOTE_JUGGERNAUTS = 44,		/* a bit for each player */
	NOTE_HOLDER = 45,		/* one for each territory: the player, or -1 */
	NOTE_KEYS = 53,

	NOTES = 20000,			/* the room for lines */
	LIES = 8000,			/* and for the places of things that nobody carries */
	TEAMS = 8,
	THINGS = 9,			/* balls use their ball numbers. Flags and bombs have one slot for each team, */
	EVERYBODYS_THING = 8,		/* and the last for one that is no team's */
	TERRITORIES = 8,

	/* milliseconds */
	OBJECTIVE_EVERY = 1500,		/* the host looks for somebody to put so often, */
	OBJECTIVE_REST = 8000,		/* and waits so long to pick that player again, half as long for a duel */
	OBJECTIVE_LIE = 5000,		/* milliseconds to leave an item alone on the first and each later odd fall in its slot */
	OBJECTIVE_STILL = 9000,		/* who stands still for the kind's sake does so for so long at most, */
	OBJECTIVE_RUN = 4000,		/* and runs for so long before the next time */
	OBJECTIVE_CARRY = 5000,		/* suppress fire for so long unless the test wants the player to drop the thing */

	OBJECTIVE_FLAG_ROTATION_MS = 10000,	/* switch flags this often while all are home */
	OBJECTIVE_CARRIER_DELAY_MS = 2500,	/* after moving a player, wait before moving them to a goal */

	NEUTRAL_FLAG_TURNS_PER_GOAL = 2,
	OBJECTIVE_LAST_TICKS = 5 * 30	/* the game's last five seconds, which a flag or a bomb can hold up */
};

static const real OBJECTIVE_REACH = 1.0f;	/* a thing so near is reached for */
static const real OBJECTIVE_FAR = 4.0f;		/* a move must be longer than 3 */
static const real OBJECTIVE_DUEL = 6.0f;	/* an opponent so near is fought */
static const real OBJECTIVE_AWAY = 1.0f;	/* once the time is up nobody stays so near to where a flag is fought for */

/* the bytes at which the fields read here lie in the state that each kind of
   game keeps for itself (objective_state). The records are their source files'
   own: s_hill_state and s_territories_state of hill_and_territories.cpp, and
   s_juggernaut_globals of juggernaut.cpp, which begins with its mask of players */
enum
{
	HILL_MIDDLE = 0x164,
	HILL_INDEX = 0x1a0,
	HILL_OCCUPANTS = 0x1a8,		/* a bit for each player */
	TERRITORY_MARKERS = 0x60,
	TERRITORY_HOLDERS = 0x70,
	TERRITORY_PLAYERS = 0x90,	/* 8 bytes for each player, */
	TERRITORY_OF_A_PLAYER = 5,	/* of which this one is the territory it stands in, or -1 */
	TERRITORY_COUNT = 0x114
};

static long objective_kind;			/* PORT_TEST_VARIANT */
static const long objective_engines[KINDS] = {	/* and the engine's number for it */
	_match_engine_slayer, _match_engine_oddball, _match_engine_juggernaut, _match_engine_king_of_the_hill,
	_match_engine_capture_the_flag, _match_engine_assault, _match_engine_territories
};
static bool objective_teams;			/* a kind that is played by teams */
static bool objective_in_rounds;	/* the variant is played in rounds */
static bool objective_ready_made;		/* one of the menu's own variants: in slayer too players look for a fight */
static long objective_was[NOTE_KEYS];
static bool objective_known[NOTE_KEYS];
static struct { unsigned int clock; long game_time; long key; long value; } objective_notes[NOTES];
static long objective_note_count;
static long objective_rounds[TEAMS];	/* a team's points in the rounds before this one: each begins at 0 */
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

/* the state of the kind that is played */
static byte *objective_state(void)
{
	return (byte *)&game_engine_multiplayer_state()->game_type_state;
}

/* the place of a player among the 16, from the identifier by which the game's lists name them; NONE for nobody */
static long objective_player_of(long player_index)
{
	return player_index == NONE ? NONE : player_index & 15;
}

/* Returns true when the test tracks objectives and helps players reach them.
   This includes every game except Slayer without a menu preset. */
static bool objective_looks(void)
{
	return objective_kind != KIND_SLAYER || objective_ready_made;
}

static bool objective_carries_things(void)
{
	return objective_kind == KIND_BALL || objective_kind == KIND_FLAG || objective_kind == KIND_BOMB;
}

/* the game's list of its balls, flags or bombs: how many there are */
static long objective_things(s_game_engine_object_entry **things)
{
	*things = game_engine_multiplayer_state()->objectives;
	long count = game_engine_multiplayer_state()->objective_count;
	return count < 0 ? 0 : count > k_objective_item_limit ? k_objective_item_limit : count;
}

static long objective_team(long player)
{
	s_player_datum *datum = (s_player_datum *)datum_get_absolute_inlined(g_player_records, player);
	return datum ? datum->signed_team : NONE;
}

/* the place of one of the map's markers */
static bool objective_marker(long marker, real *place)
{
	if (marker < 0 || !g_scenario || marker >= g_scenario->marker_count)
		return false;
	place[0] = g_scenario->marker_entries[marker].position.x;
	place[1] = g_scenario->marker_entries[marker].position.y;
	place[2] = g_scenario->marker_entries[marker].position.z;
	return true;
}

/* Tracks each slot separately so the copies can compare where an item lies.
   A fall counts when a ball becomes free or a flag or bomb becomes free
   away from home. The test leaves the item alone for a while on the first
   fall and every other fall after that. */
static struct { bool free; long falls; unsigned int since; } objective_fallen[THINGS];

static void objective_watch_falls(const s_game_engine_object_entry *things, long count)
{
	for (long i = 0; i < count; i++)
	{
		long slot = things[i].objective_slot;
		if (slot < 0 || slot >= THINGS)
			continue;
		bool free = things[i].carrier_player_index == NONE &&
			(objective_kind == KIND_BALL || g_ctf_objective_table->flags[slot] & k_ctf_slot_away_from_home_flag);
		if (free && !objective_fallen[slot].free)
		{
			objective_fallen[slot].since = port_link_test_milliseconds();
			objective_fallen[slot].falls++;
		}
		objective_fallen[slot].free = free;
	}
}

static bool objective_left_alone(const s_game_engine_object_entry *thing)
{
	return thing->objective_slot >= 0 && thing->objective_slot < THINGS && objective_fallen[thing->objective_slot].free &&
		objective_fallen[thing->objective_slot].falls % 2 &&
		port_link_test_milliseconds() - objective_fallen[thing->objective_slot].since < OBJECTIVE_LIE;
}

/* the bit of a variant's flags by which a flag counts only while one's own is
   at home (ctf_carrier_scoring.cpp's k_ctf_home_flag_to_score_flag) */
enum { HOME_FLAG_TO_SCORE = 8 };

/* tells whether the players must leave this flag alone while another is in play.
   Where a flag counts only while one's own is at home, the test keeps one flag
   in play at a time. With both on the way neither side can score. */
static bool objective_waits(const s_game_engine_object_entry *things, long count, long which)
{
	static long in_play;
	if (objective_kind != KIND_FLAG || count < 2 || !(g_current_game->engine_flags & HOME_FLAG_TO_SCORE))
		return false;
	bool away[THINGS + 1] = {false};
	long first = NONE;
	for (long i = 0; i < count && i < THINGS; i++)
	{
		away[i] = things[i].carrier_player_index != NONE || things[i].objective_slot >= 0 && things[i].objective_slot < THINGS &&
			g_ctf_objective_table->flags[things[i].objective_slot] & k_ctf_slot_away_from_home_flag;
		if (away[i] && first == NONE)
			first = i;
	}
	if (in_play >= count || !away[in_play])
		in_play = first != NONE ? first : (long)(port_link_test_shared_milliseconds() / OBJECTIVE_FLAG_ROTATION_MS % count);
	return which != in_play;
}

/* whether the kind's rules let the player take the thing (the flag game's
   can_pick_up_objective, 0x241520): any ball, another team's flag, its own
   team's bomb while it is not planted, and the one that is no team's */
static bool objective_may_take(long player, const s_game_engine_object_entry *thing)
{
	if (objective_kind == KIND_BALL || thing->objective_slot == EVERYBODYS_THING)
		return !(objective_kind == KIND_BOMB && g_ctf_objective_table->flags[EVERYBODYS_THING] & k_ctf_slot_planted_flag);
	if (thing->objective_slot < 0 || thing->objective_slot >= THINGS)
		return false;
	bool own = thing->objective_slot == objective_team(player);
	return objective_kind == KIND_FLAG ? !own : own && !(g_ctf_objective_table->flags[thing->objective_slot] & k_ctf_slot_planted_flag);
}

/* Returns true if it finds a goal for the carrier and writes its position
   to place. A flag normally goes to the player's own goal. A bomb goes
   to another team's goal. For a neutral flag the host tries both choices.
   Pass true for another to try another team's goal for the flag. */
static bool objective_goal(long player, real *place, bool another)
{
	long own = game_engine_find_team_designator(objective_team(player));
	if (objective_kind == KIND_FLAG && !another)
		return own >= 0 && own < THINGS && objective_marker(g_ctf_objective_table->first_goal_markers[own], place);
	if (objective_kind == KIND_BOMB || objective_kind == KIND_FLAG)
		for (long i = 0; i < TEAMS; i++)
		{
			long team = (short)g_multiplayer_match_state->base_teams.team_indices[i];
			if (i != own && team != NONE && (g_multiplayer_match_state->playing_teams >> team & 1) && objective_marker(g_ctf_objective_table->first_goal_markers[i], place))
				return true;
		}
	return false;
}

/* True in the last five seconds of the game or of its round. It is always false
   outside scene 0 and without a PORT_TEST_TIME_LIMIT above 0. Where the variant allows overtime,
   a carried or contested flag or bomb, or a planted bomb, holds the clock at its last five seconds
   (ctf_update_overtime_eligibility 0x2431a0, get_round_ticks_remaining
   0x241320), and it is fought over while a player who could take it is near, at
   its home too (ctf_has_eligible_player_nearby 0x244300; how near is in the
   map's own table). So nobody takes one any more, who has one drops it, all
   stand still, and the host moves away who stands too near */
static bool objective_time_is_up(void)
{
	long limit = scene == SCENE_WHOLE ? port_link_test_setting_number("PORT_TEST_TIME_LIMIT", -1) : -1;
	return limit > 0 && g_game_time_globals && g_multiplayer_match_state && g_current_game && g_multiplayer_match_state->engine_index > 0 &&
		game_engine_round_ticks_remaining(false) <= OBJECTIVE_LAST_TICKS;
}

/* True for a free item this player is allowed to take, even during a test-imposed wait. */
static bool objective_available(long player, const s_game_engine_object_entry *thing)
{
	return thing->carrier_player_index == NONE && object_data(thing->object_index) && objective_may_take(player, thing);
}

/* Returns the distance from at to the item. The caller must check
   availability first. It decides whether waiting rules apply. */
static real objective_distance(const real *at, const s_game_engine_object_entry *thing)
{
	point3f place;
	object_get_world_position(thing->object_index, &place);
	return separation(at, place.n);
}

/* Returns the list index of the first free item the player can take
   at a distance less than the pickup radius plus margin, or NONE.
   On success, if apart is supplied, it receives the distance divided
   by the pickup radius. A value of 1 is the edge of normal reach. */
static long objective_fights(long player, const real *at, real margin, real *apart)
{
	s_game_engine_object_entry *things;
	long count = objective_things(&things);
	real radius = mp_globals_block()->constants->pickup_radius;
	for (long i = 0; i < count; i++)
	{
		if (!objective_available(player, &things[i]))
			continue;
		real distance = objective_distance(at, &things[i]);
		if (distance >= radius + margin)
			continue;
		if (apart)
			*apart = distance / radius;
		return i;
	}
	return NONE;
}

/* Prints the ticks left and what can hold the clock: where each flag or bomb is, who
   carries it, and which players are near enough to take one. */
static void objective_says_what_holds(void)
{
	s_game_engine_object_entry *things;
	long count = objective_carries_things() ? objective_things(&things) : 0;
	real at[3], apart;
	printf("%sthe last five seconds, %ld ticks left:", who, game_engine_round_ticks_remaining(false));
	for (long i = 0; i < count; i++)
		if (objective_kind != KIND_BALL && things[i].objective_slot >= 0 && things[i].objective_slot < THINGS)
			printf(" thing %d %s (%x), carried by %ld;", things[i].objective_slot,
				g_ctf_objective_table->flags[things[i].objective_slot] & k_ctf_slot_away_from_home_flag ? "away" : "at home",
				g_ctf_objective_table->flags[things[i].objective_slot], objective_player_of(things[i].carrier_player_index));
	for (long i = 0; count && objective_kind != KIND_BALL && i < PLAYERS; i++)
	{
		long thing = player_unit_position(i, at) ? objective_fights(i, at, 0.0f, &apart) : NONE;
		if (thing != NONE)
			printf(" player %ld is at %.2f of the reach of thing %d;", i, apart, things[thing].objective_slot);
	}
	printf("\n");
}

/* Returns how many territories there are, TERRITORIES at most. */
static long objective_territories(void)
{
	long count = *(short *)(objective_state() + TERRITORY_COUNT);
	return count < 0 ? 0 : count > TERRITORIES ? TERRITORIES : count;
}

/* Returns the number of the map's marker for a territory, or NONE. */
static short objective_territory_marker(long territory)
{
	return ((short *)(objective_state() + TERRITORY_MARKERS))[territory];
}

/* Returns the slot of the player who holds a territory, or NONE. */
static long objective_holder(long territory)
{
	return objective_player_of(((long *)(objective_state() + TERRITORY_HOLDERS))[territory]);
}

/* Sets along to the direction from one player's eyes to the other's body.
   Returns true if the ray misses or its first hit is not _collision_hit_level.
   A hit on an instance of level geometry also returns true. */
static bool objective_sees(const real *at, const real *there, vector3f *along)
{
	point3f eyes;
	eyes.x = at[0];
	eyes.y = at[1];
	eyes.z = at[2] + EYES;
	along->i = there[0] - eyes.x;
	along->j = there[1] - eyes.y;
	along->k = there[2] + 0.4f - eyes.z;
	s_ray_hit what;
	return !collision_ray(SHOT_RAY, &eyes, along, NONE, NONE, NULL, &what) || what.type != 1;	/* 1: a wall or the ground */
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

/* ---- the gamepads ---- */

/* Turns the player toward the nearest opponent in sight and in reach,
   stops the player and fires or strikes a blow. These games score kills,
   and players who shoot as they run hit nobody. If there is no such
   opponent, the gamepad stays as it is. */
static void objective_duel(long local, long player, const real *at, unsigned int now, s_pad_state *pad)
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
		return;
	real length = sqrtf(facing.i * facing.i + facing.j * facing.j + facing.k * facing.k);
	facing.i /= length;
	facing.j /= length;
	facing.k /= length;
	player_control_point_view(local, &facing);
	reset_analog_controls(pad);
	if (now % 1000 < 800)
		pad->analog[best < 0.9f ? PAD_BLOW : PAD_FIRE] = 255;
}

/* the place of the thing in the list that a player carries, or NONE */
static long objective_carried_by(long player, const s_game_engine_object_entry *things, long count)
{
	for (long i = count - 1; i >= 0; i--)
		if (objective_player_of(things[i].carrier_player_index) == player)
			return i;
	return NONE;
}

/* whether a thing that a player at a place may take now lies in its reach */
static bool objective_takes(long player, const real *at, const s_game_engine_object_entry *things, long count)
{
	for (long i = 0; i < count; i++)
	{
		if (!objective_available(player, &things[i]) ||
			objective_left_alone(&things[i]) || objective_waits(things, count, i))
			continue;
		if (objective_distance(at, &things[i]) < OBJECTIVE_REACH)
			return true;
	}
	return false;
}

/* Sets the player's controls for a ball, flag or bomb. Returns true when
   the caller should use still to decide whether to stop and take to decide
   whether to hold X. Returns false when the controls are complete for
   this frame. */
static bool objective_things_pad(long local, long player, const real *at, unsigned int now, s_pad_state *pad, bool *still, bool *take)
{
	s_game_engine_object_entry *things;
	real there[3];
	long count = objective_things(&things), carried = objective_carried_by(player, things, count);
	/* the last seconds: everybody stands still, and whoever has a thing drops it.
	   Two who each have the other's flag wait for ever: it is let go, which a
	   trigger does (player_perform_action_requests 0x14f820), not Y */
	if (objective_kind != KIND_BALL && objective_time_is_up())
	{
		reset_analog_controls(pad);
		if (carried != NONE && now % 1000 < 300)
			pad->analog[PAD_FIRE] = 255;
		return false;
	}
	if (carried == NONE)
	{
		objective_carries_from[local] = 0;
		*still = *take = objective_takes(player, at, things, count);
		return true;
	}
	if (!objective_carries_from[local])
		objective_carries_from[local] = marked(now);
	if (objective_waits(things, count, carried))
	{
		pad->analog[PAD_FIRE] = now % 1000 < 300 ? 255 : 0;	/* a trigger lets it go */
		return false;
	}
	/* with a thing it runs on, but where a bomb is armed */
	*still = objective_kind == KIND_BOMB && objective_goal(player, there, false) && separation(at, there) < OBJECTIVE_REACH;
	if (now - objective_carries_from[local] < OBJECTIVE_CARRY)
		pad->analog[PAD_BLOW] = pad->analog[PAD_GRENADE] = pad->analog[PAD_FIRE] = 0;
	return true;
}

/* Returns true while the player is to stand still. still says whether it has a
   reason to. It stands for OBJECTIVE_STILL at most, and then runs for
   OBJECTIVE_RUN. */
static bool objective_still_stands(long local, bool still, unsigned int now)
{
	if (still && !objective_still_from[local])
		objective_still_from[local] = marked(now);
	unsigned int since = objective_still_from[local] ? now - objective_still_from[local] : 0;
	if (since >= OBJECTIVE_STILL + OBJECTIVE_RUN || (!still && since < OBJECTIVE_STILL))
		objective_still_from[local] = 0;
	return still && since < OBJECTIVE_STILL;
}

/* one frame of a local player's gamepad, now milliseconds into the play: who
   has something to do where it is stands still, or fights; any other runs on as
   house_pads has it */
static void objective_pad(long local, unsigned int now, s_pad_state *pad)
{
	long player = house_local_player(local);
	real at[3];
	if (!objective_looks() || player == NONE || !player_unit_position(player, at))
	{
		objective_still_from[local] = 0;
		return;
	}
	bool still = false, take = false;
	if (objective_kind == KIND_JUGGERNAUT || objective_kind == KIND_SLAYER)
	{
		objective_duel(local, player, at, now, pad);
		return;
	}
	if (objective_carries_things())
	{
		if (!objective_things_pad(local, player, at, now, pad, &still, &take))
			return;
	}
	else if (objective_kind == KIND_HILL)
		still = (*(word *)(objective_state() + HILL_OCCUPANTS) >> player & 1) != 0;
	else
	{
		long territory = *(char *)(objective_state() + TERRITORY_PLAYERS + player * 8 + TERRITORY_OF_A_PLAYER);
		still = territory >= 0 && territory < objective_territories() && objective_holder(territory) != player;
	}
	if (!objective_still_stands(local, still, now))
		return;
	reset_analog_controls(pad);
	if (take && now % 1700 < 1500)
		pad->analog[PAD_USE] = 255;		/* by a player that lives */
}

/* ---- the host puts somebody where the kind wants a player ---- */

/* puts a player there, looking the way it went; false for one that has no
   unit, sits in something, or stands too near for the move to hold */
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

/* Moves the next eligible player to the target if possible. The search
   starts after the last player moved and wraps around so every machine's
   players get a turn. If supplied, takes must return true for the player.
   It receives the player number and the caller's value of what. */
static void objective_put_somebody(const real *target, bool (*takes)(long player, long what), long what)
{
	static long last;
	unsigned int now = port_link_test_milliseconds();
	unsigned int rest = takes == objective_opponents ? OBJECTIVE_REST / 2 : OBJECTIVE_REST;
	for (long k = 1; k <= PLAYERS; k++)
	{
		long player = (last + k) % PLAYERS;
		if (objective_put_at[player] && now - objective_put_at[player] < rest)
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
	s_game_engine_object_entry *things;
	long count = objective_things(&things);
	return objective_carried_by(player, things, count) == NONE && what < count && objective_may_take(player, &things[what]);
}

/* Both the objective and switch searches use the same rounded angles. */
enum { SEARCH_DIRECTIONS = 16 };
static const double SEARCH_FULL_TURN = 6.2831856;
static const double SEARCH_ANGLE = SEARCH_FULL_TURN / SEARCH_DIRECTIONS;

/* Looks for a place on the ground at the level distance apart from middle, in sight
   of it and not in a place that kills. Returns true if it finds one and writes it to
   place. The place is less than height above or below middle. turn chooses the
   direction in which the search begins. */
static bool objective_in_sight(const real *middle, long turn, real apart, real height, real *place)
{
	enum { START_STRIDE = 5 };  /* advance the starting direction each turn */
	for (long k = 0; k < SEARCH_DIRECTIONS; k++)
	{
		double angle = (double)((turn * START_STRIDE + k) % SEARCH_DIRECTIONS) * SEARCH_ANGLE;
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
	long holder = objective_holder(what);
	return holder == NONE || objective_team(holder) != objective_team(player);
}

/* The host takes a turn every OBJECTIVE_EVERY milliseconds.
   It looks for somebody to move every second turn in Juggernaut and Slayer,
   every fourth turn in Hill and every turn in the other games.
   In Slayer it takes turns only with a ready-made preset and no driving test. */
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
		s_game_engine_object_entry *things;
		long count = objective_things(&things);
		for (long i = 0; i < count; i++)
		{
			if (things[i].carrier_player_index != NONE)
			{
				/* not too soon after the host's last move: every copy is to see it carried */
				long player = objective_player_of(things[i].carrier_player_index);
				bool neutral_flag = objective_kind == KIND_FLAG && things[i].objective_slot == EVERYBODYS_THING;
				bool try_other_goal = neutral_flag && turn / NEUTRAL_FLAG_TURNS_PER_GOAL % 2 == 1;
				if (now - objective_put_at[player] >= OBJECTIVE_CARRIER_DELAY_MS && objective_goal(player, place, try_other_goal))
					objective_put(player, place);
			}
			else if (object_data(things[i].object_index) && !objective_left_alone(&things[i]) && !objective_waits(things, count, i))
			{
				point3f at;
				object_get_world_position(things[i].object_index, &at);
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
				objective_put_somebody(place, objective_opponents, i);
	}
	else if (objective_kind == KIND_SLAYER)
	{
		real middle[3];
		if (turn % 2 == 0 && player_unit_position(turn / 2 % PLAYERS, middle) && objective_beside(middle, turn, place))
			objective_put_somebody(place, objective_opponents, turn / 2 % PLAYERS);
	}
	else if (objective_kind == KIND_HILL)
	{
		/* one at a time, or it is contested without end */
		const real *middle = (const real *)(objective_state() + HILL_MIDDLE);
		if (turn % 4 == 0)
			objective_put_somebody(middle, NULL, 0);
	}
	else
	{
		long count = objective_territories(), territory = count ? turn % count : 0;
		if (count && objective_marker(objective_territory_marker(territory), place))
			objective_put_somebody(place, objective_takes_territory, territory);
	}
}

/* ---- what this copy's game says ---- */

/* a line of the list (NOTE_*), when the value is another than before */
static void objective_note(long key, long value)
{
	if (objective_known[key] && objective_was[key] == value)
		return;
	if (key >= NOTE_CARRIER && key < NOTE_THING && value >= 0)
		objective_taken++;
	/* a new round begins at 0; without rounds a suicide can bring a team back to 0 too */
	if (key >= NOTE_TEAM_SCORE && key < NOTE_CARRIER && value == 0 && objective_known[key] && objective_in_rounds)
		objective_rounds[key - NOTE_TEAM_SCORE] += objective_was[key];
	objective_known[key] = true;
	objective_was[key] = value;
	if (objective_note_count >= NOTES)
		return;
	objective_notes[objective_note_count].clock = port_link_test_shared_milliseconds();
	objective_notes[objective_note_count].game_time = game_ticks();
	objective_notes[objective_note_count].key = key;
	objective_notes[objective_note_count++].value = value;
}

/* Returns true if there is ground at most depth below the place x, y, z. The ray
   ignores the object thing. It looks from 0.1 above the place down, since a ledge
   that a thing falls past is above it (ground_at looks from one above) */
static bool ground_below(long thing, real x, real y, real z, real depth)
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

/* one frame in the map: the host puts somebody, and the copy writes down what
   its game says */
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
	for (long i = 0; objective_teams && i < TEAMS; i++)
		if (g_multiplayer_match_state->playing_teams >> i & 1)
			objective_note(NOTE_TEAM_SCORE + i, g_multiplayer_match_state->score_view.teams[i].round_score);
	if (objective_carries_things())
	{
		s_game_engine_object_entry *things;
		long count = objective_things(&things), carrier[THINGS];
		objective_watch_falls(things, count);
		for (long i = 0; i < THINGS; i++)
			carrier[i] = -2;
		for (long i = 0; i < count; i++)
			if (things[i].objective_slot >= 0 && things[i].objective_slot < THINGS)
				carrier[things[i].objective_slot] = objective_player_of(things[i].carrier_player_index);
		for (long i = 0; i < THINGS; i++)
			if (carrier[i] != -2 || objective_known[NOTE_CARRIER + i])
				objective_note(NOTE_CARRIER + i, carrier[i]);
		if (objective_kind != KIND_BALL)
			for (long i = 0; i < THINGS; i++)
				if (objective_known[NOTE_CARRIER + i])
					objective_note(NOTE_THING + i, g_ctf_objective_table->flags[i] & (k_ctf_slot_away_from_home_flag | k_ctf_slot_planted_flag));
		/* and twice a second where each lies that nobody carries */
		static unsigned int looked;
		if (objective_seen_until - looked < 500)
			return;
		looked = objective_seen_until;
		for (long i = 0; i < count; i++)
			if (things[i].carrier_player_index == NONE && things[i].objective_slot >= 0 && object_data(things[i].object_index) && objective_lie_count < LIES)
			{
				objective_lies[objective_lie_count].clock = looked;
				objective_lies[objective_lie_count].slot = things[i].objective_slot;
				point3f *at = &objective_lies[objective_lie_count].at;
				object_get_world_position(things[i].object_index, at);
				objective_lies[objective_lie_count++].on_ground = ground_below(things[i].object_index, at->x, at->y, at->z, 1.0f);
			}
	}
	else if (objective_kind == KIND_HILL)
	{
		objective_note(NOTE_HILL, *(long *)(objective_state() + HILL_INDEX));
		objective_note(NOTE_ON_THE_HILL, *(word *)(objective_state() + HILL_OCCUPANTS));
	}
	else if (objective_kind == KIND_JUGGERNAUT)
		objective_note(NOTE_JUGGERNAUTS, *(word *)objective_state());
	else if (objective_kind == KIND_TERRITORIES)
		for (long i = 0; i < objective_territories(); i++)
			if (objective_territory_marker(i) != NONE)
				objective_note(NOTE_HOLDER + i, objective_holder(i));
}

/* ---- the teams ---- */

/* this copy's players share themselves out over two teams, as confirming a
   choice on the lobby's screen does it (set_team_choice_open 0x250cda), once the
   session has teams */
static void objective_take_teams(void)
{
	static bool done;
	byte *data = network_session_interface_get_game_variant();
	if (done || !objective_teams || !data || !(data[k_game_variant_rule_flags_offset] & k_variant_teams_flag))
		return;
	done = true;
	for (long i = 0; i < locals; i++)
	{
		((s_player_slot_view *)g_player_slots)[i].team = (original_machine * locals + i) % 2;
		player_slot_send_session_record(i);
	}
	step("this copy's players take their teams");
}

/* ---- the game begins, and it is over ---- */

static long objective_before[NOTE_CARRIER];	/* the points when the list began anew */
/* A bit for each player slot whose score objective_ends checks for lost points. It also checks the teams.
   All bits start set. Only play_on_without_one clears bits for players missing from the voice session.
   One that comes back has the points from before
   (player_rejoin), but the copy that comes in sees 0 for everybody until the host's numbers are there. */
static dword objective_stayed = ~0u;

/* Starts a new list when somebody leaves, this copy rejoins or a new game
   begins. Pass true for stayed if this copy remains in the game throughout.
   In that case the test saves the current scores. At the end it checks
   that previously positive scores still known for teams and for players
   who stayed have not fallen. */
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

/* the game is over: the checks, and the lists are written, the second only for things to carry */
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
		lost += (i >= NOTE_TEAM_SCORE || objective_stayed >> i & 1) && objective_before[i] > 0 && objective_known[i] &&
			objective_was[i] < objective_before[i];	/* a suicide may cost a point */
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
