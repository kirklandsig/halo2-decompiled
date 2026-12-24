// @flags /O2 /arch:SSE /Gr
/* What all multiplayer game engines share: teams, rounds, the round clock, scores, lives and respawns, map
   items, objective items, status messages and the values that the HUD and the scoreboard show. The engine of
   the running game type is asked through c_engine_peer. The end of the file holds
   g_game_subsystem_callback_table, the start and stop functions of every part of the game. */
#include "projection_storage.h"
#include "view_context_storage.h"
struct short_rectangle2d;
void text_draw_string(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);

#include "base_definitions.h"
#include "unit_weapon_views.h"
#include "camera_storage.h"
#include "game_state_memory.h"
#include "globals.h"
#include "game_subsystem_callbacks.h"
#include "engine_peer.h"
#include "game_engine_shared_rules.h"
#include "input_record.h"
#include "game_engine_events.h"
#include "text_drawing_buffer.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);
#include <string.h>
#include "unicode_characters.h"
#include "map_marker_lists.h"
#include <math.h>

extern s_record_pool *g_object_lighting_cache_pool;
struct s_location;
void unit_drop_weapon(long unit_index, long weapon_index, bool flag);
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward,
	vector3f const *up, s_location const *location, bool flag);
void object_reset_after_teleport(long object_index);
long __stdcall object_cached_state_acquire(long object_index);

struct s_engine_item_flags
{
	byte unknown00[0x16c];
	word : 7;
	word held : 1;
	word : 8;
};

// Moves an objective item to a point, first making the unit that holds it drop it.
// @retail 0x15e360
void game_engine_return_objective(point3f const *point, long object_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
		if (TEST_FIELD_BIT(((s_engine_item_flags *)object)->held))
			unit_drop_weapon(*(long *)(object + 0x154), object_index, true);
		object_set_position_and_axes(object_index, point, g_real_math_forward3d, g_real_math_up3d, NULL, false);
		object_reset_after_teleport(object_index);
		long cache_index = object_cached_state_acquire(object_index);
		if (cache_index != NONE)
			g_object_lighting_cache_pool->data[(cache_index & 0xffff) * 0x100 + 2] = 0;
		*(long *)(object + 0x150) = NONE;
		*(long *)(object + 0x14c) = NONE;
	}
}

/* A logged shot of a player: its identifier, or NONE for a free entry, its damage code and its game time. */
struct s_engine_player_mark
{
	short identifier;
	byte code;
	byte unknown03;
	long time;
};

/* A player of g_player_records. In flags, bit 1 means that the player has left, bit 11 that the player may
   not enter a vehicle and bit 14 that a rule holds the respawn back. */
struct s_engine_player
{
	short salt;
	word flags;
	byte unknown04[0x28 - 4];
	short local_index;
	byte unknown2a[2];
	long unit_index;
	byte unknown30[0x88 - 0x30];
	char appearance;
	byte unknown89[0xc0 - 0x89];
	char team;
	char handicap;
	byte unknownc2[0x164 - 0xc2];
	long respawn_ticks;
	byte respawn_penalty_ticks[0x170 - 0x168];
	long respawn_time;
	byte unknown174[0x180 - 0x174];
	short vehicle_entry_ban_ticks;
	byte unknown182[0x194 - 0x182];
	long spawn_protection_ticks;
	byte unknown198[0x1a7 - 0x198];
	bool death_delay_ticks;
	char alive_ticks;
	byte unknown1a9[0x1ac - 0x1a9];
	short remaining_life_count;
	byte unknown1ae[0x1d8 - 0x1ae];
	s_engine_player_mark marks[8];
	byte unknown218[0x21c - 0x218];
};

/* The iterator of player_iterator_next, which skips the players who have left. */
struct s_engine_player_iterator
{
	s_engine_player *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

/* Map setup selects engine 0 if the multiplayer globals tag or the pointer at offset 8 is missing. */
struct s_engine_tag
{
	byte unknown00[8];
	void *data;
};

/* The scenario's number of map item placements. */
struct s_scenario_netgame_view
{
	byte unknown00[0x120];
	long count;
};

/* A player as the game options list it. */
struct s_options_player
{
	bool valid;
	byte unknown01[0x98 - 1];
	char team;
	byte unknown99[0xe4 - 0x99];
};

/* The game options as this file reads them. In flags, bit 3 resets the whole map for every round, bit 7 lets
   teammates hurt each other and bits 8 to 10 allow kinds of items on the map. The times are in seconds. A
   round time or life count of 0 means no limit, 0 maximum teams mean eight, and mode 4 marks a client. */
struct s_engine_options
{
	byte unknown00[0xc];
	char mode;
	byte unknown0d[0x184 - 0xd];
	dword flags_bit0 : 1;
	dword flags_bit1 : 1;
	dword flags_bit2 : 1;
	dword flags_bit3 : 1;
	dword flags_bit4 : 1;
	dword flags_bit5 : 1;
	dword flags_bit6 : 1;
	dword flags_bit7 : 1;
	dword flags_bit8 : 1;
	dword flags_bit9 : 1;
	dword flags_bit10 : 1;
	dword : 21;
	byte unknown188[0x190 - 0x188];
	long maximum_round_time;
	byte unknown194[0x1b8 - 0x194];
	long starting_life_count;
	long respawn_delay_time;
	byte unknown1c0[4];
	long shield_mode;
	byte unknown1c8[0x1f0 - 0x1c8];
	long maximum_teams;
	byte unknown1f4[0x2dc - 0x1f4];
	s_options_player players[16];
};

dword g_spawn_influence_definitions[0x29];
s_local_engine_state g_game_engine_local_state;

bool player_iterator_next(long *iterator);
void simulation_entity_mark_changed(long index, dword mask);
void players_reapply_configurations();
void spawn_influences_initialize(void);
void teleporters_initialize(void);
void game_event_sounds_initialize(void);
void game_engine_choose_teams_in_play(void);
void game_engine_assign_team_designators(void);
void game_engine_update_teams_with_players(void);

static inline s_engine_options *engine_options()
{
	return (s_engine_options *)g_current_game_options;
}

/* Finds the next local user after index who has a player, or NONE. NONE starts at the first. */
static inline long local_player_next(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Allocates and clears the match state with no engine selected. The first two spawn influence words remain.
// @retail 0x157450
void game_engine_state_allocate(void)
{
	s_mp_globals *data = (s_mp_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_mp_globals));

	memset(data, 0, sizeof(*data));
	memset(g_spawn_influence_definitions + 2, 0, 0x27 * sizeof(dword));
	g_multiplayer_match_state = data;
	data->engine_index = NONE;
}

// Forgets the objects of all map item placements, except on a client.
// @retail 0x15ace0
void game_engine_clear_map_item_entries(s_netgame_entry_state *entries)
{
	if (g_current_game_options->mode != 4)
	{
		s_scenario_netgame_view *scenario = (s_scenario_netgame_view *)g_scenario;

		memset(entries, 0, sizeof(s_netgame_entry_state) * 100);
		for (short i = 0; i < scenario->count; i++)
		{
			entries[i].index = NONE;
		}
	}
}

// Asks the engine about each of the eight teams and records the ones it can use on this map.
// @retail 0x157970
void game_engine_find_supported_teams(void)
{
	if (game_engine_is_team_variant())
	{
		word teams = 0;

		for (long team = 0; team < 8; team++)
		{
			c_engine_peer *engine = game_engine_get();

			if (!engine || engine->p4(team))
			{
				if (!(teams & (1 << team)))
				{
					teams |= 1 << team;
				}
			}
		}
		game_engine_multiplayer_state()->present_teams = teams;
	}
}

// Picks the teams in play if that is not done yet, gives them designators and updates which have players.
// @retail 0x1579f0
void game_engine_refresh_teams(void)
{
	if (g_current_game_options->mode != 4 && game_engine_is_team_variant())
	{
		if (game_engine_multiplayer_state()->teams_in_play == 0)
		{
			game_engine_choose_teams_in_play();
		}
		game_engine_assign_team_designators();
		game_engine_update_teams_with_players();
	}
}

// Clears the globals for a new map, selects the engine and sets up teams, teleporters, spawns and items.
// @retail 0x1574c0
void game_engine_set_up_for_map(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	s_statborg *statborg;
	long index;

	memset(globals, 0, sizeof(*globals));
	memset(&g_game_engine_local_state, 0, sizeof(g_game_engine_local_state));
	globals->engine_index = g_current_game_options->engine_index;
	globals->globals_entity_index = NONE;
	globals->statborg_entity_index = NONE;
	memset(globals->slots, NONE, sizeof(globals->slots));
	memset(globals->team_designators, NONE, sizeof(globals->team_designators));
	statborg = game_engine_statborg_inline();
	if (statborg)
	{
		memset(statborg, 0, sizeof(*statborg));
	}
	if (game_engine_get())
	{
		long tag_index = g_globals_tag->index;

		if (tag_index == NONE || !((s_engine_tag *)g_tag_instances[tag_index & 0xffff].bytes)->data)
		{
			globals->engine_index = 0;
		}
	}
	if (game_engine_get())
	{
		spawn_influences_initialize();
		teleporters_initialize();
		game_event_sounds_initialize();
		game_engine_clear_map_item_entries(globals->netgame_entries);
		if (!game_engine_get()->p1())
		{
			game_engine_multiplayer_state()->engine_index = NONE;
		}
		game_engine_find_supported_teams();
		game_engine_refresh_teams();
	}
	statborg = game_engine_statborg_inline();
	if (statborg)
	{
		statborg->valid = true;
	}
	for (index = local_player_next(NONE); index != NONE; index = local_player_next(index))
	{
		if (index != NONE && g_local_player_assignments->entries[index] != NONE)
		{
			g_game_engine_local_state.players[index].index = NONE;
		}
	}
}

// Gives each team in play a free team designator of the map, starting from the team the engine names.
// @retail 0x157670
void game_engine_assign_team_designators(void)
{
	long team = game_engine_get()->p26();
	s_game_engine_globals *globals;

	team = team == NONE ? 0 : team;
	globals = game_engine_multiplayer_state();
	globals->assigned_teams = 0;
	globals->team_flags = 0;
	memset(globals->team_designators, NONE, sizeof(globals->team_designators));
	for (long count = 0; count < 8; count++, team++)
	{
		if (team == 8)
		{
			team = 0;
		}
		if (globals->teams_in_play & (1 << team))
		{
			long i;

			for (i = 0; i < 9; i++)
			{
				if ((globals->present_teams & (1 << i)) && !(globals->assigned_teams & (1 << i)))
				{
					break;
				}
			}
			if (i != 9)
			{
				globals->assigned_teams |= 1 << i;
				globals->team_flags |= 1 << team;
				globals->team_designators[i] = (short)team;
			}
		}
	}
	players_reapply_configurations();
	if (game_engine_get() && game_engine_multiplayer_state()->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(game_engine_multiplayer_state()->globals_entity_index, 1);
	}
}

// Keeps every team chosen by a player. If anyone chose a team, fills empty slots up to the smaller of
// the team limit and the number of teams the map supports.
// @retail 0x157790
void game_engine_choose_teams_in_play(void)
{
	s_engine_options *options = engine_options();
	s_game_engine_globals *globals;
	word teams = 0;
	long count = 0;
	long maximum;
	long present;
	long i;

	for (i = 0; i < 16; i++)
	{
		if (options->players[i].valid)
		{
			short team = options->players[i].team;

			if (team != -1 && !(teams & (1 << team)))
			{
				teams |= 1 << team;
				count++;
			}
		}
	}
	maximum = engine_options()->maximum_teams;
	if (!maximum)
	{
		maximum = 8;
	}
	globals = game_engine_multiplayer_state();
	present = 0;
	for (i = 0; i < 8; i++)
	{
		if (globals->present_teams & (1 << i))
		{
			present++;
		}
	}
	if (maximum > present)
	{
		maximum = present;
	}
	if (count > 0 && count < maximum)
	{
		for (i = 0; i < 8; i++)
		{
			if (!(teams & (1 << i)))
			{
				teams |= 1 << i;
				count++;
				if (count == maximum)
				{
					break;
				}
			}
		}
	}
	globals->teams_in_play = teams;
	if (game_engine_get() && globals->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(globals->globals_entity_index, 1);
	}
}

// Returns a bit for each team that a player may change to, or 0 without teams.
// @retail 0x157a40
word game_engine_get_selectable_teams(void)
{
	word result = 0;

	if (game_engine_is_team_variant())
	{
		result = game_engine_multiplayer_state()->team_flags;
	}
	return result;
}

// Sets the death timer to zero and marks the time alive as unset for each player still in the game.
// @retail 0x157a80
void game_engine_reset_player_life_timers(void)
{
	s_engine_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		iterator.player->death_delay_ticks = false;
		iterator.player->alive_ticks = NONE;
	}
}

// Tells the current game engine that the map ends, then selects no engine.
// @retail 0x157bb0
void game_engine_close_for_map(void)
{
	c_engine_peer *object = g_game_engine_table[g_multiplayer_match_state->engine_index];

	if (object)
	{
		object->p2();
		g_multiplayer_match_state->engine_index = NONE;
	}
}

void game_results_mark_active_teams(void);

/* The same as game_results_set_statistic, which the original inlines here: sets statistic b of a team (c), a
   player (a) or both, held within the limits of that statistic. */
static inline void input_counter_set_inlined(long c, long a, long b, long value)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[b].minimum;
		long maximum = g_game_results_statistic_table[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_game_results.counters.all[a * 0x1b5 + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
		if (c != NONE)
		{
			s_input_counter *counter = &g_game_results.counters.counters[0][c * 0x2d + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// Works out which teams have players. playing_teams leaves out the players who have left; team_mask keeps
// every team that ever had one. A team that starts to play gets its statistic 0, the games played, set to 1.
// @retail 0x158140
void game_engine_update_teams_with_players(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	dword old_playing_teams = globals->playing_teams;
	dword old_team_mask = globals->team_mask;
	dword playing_teams = 0;
	dword present_teams = 0;
	s_record_pool_iterator iterator;
	s_engine_player *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_engine_player *)data_iterator_next_inlined(&iterator)) != 0)
	{
		long team = player->team;

		if (team != NONE)
		{
			present_teams |= 1 << team;
			if (!(player->flags & 2))
			{
				playing_teams |= 1 << player->team;
			}
		}
	}
	if (playing_teams != old_playing_teams || present_teams != old_team_mask)
	{
		dword added_teams = ~old_playing_teams & playing_teams;
		long team;

		globals->playing_teams = (word)playing_teams;
		globals->team_mask |= present_teams;
		if (game_engine_get() && globals->globals_entity_index != NONE)
		{
			simulation_entity_mark_changed(globals->globals_entity_index, 1);
		}
		game_results_mark_active_teams();
		for (team = 0; team < 8; team++)
		{
			if (added_teams & (1 << team))
			{
				input_counter_set_inlined(team, NONE, 0, 1);
			}
		}
	}
}

// Starts the local view at full black while map geometry loads and resets the displayed respawn delay.
// @retail 0x1584c0
void game_engine_on_local_player_spawned(long index)
{
	long player_index = NONE;

	if (index != NONE)
	{
		player_index = g_local_player_assignments->entries[index];
	}
	game_engine_multiplayer_state()->timers[index] = 1.0f;
	game_engine_multiplayer_state()->timer_flags |= 1 << index;
	if (player_index != NONE)
	{
		((s_engine_player *)g_player_records->data)[player_index & 0xffff].respawn_time = engine_options()->respawn_delay_time;
	}
}

// Returns the score of a player alone, or 0 without a game engine.
// @retail 0x1587b0
long game_engine_get_individual_score(long player_index)
{
	long result = 0;
	s_statborg *statborg = game_engine_statborg_inline();

	if (statborg)
	{
		result = statborg->players[player_index & 0xffff].score;
	}
	return result;
}

// Returns the score of an active team, or -1 for any other team or without teams.
// @retail 0x1587f0
long statborg_get_team_score(long team)
{
	long result = NONE;

	if (game_engine_statborg_inline() && game_engine_is_team_variant() && game_engine_team_is_active(team))
	{
		result = game_engine_get_statborg()->teams[team].score;
	}
	return result;
}

// Gets the seconds on the round clock and whether they are time left or time played.
// @retail 0x158850
void game_engine_get_clock_for_summary(long *type, long *count)
{
	if (engine_options()->maximum_round_time)
	{
		*type = 2;
		short number = game_engine_multiplayer_state()->round_time;
		*count = number > 0 ? number : 0;
	}
	else
	{
		*type = 1;
		short number = game_engine_multiplayer_state()->round_time;
		*count = number > 0 ? number : 0;
	}
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))

/* The juggernauts, a bit for each player and each team. */
struct s_juggernaut_globals
{
	word players;
	word teams;
};

extern s_juggernaut_globals *g_juggernaut_globals;

bool game_engine_is_active(void);
bool juggernaut_is(short player_index);
bool player_is_out_of_lives(long player_index);
long unit_seat_find_seated_child(long unit_index, short seat_index);

static inline s_engine_player *engine_player_get(long player_index)
{
	return (s_engine_player *)g_player_records->data + (player_index & 0xffff);
}

static inline bool engine_team_is_active(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && team >= 0 && team < 8)
	{
		result = (game_engine_multiplayer_state()->team_mask & (1 << team)) != 0;
	}
	return result;
}

// Returns the most shield a player may have by the game options, the juggernaut rules and the handicap. A
// full shield is 1. Shield mode 1 gives none and mode 2 gives 3, but a juggernaut gets 3 only by an option of
// its own. The limits hold for type 2 only; every other type gives 1.
// @retail 0x1588b0
real game_engine_get_maximum_shield(long player_index, long type)
{
	player_index &= 0xffff;
	long index = player_index;
	s_engine_player *player = (s_engine_player *)g_player_records->data + index;
	real result = 1.0f;

	switch (type)
	{
	case 2:
		if (g_current_game_options->engine_index == 7 && juggernaut_is((short)player_index))
		{
			if (g_current_game_options->engine_flags & 2)
			{
				result = 3.0f;
			}
			else
			{
				switch (engine_options()->shield_mode)
				{
				case 0:
					result = 1.0f;
					break;
				case 1:
					result = 0.0f;
					break;
				case 2:
					result = 1.0f;
					break;
				}
			}
		}
		else
		{
			switch (engine_options()->shield_mode)
			{
			case 0:
				result = 1.0f;
				break;
			case 1:
				result = 0.0f;
				break;
			case 2:
				result = 3.0f;
				break;
			}
		}
		switch (player->handicap)
		{
		case 0:
			result *= 1.0f;
			break;
		case 1:
			result *= 0.75f;
			break;
		case 2:
			result *= 0.5f;
			break;
		case 3:
			result *= 0.25f;
			break;
		}
		break;
	}
	return result;
}

static inline bool team_designator_is_assigned(long index)
{
	bool result = false;

	if (index >= 0 && index < 9)
	{
		result = (game_engine_multiplayer_state()->assigned_teams & (1 << index)) != 0;
	}
	return result;
}

// Finds the team designator of the map that a team was given, or -1.
// @retail 0x158990
short game_engine_find_team_designator(long team)
{
	long i;

	for (i = 0; i < 9; i++)
	{
		if (team_designator_is_assigned(i) && game_engine_multiplayer_state()->team_designators[i] == team)
		{
			break;
		}
	}
	if (i == 9)
	{
		i = NONE;
	}
	return i;
}

// Tells whether a player is active on a team and has a unit or may still respawn.
// @retail 0x158a50
bool game_engine_player_is_in_play(long player_index)
{
	s_engine_player *player = engine_player_get(player_index);
	word flags = player->flags;
	bool result = false;

	if ((flags & 1) && !(flags & 2) && player->team != NONE)
	{
		if (player->unit_index != NONE)
			result = true;
		else if (!(flags & 0x4000) && !player_is_out_of_lives(player_index))
			result = true;
	}
	return result;
}

// Counts the active teams, or without teams all players, also those who have left.
// @retail 0x158ab0
long game_engine_count_sides(void)
{
	long count = 0;

	if (game_engine_is_team_variant())
	{
		for (long team = 0; team < 8; team++)
		{
			if (engine_team_is_active(team))
			{
				count++;
			}
		}
	}
	else
	{
		s_record_pool_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		while (data_iterator_next_inlined(&iterator))
		{
			count++;
		}
	}
	return count;
}

/* The same as data_datum_iterator_next, which the original inlines here. */
static inline bool data_datum_iterator_next_inlined(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_next_absolute_index_inlined(data, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		datum = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)datum << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		datum = 0;
	}
	iterator->datum = datum;
	return datum != 0;
}

// Counts teams with players who have not left. A team counts as still in play if a player passes
// game_engine_player_is_in_play or has both low flag bits clear. Stores the last such player, if any.
// @retail 0x158c00
void game_engine_count_teams_still_in_play(long *player_index, long *active_count, long *team_count)
{
	dword field_c_2 = 0;
	dword teams = 0;
	long teams_counted = 0;
	long active_counted = 0;
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_engine_player *player = (s_engine_player *)iterator.datum;
		long team = player->team;
		long datum_index = iterator.datum_index;

		if (!(player->flags & 2) && team >= 0 && team < 16 && team != NONE)
		{
			dword bit = 1 << team;

			if (!(teams & bit))
			{
				teams |= bit;
				teams_counted++;
			}
			if (game_engine_player_is_in_play(datum_index) || !(player->flags & 3))
			{
				*player_index = datum_index;
				if (!(field_c_2 & bit))
				{
					field_c_2 |= bit;
					active_counted++;
				}
			}
		}
	}
	if (team_count)
	{
		*team_count = teams_counted;
	}
	if (active_count)
	{
		*active_count = active_counted;
	}
}

// Sets flags of the globals by the number of players: bit 2 from five, bit 1 from seven and bit 3 from nine.
// @retail 0x158e20
void game_engine_set_player_count_flags(void)
{
	s_engine_player_iterator iterator;
	long count = 0;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		count++;
	}
	if (count > 6)
	{
		game_engine_multiplayer_state()->flags |= 2;
	}
	if (count >= 5)
	{
		game_engine_multiplayer_state()->flags |= 4;
	}
	if (count >= 9)
	{
		game_engine_multiplayer_state()->flags |= 8;
	}
}

/* An element of g_object_headers. */
struct s_engine_unit_header
{
	byte unknown00[8];
	long *object;
};

struct s_engine_unit_definition
{
	byte unknown00[0x1c8];
	long seat_count;
};

// Tells whether anyone sits in one of the seats of a unit.
// @retail 0x158ff0
bool unit_has_seat_occupant(long unit_index)
{
	long *unit = ((s_engine_unit_header *)g_object_headers->data)[unit_index & 0xffff].object;
	s_engine_unit_definition *definition = (s_engine_unit_definition *)g_tag_instances[*unit & 0xffff].bytes;
	long seat_count = definition->seat_count;
	long seat;

	for (seat = 0; seat < seat_count; seat++)
	{
		if (unit_seat_find_seated_child(unit_index, (short)seat) != NONE)
		{
			break;
		}
	}
	return seat != seat_count;
}

/* How far the scoreboard of a local player is open, from 0 to 1. It opens within a quarter of a second. */
static inline real local_player_fraction(long local_index)
{
	real fraction = (real)g_game_engine_local_state.timers[local_index] * g_game_time_globals->rate * 4.0f;

	return PIN(fraction, 0.0f, 1.0f);
}

// Hides the HUD only when the local scoreboard is fully open.
// @retail 0x159170
bool game_engine_hud_is_visible(long player_index)
{
	bool result = true;

	if (game_engine_get())
	{
		if (local_player_fraction(engine_player_get(player_index)->local_index) >= 1.0f)
		{
			result = false;
		}
	}
	return result;
}

// Returns the opacity of the HUD, which fades out as the scoreboard of the local player opens.
// @retail 0x1591e0
real game_engine_get_hud_opacity(long local_index)
{
	real result = 1.0f;

	if (game_engine_get())
	{
		result = 1.0f - local_player_fraction(local_index);
	}
	return result;
}


// Tells whether the view of a local player without a unit is all black, so that it need not be drawn.
// @retail 0x159610
bool game_engine_view_is_blacked_out(void)
{
	bool result = false;

	if (game_engine_get())
	{
		real timer = 1.0f;

		if (g_render_view_storage.view_context.local_user != NONE)
		{
			timer = game_engine_multiplayer_state()->timers[g_render_view_storage.view_context.local_user];
		}

		long local_user = g_render_view_storage.view_context.local_user;

		if (timer >= 1.0f)
		{
			long player_index = NONE;

			if (local_user != NONE)
			{
				player_index = g_local_player_assignments->entries[local_user];
			}
			result = true;
			if (player_index != NONE && engine_player_get(player_index)->unit_index != NONE)
				result = false;
		}
	}
	return result;
}

/* Whether the options keep the carrier of an objective item out of vehicles: bit 4 of the options of flag (1)
   and bomb (9) games, bit 0 of those of ball games (3). Each bit allows it when set. Other games do not
   forbid it. */
static inline bool game_engine_respawn_flag()
{
	bool result = false;
	long mode = g_current_game_options->engine_index;

	if (mode == 1 || mode == 9)
	{
		result = !g_current_game_options->flags22c_bits.bit4;
	}
	else if (mode == 3)
	{
		result = !g_current_game_options->flags22c_bits.bit0;
	}
	return result;
}

// Tells whether the weapon's driver and gunner seat restrictions still apply to the carrier.
// @retail 0x159d40
bool game_engine_bars_carrier_from_vehicles(void)
{
	return game_engine_respawn_flag();
}

// Tells whether the game options let the carrier of an objective item take a vehicle seat with it.
// @retail 0x159d80
bool game_engine_carrier_can_use_vehicles(void)
{
	return !game_engine_respawn_flag();
}

// Tells whether the player is a juggernaut whose weapons use no rounds and never overheat.
// @retail 0x159dd0
bool game_engine_player_has_infinite_ammunition(long player_index)
{
	bool result = false;

	if (game_engine_is_active() && g_current_game_options->engine_index == 7 && juggernaut_is((short)player_index) && (g_current_game_options->engine_flags & 0x20))
	{
		result = true;
	}
	return result;
}

// @retail 0x15dea0
bool game_engine_is_active(void)
{
	return game_engine_get() ? true : false;
}

// Asks for the state the round should change to, except on a client: 1 runs the round, 2 ends it and 3 waits
// for the next one.
// @retail 0x15fe50
void game_engine_request_round_state(long value)
{
	if (g_current_game_options->mode != 4)
	{
		game_engine_multiplayer_state()->requested_round_state = value;
	}
}

// Asks the engine if its rules give a player a bonus: 1 camouflage, 2 more damage, 3 less damage taken.
// @retail 0x15ff50
bool game_engine_player_has_trait(long a, long b)
{
	bool result = false;
	c_engine_peer *engine = game_engine_get();

	if (engine)
	{
		result = engine->p35(a, b);
	}
	return result;
}

// Tells whether the game options give a player the motion sensor, with an option of its own for juggernauts.
// @retail 0x15fef0
bool game_engine_player_has_motion_sensor(long player_index)
{
	bool result = true;

	if (game_engine_get())
	{
		if (g_current_game_options->engine_index == 7 && juggernaut_is((short)player_index))
		{
			result = g_current_game_options->flags22c_bits.bit0;
		}
		else
		{
			result = g_current_game_options->variant_flags.bit1;
		}
	}
	return result;
}

/* The multiplayer globals tag. equipment lists the vehicles that the game options can put on a map; the two
   lists of pickups hold the items that the options can forbid. */
struct s_tag_reference
{
	dword group_tag;
	long index;
};

struct s_multiplayer_equipment
{
	s_tag_reference references[12];
};

struct s_multiplayer_globals_data
{
	byte unknown00[0x74];
	s_multiplayer_equipment *equipment;
	byte unknown78[4];
	s_tag_reference *paired_pickups;
	byte unknown80[4];
	s_tag_reference *individual_pickup_references;
};

struct s_multiplayer_globals_tag
{
	byte unknown00[0xc];
	s_multiplayer_globals_data *data;
};

static inline s_multiplayer_globals_data *multiplayer_globals_data()
{
	return ((s_multiplayer_globals_tag *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->data;
}

/* Draws an option from 1 to range. */
static inline char random_option(short range)
{
	return (char)(random_index((dword *)&g_random_seeds->deterministic_seed, range) + 1);
}

/* Stores the map item placements. Vehicle selection uses the options alone, without reading the entries.
   An unknown option keeps the map's default_value and leaves the model variant in name unchanged.
   Explicit vehicle choices set name to the chosen variant or 0 for the usual one. */
class c_engine_equipment
{
public:
	long choose_five_way_vehicle(long default_value, char option, long *name);
	long choose_two_way_vehicle(long default_value, char option, long *name);
	long choose_single_vehicle(long default_value, char option, long *name);
	long choose_four_way_vehicle(long default_value, char option, long *name);
	long choose(long default_value, long *name, char kind);
	void release_entry(long object_index, long index);

	s_netgame_entry_state entries[100];
};

// Picks the vehicle for the first two kinds of placement by an option: one of five, random, none or default.
// @retail 0x15a140
long c_engine_equipment::choose_five_way_vehicle(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[0].index;
		*name = 0;
		break;
	case 2:
		result = data->equipment->references[0].index;
		*name = 0x5000694;
		break;
	case 3:
		result = data->equipment->references[1].index;
		*name = 0;
		break;
	case 4:
		result = data->equipment->references[6].index;
		*name = 0;
		break;
	case 5:
		result = data->equipment->references[5].index;
		*name = 0;
		break;
	case 6:
		do
		{
			result = choose_five_way_vehicle(default_value, random_option(5), name);
		}
		while (result == NONE);
		break;
	case 7:
		result = NONE;
		break;
	}
	return result;
}

// Picks the vehicle for the third and fifth kind of placement: one of two, random, none or default.
// @retail 0x15a250
long c_engine_equipment::choose_two_way_vehicle(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[2].index;
		*name = 0xb00078b;
		break;
	case 2:
		result = data->equipment->references[3].index;
		*name = 0xb00078b;
		break;
	case 3:
		do
		{
			result = choose_two_way_vehicle(default_value, random_option(2), name);
		}
		while (result == NONE);
		break;
	case 4:
		result = NONE;
		break;
	}
	return result;
}

// For placement kind 4, options 1 and 2 select the same vehicle. Option 3 retries until it finds
// that vehicle. Option 4 selects none. Unrecognized options keep the map default.
// @retail 0x15a310
long c_engine_equipment::choose_single_vehicle(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[4].index;
		*name = 0;
		break;
	case 2:
		result = data->equipment->references[4].index;
		*name = 0;
		break;
	case 3:
		do
		{
			result = choose_single_vehicle(default_value, random_option(2), name);
		}
		while (result == NONE);
		break;
	case 4:
		result = NONE;
		break;
	}
	return result;
}

// Picks the vehicle for the last two kinds of placement: one of four, random, none or default.
// @retail 0x15a3d0
long c_engine_equipment::choose_four_way_vehicle(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[7].index;
		*name = 0;
		break;
	case 2:
		result = data->equipment->references[9].index;
		*name = 0;
		break;
	case 3:
		result = data->equipment->references[8].index;
		*name = 0;
		break;
	case 4:
		result = data->equipment->references[10].index;
		*name = 0;
		break;
	case 5:
		do
		{
			result = choose_four_way_vehicle(default_value, random_option(4), name);
		}
		while (result == NONE);
		break;
	case 6:
		result = NONE;
		break;
	}
	return result;
}

/* The options that choose the vehicles, one for each kind of placement from 1 to 7. */
struct s_options_equipment
{
	byte unknown00[0x209];
	char options[7];
};

// Chooses the vehicle of a placement by its kind, 1 to 7. No caller passes another kind.
// @retail 0x15a4d0
long c_engine_equipment::choose(long default_value, long *name, char kind)
{
	switch (kind)
	{
	case 1:
		return choose_five_way_vehicle(default_value, ((s_options_equipment *)g_current_game_options)->options[0], name);
	case 2:
		return choose_five_way_vehicle(default_value, ((s_options_equipment *)g_current_game_options)->options[1], name);
	case 3:
		return choose_two_way_vehicle(default_value, ((s_options_equipment *)g_current_game_options)->options[2], name);
	case 4:
		return choose_single_vehicle(default_value, ((s_options_equipment *)g_current_game_options)->options[3], name);
	case 5:
		return choose_two_way_vehicle(default_value, ((s_options_equipment *)g_current_game_options)->options[4], name);
	case 6:
		return choose_four_way_vehicle(default_value, ((s_options_equipment *)g_current_game_options)->options[5], name);
	case 7:
		return choose_four_way_vehicle(default_value, ((s_options_equipment *)g_current_game_options)->options[6], name);
	default:
		__assume(0);
	}
}

// Returns the tag of an item, or -1 when the game options forbid that kind of item.
// @retail 0x15a5b0
long game_engine_filter_item_by_options(long tag_index)
{
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	if (tag_index == data->paired_pickups[0].index && !TEST_FIELD_BIT(engine_options()->flags_bit10) ||
		tag_index == data->paired_pickups[1].index && !TEST_FIELD_BIT(engine_options()->flags_bit10) ||
		tag_index == data->individual_pickup_references[0].index && !TEST_FIELD_BIT(engine_options()->flags_bit9) ||
		tag_index == data->individual_pickup_references[1].index && (!TEST_FIELD_BIT(engine_options()->flags_bit8) || engine_options()->shield_mode == 1))
	{
		return NONE;
	}
	return tag_index;
}

/* An object, with the fields of units and items that this file reads. netgame_entry is the map item placement
   that created it, or NONE; for an item, unit_index is the unit that holds it. */
struct s_engine_object
{
	long definition_index;
	byte unknown04[0x30 - 4];
	point3f position;
	byte unknown3c[0xaa - 0x3c];
	byte type;
	byte unknownab[0xaf - 0xab];
	char netgame_entry;
	byte unknownb0[0xd4 - 0xb0];
	long simulation_index;
	byte unknownd8[0x10a - 0xd8];
	word : 2;
	word flag10a_bit2 : 1;
	word : 13;
	byte unknown10c[0x12c - 0x10c];
	word flag12c_bit0 : 1;
	word flag12c_bit1 : 1;
	word : 14;
	byte unknown12e[0x13c - 0x12e];
	long player_index;
	byte unknown140[0x150 - 0x140];
	long cleanup_start_time;
	long unit_index;
	byte unknown158[0x16c - 0x158];
	union
	{
		byte weapon_status_flags;
		struct
		{
			word flag16c_bit0_5 : 6;
			word flag16c_bit6 : 1;
			word flag16c_bit7 : 1;
		};
	};
	byte unknown16e[0x17e - 0x16e];
	short objective_slot;
};

struct s_engine_object_header
{
	byte unknown00[8];
	s_engine_object *object;
};

static inline s_engine_object *engine_object_get(long object_index)
{
	return ((s_engine_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* Marks fields of an object as changed, so that they are sent to the other machines. */
static inline void engine_object_mark_dirty(long object_index, dword mask)
{
	s_engine_object *object = engine_object_get(object_index);

	if (object->simulation_index != NONE)
	{
		simulation_entity_mark_changed(object->simulation_index, mask);
	}
}

/* Finds an item in the list of objective items, or returns 0. */
static inline s_game_engine_object_entry *game_engine_object_entry(long object_index)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	s_game_engine_object_entry *result = 0;

	for (long i = 0; i < globals->object_count; i++)
	{
		if (globals->objects[i].object_index == object_index)
		{
			result = &globals->objects[i];
		}
	}
	return result;
}

/* A map item placement of the scenario. Its tag is a collection of items ('itmc') or of vehicles ('vehc'). */
struct s_scenario_netgame_equipment
{
	byte unknown00[0xe];
	short spawn_time;
	byte unknown10[0x58 - 0x10];
	dword group_tag;
	long tag_index;
	byte unknown60[0x90 - 0x60];
};

struct s_scenario_netgame_equipment_view
{
	byte unknown00[0x124];
	s_scenario_netgame_equipment *equipment;
};

struct s_item_collection
{
	byte unknown00[8];
	short spawn_time;
};

// Returns the seconds until a map item comes back: its own time, that of its collection, or 30.
// @retail 0x15ac50
long game_engine_get_item_spawn_time(long index)
{
	s_scenario_netgame_equipment *equipment = &((s_scenario_netgame_equipment_view *)g_scenario)->equipment[index];
	real seconds = 30.0f;
	if (equipment->spawn_time)
	{
		seconds = (real)equipment->spawn_time;
	}
	else if ((equipment->group_tag == 'itmc' || equipment->group_tag == 'vehc') && equipment->tag_index != NONE)
	{
		s_item_collection *collection = (s_item_collection *)g_tag_instances[equipment->tag_index & 0xffff].bytes;
		if (collection->spawn_time)
			seconds = (real)collection->spawn_time;
	}
	return real_to_long(seconds);
}

// Unlinks an object from the map item placement that created it. A client changes only the object.
// @retail 0x15b1e0
void c_engine_equipment::release_entry(long object_index, long index)
{
	s_engine_object *object = (((s_engine_object_header *)g_object_headers->data) + (object_index & 0xffff))->object;

	if (g_current_game_options->mode != 4)
	{
		entries[index].index = NONE;
	}
	object->netgame_entry = NONE;
}

// Unlinks an object from the map item placement of the running game that created it. index is read through a
// volatile pointer to match the original's code.
// @retail 0x15b220
void game_engine_release_map_item(long object_index, long index)
{
	s_engine_object *object = engine_object_get(object_index);

	if (g_current_game_options->mode != 4)
	{
		game_engine_multiplayer_state()->netgame_entries[*(long const volatile *)&index].index = NONE;
	}
	object->netgame_entry = NONE;
}

void game_results_add_statistic(long a, long c, long b, long delta);

// Adds to a counter of the game results for a player and, if asked, for the team of the player. The pointers
// to the parameters are there to match the original's code.
// @retail 0x15b930
void game_results_add_player_counter(long player_index, bool by_team, long counter, long delta)
{
	long index = player_index & 0xffff;
	long const *counter_reference = &counter;
	long const *delta_reference = &delta;
	long team;

	if (by_team)
	{
		team = ((s_engine_player *)g_player_records->data)[index].team;
	}
	else
	{
		team = NONE;
	}
	game_results_add_statistic(index, team, *counter_reference, *delta_reference);
}

long game_results_category_from_damage_type(byte code);
void game_results_add_category_statistic(long b, long a, long c, long delta);

short g_game_engine_next_shot_id = 42;

// Counts a shot of a player and logs it under a new identifier, so that a hit can be credited later. The log
// holds eight shots; a new one takes a free entry, one older than a minute, or else the oldest.
// @retail 0x15cca0
short player_shot_log_add(long player_index, byte code)
{
	short result = NONE;

	if (game_engine_get() && player_index != NONE)
	{
		long maximum_age = g_game_time_globals->ticks_per_second * 60;
		s_engine_player *player = engine_player_get(player_index);
		long slot = 0;
		long oldest_age = 0;
		long i;

		for (i = 0; i < 8; i++)
		{
			s_engine_player_mark *mark = &player->marks[i];
			long age = g_game_time_globals->game_time - mark->time;

			if (mark->identifier == NONE || age > maximum_age)
			{
				slot = i;
				break;
			}
			if (age > oldest_age)
			{
				slot = i;
				oldest_age = age;
			}
		}
		long time = g_game_time_globals->game_time;
		result = g_game_engine_next_shot_id++;
		player->marks[slot].identifier = result;
		player->marks[slot].code = code;
		player->marks[slot].time = time;
		game_results_add_category_statistic(player_index & 0xffff, 4, game_results_category_from_damage_type(code), 1);
	}
	return result;
}

/* Asks the engine about two teams. The result is true when they are enemies, the opposite of what the name
   says. */
static inline bool game_engine_teams_friendly(short team, short other_team)
{
    bool result = false;
    c_engine_peer *engine = game_engine_get();

    if (engine)
    {
        result = engine->p27(team, other_team);
    }
    return result;
}

// Counts a logged shot as a hit if it struck an enemy, and removes it from the log.
// @retail 0x15cd90
void player_shot_log_credit_hit(long player_index, short identifier, long other_player_index)
{
	s_engine_player *player = (s_engine_player *)datum_get_inlined(g_player_records, player_index);

	if (identifier != NONE && player && game_engine_get())
	{
		if (game_engine_teams_friendly(engine_player_get(other_player_index)->team, player->team))
		{
			for (long i = 0; i < 8; i++)
			{
				s_engine_player_mark *mark = &player->marks[i];

				if (mark->identifier == identifier)
				{
					game_results_add_category_statistic(player_index & 0xffff, 5, game_results_category_from_damage_type(mark->code), 1);
					mark->identifier = NONE;
				}
			}
		}
	}
}

// Tells whether no player of a team has a unit or a life left, in a team game with limited lives.
// @retail 0x15db80
bool game_engine_team_is_eliminated(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && g_current_game_options->lives_per_round > 0)
	{
		s_engine_player_iterator iterator;

		result = true;
		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			s_engine_player *player = iterator.player;

			if (player->team == team && (player->unit_index != NONE || player->remaining_life_count != 0))
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

static inline void game_engine_player_mark_dirty(short absolute_index, dword mask)
{
	if (game_engine_get())
	{
		long index = game_engine_multiplayer_state()->slots[absolute_index];

		if (index != NONE)
		{
			simulation_entity_mark_changed(index, mask);
		}
	}
}

void game_results_rearrange_players(void);

// Tells the engine that a player moved to another index and has the state of both sent again.
// @retail 0x158000
void game_engine_on_player_index_changed(long previous_index, long player_index)
{
	c_engine_peer *engine = game_engine_get();

	if (engine)
	{
		long absolute_index = player_index & 0xffff;

		engine->p9(previous_index, player_index);
		game_engine_player_mark_dirty((short)previous_index, 0x7ff);
		game_engine_player_mark_dirty((short)absolute_index, 0x7ff);
		game_results_rearrange_players();
	}
}

// Keeps a player who was thrown out of a vehicle from entering one for two seconds.
// @retail 0x152140
void player_block_vehicle_entry(long player_index)
{
	if (g_current_game_options->mode != 4)
	{
		s_engine_player *player = engine_player_get(player_index);
		player->flags |= 0x800;
		player->vehicle_entry_ban_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 2.0f);
		game_engine_player_mark_dirty((short)player_index, 0x100);
	}
}

// Clears the respawn countdown and hides the death marker for each player still in the game.
// @retail 0x15dc40
void game_engine_reset_respawn_times(void)
{
	s_engine_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long absolute_index = iterator.index & 0xffff;

		iterator.player->respawn_ticks = 0;
		game_engine_multiplayer_state()->players[absolute_index].has_death_marker = 0;
		game_engine_player_mark_dirty((short)absolute_index, 1);
	}
}

// Notes again which player owns the unit that holds an objective item.
// @retail 0x15e300
void game_engine_update_objective_holder(long object_index)
{
	if (game_engine_get())
	{
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

		if (entry->other_index != NONE)
		{
			entry->carrier_player_index = engine_object_get(entry->other_index)->player_index;
		}
	}
}

// Records the unit and the player that took an objective item and tells the engine.
// @retail 0x15e250
void game_engine_on_objective_picked_up(long object_index, long other_index)
{
	if (game_engine_get())
	{
		s_engine_object *object = engine_object_get(object_index);
		s_engine_object *other = engine_object_get(other_index);
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

		entry->other_index = other_index;
		entry->carrier_player_index = other->player_index;
		object->weapon_status_flags |= 0x80;
		game_engine_get()->p23(object_index, other_index);
	}
}

// Records that nobody holds an objective item any more and tells the engine who dropped it.
// @retail 0x15e460
void game_engine_on_objective_dropped(long object_index, long value)
{
	s_engine_object *object = engine_object_get(object_index);
	s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

	object->flag16c_bit7 = false;
	entry->other_index = NONE;
	entry->carrier_player_index = NONE;
	game_engine_get()->p24(object_index, value);
}

// Tells whether a player has shields by the game options, which can give them to juggernauts alone.
// @retail 0x15eb20
bool game_engine_player_has_shields(long player_index)
{
	bool result = true;
	if (game_engine_get() && player_index != NONE)
	{
		if (g_current_game_options->engine_index == 7)
		{
			if (juggernaut_is((short)player_index) && (g_current_game_options->engine_flags & 2))
				result = true;
			else
				result = engine_options()->shield_mode != 1;
		}
		else
			result = engine_options()->shield_mode != 1;
	}
	return result;
}

/* The multiplayer globals' list of the weapons that a weapon set can swap. */
struct s_multiplayer_globals_blocks
{
	byte unknown00[0x68];
	long count;
	s_tag_reference *elements;
};

// Finds a tag in the list of weapons that the weapon set option can swap, or -1.
// @retail 0x15eb80
long game_engine_find_swappable_weapon(long tag_index)
{
	s_multiplayer_globals_blocks *data = (s_multiplayer_globals_blocks *)multiplayer_globals_data();
	long result = NONE;

	if (data->count > 0)
	{
		for (long i = 0; i < data->count; i++)
		{
			if (tag_index == data->elements[i].index)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Lets the game engine draw its own things in the world for the local player of the view.
// @retail 0x1595d0
void game_engine_render_world_for_player(void)
{
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];

		if (player_index != NONE)
		{
			c_engine_peer *engine = game_engine_get();

			if (engine)
			{
				engine->p13(player_index);
			}
		}
	}
}

// Lets the game engine draw its own marks on the HUD of a player.
// @retail 0x15ea50
void game_engine_render_hud_for_player(long player_index)
{
	c_engine_peer *engine = game_engine_get();

	if (engine && player_index != NONE)
	{
		engine->p14(player_index);
	}
}

/* A weapon tag. The type is 0 for a plain weapon and tells the kind of an objective item otherwise. */
struct s_engine_weapon_definition
{
	byte unknown00[0x290];
	short objective_type;
};

// Tells the engine a player is at an objective item, or restarts the cleanup time of a plain weapon.
// @retail 0x15e8e0
void game_engine_on_player_at_weapon(long object_index, long value)
{
	c_engine_peer *engine = game_engine_get();

	if (engine)
	{
		s_engine_object *object = engine_object_get(object_index);

		if ((1 << object->type) & 4)
		{
			if (((s_engine_weapon_definition *)g_tag_instances[object->definition_index & 0xffff].bytes)->objective_type)
			{
				engine->p17(value, object_index);
			}
			else
			{
				object->cleanup_start_time = g_game_time_globals->game_time;
			}
		}
	}
}

// Adds an item to the list of up to eight objective items, with the team or place it belongs to.
// @retail 0x15e050
void game_engine_register_objective(long object_index, short value)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();

	if (g_game_engine_table[globals->engine_index])
	{
		s_engine_object *object = engine_object_get(object_index);
		long count = globals->object_count;

		if (count < sizeof(globals->objects) / sizeof(globals->objects[0]))
		{
			s_game_engine_object_entry *entry;

			globals->object_count = count + 1;
			object->flag16c_bit6 = true;
			entry = &globals->objects[count];
			object->objective_slot = value;
			engine_object_mark_dirty(object_index, 0x1000);
			entry->objective_slot = value;
			entry->object_index = object_index;
			entry->other_index = NONE;
			entry->carrier_player_index = NONE;
			g_game_engine_table[globals->engine_index]->p21(object_index);
			if (object->unit_index != NONE)
			{
				game_engine_on_objective_picked_up(object_index, object->unit_index);
			}
		}
	}
}

// Takes an item off the list of objective items, after noting that its holder lost it.
// @retail 0x15e130
void game_engine_unregister_objective(long object_index)
{
	if (game_engine_get())
	{
		s_engine_object *object = engine_object_get(object_index);
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);
		long index;

		if (entry->other_index != NONE)
		{
			game_engine_on_objective_dropped(object_index, object->unit_index);
		}
		game_engine_get()->p22(object_index);
		object->flag16c_bit6 = false;
		object->objective_slot = NONE;
		engine_object_mark_dirty(object_index, 0x1000);
		index = entry - game_engine_multiplayer_state()->objects;
		if (index < game_engine_multiplayer_state()->object_count - 1)
		{
			game_engine_multiplayer_state()->objects[index] = game_engine_multiplayer_state()->objects[game_engine_multiplayer_state()->object_count - 1];
		}
		game_engine_multiplayer_state()->object_count--;
	}
}

void __stdcall object_request_deletion(long a);

// Copies the objective list before removing entries, since each removal can move the last item into the gap.
// @retail 0x15e4d0
void game_engine_delete_all_objectives(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	long objects[8];
	long count = 0;
	long i;

	for (i = 0; i < globals->object_count; i++)
	{
		objects[count++] = globals->objects[i].object_index;
	}
	for (i = 0; i < count; i++)
	{
		long object_index = objects[i];

		game_engine_unregister_objective(object_index);
		object_request_deletion(object_index);
	}
}

// Takes an objective item off the list when its object is being deleted.
// @retail 0x15e7a0
void __stdcall game_engine_on_object_deleted(long object_index)
{
	s_engine_object *object = engine_object_get(object_index);

	if (((1 << object->type) & 4) && TEST_FIELD_BIT(object->flag16c_bit6))
	{
		game_engine_unregister_objective(object_index);
	}
}

/* The functions that are told about every object that is being deleted. */
void __stdcall objects_notify_object_removed(long object_index);
void __stdcall lights_on_object_deleted(long object_index);
void __stdcall ai_on_object_deleted(long object_index);
void __stdcall players_on_object_deleted(long object_index);
void __stdcall first_person_weapons_on_object_deleted(long object_index);
void __stdcall hs_on_object_deleted(long object_index);
void __stdcall effects_on_object_deleted(long object_index);

void (__stdcall *g_object_deletion_callback_table[])(long object_index) =
{
	objects_notify_object_removed,
	lights_on_object_deleted,
	ai_on_object_deleted,
	players_on_object_deleted,
	first_person_weapons_on_object_deleted,
	game_engine_on_object_deleted,
	hs_on_object_deleted,
	effects_on_object_deleted,
};

// Every three seconds, the host marks each player's connection statistics for transmission.
// @retail 0x15ece0
void game_engine_refresh_connection_statistics(void)
{
	if (g_current_game_options->mode != 4)
	{
		s_game_time_globals *time = g_game_time_globals;
		s_game_engine_globals *globals = game_engine_multiplayer_state();

		if (time->game_time >= globals->update_time + time->ticks_per_second * 3)
		{
			for (long i = 0; i < 16; i++)
			{
				game_engine_player_mark_dirty((short)i, 0x10);
			}
			globals->update_time = time->game_time;
		}
	}
}

// Tells whether a player, or the team of the player, is in the lead and whether the lead is shared.
// @retail 0x159460
void game_engine_get_player_standing(long player_index, bool *leading, bool *tied)
{
	long absolute_index = player_index & 0xffff;
	s_engine_player *player = (s_engine_player *)g_player_records->data + absolute_index;
	bool is_tied = false;
	bool is_leading = true;

	if (game_engine_is_team_variant())
	{
		long score = statborg_get_team_score(player->team);

		for (long team = 0; team < 8; team++)
		{
			if (team != player->team && game_engine_team_is_active(team))
			{
				long difference = statborg_get_team_score(team) - score;

				if (difference == 0)
				{
					is_tied = true;
				}
				else if (difference > 0)
				{
					is_leading = false;
					break;
				}
			}
		}
	}
	else
	{
		long score = game_engine_get_individual_score(player_index);
		s_engine_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.index != player_index)
			{
				long difference = game_engine_get_individual_score(iterator.index) - score;

				if (difference == 0)
				{
					is_tied = true;
				}
				if (difference > 0)
				{
					is_leading = false;
					break;
				}
			}
		}
	}
	if (is_leading)
	{
		*leading = true;
		*tied = is_tied;
	}
	else
	{
		*leading = false;
		*tied = false;
	}
}

#include "object_iterator.h"

// Links every vehicle and item of the map to its placement again. Of two objects with the same placement the
// later one keeps it. The two locals share a struct to match the original's code.
// @retail 0x15adb0
void game_engine_rebind_map_items(s_netgame_entry_state *entries)
{
	struct { s_engine_object *object; s_object_table_cursor iterator; } local;
	s_scenario_netgame_view *scenario = (s_scenario_netgame_view *)g_scenario;

	game_engine_clear_map_item_entries(entries);
	object_iterator_new(&local.iterator, 0x1e, 0);
	while ((local.object = (s_engine_object *)object_advance_walk(&local.iterator)) != 0)
	{
		long index = local.object->netgame_entry;

		if (index >= 0 && index < scenario->count)
		{
			if (entries[index].index != NONE)
			{
				((c_engine_equipment *)entries)->release_entry(entries[index].index, index);
			}
			entries[index].respawn_time = 0;
			entries[index].index = local.iterator.object_index;
		}
		else
		{
			local.object->netgame_entry = NONE;
		}
	}
}

bool game_engine_is_opposing_team(short a, short b);

// Returns the damage factor between players: handicap, bonuses, spawn protection and friendly fire.
// @retail 0x15dec0
real game_engine_damage_scale_between_players(long player_index, long other_index)
{
	real result = 1.0f;

	if (game_engine_get() && player_index != other_index)
	{
		result = 1.0f;

		if (player_index != NONE)
		{
			switch (engine_player_get(player_index)->handicap)
			{
			case 0:
				result *= 1.0f;
				break;
			case 1:
				result *= 0.75f;
				break;
			case 2:
				result *= 0.5f;
				break;
			case 3:
				result *= 0.25f;
				break;
			}
			if (other_index != NONE)
			{
				if (game_engine_player_has_trait(player_index, 2))
				{
					result *= 1.5f;
				}
				if (game_engine_player_has_trait(other_index, 3))
				{
					result *= 0.5f;
				}
				if (engine_player_get(other_index)->spawn_protection_ticks > 0)
				{
					result *= 0.1f;
				}
				if (!TEST_FIELD_BIT(engine_options()->flags_bit7) && !game_engine_is_opposing_team(engine_player_get(player_index)->team, engine_player_get(other_index)->team))
				{
					result = 0.0f;
				}
			}
		}
	}
	return result;
}

// Uses the earliest friendly respawn with at least minimum ticks left. Keeps maximum ticks if no
// qualifying countdown is shorter. The search includes the player's own countdown.
// @retail 0x15d6c0
void player_join_team_respawn(long player_index, long maximum, long minimum)
{
	s_engine_player *player = engine_player_get(player_index);
	s_engine_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		s_engine_player *other = iterator.player;

		if (other->respawn_ticks > 0 &&
			!game_engine_get()->p27(other->team, player->team) &&
			other->respawn_ticks >= minimum && other->respawn_ticks < maximum)
		{
			maximum = other->respawn_ticks;
		}
	}
	player->respawn_ticks = maximum;
}

// Finds the first entry of a list of game types that covers a game type, or -1. Types 1 (flag) and 9 (bomb)
// count as the same. Entry 12 covers every type, 13 and 14 all but those two, and 0 stands for no game
// engine. The pointer to count matches the original's code.
// @retail 0x15a090
long game_engine_type_list_find(long type, long count, short const *types)
{
	long const *count_reference = &count;
	long result = NONE;
	long i;

	if (game_engine_get())
	{
		for (i = 0; i < *count_reference; i++)
		{
			short entry = types[i];
			bool match = entry == type;

			if ((type == 9 || type == 1) && (entry == 9 || entry == 1))
			{
				match = true;
			}
			if (entry == 12)
			{
				match |= true;
			}
			else if (entry == 13)
			{
				match |= type != 1 && type != 9;
			}
			else if (entry == 14)
			{
				match |= type != 1 && type != 9;
			}
			if (match)
			{
				result = i;
				break;
			}
		}
	}
	else
	{
		for (i = 0; i < *count_reference; i++)
		{
			if (types[i] == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Before the first round or a full map reset, requests deletion of the old objects and sets each placement
// to try spawning on its next update. Only placements that match the game type get that update.
// @retail 0x15ad30
void game_engine_restart_map_items(s_netgame_entry_state *entries)
{
	if (g_current_game_options->mode != 4)
	{
		s_scenario_netgame_view *scenario = (s_scenario_netgame_view *)g_scenario;

		if (TEST_FIELD_BIT(engine_options()->flags_bit3) || game_engine_multiplayer_state()->current_round_index == 0)
		{
			for (short i = 0; i < scenario->count; i++)
			{
				if (entries[i].index != NONE)
				{
					object_request_deletion(entries[i].index);
					entries[i].index = NONE;
				}
				entries[i].respawn_time = 1;
				entries[i].abandoned_time = 0;
			}
		}
	}
}

void __stdcall game_engine_add_team_score(long team, long delta);
void game_engine_win_round(long player_or_team, bool value);

static __forceinline bool score_teams_enabled()
{
	bool result = false;

	if (game_engine_get())
	{
		result = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
	}
	return result;
}

static __forceinline void add_clamped_score(short *score, short delta)
{
	*score = (short)PIN(*score + delta, -30000, 30000);
}

// Adds points to a player and the team, and ends the round when the score to win is reached. A score stays
// between -30000 and 30000. Returns false when no round is running or there is no player.
// @retail 0x15b7c0
bool game_engine_add_player_score(long delta, long player_index)
{
	bool result = false;
	s_game_engine_globals *globals = game_engine_multiplayer_state();

	if (game_engine_get() && globals->round_state == 1 &&
		(g_current_game_options->mode == 4 || globals->requested_round_state == 1) && player_index != NONE)
	{
		long index = player_index & 0xffff;
		s_engine_player *player = &((s_engine_player *)g_player_records->data)[index];
		add_clamped_score(&globals->statborg.players[index].score, (short)delta);
		if (game_engine_get() && globals->statborg_entity_index != NONE)
		{
			simulation_entity_mark_changed(globals->statborg_entity_index, 1 << index);
		}
		result = true;
		if (score_teams_enabled() && player->team != NONE)
		{
			game_engine_add_team_score(player->team, delta);
		}
		else if (!score_teams_enabled() && delta > 0 && g_current_game_options->score_to_win &&
			globals->statborg.players[player_index & 0xffff].score >= g_current_game_options->score_to_win)
		{
			game_engine_win_round(player_index, 0);
		}
		game_engine_multiplayer_state()->flags |= 0x20;
	}
	return result;
}

/* The fields of a unit that belong to its active camouflage. */
struct s_engine_unit_effect
{
	byte unknown00[0x134];
	union
	{
		dword flags134;
		struct
		{
			dword unknown134 : 3;
			dword has_active_camouflage : 1;
			dword is_secondary_fade_active : 1;
			dword : 27;
		};
	};
	byte unknown138[0x2b0 - 0x138];
	real camouflage_strength;
	real value2b4;
	real camouflage_fade_rate;
};

static __forceinline s_engine_object *effect_object_get(long object_index)
{
	s_engine_object_header *headers = (s_engine_object_header *)g_object_headers->data;
	long index = object_index & 0xffff;
	return (headers + index)->object;
}

// Starts a timed effect of a player. Only effect 0 does something here: it turns on the active camouflage of
// the unit. The effect is read through a pointer to match the original's code.
// @retail 0x152240
void player_powerup_effect_begin(long player_index, short effect)
{
	short const *effect_reference = &effect;

	if (*effect_reference == 0)
	{
		long unit_index = engine_player_get(player_index)->unit_index;
		s_engine_unit_effect *unit = (s_engine_unit_effect *)effect_object_get(unit_index);

		unit->has_active_camouflage = true;
		unit->camouflage_fade_rate = 0.25f;
		s_engine_object *object = effect_object_get(unit_index);
		if (object->simulation_index != NONE)
		{
			simulation_entity_mark_changed(object->simulation_index, 0x800000);
		}
	}
}

// Renews a timed effect of a player that is running, setting both camouflage flags of the unit.
// @retail 0x1522b0
void player_extend_timed_effect(long player_index, short effect)
{
	if (effect == 0)
	{
		long unit_index = engine_player_get(player_index)->unit_index;
		s_engine_unit_effect *unit = (s_engine_unit_effect *)effect_object_get(unit_index);
		/* The second lookup of the same unit matches the original's code. */
		s_engine_unit_effect *same_unit = (s_engine_unit_effect *)effect_object_get(unit_index);

		unit->has_active_camouflage = true;
		same_unit->is_secondary_fade_active = true;
		unit->camouflage_fade_rate = 0.25f;
		s_engine_object *object = effect_object_get(unit_index);
		if (object->simulation_index != NONE)
		{
			simulation_entity_mark_changed(object->simulation_index, 0x800000);
		}
	}
}

void simulation_object_mark_changed(long object_index, dword mask);

// Lowers the active camouflage of a player to one half at most, as for the carrier of an objective.
// @retail 0x15fe70
void player_weaken_camouflage(long player_index)
{
	if (player_index != NONE)
	{
		s_engine_player *player = engine_player_get(player_index);

		if (player->unit_index != NONE)
		{
			s_engine_unit_effect *unit = (s_engine_unit_effect *)engine_object_get(player->unit_index);

			if (TEST_FIELD_BIT(unit->has_active_camouflage))
			{
				unit->camouflage_strength = unit->camouflage_strength > 0.5f ? 0.5f : unit->camouflage_strength;
				simulation_object_mark_changed(player->unit_index, 0x800000);
			}
		}
	}
}

void game_finish_countdown_start(void);

// Starts the countdown to the end of the game unless it runs already or this is a client.
// @retail 0x15ba00
void game_engine_finish_game(void)
{
	if (!g_current_game_options->finish_countdown_started && g_current_game_options->mode != 4)
	{
		game_finish_countdown_start();
	}
}

void game_engine_format_time(long seconds, word *text);
word *unicode_string_format(word *buffer, word const *format, ...);

__declspec(noinline) void game_engine_score_to_text(long value, word *text);

// Writes a score as text: as a time in the games that count seconds, else as a number.
// @retail 0x159130
void game_engine_score_to_text(long value, word *text)
{
	switch (g_current_game_options->engine_index)
	{
	case 3:
	case 4:
	case 8:
		game_engine_format_time(value, text);
		break;
	default:
		unicode_string_format(text, (word const *)L"%d", value);
		break;
	}
}

long object_list_create(void);
void object_list_prepend(long list_index, long object_index);

// Makes an object list for scripts that holds every objective item.
// @retail 0x15e730
long game_engine_get_objective_list(void)
{
	long list_index = object_list_create();

	if (list_index != NONE)
	{
		s_game_engine_globals *globals = game_engine_multiplayer_state();

		if (game_engine_get())
		{
			for (long i = 0; i < globals->object_count; i++)
			{
				object_list_prepend(list_index, globals->objects[i].object_index);
			}
		}
	}
	return list_index;
}

// Asks for the end of the round and announces it, unless the caller skips that or the game is over. The
// pointer to the parameter matches the original's code.
// @retail 0x15b980
void game_engine_request_round_end(bool skip_event)
{
	bool const *skip_reference = &skip_event;
	s_event event;

	if (g_current_game_options->mode != 4)
	{
		game_engine_multiplayer_state()->requested_round_state = 2;
		if (g_current_game_options->mode != 4 && !g_current_game_options->finish_countdown_started && !*skip_reference)
		{
			game_engine_event_initialize_inline(&event, 0, 0x1f);
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
	}
}

void game_engine_add_team_statistic(long team, s_statborg *statistics, long field, long counter, short delta);
void game_engine_add_player_statistic(long player_index, long counter, s_statborg *statistics, long field, long delta, bool by_team);

// Changes the score of a team and tests the score to win. The option at +0x1e0 decides how: 0 adds the
// points, 1 takes the lowest and 2 the highest score of the players of the team, which can only raise the
// score. Flag, ball and bomb games also keep the points in a statistic of their own.
// @retail 0x15b650
void __stdcall game_engine_add_team_score(long team, long delta)
{
	s_statborg *statistics = game_engine_statborg_inline();
	long mode = *(long *)((byte *)g_current_game_options + 0x1e0);
	long old_score = statistics->teams[team].score;
	long score = (long)0x80000000;
	if (mode == 0)
		score = old_score + delta;
	else
	{
		s_engine_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.player->team == team)
			{
				long current = statistics->players[iterator.index & 0xffff].score;
				if (score == (long)0x80000000) score = current;
				else switch (*(long *)((byte *)g_current_game_options + 0x1e0))
				{
				case 1: if (score > current) score = current; break;
				case 2: if (score <= current) score = current; break;
				}
			}
		}
		if (score <= old_score) return;
	}
	if (score != old_score)
	{
		game_engine_add_team_statistic(team, statistics, 0, NONE, score - old_score);
		switch (g_current_game_options->engine_index)
		{
		case 1: game_results_add_statistic(NONE, team, 0xe, score - old_score); break;
		case 3: game_results_add_statistic(NONE, team, 0x17, score - old_score); break;
		case 9: game_results_add_statistic(NONE, team, 0x12, score - old_score); break;
		}
	}
	if (score > old_score && g_current_game_options->score_to_win && score >= g_current_game_options->score_to_win)
		game_engine_win_round(team, false);
}

/* The option that ends the game: 0 to 3 after 1, 2, 4 or 6 rounds, 4 to 6 when a side has won 2, 3 or 4
   rounds. */
struct s_round_limit_options
{
	byte unknown00[0x188];
	long limit_kind;
};

/* The part of game_results_set_statistic that sets statistic b of a player (a), inlined in the original. */
static __forceinline void game_results_set_player_counter(long a, long b, long value)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[b].minimum;
		long maximum = g_game_results_statistic_table[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_game_results.counters.all[a * 0x1b5 + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// Credits the winner in field 7 (rounds won). Reaching the round or win limit, finishing round 32 or
// passing true for value starts the end-of-game countdown on the host. Otherwise only the round ends.
// @retail 0x15b3a0
void game_engine_win_round(long player_or_team, bool value)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	long wins = 0;

	if (player_or_team != NONE)
	{
		if (score_teams_enabled())
		{
			game_engine_add_team_statistic(player_or_team, &globals->statborg, 7, 6, 1);
			s_engine_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.absolute_index = NONE;
			iterator.index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				if (iterator.player->team == player_or_team)
				{
					s_statborg *statistics = game_engine_statborg_inline();
					long index = iterator.index & 0xffff;
					short *score = &((short *)&statistics->players[index])[7];

					add_clamped_score(score, 1);
					if (game_engine_get() && globals->statborg_entity_index != NONE)
					{
						simulation_entity_mark_changed(globals->statborg_entity_index, 1 << index);
					}
					game_results_set_player_counter(index, 6, *score);
				}
			}
			wins = ((short *)&game_engine_statborg_inline()->teams[player_or_team])[7];
		}
		else if (record_pool_lookup(g_player_records, player_or_team))
		{
			game_engine_add_player_statistic(player_or_team, 6, game_engine_get_statborg(), 7, 1, false);
			wins = ((short *)&game_engine_get_statborg()->players[player_or_team & 0xffff])[7];
		}
	}

	long limit_kind = ((s_round_limit_options *)g_current_game_options)->limit_kind;
	if ((limit_kind == 0 && (short)globals->current_round_index >= 0) ||
		(limit_kind == 1 && (short)globals->current_round_index >= 1) ||
		(limit_kind == 2 && (short)globals->current_round_index >= 3) ||
		(limit_kind == 3 && (short)globals->current_round_index >= 5) ||
		(limit_kind == 4 && player_or_team != NONE && wins >= 2) ||
		(limit_kind == 5 && player_or_team != NONE && wins >= 3) ||
		(limit_kind == 6 && player_or_team != NONE && wins >= 4))
	{
		value = true;
	}
	bool finished = (short)globals->current_round_index >= 31 || value;
	if (finished)
	{
		if (g_current_game_options->mode != 4)
		{
			globals->requested_round_state = 2;
		}
		if (!g_current_game_options->finish_countdown_started && g_current_game_options->mode != 4)
		{
			game_finish_countdown_start();
		}
	}
	else
	{
		game_engine_request_round_end(false);
	}
	game_engine_multiplayer_state()->flags |= 0x20;
}

void unicode_string_snprintf(word *buffer, long maximum_count, word const *format, ...);

// Writes the time on the round clock as the text for its special character.
// @retail 0x15ea80
void game_engine_get_clock_text(long code, word *buffer, long maximum_count)
{
	word text[0x100];

	if (code != 0xe423)
	{
		unicode_string_snprintf(buffer, maximum_count, (word const *)L"invalid game engine character");
	}
	else
	{
		short remaining = game_engine_multiplayer_state()->round_time;
		long seconds = 0;

		text[0] = 0;
		if (remaining > 0)
		{
			seconds = remaining;
		}
		game_engine_format_time(seconds, text);
		unicode_string_snprintf(buffer, maximum_count, (word const *)L"%s", text);
	}
}

bool player_iterator_next_with_unit(long *iterator);

static __forceinline real engine_distance_squared(point3f const *a, point3f const *b)
{
	real x = a->x - b->x;
	real y = a->y - b->y;
	real z = a->z - b->z;
	real result = z * z;
	result += x * x;
	result += y * y;
	return result;
}

// Tells whether the unit of any player is within a distance of a point.
// @retail 0x15f060
bool players_any_near_point(point3f const *position, real radius)
{
	s_engine_player_iterator iterator;

	radius *= radius;
	bool result = false;
	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		s_engine_object *object = engine_object_get(iterator.player->unit_index);

		result = engine_distance_squared(position, &object->position) < radius;
		if (result)
		{
			break;
		}
	}
	return result;
}

struct s_object_values;
void game_engine_accumulate_round_scores(s_object_values *table);
bool game_engine_is_round_active(void);

// Adds the scores of the round to the totals of the players and teams.
// @retail 0x15dd10
void game_engine_bank_round_scores(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	s_statborg *statistics = game_engine_statborg_inline();
	if (statistics)
		game_engine_accumulate_round_scores((s_object_values *)statistics);
	globals->flags |= 0x20;
}

void player_powerup_ensure_time(long player_index, short effect, short ticks);

// Keeps a player under active camouflage for as long as the rules of the engine grant it.
// @retail 0x15b270
void game_engine_update_player_camouflage(long player_index)
{
	c_engine_peer *engine = game_engine_get();
	if (engine && engine->p35(player_index, 1) && engine_player_get(player_index)->unit_index != NONE)
	{
		player_powerup_ensure_time(player_index, 0, (short)real_to_long(g_game_time_globals->ticks_per_second * 0.5f));
	}
}

// Adds a second to the time alive of a team, once a second, while one of its players has a unit.
// @retail 0x15ba90
void game_engine_count_team_time_alive(long team)
{
	if (g_current_game_options->mode != 4 && game_engine_is_round_active() && g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0)
	{
		s_engine_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.player->team == team && iterator.player->unit_index != NONE)
			{
				game_results_add_statistic(NONE, team, 13, 1);
				break;
			}
		}
	}
}

struct s_damage_owner;
void damage_apply_default_kill(long object_index, s_damage_owner const *owner, bool a, bool b, bool c);
void player_set_unit(long player_index, long unit_index);

// Kills a player who changes team while having a unit. If the player still has the unit after that, it is
// taken away and the respawn takes two seconds. The pointers to the parameters match the original's code.
// @retail 0x158090
void game_engine_kill_player_changing_team(long player_index, short old_team)
{
	long const *player_reference = &player_index;
	short const *team_reference = &old_team;
	if (game_engine_is_team_variant() && g_current_game_options->mode != 4)
	{
		s_engine_player *player = engine_player_get(*player_reference);
		if (*team_reference != player->team && player->unit_index != NONE)
		{
			damage_apply_default_kill(player->unit_index, 0, false, true, true);
			if (player->unit_index != NONE)
			{
				player_set_unit(*player_reference, NONE);
				player->respawn_ticks = 2 * g_game_time_globals->ticks_per_second;
			}
		}
	}
}

// Updates the teams after a player left, tells the engine and announces it.
// @retail 0x157de0
void game_engine_on_player_left(long player_index)
{
	if (game_engine_get())
	{
		if (g_current_game_options->mode != 4 && game_engine_is_team_variant())
			game_engine_update_teams_with_players();
		game_engine_get()->p7(player_index);
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 11);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			game_engine_event_dispatch(&event);
		}
		game_results_rearrange_players();
		game_engine_player_mark_dirty((short)player_index, 0x200);
	}
}

void game_engine_clear_player_statistic(long object_index, long column, s_object_values *table);

// Tells the engine about a team change. Outside client mode it also clears the player's score and updates
// team membership. Changes are announced only after tick 1. The pointer matches the original's code.
// @retail 0x1582d0
void game_engine_on_player_team_changed(long player_index, short old_team)
{
	short const *old_team_reference = &old_team;
	if (game_engine_is_team_variant())
	{
		s_statborg *statistics = game_engine_statborg_inline();
		if (g_current_game_options->mode != 4)
			game_engine_clear_player_statistic(player_index, 0, (s_object_values *)statistics);
		game_engine_get()->p10(player_index);
		if (g_current_game_options->mode != 4)
			game_engine_update_teams_with_players();
		if (g_game_time_globals->game_time > 1)
		{
			s_engine_player *player = engine_player_get(player_index);
			long previous_team = *old_team_reference;
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 23);
			event.cause_player_index = player_index;
			event.cause_team = player->team;
			event.effect_team = previous_team;
			game_engine_event_send_inline(&event);
		}
	}
}

struct s_engine_health_object
{
	byte unknown00[0xf0];
	real shield;
	byte unknownf4[0x104 - 0xf4];
	short update_ticks;
};

void simulation_object_mark_changed(long object_index, dword flags);

// Fits the shield of a player to a new handicap: lets it recharge, or cuts it to the new limit.
// @retail 0x1583d0
void game_engine_on_player_handicap_changed(short old_value, short new_value, long player_index)
{
	if (game_engine_get() && g_current_game_options->mode != 4 && old_value != new_value)
	{
		if (old_value > new_value)
		{
			s_engine_player *player = engine_player_get(player_index);
			if (player->unit_index != NONE)
			{
				s_engine_health_object *object = (s_engine_health_object *)engine_object_get(player->unit_index);
				if (object->update_ticks == 0)
					object->update_ticks = 1;
			}
		}
		else
		{
			s_engine_player *player = engine_player_get(player_index);
			if (player->unit_index != NONE)
			{
				s_engine_health_object *object = (s_engine_health_object *)engine_object_get(player->unit_index);
				real maximum = game_engine_get_maximum_shield(player_index, 2);
				if (object->shield >= maximum)
				{
					object->shield = maximum;
					simulation_object_mark_changed(player->unit_index, 0x80);
				}
			}
		}
	}
}

struct s_engine_seated_unit
{
	byte unknown00[0x13c];
	long player_index;
	byte unknown140[0x1fc - 0x140];
	short seat;
};

struct s_engine_seat_entry
{
	dword flags;
	byte unknown04[0xb0 - 4];
};

struct s_engine_seat_definition
{
	byte unknown00[0x1cc];
	s_engine_seat_entry *seats;
};

void game_results_add_medal(long player_index, long counter, long delta);

// Announces and counts a boarding when a player takes a seat meant for it, which bit 11 of the seat's flags
// marks.
// @retail 0x15e7f0
void game_engine_on_vehicle_boarded(long unit_index, long vehicle_index)
{
	s_engine_seated_unit *unit = (s_engine_seated_unit *)engine_object_get(unit_index);
	if (g_current_game_options->state == 2 && g_current_game_options->mode != 4 && unit->player_index != NONE && unit->seat != NONE)
	{
		long definition_index = engine_object_get(vehicle_index)->definition_index;
		s_engine_seat_definition *definition = (s_engine_seat_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		if ((bool)((definition->seats[unit->seat].flags >> 11) & 1))
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 44);
			game_engine_event_set_cause_player(unit->player_index, &event);
			game_engine_event_send(&event);
			game_results_add_medal(unit->player_index & 0xffff, 11, 1);
		}
	}
}

bool game_engine_is_team_game(void);

/* The globals during a flag or bomb game: the team that defends. */
struct s_engine_winner_view
{
	byte unknown00[0x2f0];
	long team;
};

struct s_engine_winner_options
{
	byte unknown00[0x240];
	long team_mode;
};

// Checks for fewer than two sides still in play, or zero if the game has at most one side. The same
// test on sides with players sets few_teams. Its pointer matches the original's code.
// In single-defender flag and bomb games the last defender gets no win while another team has players.
// @retail 0x158d20
bool game_engine_find_last_side_in_play(long *winner, bool *few_teams)
{
	bool result = false;
	bool teams_result = false;
	bool *const *few_teams_reference = &few_teams;
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	if (game_engine_get())
	{
		long player_index = NONE;
		long active_count;
		long team_count;
		long total = (short)game_engine_count_sides();
		game_engine_count_teams_still_in_play(&player_index, &active_count, &team_count);
		if (total > 1)
		{
			result = active_count < 2;
			teams_result = team_count < 2;
		}
		else
		{
			result = active_count <= 0;
			teams_result = team_count <= 0;
		}
		if (result && active_count == 1 && player_index != NONE)
		{
			if (game_engine_is_team_game())
			{
				*winner = engine_player_get(player_index)->team;
				if (!teams_result && (g_current_game_options->engine_index == 1 || g_current_game_options->engine_index == 9) &&
					((s_engine_winner_options *)g_current_game_options)->team_mode == 1 &&
					((s_engine_winner_view *)globals)->team == *winner)
					*winner = NONE;
			}
			else
				*winner = player_index;
		}
	}
	if (*few_teams_reference)
		**few_teams_reference = teams_result;
	return result;
}

struct s_engine_round_clock
{
	byte unknown00[0x70];
	long start_time;
};

void __stdcall game_engine_player_mark_changed(short player_index, dword mask);

// Counts down the respawn of a player, sounds the last seconds and tells if the player may spawn now. After
// the first ticks of a round each player can spawn only in every 32nd tick, chosen by the player index.
// @retail 0x15dd40
bool game_engine_update_player_respawn(long player_index)
{
	bool result = true;
	if (game_engine_get())
	{
		s_engine_player *player = engine_player_get(player_index);
		if (game_engine_player_is_in_play(player_index) && game_engine_is_round_active())
		{
			if (player->respawn_ticks > 0)
			{
				long ticks = g_game_time_globals->ticks_per_second;
				if (player->respawn_ticks == ticks * 3 || player->respawn_ticks == ticks * 2 || player->respawn_ticks == ticks)
				{
					s_event event;
					game_engine_event_initialize_inline(&event, 0, 20);
					event.cause_player_index = player_index;
					event.a = player_index;
					game_engine_event_send(&event);
				}
				else if (player->respawn_ticks == 1)
				{
					s_event event;
					game_engine_event_initialize_inline(&event, 0, 21);
					event.cause_player_index = player_index;
					event.a = player_index;
					game_engine_event_send(&event);
				}
				player->respawn_ticks--;
				player->respawn_time = player->respawn_ticks / g_game_time_globals->ticks_per_second;
				player->respawn_time = player->respawn_time < 0 ? 0 : player->respawn_time > 0x3ff ? 0x3ff : player->respawn_time;
				game_engine_player_mark_changed((short)player_index, 0x80);
			}
			result = player->respawn_ticks == 0;
			if (result)
			{
				long elapsed = g_game_time_globals->game_time - ((s_engine_round_clock *)g_multiplayer_match_state)->start_time;
				if (elapsed >= 0 && elapsed > 3 && elapsed % 32 != (player_index & 0xffff) % 32)
					result = false;
			}
		}
		else
			result = false;
	}
	return result;
}

/* The globals as the test below reads them. It is the test of game_engine_is_round_active, which the original
   inlines in game_engine_check_round_survivors. */
struct s_engine_running_state
{
	byte unknown00[0x6c];
	short round_state;
	byte unknown6e[0xc04 - 0x6e];
	long requested_round_state;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
};

static inline bool engine_running_inline()
{
	s_engine_running_state *g = (s_engine_running_state *)g_multiplayer_match_state;
	bool mode_gate_open = false;

	if (g_game_engine_table[g->engine_index] && g->round_state == 1 && (g_current_game_options->mode == 4 || g->requested_round_state == 1))
		mode_gate_open = true;

	return mode_gate_open;
}

// Ends a round when only one of several sides survives or none remain. If too few sides still have
// players, the game ends too.
// @retail 0x15ba20
void game_engine_check_round_survivors(void)
{
	long winner = NONE;
	bool few_teams = false;
	if (engine_running_inline() && game_engine_find_last_side_in_play(&winner, &few_teams))
		game_engine_win_round(winner, few_teams);
}

// Updates the teams after a known player came back, tells the engine and announces it.
// @retail 0x157ed0
void game_engine_on_player_rejoined(long player_index)
{
	if (game_engine_get())
	{
		long index = player_index & 0xffff;
		if (g_current_game_options->mode != 4 && game_engine_is_team_variant())
			game_engine_update_teams_with_players();
		game_engine_get()->p8(player_index);
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 24);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			game_engine_event_send_inline(&event);
		}
		game_results_rearrange_players();
		if (g_game_results.enabled && !g_game_results.locked)
		{
			long minimum = g_game_results_statistic_table[0].minimum;
			long maximum = g_game_results_statistic_table[0].maximum;
			if (index != NONE)
			{
				s_input_counter *counter = &g_game_results.counters.all[index * 0x1b5];
				counter->value = 1 < minimum ? minimum : 1 > maximum ? maximum : 1;
			}
		}
	}
}

struct s_engine_scaled_player
{
	byte unknown00[0x19c];
	real scale;
};

/* The parts of the simulation that engine_player_scale_mark_dirty reads and writes. */
struct s_engine_dirty_slot
{
	byte unknown00[0xc];
	dword flags;
	byte unknown10[0x10];
};

struct s_engine_dirty_state
{
	byte unknown00[0x44];
	struct { byte flags; byte unknown01[7]; } entries[1024];
};

struct s_engine_dirty_pool
{
	byte unknown00[0xc];
	s_engine_dirty_state *state;
	byte unknown10[4];
	s_engine_dirty_slot slots[1024];
};

struct s_engine_dirty_data
{
	byte unknown00[0x2098];
	s_engine_dirty_pool pool;
};

struct s_engine_dirty_world
{
	byte unknown00[4];
	s_engine_dirty_data *data;
	long state;
};

/* Marks the speed factor of a player as changed, so that it is sent to the other machines. This is the work
   of simulation_entity_mark_changed, which the original inlines here with its double test of the state. */
static __forceinline void engine_player_scale_mark_dirty(short index)
{
	if (game_engine_get())
	{
		long identifier = game_engine_multiplayer_state()->slots[index];
		if (identifier != NONE)
		{
			s_engine_dirty_world *world = (s_engine_dirty_world *)g_simulation_shared_game;
			long state = world->state;
			if ((state == 4 || state == 5) && state != 3 && state != 5)
			{
				s_engine_dirty_pool *pool = &world->data->pool;
				if (pool->state->entries[identifier & 0x3ff].flags & 4)
				{
					s_engine_dirty_slot *slot = &pool->slots[identifier & 0x3ff];
					slot->flags |= 2;
				}
			}
		}
	}
}

// Moves the speed factor of each player to the one the engine sets: down at once, up by 0.15 a second.
// @retail 0x15c000
void game_engine_update_player_speeds(void)
{
	s_engine_player_iterator iterator;
	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		s_engine_scaled_player *player = (s_engine_scaled_player *)iterator.player;
		real current = player->scale;
		real target = 1.0f;
		c_engine_peer *engine = game_engine_get();
		if (engine)
			target = engine->p19(iterator.index);
		if (current != target)
		{
			long index = iterator.index & 0xffff;
			if (current > target)
				current = target;
			else
			{
				current += 0.15f / g_game_time_globals->ticks_per_second;
				current = current < 0.0f ? 0.0f : current > target ? target : current;
			}
			player->scale = current;
			engine_player_scale_mark_dirty((short)index);
		}
	}
}

void player_marker_set_activity(long player_index, char state);

// Sets the damaged state shown for a player and tells the engine who did the damage.
// @retail 0x15cbf0
void game_engine_player_take_hit(long attacker_index, long player_index, bool flags)
{
	if (!datum_get_inlined(g_player_records, attacker_index))
		attacker_index = NONE;
	if (!datum_get_inlined(g_player_records, player_index))
		player_index = NONE;
	if (player_index != NONE)
		player_marker_set_activity(player_index, 3);
	c_engine_peer *engine = game_engine_get();
	if (engine && player_index != NONE)
		engine->p29(attacker_index, player_index, flags);
}

struct s_engine_border_state
{
	byte unknown00[0x90];
	s_short_rectangle bounds;
	byte unknown98[0xb4 - 0x98];
	color4f color;
	byte unknownc4[0x138 - 0xc4];
	bool has_score_column;
	byte unknown139[0x180 - 0x139];
	bool has_time_column;
	byte unknown181[0x1c0 - 0x181];
	bool has_connection_indicator;
};

void solid_rectangle_draw(s_short_rectangle const *rectangle, color4f const *color);

// Draws a border around the row of a player on the scoreboard. Its opacity pulses once every two seconds.
// @retail 0x15ff80
void score_panel_draw_row_border(s_engine_border_state const *state)
{
	s_short_rectangle bounds = state->bounds;
	color4f color = state->color;
	color.alpha = ((sinf((real)g_game_time_globals->game_time * 3.1415927410125732f / g_game_time_globals->ticks_per_second) + 1.0f) * 0.5f) * color.alpha;
	bounds.left -= 45;
	bounds.right += (state->has_connection_indicator ? 7 : 0) + (state->has_time_column ? 54 : 0) + (state->has_score_column ? 50 : 0);
	s_short_rectangle border;
	border.top = bounds.top - 1;
	border.left = bounds.left;
	border.right = bounds.right;
	border.bottom = bounds.top;
	solid_rectangle_draw(&border, &color);
	border.right = bounds.right + 1;
	short bottom = bounds.bottom + 1;
	border.left = bounds.right;
	border.top = bounds.top - 1;
	border.bottom = bottom;
	solid_rectangle_draw(&border, &color);
	border.left = bounds.left;
	border.top = bounds.bottom;
	border.right = bounds.right;
	border.bottom = bottom;
	solid_rectangle_draw(&border, &color);
	border.left = bounds.left - 1;
	border.top = bounds.top - 1;
	border.right = bounds.left;
	border.bottom = bottom;
	solid_rectangle_draw(&border, &color);
}

bool player_respawn_is_queued(long player_index);
bool player_respawn_is_balance_limited(long player_index);

// Marks the players whom the rules on living players and even teams keep from respawning.
// @retail 0x15ed60
void game_engine_update_respawn_holds(void)
{
	if (g_current_game_options->mode != 4)
	{
		s_engine_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long player_index = iterator.index;
			bool blocked = false;
			if (player_respawn_is_queued(player_index) || player_respawn_is_balance_limited(player_index))
				blocked = true;
			s_engine_player *player = iterator.player;
			if (blocked != (bool)((player->flags >> 14) & 1))
			{
				if (blocked)
					player->flags |= 0x4000;
				else
					player->flags &= ~0x4000;
				game_engine_player_mark_dirty((short)player_index, 0x400);
			}
		}
	}
}

struct s_engine_player_fade
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x1a0 - 0x30];
	long target_index;
	byte unknown1a4[2];
	char shared_time;
	char death_time;
	byte unknown1a8[2];
	short target_time;
};

struct s_engine_unit_fade
{
	byte unknown00[0x2b0];
	real amount;
};

long object_get_root(long object_index);

// Aiming at a player or dying fades that player's name in. While both units share a vehicle, the viewer's
// seat timer overrides aim, showing the name fully for one second and fading it out over the next.
// The target's camouflage reduces the resulting opacity, which ranges from 0 to 1.
// @retail 0x159690
real player_name_get_opacity(long player_index, long target_index)
{
	s_engine_player_fade *player = (s_engine_player_fade *)engine_player_get(player_index);
	s_engine_player_fade *target = (s_engine_player_fade *)engine_player_get(target_index);
	real result = 0.0f;
	long target_unit = target->unit_index;
	if (target->unit_index != NONE)
	{
		long unit_index = player->unit_index;
		if (unit_index == NONE && player->death_time != NONE)
		{
			real amount = 1.0f - (real)player->death_time / g_game_time_globals->ticks_per_second;
			amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
			result = powf(amount, 1.9f);
		}
		else
		{
			if (player->target_index == target_index)
			{
				long ticks = player->target_time < 256 ? player->target_time : 256;
				result = powf(ticks * 0.00390625f, 1.9f);
			}
			char shared_time = player->shared_time;
			if (shared_time != NONE && unit_index != NONE && object_get_root(unit_index) == object_get_root(target_unit))
			{
				real amount = (real)shared_time / g_game_time_globals->ticks_per_second;
				amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
				result = powf(amount, 1.9f);
			}
		}
		if (result > 0.0f)
		{
			s_engine_unit_fade *unit = (s_engine_unit_fade *)engine_object_get(target_unit);
			real amount = unit->amount < 0.0f ? 0.0f : unit->amount > 1.0f ? 1.0f : unit->amount;
			result *= 1.0f - amount;
		}
	}
	return result;
}

void game_engine_reset_player_statistics(long player_index, s_object_values *table);

// Sets up a new player: updates the teams, clears the statistics, announces the player and sets the lives.
// @retail 0x157be0
void game_engine_on_player_joined(dword player_index)
{
	if (game_engine_get())
	{
		long index = player_index & 0xffff;
		if (engine_options()->mode != 4 && game_engine_is_team_variant())
			game_engine_update_teams_with_players();
		game_engine_get()->p5(player_index);
		s_statborg *statistics = game_engine_statborg_inline();
		if (engine_options()->mode != 4)
			game_engine_reset_player_statistics(player_index, (s_object_values *)statistics);
		if ((real)g_game_time_globals->game_time * g_game_time_globals->rate > 1.0f)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 12);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			game_engine_event_dispatch(&event);
		}
		if (engine_options()->mode != 4)
		{
			s_engine_player *player = engine_player_get(player_index);
			long lives = engine_options()->starting_life_count;
			player->remaining_life_count = (short)(lives ? lives : NONE);
			game_engine_player_mark_dirty((short)index, 0x20);
		}
		s_engine_player *player = engine_player_get(player_index);
		if (player->local_index != NONE)
		{
			game_engine_multiplayer_state()->timers[player->local_index] = 1.0f;
			game_engine_multiplayer_state()->timer_flags |= 1 << player->local_index;
		}
		game_results_rearrange_players();
		if (g_game_results.enabled && !g_game_results.locked)
		{
			long minimum = g_game_results_statistic_table[0].minimum;
			long maximum = g_game_results_statistic_table[0].maximum;
			if (index != NONE)
			{
				s_input_counter *counter = &g_game_results.counters.all[index * 0x1b5];
				counter->value = 1 < minimum ? minimum : 1 > maximum ? maximum : 1;
			}
		}
	}
}

/* A status message of the multiplayer globals: its number and its texts without and with teams. */
struct s_engine_notice_definition
{
	byte unknown00[4];
	short type;
	byte unknown06[2];
	long text;
	long team_text;
	byte unknown10[0x1c - 0x10];
};

struct s_engine_notice_settings
{
	byte unknown00[0x8c];
	long string_list;
	byte unknown90[0x538 - 0x90];
	long notice_count;
	s_engine_notice_definition *notices;
};

struct s_engine_notice_root
{
	byte unknown00[0xc];
	s_engine_notice_settings *settings;
};

struct s_engine_local_notice
{
	long type;
	long unknown04;
	long definition_index;
};

void game_engine_get_localized_text(long string_handle, word *buffer);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
void game_engine_event_format_text(word const *string, long size, word *buffer, s_event *event);

int unicode_string_vsnprintf(word *buffer, long maximum_count, const word *format, ...);

// Writes the status message of a player, or the text for the end of a round or the game. suppress_score
// leaves out the messages about who leads, 5 to 7 and 25 to 27. Returns false when there is nothing to show.
// @retail 0x15f120
bool game_engine_get_status_text(long player_index, word *buffer, long size, long suppress_score)
{
	long user_index = engine_player_get(player_index)->local_index;
	bool result = false;
	if (game_engine_get())
	{
		short state = game_engine_multiplayer_state()->round_state;
		if (state == 1)
		{
			if (g_game_engine_local_state.players[user_index].index != NONE && g_game_engine_local_state.players[user_index].notice_definition_index != NONE)
			{
				s_engine_notice_settings *settings = ((s_engine_notice_root *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->settings;
				s_engine_notice_definition *definition = &settings->notices[g_game_engine_local_state.players[user_index].notice_definition_index];
				long string_handle = game_engine_is_team_game() ? definition->team_text : definition->text;
				if ((!(byte)suppress_score || (g_game_engine_local_state.players[user_index].index != 25 && g_game_engine_local_state.players[user_index].index != 5 && g_game_engine_local_state.players[user_index].index != 26 &&
					g_game_engine_local_state.players[user_index].index != 6 && g_game_engine_local_state.players[user_index].index != 27 && g_game_engine_local_state.players[user_index].index != 7)) && string_handle != NONE && string_handle != 0)
				{
					word text[256];
					text[0] = 0;
					localized_text_copy(settings->string_list, string_handle, text);
					game_engine_event_format_text(text, size, buffer, 0);
					result = true;
				}
				else
				{
					buffer[0] = 0;
				}
			}
			else
			{
				buffer[0] = 0;
			}
		}
		else if (g_current_game_options->finish_countdown_started)
		{
			word text[256];
			text[0] = 0;
			game_engine_get_localized_text(0x0c000108, text);
			unicode_string_vsnprintf(buffer, size, text);
			result = true;
		}
		else if (state == 2)
		{
			word text[256];
			text[0] = 0;
			game_engine_get_localized_text(0x0d000109, text);
			unicode_string_vsnprintf(buffer, size, text);
			result = true;
		}
		else if (state == 3)
		{
			word text[256];
			text[0] = 0;
			game_engine_get_localized_text(0x1900010a, text);
			unicode_string_vsnprintf(buffer, size, text);
			result = true;
		}
	}
	return result;
}

bool player_is_out_of_lives(long player_index);

// Uses the engine's message unless it returns NONE or allows an override. Messages 5 to 7 mean leading,
// tied for first or behind. Without a score limit these are 25 to 27. Final results 8 to 10 mean win,
// tie or loss. The struct and pointers match the original's code.
// @retail 0x15ee30
long game_engine_choose_status_message(long player_index)
{
	long const *player_reference = &player_index;
	struct { byte padding[2]; bool override_status; bool tied; } status;
	status.override_status = false;
	long result = game_engine_get()->p37(*player_reference, &status.override_status);
	if (status.override_status || result == NONE)
	{
		bool leading;
		if (g_current_game_options->finish_countdown_started)
		{
			game_engine_get_player_standing(*player_reference, &leading, &status.tied);
			if (leading)
				result = status.tied ? 9 : 8;
			else
				result = 10;
		}
		else
		{
			s_engine_player *player = engine_player_get(*player_reference);
			long countdown = game_engine_multiplayer_state()->round_time;
			if (player->unit_index == NONE)
			{
				/* Messages 1 to 4 mean no team, waiting, blocked or out of lives. */
				if (player->team == NONE)
					result = 1;
				else if (player_is_out_of_lives(*player_reference))
					result = 4;
				else if (player->flags & 0x4000)
					result = 3;
				else if (player->respawn_ticks >= 0)
					result = 2;
			}
			else
			{
				long duration = 3 * g_game_time_globals->ticks_per_second;
				if (player->alive_ticks < duration && g_current_game_options->lives_per_round)
				{
					/* One life gives 24, two give 23 and all other counts give 22. */
					long lives = player->remaining_life_count;
					if (lives == 1)
						result = 24;
					else
						result = lives == 2 ? 23 : 22;
				}
				else
				{
					long elapsed = g_game_time_globals->game_time - ((s_engine_round_clock *)g_multiplayer_match_state)->start_time;
					elapsed = elapsed < 0 ? 0 : elapsed;
					long const *elapsed_reference = &elapsed;
					/* 18 marks the first three seconds. 17 skips 0 and NONE below five. */
					if (*elapsed_reference < duration)
						result = 18;
					else if (countdown != NONE && countdown != 0 && countdown < 5)
						result = 17;
					else if (result == NONE)
					{
						bool unlimited = g_current_game_options->score_to_win == 0;
						game_engine_get_player_standing(*player_reference, &leading, &status.tied);
						if (leading)
							result = !status.tied ? (unlimited ? 25 : 5) : (unlimited ? 26 : 6);
						else
							result = unlimited ? 27 : 7;
					}
				}
			}
		}
	}
	return result;
}

// Chooses the status message of each local player and looks up its texts when it changed.
// @retail 0x15ebd0
void game_engine_update_status_messages(void)
{
	for (long user_index = local_player_next(NONE); user_index != NONE; user_index = local_player_next(user_index))
	{
		if (user_index != NONE)
		{
			long player_index = g_local_player_assignments->entries[user_index];
			if (player_index != NONE)
			{
				long type = game_engine_choose_status_message(player_index);
				if (type != g_game_engine_local_state.players[user_index].index)
				{
					s_engine_notice_settings *settings = ((s_engine_notice_root *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->settings;
					g_game_engine_local_state.players[user_index].index = type;
					g_game_engine_local_state.players[user_index].value04 = 0;
					g_game_engine_local_state.players[user_index].notice_definition_index = NONE;
					for (long i = 0; i < settings->notice_count; i++)
					{
						if (settings->notices[i].type == type)
						{
							g_game_engine_local_state.players[user_index].notice_definition_index = i;
							break;
						}
					}
				}
			}
		}
	}
}

/* The two identifiers of the game in the game options, copied as a pair to match the original's code. */
struct s_game_identifier_pair
{
	long a;
	long b;
};

// Replaces listed weapons by their indices in the multiplayer globals. Set 1 removes every listed weapon.
// Set 19 uses the game identifiers to pick the same set from 2 to 18 throughout the game.
// @retail 0x15a640
long game_engine_apply_weapon_set(long tag_index)
{
    long index = game_engine_find_swappable_weapon(tag_index);
    if (index != NONE)
    {
    long mode = *(signed char *)((byte *)g_current_game_options + 0x210);
    if (mode == 19)
    {
        s_game_identifier_pair ids = *(s_game_identifier_pair const *)&g_current_game_options->id_a;
        dword seed = (ids.a ^ ids.b) * 1664525 + 1013904223;
        mode = (long)(seed >> 16) % 17 + 2;
    }
    switch (mode)
    {
    case 1:
        index = -1;
        break;
    case 2:
        index = 5;
        break;
    case 3:
        index = 2;
        break;
    case 4:
        index = 14;
        break;
    case 5:
        index = 12;
        break;
    case 6:
        switch (index)
        {
        case 1: index = 0; break;
        case 8: index = 7; break;
        case 10: index = 3; break;
        case 11: index = 2; break;
        case 12: index = 5; break;
        case 13: index = 4; break;
        case 14: index = 2; break;
        case 15: index = 5; break;
        case 16: index = 7; break;
        case 17: index = 5; break;
        }
        break;
    case 7:
        switch (index)
        {
        case 0: index = 1; break;
        case 2: index = 14; break;
        case 3: index = 10; break;
        case 4: index = 13; break;
        case 5: index = 12; break;
        case 6: index = 1; break;
        case 7: index = 10; break;
        case 8: index = 10; break;
        case 9: index = 1; break;
        }
        break;
    case 8:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
            index = 5;
            break;
        case 4:
        case 9:
        case 13:
        case 16:
            index = 15;
            break;
        case 6:
        case 7:
        case 8:
        case 10:
        case 11:
        case 14:
            index = 12;
            break;
        }
        break;
    case 9:
        switch (index)
        {
        case 2: index = 0; break;
        case 3: index = 1; break;
        case 4: index = 0; break;
        case 5: index = 9; break;
        case 10: index = 7; break;
        case 11: index = 6; break;
        case 12: index = 9; break;
        case 13: index = 7; break;
        case 14: index = 6; break;
        case 15: index = 6; break;
        case 16: index = 7; break;
        case 17: index = 8; break;
        }
        break;
    case 10:
        switch (index)
        {
        case 0: index = 3; break;
        case 1: index = 3; break;
        case 6: index = 2; break;
        case 7: index = 10; break;
        case 8: index = 10; break;
        case 9: index = 10; break;
        }
        break;
    case 11:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 5:
            index = 3;
            break;
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 14:
        case 15:
            index = 10;
            break;
        }
        break;
    case 12:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            index = 4;
            break;
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
        case 17:
            index = 13;
            break;
        }
        break;
    case 13:
        switch (index)
        {
        case 4: index = 3; break;
        case 13: index = 10; break;
        }
        break;
    case 14:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            index = 0;
            break;
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
        case 17:
            index = 6;
            break;
        }
        break;
    case 15:
        switch (index)
        {
        case 0: index = 6; break;
        case 1: index = 7; break;
        case 2: index = 7; break;
        case 3: index = 7; break;
        case 4: index = 8; break;
        case 5: index = 8; break;
        case 9: index = 7; break;
        case 10: index = 7; break;
        case 11: index = 7; break;
        case 12: index = 8; break;
        case 13: index = 7; break;
        case 14: index = 8; break;
        case 15: index = 8; break;
        case 16: index = 7; break;
        case 17: index = 8; break;
        }
        break;
    case 16:
        switch (index)
        {
        case 6: index = 0; break;
        case 7: index = 3; break;
        case 8: index = 3; break;
        case 9: index = 1; break;
        case 10: index = 3; break;
        case 11: index = 1; break;
        case 12: index = 5; break;
        case 13: index = 4; break;
        case 14: index = 2; break;
        case 15: index = 5; break;
        case 16: index = 3; break;
        case 17: index = 5; break;
        }
        break;
    case 17:
        switch (index)
        {
        case 0:
            index = 6;
            break;
        case 1:
        case 2:
            index = 9;
            break;
        case 3:
            index = 10;
            break;
        case 4:
            index = 13;
            break;
        case 5:
            index = 12;
            break;
        case 16:
            index = 7;
            break;
        case 17:
            index = 8;
            break;
        }
        break;
    case 18:
        switch (index)
        {
        case 0: index = 16; break;
        case 1: index = 16; break;
        case 2: index = 16; break;
        case 3: index = 16; break;
        case 4: index = 16; break;
        case 5: index = 16; break;
        case 6: index = 16; break;
        case 7: index = 16; break;
        case 8: index = 16; break;
        case 9: index = 16; break;
        case 10: index = 16; break;
        case 11: index = 16; break;
        case 12: index = 16; break;
        case 13: index = 16; break;
        case 14: index = 16; break;
        case 15: index = 16; break;
        }
        break;
    }
    long result = NONE;
    if (index != NONE)
    {
        s_multiplayer_globals_blocks *data = (s_multiplayer_globals_blocks *)multiplayer_globals_data();
        result = data->elements[index].index;
    }
    return result;
    }
    return tag_index;
}

#include "object_markers.h"
long game_time_seconds_to_ticks(real seconds);
extern point3f g_game_engine_invalid_death_position;

/* The marker at the place where a player died, and the ticks of the respawn that it counts down. */
struct s_player_death_state
{
    byte active;
    byte unknown01[3];
    point3f position;
    short ticks;
    short initial_ticks;
    byte unknown14[4];
};

static inline long death_seconds_to_ticks(real seconds)
{
    return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

// Sets lives and respawn time, announces the kill and awards medals. The low six damage bits give the type.
// The high two bits mark a headshot (1), stealth kill or stuck grenade (2), or collision (3).
// @retail 0x15ce70
void game_engine_player_death(long attacker_index, long victim_index, bool betrayal, byte damage)
{
    if (!game_engine_get()) return;
    s_engine_player *victim = engine_player_get(victim_index);
    long award = NONE;
    long damage_type = damage & 0x3f;
    long damage_modifier = damage >> 6;
    /* These damage types count as melee attacks. */
    bool special = damage_type == 3 || damage_type == 0x1a || damage_type == 0x18 || damage_type == 0x17 || damage_type == 0x14;
    *(long *)((byte *)victim + 0x1b4) = MAX(0, g_game_time_globals->game_time - ((s_engine_round_clock *)g_multiplayer_match_state)->start_time);
    if (attacker_index != NONE)
    {
        bool different = attacker_index != victim_index;
        /* same_team is true for enemies. A suicide adds the penalty at +0x1c0 to the killer's next respawn.
           A team kill adds the penalty at +0x1e8 only if the victim's timer is zero. Both use seconds. */
        bool same_team = game_engine_teams_friendly(engine_player_get(attacker_index)->team, victim->team);
        if (!different)
            *(long *)victim->respawn_penalty_ticks += death_seconds_to_ticks((real)*(long *)((byte *)g_current_game_options + 0x1c0));
        else if (!same_team && !victim->respawn_ticks)
            *(long *)engine_player_get(attacker_index)->respawn_penalty_ticks += game_time_seconds_to_ticks((real)*(long *)((byte *)g_current_game_options + 0x1e8));
    }
    if (g_current_game_options->state == 2 && g_current_game_options->mode != 4 && game_engine_is_round_active() && victim->remaining_life_count != NONE)
    {
        victim->remaining_life_count = (short)MAX(victim->remaining_life_count - 1, 0);
        game_engine_player_mark_changed((short)victim_index, 0x20);
    }
    s_player_death_state *state = (s_player_death_state *)&game_engine_multiplayer_state()->players[(short)victim_index];
    long interval = death_seconds_to_ticks((real)engine_options()->respawn_delay_time);
    long minimum = death_seconds_to_ticks(1.0f);
    long penalty = *(long *)victim->respawn_penalty_ticks;
    long delay = MAX(penalty, minimum);
    long total = MAX(penalty + interval, minimum);
    long mode = 2;
    /* Team respawns can join a teammate (0), follow fixed waves (1) or run individually (2). */
    if (game_engine_is_team_variant()) mode = *(long *)((byte *)g_current_game_options + 0x1e4);
    switch (mode)
    {
    case 0:
        player_join_team_respawn(victim_index, total, delay);
        break;
    case 1:
    {
        long now = MAX(0, g_game_time_globals->game_time - ((s_engine_round_clock *)g_multiplayer_match_state)->start_time);
        long next = (now / interval + 1) * interval;
        while (next < now + delay) next += interval;
        victim->respawn_ticks = next - now;
        break;
    }
    case 2:
        victim->respawn_ticks = total;
        break;
    }
    *(long *)victim->respawn_penalty_ticks = 0;
    if (victim->unit_index != NONE)
    {
        s_object_marker marker;
        state->active = 1;
        object_find_markers(victim->unit_index, 0x4000095, &marker, 1, false);
        state->position = marker.matrix.position;
    }
    else
    {
        state->active = 0;
        state->position = g_game_engine_invalid_death_position;
    }
    state->ticks = (short)victim->respawn_ticks;
    state->initial_ticks = (short)victim->respawn_ticks;
    if (game_engine_get())
    {
        long object = game_engine_multiplayer_state()->slots[(short)victim_index];
        if (object != NONE) simulation_entity_mark_changed(object, 1);
    }
    long subtype = NONE;
    if (damage_type != 0x29)
    {
        if (victim->flags & 2) subtype = 0xb;
        else if (attacker_index == NONE)
        {
            if (damage_type == 1) subtype = 0x22;
            else if (damage_type != 0x19) subtype = 0xd;
        }
        else if (attacker_index == victim_index) subtype = damage_type == 1 ? 0x22 : 1;
        else if (betrayal) subtype = 2;
        else
        {
            if (special)
            {
                award = 0;
                if (damage_modifier == 2) subtype = 0x2b;
                else subtype = 0x24;
            }
            else if (damage_type == 2 || damage_modifier == 3)
            {
                subtype = 0x23;
                award = 1;
            }
            else if (damage_type == 0x16 && damage_modifier == 2)
            {
                subtype = 0x29;
                award = 2;
            }
            else subtype = damage_type == 0xd || damage_type == 0xe ? 0x2a : 0;
            if (damage_modifier == 1) award = 0xe;
        }
    }
    long override_type = game_engine_get()->p31(attacker_index, victim_index, betrayal);
    if (override_type != NONE) subtype = override_type;
    if (subtype != NONE)
    {
        s_event event;
        game_engine_event_initialize_inline(&event, 0, subtype);
        if (attacker_index != NONE)
        {
            event.cause_player_index = attacker_index;
            event.cause_team = engine_player_get(attacker_index)->team;
        }
        game_engine_event_set_effect_player_inline(&event, victim_index);
        game_engine_event_send_inline(&event);
    }
    if (attacker_index != NONE && attacker_index != victim_index && !betrayal)
    {
        long index = attacker_index & 0xffff;
        /* A chain allows up to four seconds between kills. A streak counts kills without dying. */
        long chain = *(short *)((byte *)&game_engine_get_statborg()->players[index] + 0x14);
        long streak = *(short *)((byte *)&game_engine_get_statborg()->players[index] + 0x12);
        long victim_streak = *(short *)((byte *)&game_engine_get_statborg()->players[victim_index & 0xffff] + 0x12);
        if (chain >= 7) game_results_add_medal(index, 5, 1);
        else if (chain == 6) game_results_add_medal(index, 4, 1);
        else if (chain == 5) game_results_add_medal(index, 3, 1);
        else if (chain == 4) game_results_add_medal(index, 2, 1);
        else if (chain == 3) game_results_add_medal(index, 1, 1);
        else if (chain == 2) game_results_add_medal(index, 0, 1);
        if (streak == 5) game_results_add_medal(index, 0xd, 1);
        else if (streak == 10) game_results_add_medal(index, 0xe, 1);
        else if (streak == 15) game_results_add_medal(index, 0xf, 1);
        else if (streak == 20) game_results_add_medal(index, 0x10, 1);
        else if (streak == 25) game_results_add_medal(index, 0x11, 1);
        if (damage_type == 0xd || damage_type == 0xe) game_results_add_medal(index, 6, 1);
        if (damage_type == 2 || damage_modifier == 3) game_results_add_medal(index, 7, 1);
        if (damage_type == 0x16 && damage_modifier == 2) game_results_add_medal(index, 0xc, 1);
        if (special)
        {
            if (damage_modifier == 2) game_results_add_medal(index, 9, 1);
            else game_results_add_medal(index, 8, 1);
        }
        long message = NONE;
        if (chain >= 7) { message = 9; award = 8; }
        else if (chain == 6) { message = 8; award = 7; }
        else if (chain == 5) { message = 7; award = 6; }
        else if (chain == 4) { message = 2; award = 5; }
        else if (chain == 3) { message = 1; award = 4; }
        else if (chain == 2) { message = 0; award = 3; }
        else if (streak == 5) { message = 3; award = 9; }
        else if (streak == 10) { message = 4; award = 10; }
        else if (streak == 15) { message = 10; award = 11; }
        else if (streak == 20) { message = 11; award = 12; }
        else if (streak > 20 && streak % 5 == 0) { message = 12; award = 13; }
        else if (victim_streak >= 5) message = 6;
        if (message != NONE)
        {
            s_event event;
            game_engine_event_initialize_inline(&event, 1, message);
            game_engine_event_set_cause_player(attacker_index, &event);
            game_engine_event_set_effect_player(&event, victim_index);
            game_engine_event_send(&event);
        }
    }
    game_engine_get()->p30(attacker_index, victim_index, betrayal, award);
}

#include "player_team_colors.h"
#include <wchar.h>

extern color3f *g_color_rgb_gray;
dword __cdecl pack_color3f(color3f const *color);
bool game_engine_is_team_game(void);
bool game_engine_team_has_players(long team);
void game_engine_format_time(long seconds, word *text);
bool game_engine_is_assault_bomb(long object_index);
real assault_bomb_charge_fraction(long object_index);

/* The score display of the HUD. type is 0 without a game engine, 2 for flag, 3 for bomb and 1 for other
   games; limit is the score or the number of rounds that fills the bar. */
struct s_player_score_display
{
    long type;
    bool teams;
    byte unknown05[3];
    long limit;
    word name[32];
    bool timer;
    byte unknown4d;
    word timer_text[8];
    byte unknown5e[2];
    color3f color;
    bool leading;
    byte unknown6d[3];
    long player_index;
    long score;
    word score_text[8];
    bool rival;
    byte unknown89[3];
    long rival_index;
    color3f rival_color;
    long rival_score;
    word rival_text[8];
    bool charge;
    byte unknownb1[3];
    real charge_fraction;
    long zone_count;
    dword zone_colors[8];
    real zone_progress[8];
};

/* The territory that a player stands in and how far the player has taken it, up to 63. */
struct s_player_zone_progress
{
    byte unknown00;
    char zone;
    byte progress;
    byte unknown03[5];
};
/* The globals during a territories game: the holder of each territory (a player) and the progress of all
   players. */
struct s_score_zone_view
{
    byte unknown00[0x15c];
    short indices[8];
    long holders[8];
    byte unknown18c[4];
    s_player_zone_progress players[16];
    short count;
};
void game_engine_get_team_color(long team_index, color3f *color);
long player_get_index(long local_player_index);

// Fills in the score display of a local player: own and best rival score, clock, charge and territories. The
// scores are rounds won if the score to win is 1. Returns false without a game engine, a player or a team.
// @retail 0x15f3a0
bool game_engine_build_score_display(long local_index, s_player_score_display *display)
{
    s_statborg *stats = game_engine_statborg_inline();
    long player_index = player_get_index(local_index);
    bool result = true;
    memset(display, 0, sizeof(*display));
    if (player_index != NONE && stats)
    {
        bool rounds = false;
        s_engine_player *player = engine_player_get(player_index);
        if (*(long *)((byte *)g_current_game_options + 0x18c) == 1) rounds = true;
        if (player->team != NONE)
        {
            unicode_string_snprintf(display->name, 32, (word const *)L"%s", (word *)((byte *)g_current_game_options + 0x140));
            c_engine_peer *engine = game_engine_get();
            if (engine)
            {
                switch (engine->p0())
                {
                case 1: display->type = 2; break;
                case 9: display->type = 3; break;
                default: display->type = 1; break;
                }
            }
            else display->type = 0;
            if (engine_options()->maximum_round_time == 0) display->timer = false;
            else
            {
                display->timer = true;
                game_engine_get_clock_text(0xe423, display->timer_text, 8);
            }
            if (rounds)
            {
                switch (*(long *)((byte *)g_current_game_options + 0x188))
                {
                case 0: display->limit = 1; break;
                case 1: display->limit = 2; break;
                case 2: display->limit = 4; break;
                case 3: display->limit = 6; break;
                case 4: display->limit = 2; break;
                case 5: display->limit = 3; break;
                case 6: display->limit = 4; break;
                default: __assume(0);
                }
            }
            else display->limit = *(long *)((byte *)g_current_game_options + 0x18c);
            display->teams = game_engine_is_team_game();
            if (display->teams)
            {
                long field = rounds ? 7 : 0;
                long score = ((short *)&stats->teams[player->team])[field];
                display->player_index = NONE;
                display->rival_index = NONE;
                long best_score = -32768;
                long best = NONE;
                for (long team = 0; team < 8; team++)
                {
                    if (team != player->team && game_engine_team_has_players(team))
                    {
                        long candidate = ((short *)&stats->teams[team])[field];
                        if (candidate > best_score) { best = team; best_score = candidate; }
                    }
                }
                if (best != NONE)
                {
                    word text[256];
                    text[0] = 0;
                    game_engine_score_to_text(best_score, text);
                    unicode_string_copy(display->rival_text, text, 8);
                    display->rival_color = team_get_color((short)best);
                    display->rival_score = best_score;
                    display->leading = score > best_score;
                    display->rival = true;
                }
                else { display->rival = false; display->leading = true; }
                {
                    word text[256];
                    text[0] = 0;
                    long mode = g_current_game_options->engine_index;
                    if (mode >= 3 && (mode <= 4 || mode == 8)) game_engine_format_time(score, text);
                    else unicode_string_format(text, (word const *)L"%d", score);
                    unicode_string_copy(display->score_text, text, 8);
                }
                display->score = score;
                display->color = team_get_color(player->team);
            }
            else
            {
                long field = rounds ? 7 : 0;
                long score = ((short *)&stats->players[player_index & 0xffff])[field];
                long best = NONE;
                long best_score = -32768;
                display->player_index = player_index;
                s_engine_player_iterator iterator;
                iterator.data = g_player_records;
                iterator.absolute_index = NONE;
                iterator.index = NONE;
                while (player_iterator_next((long *)&iterator))
                {
                    if (iterator.index != player_index)
                    {
                        long candidate = ((short *)&stats->players[iterator.index & 0xffff])[field];
                        if (candidate > best_score) { best = iterator.index; best_score = candidate; }
                    }
                }
                if (best != NONE)
                {
                    word text[256];
                    text[0] = 0;
                    s_engine_player *other = engine_player_get(best);
                    game_engine_score_to_text(best_score, text);
                    unicode_string_copy(display->rival_text, text, 8);
                    color3f colors[4];
                    player_get_appearance_colors(display->teams ? other->team : NONE, false, (s_player_appearance *)((byte *)other + 0x84), colors);
                    display->rival_color = colors[0];
                    display->rival_score = best_score;
                    display->rival_index = best;
                    display->leading = score > best_score;
                    display->rival = true;
                }
                else { display->rival = false; display->leading = true; }
                {
                    word text[256];
                    text[0] = 0;
                    game_engine_score_to_text(score, text);
                    unicode_string_copy(display->score_text, text, 8);
                }
                display->score = score;
                color3f colors[4];
                player_get_appearance_colors(display->teams ? player->team : NONE, false, (s_player_appearance *)((byte *)player + 0x84), colors);
                display->color = colors[0];
            }
            if (!rounds && display->limit == 0)
            {
                display->limit = FLOOR(MAX(display->rival_score, display->score), 1);
            }
            if (g_current_game_options->engine_index == 8)
            {
                s_score_zone_view *zones = (s_score_zone_view *)g_multiplayer_match_state;
                dword present = 0;
                display->zone_count = 0;
                s_engine_player_iterator iterator;
                iterator.data = g_player_records;
                iterator.absolute_index = NONE;
                iterator.index = NONE;
                while (player_iterator_next((long *)&iterator)) present |= 1 << (short)iterator.index;
                for (long zone = 0; zone < zones->count; zone++)
                {
                    if (zones->indices[zone] != NONE)
                    {
                        long holder = zones->holders[zone];
                        byte progress = 0;
                        if (holder != NONE)
                        {
                            s_engine_player *owner = engine_player_get(holder);
                            color3f color = *g_color_rgb_gray;
                            if (owner->team != NONE)
                                game_engine_get_team_color(owner->team, &color);
                            for (long p = 0; p < 16; p++)
                                if (((word)present & (1 << p)) && zones->players[p].zone == zone && progress <= zones->players[p].progress)
                                    progress = zones->players[p].progress;
                            display->zone_colors[display->zone_count] = pack_color3f(&color);
                            display->zone_progress[display->zone_count] = 1.0f - (real)progress * (1.0f / 63.0f);
                        }
                        else
                        {
                            long best = NONE;
                            for (long p = 0; p < 16; p++)
                                if (((word)present & (1 << p)) && zones->players[p].zone == zone && zones->players[p].progress > progress)
                                { best = p; progress = zones->players[p].progress; }
                            if (best != NONE)
                            {
                                s_engine_player *owner = 0;
                                if (best >= 0 && best < g_player_records->high_water_index)
                                {
                                    s_engine_player *entry = (s_engine_player *)(g_player_records->data + g_player_records->size * best);
                                    if (entry->salt) owner = entry;
                                }
                                color3f color = *g_color_rgb_gray;
                                if (owner->team != NONE)
                                    game_engine_get_team_color(owner->team, &color);
                                display->zone_colors[display->zone_count] = pack_color3f(&color);
                                display->zone_progress[display->zone_count] = (real)progress * (1.0f / 63.0f);
                            }
                            else
                            {
                                display->zone_colors[display->zone_count] = 0;
                                display->zone_progress[display->zone_count] = 0.0f;
                            }
                        }
                        display->zone_count++;
                    }
                }
            }
            else display->zone_count = 0;
        }
        else result = false;
        if (player->unit_index != NONE)
        {
            short slot = unit_weapon_view_get(player->unit_index)->current_weapon_index;
            s_unit_weapon_view *unit = unit_weapon_view_get(player->unit_index);
            long weapon = slot != NONE ? unit->weapon_indices[slot] : NONE;
            if (game_engine_is_assault_bomb(weapon))
            {
                real charge = assault_bomb_charge_fraction(weapon);
                if (charge > 0.0f) { display->charge = true; display->charge_fraction = charge; }
            }
            else if (g_current_game_options->engine_index == 8)
            {
                s_player_zone_progress *progress = &((s_score_zone_view *)g_multiplayer_match_state)->players[player_index & 0xffff];
                if (progress->progress && progress->zone != NONE)
                { display->charge = true; display->charge_fraction = (real)progress->progress * (1.0f / 63.0f); }
            }
        }
    }
    else result = false;
    return result;
}

bool game_engine_has_betrayal_prompt(long player_index, long *spectated_player_index);

/* A player as game_engine_update_player_timers sees it. A timer of NONE is not running. */
struct s_player_timers_view
{
    short salt;
    word flags;
    byte unknown04[0x28 - 4];
    short local_index;
    byte unknown2a[2];
    long unit_index;
    byte unknown30[0x170 - 0x30];
    long respawn_time;
    byte unknown174[0x194 - 0x174];
    long spawn_protection_ticks;
    byte unknown198[0x1a6 - 0x198];
    char seat_timer;
    char dead_timer;
    char alive_timer;
    byte unknown1a9[0x1b0 - 0x1a9];
    long last_betrayer_index;
    byte unknown1b4[0x218 - 0x1b4];
    short dead_count;
};


// Updates player timers each tick. Unless a betrayal prompt intervenes, the scoreboard opens on input,
// near respawn (at most one second displayed) or after a second's worth of local updates outside play.
// Local players with controllers advance the same end-of-round counter.
// @retail 0x15bb20
void __stdcall game_engine_update_player_timers(long player_index)
{
    long absolute_index = player_index & 0xffff;
    s_player_timers_view *player = (s_player_timers_view *)engine_player_get(player_index);
    if (player->spawn_protection_ticks > 0)
        --player->spawn_protection_ticks;
    if (g_current_game_options->mode != 4 && player->unit_index != NONE && game_engine_is_round_active() &&
        g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0)
        game_results_add_statistic(absolute_index, NONE, 13, 1);

    long unit_index = player->unit_index;
    if (unit_index != NONE)
    {
        byte *unit = (byte *)engine_object_get(unit_index);
        if (*(long *)(unit + 0x14) != NONE && *(short *)(unit + 0x1fc) != NONE)
        {
            if (player->seat_timer == NONE)
                player->seat_timer = (char)(g_game_time_globals->ticks_per_second * 2);
            else if (player->seat_timer > 0)
                --player->seat_timer;
        }
        else
            player->seat_timer = NONE;
    }
    if (player->unit_index != NONE)
    {
        if (player->dead_timer != NONE && g_current_game_options->mode == 4)
            ++player->dead_count;
        player->dead_timer = NONE;
        if (player->alive_timer == NONE)
        {
            player->alive_timer = 0;
            if (g_current_game_options->mode != 4)
            {
                player->last_betrayer_index = NONE;
                game_engine_player_mark_changed((short)player_index, 0x40);
            }
        }
        else if (player->alive_timer < 0x7f)
            ++player->alive_timer;
    }
    else
    {
        if (player->dead_timer == NONE)
            player->dead_timer = (char)g_game_time_globals->ticks_per_second;
        else if (player->dead_timer > 0)
            --player->dead_timer;
        player->alive_timer = NONE;
    }

    if (player->local_index != NONE && *(long *)((byte *)player + 0x24) != NONE)
    {
        s_input_state *input = NULL;
        short controller = (short)*(long *)((byte *)player + 0x24);
        if (g_input_globals.gamepads[controller] != 0)
            input = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state : &g_input_globals.gamepad_states[controller];
        long ticks = g_game_time_globals->ticks_per_second;
        long minimum_time = ticks * 3;
        bool active = input && input->values[0xd] != 0;
        if (!game_engine_is_round_active())
        {
            long elapsed = (long)g_game_engine_local_state.scoreboard_state[0] + 1;
            g_game_engine_local_state.scoreboard_state[0] = (byte)(elapsed > ticks ? ticks : elapsed);
        }
        else
            g_game_engine_local_state.scoreboard_state[0] = 0;

        if ((active || g_game_engine_local_state.scoreboard_state[0] == ticks ||
            (player->unit_index == NONE && player->respawn_time <= 1 && !(player->flags & 0x4000) &&
                !player_is_out_of_lives(player_index) && g_game_time_globals->game_time > minimum_time && (player->flags & 1))) &&
            !game_engine_has_betrayal_prompt(player_index, &player_index))
        {
                long maximum = real_to_long((real)g_game_time_globals->ticks_per_second * 0.25f);
                g_game_engine_local_state.timers[player->local_index] = (byte)((long)g_game_engine_local_state.timers[player->local_index] + 1 > maximum ? maximum : (long)g_game_engine_local_state.timers[player->local_index] + 1);
                if (input)
                {
                    short delta = (short &)input->values[0x36];
                    real change = (real)(-delta);
                    change *= 3.0518509447574615e-05f;
                    real scale = 240.0f / (real)g_game_time_globals->ticks_per_second;
                    change *= scale;
                    (real &)g_game_engine_local_state.scoreboard_state[4 + player->local_index * 4] += change;
                }
        }
        else
        {
            g_game_engine_local_state.timers[player->local_index] = (byte)((long)g_game_engine_local_state.timers[player->local_index] - 1 > 0 ? (long)g_game_engine_local_state.timers[player->local_index] - 1 : 0);
        }
    }
}

long game_engine_get_team_rank(long team, long mode);
long game_engine_get_player_rank(long player_index, long value, long mode);

// Returns how many teams rank above a team, by the round or by the whole game once it ends. The rank is
// halved because game_engine_get_team_rank returns twice the number ahead, plus one for a tie.
// @retail 0x158e90
long game_engine_rank_team(long team)
{
    bool flag = g_current_game_options->finish_countdown_started;
    return game_engine_get_team_rank(team, flag != 0) / 2;
}

// Tells whether all active teams share the first place.
// @retail 0x158eb0
bool game_engine_teams_are_all_tied()
{
    bool result = true;
    for (long team = 0; team < 8; ++team)
    {
        if (engine_team_is_active(team) && game_engine_rank_team(team) > 0)
        {
            result = false;
            break;
        }
    }
    return result;
}

// Tells whether all players share the first place. The answer is false for a player who is alone in the game.
// @retail 0x158f50
bool game_engine_players_are_all_tied()
{
    long count = 0;
    bool result = true;
    s_engine_player_iterator iterator;
    iterator.data = g_player_records;
    iterator.absolute_index = NONE;
    iterator.index = NONE;
    while (player_iterator_next((long *)&iterator))
    {
        ++count;
        bool flag = g_current_game_options->finish_countdown_started;
        if (game_engine_get_player_rank(iterator.index, NONE, flag != 0) / 2 > 0)
        {
            result = false;
            break;
        }
    }
    if (count == 1)
        result = false;
    return result;
}

void __stdcall unit_give_starting_weapons(long unit_index, long *first_count, long *second_count);

// Gives a new unit its starting weapons and sets its two kinds of grenades by the options and the weapon set.
// The starting limit is two of each kind, or one if the game started with at least nine players.
// @retail 0x15e970
void game_engine_give_starting_equipment(long unit_index)
{
    byte *unit = (byte *)engine_object_get(unit_index);
    long first_limit, second_limit;
    if (game_engine_multiplayer_state()->flags & 8)
    {
        first_limit = 1;
        second_limit = first_limit;
    }
    else
    {
        first_limit = 2;
        second_limit = first_limit;
    }
    long first_count = first_limit;
    long second_count = 0;
    unit_give_starting_weapons(unit_index, &first_count, &second_count);
    if (!((bool)((*(dword *)((byte *)g_current_game_options + 0x184) >> 11) & 1)))
        second_count = first_count = 0;
    switch (*(char *)((byte *)g_current_game_options + 0x210))
    {
    case 15:
    case 17:
        second_count += first_count;
        first_count = 0;
        break;
    case 16:
        first_count += second_count;
        second_count = 0;
        break;
    }
    if (first_count > first_limit) first_count = first_limit;
    if (second_count > second_limit) second_count = second_limit;
    unit[0x23e] = (byte)first_count;
    unit[0x23f] = (byte)second_count;
    engine_object_mark_dirty(unit_index, 0x400000);
}

#include "font_loading.h"
#include "render_view_records.h"
#include "text_style_clear.h"
extern long g_render_player_view_count;
#include "interface_draw_inputs.h"
extern point3f *g_color_rgb_black;
void text_set_style(long font, long style, long justification, dword flags,
    color4f const *color, color4f const *shadow);
void text_set_color(color4f const *color);
/* A text of wide characters; the pointer to it is the pointer to its first character. */
class c_text_string
{
public:
};
#define score_text_color (g_hud_marker_style_colors[0].rgb)
#define alternate_score_text_color (g_hud_marker_style_colors[1].rgb)

// Centers the name above the screen point and scales its opacity by the local view's opacity.
// @retail 0x15e530
void __stdcall player_name_draw_label(c_text_string const *text, real alpha, point2f const *point)
{
    long font_index = (g_render_player_view_count <= 1) + 5;
    short_rectangle2d bounds = g_render_view_storage.camera.outer;
    s_font_header *font = font_get(g_font_index_table[font_index]);
    long height = 10;
    if (font)
        height = font->leading_height + font->descending_height + font->ascending_height;
    color3f const *rgb = &score_text_color;
    if (g_render_view_storage.view_context.local_user != NONE)
    {
        long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
        if (player_index != NONE)
        {
            s_engine_player const *player = engine_player_get(player_index);
            char appearance = player->appearance;
            if (player->appearance == 1 || appearance == 3)
                rgb = &alternate_score_text_color;
        }
    }
    color4f color;
    *(color3f *)&color.red = *rgb;
    color.alpha = ((g_render_view_storage.view_context.local_user >= 0 && g_render_view_storage.view_context.local_user < 4) ? g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] : 1.0f) * alpha;
    color4f shadow;
    *(point3f *)&shadow.red = *g_color_rgb_black;
    shadow.alpha = ((g_render_view_storage.view_context.local_user >= 0 && g_render_view_storage.view_context.local_user < 4) ? g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user] : 1.0f) * alpha;
    real x = point->x - g_render_view_storage.camera.left;
    real y = point->y - g_render_view_storage.camera.top;
    bounds.left = (short)(x - 300.0f);
    bounds.right = (short)(x + 300.0f);
    bounds.top = (short)(y - (short)height);
    bounds.bottom = (short)y;
    text_set_style(font_index, NONE, 2, 0, &color, &shadow);
    text_set_color(&color);
    text_draw_string(&bounds, (word const *)text, 0, 0, 0, 1.0f, 0, 0);
    text_style_clear();
}

bool game_engine_is_round_active();
long game_engine_round_ticks_remaining(bool flag);
void __stdcall game_engine_globals_mark_changed(dword flags);
long game_engine_get_sole_leader(bool teams);

// Updates the round clock, announces the time left and ends the round when the time is up.
// @retail 0x15be20
void game_engine_update_round_clock()
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	if (game_engine_get() && globals->round_state == 1)
	{
		/* The mode is read as a long for each test to match the original's code. */
		long const &first_mode = (long)g_current_game_options->mode;
		if (first_mode == 4 || globals->requested_round_state == 1)
		{
			long const &mode = (long)g_current_game_options->mode;
			if (mode != 4)
			{
				if (engine_options()->maximum_round_time)
				{
					long ticks = game_engine_round_ticks_remaining(true);
					long seconds = real_truncate((real)ticks * g_game_time_globals->rate);
					if (seconds != game_engine_multiplayer_state()->round_time)
					{
						game_engine_multiplayer_state()->round_time = (short)seconds;
						game_engine_globals_mark_changed(0x10);
						long subtype = NONE;
						if (seconds == 1800) subtype = 0xe;
						else if (seconds == 900) subtype = 0xf;
						else if (seconds == 300) subtype = 0x10;
						else if (seconds == 60) subtype = 0x11;
						else if (seconds == 30) subtype = 0x20;
						else if (seconds == 10) subtype = 0x21;
						if (subtype != NONE)
						{
							s_event event;
							game_engine_event_initialize_inline(&event, 0, subtype);
							game_engine_event_send(&event);
						}
					}
					if (ticks <= 0)
					{
						s_event event;
						game_engine_event_initialize_inline(&event, 0, 0x12);
						game_engine_event_send(&event);
						game_engine_win_round(game_engine_get_sole_leader(false), 0);
					}
				}
				else
				{
					long ticks = 0 > g_game_time_globals->game_time - ((s_engine_round_clock *)globals)->start_time ? 0 :
						g_game_time_globals->game_time - ((s_engine_round_clock *)globals)->start_time;
					long seconds = real_truncate((real)ticks * g_game_time_globals->rate);
					if (seconds > 0x7fff) seconds = 0x7fff;
					if (seconds != globals->round_time)
					{
						globals->round_time = (short)seconds;
						game_engine_globals_mark_changed(0x10);
					}
				}
			}
		}
	}
}

#include <wchar.h>
bool render_project_point_to_screen(s_camera const *camera, short_rectangle2d const *bounds, vector3f const *vector, point2f *point, s_view const *view);
void parse_text(word *text);

// Draws the name of a player on the screen above the head of the unit.
// @retail 0x159250
void player_name_draw_above_unit(long player_index, real alpha)
{
	s_engine_player *player = 0;
	if (player_index != NONE)
	{
		s_record_pool *players = g_player_records;
		long index = player_index & 0xffff;
		if (index < players->high_water_index)
		{
			s_engine_player *entry = (s_engine_player *)(players->data + players->size * index);
			if (entry->salt && entry->salt == (player_index >> 16))
				player = entry;
		}
	}
	if (player && player->unit_index != NONE)
	{
		word text[0x100];
		point2f point;
		s_object_marker marker;
		object_find_markers(player->unit_index, 0x04000095, &marker, 1, false);
		point3f position = marker.matrix.position;
		position.z += 0.05f;
		real x = position.x;
		real y = position.y;
		real z = position.z;
		real scale = g_render_view_storage.projection.camera.scale;
		if (scale != 1.0f)
		{
			x = scale * x;
			y = scale * y;
			z = scale * z;
		}
		vector3f transformed;
		transformed.i = g_render_view_storage.projection.camera.forward.i * z;
		transformed.i += g_render_view_storage.projection.camera.right.i * x;
		transformed.i += g_render_view_storage.projection.camera.up.i * y;
		transformed.i += g_render_view_storage.projection.camera.position.x;
		transformed.j = g_render_view_storage.projection.camera.forward.j * z;
		transformed.j += g_render_view_storage.projection.camera.right.j * x;
		transformed.j += g_render_view_storage.projection.camera.up.j * y;
		transformed.j += g_render_view_storage.projection.camera.position.y;
		transformed.k = g_render_view_storage.projection.camera.forward.k * z;
		transformed.k += g_render_view_storage.projection.camera.right.k * x;
		transformed.k += g_render_view_storage.projection.camera.up.k * y;
		transformed.k += g_render_view_storage.projection.camera.position.z;
		if (render_project_point_to_screen((s_camera const *)&g_render_view_storage.projection.camera, 0, &transformed, &point, (s_view const *)&g_render_view_storage.camera))
		{
			text[0] = 0;
			wcsncpy((wchar_t *)text, (wchar_t const *)((byte *)player + 0x44), 0xff);
			text[0xff] = 0;
			parse_text(text);
			player_name_draw_label((c_text_string const *)text, alpha, &point);
		}
	}
}


struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);
void angles_get_forward_and_up(vector3f const *rotation, vector3f *forward, vector3f *up);
long weighted_choice_random(long tag_index, long *extra);
long weighted_vehicle_choice_random(long tag_index, long *extra);

/* The pragmas keep the call of angles_get_forward_and_up from being inlined, to match the original's code. */
#pragma inline_depth(0)
PRIVATE __forceinline void placement_angles_get_vectors(vector3f const *rotation, vector3f *forward, vector3f *up)
{
    angles_get_forward_and_up(rotation, forward, up);
}
#pragma inline_depth(255)

void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void __stdcall simulation_object_create_entities(long object_index);

// Creates the object of a map item placement, as the game options change it, in place of the old one. The
// byte at +0x14 of the placement is its kind: 0 a weapon, 1 to 7 a vehicle, 8 and 9 an item that the options
// can forbid. The pointers to the parameters match the original's code.
// @retail 0x15aad0
void game_engine_create_map_item(s_netgame_entry_state *entries, long index)
{
    s_netgame_entry_state *const *entries_reference = &entries;
    long const *index_reference = &index;
    byte *placement = *(byte **)((byte *)g_scenario + 0x124) + *index_reference * 0x90;
    long name = 0;
    long original = NONE;
    if (*(long *)(placement + 0x5c) != NONE)
    {
        /* Both item ('itmc') and vehicle ('vehc') collections use weighted choices. */
        switch (*(long *)(placement + 0x58))
        {
        case 0x69746d63:
            original = weighted_choice_random(*(long *)(placement + 0x5c), &name);
            break;
        case 0x76656863:
            original = weighted_vehicle_choice_random(*(long *)(placement + 0x5c), &name);
            break;
        }
    }
    long selected;
    if ((char)placement[0x14] >= 1 && (char)placement[0x14] <= 7)
        selected = ((c_engine_equipment *)*entries_reference)->choose(original, &name, (char)placement[0x14]);
    else if ((char)placement[0x14] == 8 || (char)placement[0x14] == 9)
        selected = game_engine_filter_item_by_options(original);
    else if ((char)placement[0x14] == 0)
        selected = game_engine_apply_weapon_set(original);
    else
        selected = original;
    if (selected != NONE)
    {
        byte creation[0xc4];
        object_placement_set_defaults(creation, selected, NONE, NULL);
        *(long *)(creation + 0xc) = name;
        *(point3f *)(creation + 0x1c) = *(point3f *)(placement + 0x40);
        placement_angles_get_vectors((vector3f const *)(placement + 0x4c), (vector3f *)(creation + 0x28), (vector3f *)(creation + 0x34));
        if ((*entries_reference)[*index_reference].index != NONE)
            ((c_engine_equipment *)*entries_reference)->release_entry((*entries_reference)[*index_reference].index, *index_reference);
        long object_index = object_new_from_placement(creation);
        (*entries_reference)[*index_reference].index = object_index;
        (*entries_reference)[*index_reference].respawn_time = 0;
        (*entries_reference)[*index_reference].abandoned_time = 0;
        if (object_index != NONE)
        {
            engine_object_get(object_index)->netgame_entry = (char)*index_reference;
            if ((placement[0] & 1) && selected == original)
                object_set_physics_at_rest((*entries_reference)[*index_reference].index, true);
            simulation_object_create_entities((*entries_reference)[*index_reference].index);
        }
    }
}


#include "object_iterator.h"
extern byte *g_breakable_surface_state;
void __stdcall object_prepare_for_freeing(long object_index, bool flag);
void __stdcall object_free_with_children(long object_index, bool flag);
void decals_delete_all_temporary(void);
void contrails_delete_all(void);
void effects_delete_all(void);
void device_groups_reset(void);
void lights_delete_except_attachments(void);
void sound_playbacks_stop_one_shots(void);
void object_placement_spawn_map_objects(bool skip_existing);
void lights_create_from_scenario(long mode);
void object_placement_spawn_missing_bsp_objects(void);

// Frees player units and their children between rounds. A partial reset skips types 6 to 10 and keeps
// objects linked to map placements. The host skips objective weapons with no placement on them or their
// root. On a full reset clients remove only roots without simulation entities and their children.
// @retail 0x159e20
void game_engine_clear_map_for_round(void)
{
    bool clear_all = false;
    if (TEST_FIELD_BIT(engine_options()->flags_bit3)) clear_all = true;
    if (g_current_game_options->mode != 4)
    {
        s_engine_player_iterator players;
        players.data = g_player_records;
        players.absolute_index = NONE;
        players.index = NONE;
        while (player_iterator_next_with_unit((long *)&players))
        {
            long unit = players.player->unit_index;
            object_prepare_for_freeing(unit, true);
            object_free_with_children(unit, true);
        }
        struct { byte *object; s_object_table_cursor iterator; } state;
        dword type_mask = NONE;
        if (!clear_all) type_mask = 0xfffff83f;
        object_iterator_new(&state.iterator, type_mask, 0);
        while ((state.object = (byte *)object_advance_walk(&state.iterator)) != NULL)
        {
            byte *object = state.object;
            long index = state.iterator.object_index;
            long current = index;
            long root = NONE;
            while (current != NONE)
            {
                root = current;
                current = *(long *)((byte *)engine_object_get(current) + 0x14);
            }
            bool remove;
            if (*(char *)(object + 0xaf) == NONE && engine_object_get(root)->netgame_entry == NONE)
            {
                switch (*(char *)(object + 0xaa))
                {
                case 2:
                    remove = *(short *)(g_tag_instances[*(long *)engine_object_get(index) & 0xffff].bytes + 0x290) == 0;
                    break;
                case 11:
                    remove = clear_all || (bool)((*(dword *)(object + 4) >> 14) & 1);
                    break;
                default:
                    remove = true;
                    break;
                }
            }
            else
                remove = clear_all;
            if (remove)
            {
                object_prepare_for_freeing(index, true);
                object_free_with_children(index, true);
            }
        }
    }
    else if (clear_all)
    {
        struct { byte *object; s_object_table_cursor iterator; } state;
        object_iterator_new(&state.iterator, ~0UL, 0);
        while ((state.object = (byte *)object_advance_walk(&state.iterator)) != NULL)
        {
            byte *object = state.object;
            if (*(long *)(object + 0x14) == NONE && *(long *)(object + 0xd4) == NONE)
            {
                object_prepare_for_freeing(state.iterator.object_index, true);
                object_free_with_children(state.iterator.object_index, true);
            }
        }
    }
    if (clear_all)
    {
        decals_delete_all_temporary();
        memset(g_breakable_surface_state, 0xff, 0x4201);
        contrails_delete_all();
        effects_delete_all();
        device_groups_reset();
        lights_delete_except_attachments();
        if (g_game_engine_table[g_multiplayer_match_state->engine_index]) sound_playbacks_stop_one_shots();
        object_placement_spawn_map_objects(false);
        lights_create_from_scenario(g_current_game_options->state);
        object_placement_spawn_missing_bsp_objects();
    }
}

bool weapon_has_ammunition(long object_index);
bool object_has_approaching_player(long object_index);
void __stdcall object_request_deletion(long object_index);
/* The seconds after which an object that lies around may be deleted. The second value of each table is for
   games of more than eight players. Bodies and debris go after the inactivity time, and after the lifetime in
   any case. */
extern __declspec(align(8)) real const g_game_engine_item_lifetime_table[2] = { 30.0f, 30.0f };
extern real const g_game_engine_corpse_inactivity_table[2] = { 30.0f, 5.0f };
extern real const g_game_engine_corpse_lifetime_table[2] = { 90.0f, 15.0f };
extern real const g_game_engine_debris_inactivity_table[2] = { 15.0f, 5.0f };
extern real const g_game_engine_debris_lifetime_table[2] = { 90.0f, 10.0f };

struct s_cleanup_object_flags
{
	byte unknown00[0x10a];
	word : 2;
	word is_body_depleted : 1;
	word : 13;
	byte unknown10c[0x12c - 0x10c];
	word : 2;
	word was_picked_up : 1;
	word : 13;
};

// Checks each object once every 30 ticks. Bodies and debris expire sooner with more than eight players.
// An approaching player protects items except empty weapons. Objective weapons also require the engine's
// approval for removal and skip the ordinary item timer.
// @retail 0x159ac0
void game_engine_remove_abandoned_objects(void)
{
    if (g_current_game_options->mode != 4)
    {
        long now = g_game_time_globals->game_time;
        long mode = *(long *)((byte *)g_multiplayer_match_state + 0xc0c);
        struct { byte *object; s_object_table_cursor iterator; } state;
        object_iterator_new(&state.iterator, 0x81f, 0);
        while ((state.object = (byte *)object_advance_walk(&state.iterator)) != NULL)
        {
            byte *object = state.object;
            long index = state.iterator.object_index;
            if ((index & 0xffff) % 30 != g_game_time_globals->game_time % 30) continue;
            long type = *(char *)(object + 0xaa);
            if ((1 << type) & 0x1c)
            {
                bool available = true;
                long special = 0;
                if ((1 << *(char *)(object + 0xaa)) & 4)
                {
                    byte *definition = g_tag_instances[*(long *)engine_object_get(index) & 0xffff].bytes;
                    special = *(short *)(definition + 0x290);
                    available = weapon_has_ammunition(index);
                }
                if (!special)
                {
                    if (*(char *)(object + 0xaf) != NONE && !TEST_FIELD_BIT(((s_cleanup_object_flags *)object)->was_picked_up) && available) continue;
                    if (object_has_approaching_player(index) && available) continue;
                    if (object[0x12c] & 1) continue;
                    if (g_game_engine_item_lifetime_table[mode] > (real)(now - *(long *)(object + 0x150)) * g_game_time_globals->rate) continue;
                }
                else if (!g_game_engine_table[g_multiplayer_match_state->engine_index]->p38(index) || object_has_approaching_player(index)) continue;
            }
            else if ((1 << type) & 1)
            {
                if (!TEST_FIELD_BIT(((s_cleanup_object_flags *)object)->is_body_depleted)) continue;
                if (g_game_engine_corpse_inactivity_table[mode] > (real)(now - *(long *)(object + 0xbc)) * g_game_time_globals->rate &&
                    g_game_engine_corpse_lifetime_table[mode] > (real)(now - *(long *)(object + 0x2e0)) * g_game_time_globals->rate) continue;
            }
            else
            {
                if (!(bool)((*(dword *)(object + 4) >> 14) & 1) || now < *(long *)(object + 0x20)) continue;
                if (g_game_engine_debris_inactivity_table[mode] > (real)(now - *(long *)(object + 0xbc)) * g_game_time_globals->rate &&
                    g_game_engine_debris_lifetime_table[mode] > (real)(now - *(long *)(object + 0x20)) * g_game_time_globals->rate) continue;
            }
            object_set_physics_at_rest(index, false);
            object_request_deletion(index);
        }
    }
}

__declspec(noinline) void game_engine_on_round_state_changed(long mode);

// Notes the start time of a round that starts, or clears the map before the next round.
// @retail 0x15cba0
void game_engine_on_round_state_changed(long mode)
{
    switch (mode)
    {
    case 1:
        {
            s_game_engine_globals *globals = game_engine_multiplayer_state();
            *(long *)globals->round_start_time = g_game_time_globals->game_time;
            game_engine_reset_player_life_timers();
            c_engine_peer *engine = game_engine_get();
            if (engine && g_current_game_options->engine_index == 4) engine->p3();
        }
        break;
    case 3: game_engine_clear_map_for_round(); break;
    }
}

// Prepares a round: clock, map, respawns, items and scores, then tells the engine.
// @retail 0x157ae0
void game_engine_prepare_round(void)
{
    s_game_engine_globals *globals = game_engine_multiplayer_state();
    if (game_engine_get())
    {
        memset(globals->round_start_time + 4, 0, 0x6c);
        globals->round_time = *(short *)((byte *)g_current_game_options + 0x190);
        if ((short)globals->current_round_index > 0)
        {
            game_engine_clear_map_for_round();
            globals = game_engine_multiplayer_state();
        }
        if (g_current_game_options->mode != 4)
        {
            game_engine_reset_respawn_times();
            game_engine_restart_map_items(globals->netgame_entries);
            globals = game_engine_multiplayer_state();
            s_statborg *table = game_engine_statborg_inline();
            if (table) game_engine_accumulate_round_scores((s_object_values *)table);
            globals->flags |= 0x20;
        }
        if (g_current_game_options->mode != 4 && g_game_results.enabled) g_game_results.locked = false;
        game_engine_reset_player_life_timers();
        game_engine_get()->p3();
    }
}



#include "render_view_records.h"
#include "text_drawing_buffer.h"
#include <math.h>
extern long g_geometry_cache_missing_structure_count;
void solid_rectangle_begin(void);
void solid_rectangle_draw(s_short_rectangle const *rectangle, color4f const *color);
void game_engine_scoreboard_draw(long player_index, real alpha);

// Draws player names, the black fade and the scoreboard. Missing geometry delays the fade from black
// until the view has been drawn more times than there are ticks in three seconds.
// @retail 0x159880
void game_engine_render_overlay(void)
{
    s_game_engine_globals *globals = game_engine_multiplayer_state();
    if (game_engine_get())
    {
        long local_user = g_render_view_storage.view_context.local_user;
        long player_index = NONE;
        if (local_user != NONE)
        {
            player_index = g_local_player_assignments->entries[local_user];
            byte *ticks = (byte *)globals + 0xf5 + local_user;
            if (globals->timer_flags & (1 << local_user))
            {
                if (g_geometry_cache_missing_structure_count > 0)
                {
                    long limit = death_seconds_to_ticks(3.0f);
                    ++*ticks;
                    if (*ticks > limit) globals->timer_flags &= ~(1 << local_user);
                }
                else globals->timer_flags &= ~(1 << local_user);
            }
            else *ticks = 0;
            if (player_index != NONE)
            {
                s_engine_player_iterator iterator;
                iterator.data = g_player_records;
                iterator.absolute_index = NONE;
                iterator.index = NONE;
                while (player_iterator_next_with_unit((long *)&iterator))
                {
                    long target_index = iterator.index;
                    if (target_index == player_index) continue;
                    real alpha = player_name_get_opacity(player_index, target_index);
                    if (alpha > 0.0f)
                    {
                        player_name_draw_above_unit(target_index, alpha);
                    }
                }
            }
        }
        real fade = local_user == NONE ? 1.0f : game_engine_multiplayer_state()->timers[local_user];
        if (fade > 0.0f)
        {
            color4f color;
            color.alpha = fade;
            *(point3f *)&color.red = *g_color_rgb_black;
            s_short_rectangle bounds;
            bounds.left = 0;
            bounds.top = 0;
            bounds.right = (short)(g_render_view_storage.camera.right - g_render_view_storage.camera.left);
            bounds.bottom = (short)(g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
            solid_rectangle_begin();
            solid_rectangle_draw(&bounds, &color);
        }
        if (player_index != NONE)
        {
            real alpha = local_player_fraction(local_user);
            real intensity = alpha;
            if (intensity < 0.0f) intensity = 0.0f;
            else if (intensity > 1.0f) intensity = 1.0f;
            if (intensity > 0.0f)
            {
                real power = pow(intensity, 1.9f);
                game_engine_scoreboard_draw(player_index, power);
            }
        }
    }
}



void __stdcall damage_destroy_object(long object_index);

// Checks each map item placement once a second, and brings back what was taken or left behind. The options at
// +0x208 (vehicles) and +0x211 (weapons) set how fast: 1 never, 2 in half the time, 3 in twice the time.
// @retail 0x15ae70
void __stdcall game_engine_update_map_items(s_netgame_entry_state *entries)
{
    if (g_current_game_options->mode == 4) return;
    byte *globals_tag = g_tag_instances[*(long *)((byte *)g_globals_tag + 0x16c) & 0xffff].bytes;
    byte *preset = *(byte **)(*(byte **)(globals_tag + 0xc) + 0x534);
    byte *scenario = (byte *)g_scenario;
    long ticks_per_second = g_game_time_globals->ticks_per_second;
    for (short i = 0; i < *(long *)(scenario + 0x120); ++i)
    {
        byte *placement = *(byte **)(scenario + 0x124) + i * 0x90;
        if (i % ticks_per_second != g_game_time_globals->game_time % ticks_per_second) continue;
        long type = NONE;
        c_engine_peer *engine = game_engine_get();
        if (engine)
            type = engine->p0();
        if (game_engine_type_list_find(type, 4, (short *)(placement + 4)) == NONE) continue;
        long index = entries[i].index;
        s_engine_object *object = NULL;
        if (index != NONE)
        {
            object = engine_object_get(index);
            if (object->type == 1 && *(short *)(placement + 0x10) && ((byte *)g_current_game_options)[0x208] != 1)
            {
                bool reset = unit_has_seat_occupant(index);
                if (!reset)
                {
                    vector3f displacement;
                    vector3d_from_points3d(&object->position, (point3f *)(placement + 0x40), &displacement);
                    real distance_squared = dot3f(&displacement, &displacement);
                    if (distance_squared > 100.0f)
                        reset = players_any_near_point(&object->position, *(real *)(preset + 0x28));
                    else
                        reset = true;
                }
                if (!reset) ++entries[i].abandoned_time;
                else entries[i].abandoned_time = 0;
                if (entries[i].abandoned_time > *(short *)(placement + 0x10)) entries[i].respawn_time = 1;
            }
        }
        if (entries[i].respawn_time == 0)
        {
            bool schedule;
            if (entries[i].index == NONE)
                schedule = true;
            else
            {
                schedule = false;
                switch (*(short *)(placement + 0x12))
                {
                case 1:
                    if (TEST_FIELD_BIT(object->flag10a_bit2)) schedule = true;
                    break;
                case 0:
                    if (((1 << object->type) & 0x1c) && (TEST_FIELD_BIT(object->flag12c_bit0) || TEST_FIELD_BIT(object->flag12c_bit1)))
                        schedule = true;
                    else
                    {
                        vector3f displacement;
                        vector3d_from_points3d((point3f *)(placement + 0x40), &object->position, &displacement);
                        real distance_squared = dot3f(&displacement, &displacement);
                        schedule = distance_squared > 1.0f;
                    }
                    break;
                }
            }
            if (schedule)
            {
                long delay = game_engine_get_item_spawn_time(i);
                signed char kind = *(signed char *)(placement + 0x14);
                if (kind == 0)
                {
                    switch (*(signed char *)((byte *)g_current_game_options + 0x211))
                    {
                    case 1: delay = NONE; break;
                    case 2: delay >>= 1; break;
                    case 3: delay <<= 1; break;
                    }
                }
                else if (kind >= 1 && kind <= 7)
                {
                    switch (*(signed char *)((byte *)g_current_game_options + 0x208))
                    {
                    case 1: delay = NONE; break;
                    case 2: delay >>= 1; break;
                    case 3: delay <<= 1; break;
                    }
                }
                entries[i].respawn_time = (short)delay;
            }
        }
        short countdown = entries[i].respawn_time;
        if (countdown > 0)
        {
            --countdown;
            entries[i].respawn_time = countdown;
            if (countdown == 0)
            {
                if (entries[i].index != NONE && (placement[0] & 2) && object->type != 2)
                {
                    if (object->type == 1 && (unit_has_seat_occupant(entries[i].index) || players_any_near_point(&object->position, *(real *)(preset + 0x28))))
                    {
                        entries[i].respawn_time = 1;
                        continue;
                    }
                    damage_destroy_object(entries[i].index);
                }
                /* The volatile read of entries matches the original's code. */
                game_engine_create_map_item((*(s_netgame_entry_state *const volatile *)&entries), i);
            }
        }
    }
}



#include "bitstream.h"
#include "simulation_view_records.h"
struct s_entry;

/* What an update of an entity was last sent with: flags, a time and the observers. */
struct s_relevance_observers;
struct s_update_state
{
	dword flags;
	long time;
	s_relevance_observers const *observers;
};

/* The observers for whom an update is weighed. */
struct s_update_observers
{
	byte unknown00[4];
	bool none;
};

/* A block that an update carries: the creation data (type 0xc) or the state (type 0xd) of an entity. */
struct s_update_block
{
	short size;
	short type;
	void *block;
};

/* The definition of a kind of entity: how its data is written, read and applied to the game. */
class c_entry_handler
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual long get_state_size() { return 0; }
	virtual long get_data_size() { return 0; }
	virtual long get_bit_count() { return 0; }
	virtual dword get_update_mask() { return 0; }
	virtual bool v6(s_entry *entry) { return false; }
	virtual void slot7() {}
	virtual bool v8(s_entry *entry, s_update_observers const *observers) { return false; }
	virtual void v9(s_entry *entry, s_update_observers const *observers, long *bits) {}
	virtual void v10(s_entry *entry, long a, long b, long c) {}
	virtual void v11(s_entry *entry, s_update_state const *state, long *bits) {}
	virtual void v12(long data_size, void *data, long a, s_bitstream *stream) {}
	virtual bool v13(long data_size, void *data, s_bitstream *stream) { return false; }
	virtual bool v14(bool writing, dword mask, dword *written_mask, long state_size, void *state, long a, s_bitstream *stream, long b) { return false; }
	virtual bool v15(bool reading, dword *read_mask, long state_size, void *state, s_bitstream *stream) { return false; }
	virtual void slot16() {}
	virtual void slot17() {}
	virtual void v18(s_entry *entry, long data_size, void *data) {}
	virtual bool save(long, long, long, void *) { return false; }
	virtual bool load(void *entry, long *out, long size, void *buffer) { return false; }
	virtual void advance(void *entry) {}
	virtual bool v22(s_entry *entry, long data_size, void *data, long count, long state_size, void *state) { return false; }
	virtual bool v23(s_entry *entry, long a, long state_size, void *state) { return false; }
	virtual bool v24(s_entry *entry) { return false; }
	virtual bool is_valid(void *entry) { return false; }
};


/* An entity: an object or a part of the game that the authority sends to the other machines. */
struct s_entry
{
	dword identifier;
	short handler_index;
	byte has_game_entity;
	signed char unknown07;
	long object_index;
	long dirty_fields;
	long data_size;
	void *data;
	long state_size;
	void *state;
};

/* The state that apply_update takes over. */
struct s_update_source
{
	long unknown00;
	void *state;
};

/* The table of all entities, with the same layout as in simulation_entity_table.h. */
struct c_entry_table
{
	virtual bool write_creation(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_creation(long a, long *handler_index_out, dword *mask_out, long b, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void create(dword identifier, long handler_index, long a, long count, s_update_block *blocks);
	virtual void creation_relevance(dword identifier, dword flags, s_update_observers const *observers, real *relevance, long *bits);
	virtual void v9(dword identifier, long a, long b, long c);
	virtual bool write_update(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_update(dword identifier, long *size_out, long a, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void apply_update(dword identifier, long a, long b, s_update_source const *source);
	virtual void update_relevance(dword identifier, dword flags, long time, s_update_observers const *observers, real *relevance, long *bits);
	virtual void deletion_relevance(dword identifier, long a, real *relevance);
	virtual void v15(dword identifier);
	virtual void slot16(long, long, long, long) {}
	virtual void v17(dword identifier);
	virtual bool is_entity_valid(dword identifier);
	virtual void advance_identifiers();
	virtual dword get_initial_update_mask(dword identifier);
	bool initialized;
	bool busy;
	byte unknown06[2];
	long unknown08;
	long unknown0c;
	struct { long count; c_entry_handler *handlers[1]; } *handlers;
	s_entry entries[1024];

	void fill_entry(dword identifier, long handler_index, long a, long b, long c, long d);
	void release_entity_blocks(dword identifier);
	bool allocate_creation_data(long handler_index, long *size, void **data);
	bool allocate_state(long handler_index, long *size, void **data);
	void reset_entries();
	void capture_from_game(dword identifier);
};


long entity_table_new_entity(c_entry_table *table, long handler_index);
long simulation_entity_new(long handler_index, long object_index);
void game_engine_on_round_state_changed(long mode);

static inline long local_user_find_next_with_player(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Starts the game after a map is loaded: prepares the round and creates the network entities of the engine,
// of the statistics (kind 7) and of the 16 players (kind 6). The double test of the state matches the
// original's code.
// @retail 0x158530
void game_engine_start_game(void)
{
    if (game_engine_get())
    {
        if (g_current_game_options->mode != 4) game_engine_prepare_round();
        s_game_engine_globals *globals = game_engine_multiplayer_state();
        for (long user = local_user_find_next_with_player(NONE); user != NONE; user = local_user_find_next_with_player(user))
        {
            globals->timers[user] = 1.0f;
            globals->timer_flags |= (byte)(1 << user);
        }
        globals->round_state = 1;
        globals->requested_round_state = 1;
        if (g_current_game_options->mode == 4) game_engine_on_round_state_changed(1);
        c_engine_peer *engine = game_engine_get();
        if (engine)
        {
            long current = engine->get_current_id();
            if (current != NONE)
            {
                long handle = simulation_entity_new(current, NONE);
                if (handle != NONE)
                {
                    c_entry_table *entry_table = (c_entry_table *)&((c_simulation_world_state *)g_simulation_shared_game)->distribution->replicated_entries;
                    game_engine_multiplayer_state()->globals_entity_index = handle;
                    entry_table->capture_from_game(handle);
                }
            }
        }
        long mode = ((c_simulation_world_state *)g_simulation_shared_game)->state;
        if ((mode == 4 || mode == 5) && mode != 3 && mode != 5)
        {
            c_entry_table *table = (c_entry_table *)&((c_simulation_world_state *)g_simulation_shared_game)->distribution->replicated_entries;
            long handle = entity_table_new_entity(table, 7);
            if (handle != NONE)
            {
                table->entries[handle & 0x3ff].object_index = NONE;
                c_entry_table *entry_table = (c_entry_table *)&((c_simulation_world_state *)g_simulation_shared_game)->distribution->replicated_entries;
                game_engine_multiplayer_state()->statborg_entity_index = handle;
                entry_table->capture_from_game(handle);
            }
        }
        for (long i = 0; i < 16; ++i)
        {
            c_simulation_world_state *state_object = (c_simulation_world_state *)g_simulation_shared_game;
            mode = state_object->state;
            if ((mode == 4 || mode == 5) && mode != 3 && mode != 5)
            {
                c_entry_table *table = (c_entry_table *)&state_object->distribution->replicated_entries;
                long handle = entity_table_new_entity(table, 6);
                if (handle != NONE)
                {
                    table->entries[handle & 0x3ff].object_index = NONE;
                    table = (c_entry_table *)&state_object->distribution->replicated_entries;
                    game_engine_multiplayer_state()->slots[(short)i] = handle;
                    s_entry *entry = &table->entries[handle & 0x3ff];
                    c_entry_handler *handler = table->handlers->handlers[entry->handler_index];
                    handler->v18(entry, entry->data_size, entry->data);
                    handler->save(entry->data_size, (long)entry->data, entry->state_size, entry->state);
                    entry->has_game_entity = true;
                    entry->dirty_fields = (1 << handler->get_bit_count()) - 1;
                }
            }
        }
        game_engine_get()->p12();
        game_engine_set_player_count_flags();
    }
}


void render_device_initialize();
void render_device_dispose();
void render_map_begin();
void render_bsp_begin(void);
void render_bsp_end(void);
void render_map_end();
void render_globals_setup(void);
void render_reset_for_map(void);
void render_close_map_states(void);
void render_globals_teardown(void);
void placement_visible_nodes_clear(void);
void simulation_initialize(void);
void simulation_dispose(void);
void simulation_begin_map(void);
void simulation_leave_map(void);
void transport_layer_create(void);
void transport_dispose(void);
void network_create_subsystems();
void network_shut_down_subsystems(void);
void objects_system_create();
void objects_system_shut_down(void);
void objects_system_begin_map(void);
void objects_system_end_map(void);
void objects_enter_structure_bsp();
void objects_leave_structure_bsp();
void __stdcall objects_update_active_clusters(dword const *previous, dword const *current, long count);
void object_placement_allocate_globals(void);
void object_placement_on_map_load(void);
void object_placement_on_bsp_load(void);
void __stdcall object_placement_on_bsp_change(short bsp_index);
void object_list_initialize(void);
void object_list_dispose(void);
void object_list_initialize_for_new_map(void);
void object_list_dispose_from_old_map(void);
void object_interpolated_values_initialize(void);
void object_interpolated_values_dispose(void);
void object_interpolated_values_open(void);
void object_interpolated_values_close(void);
void particle_direction_cells_initialize_for_new_map(void);
void particle_direction_cells_dispose_from_old_map(void);
void static_memory_pool_mark_initialized(void);
void game_state_allocate_storage(void);
void game_state_release_storage(void);
void game_state_map_begin(void);
void game_state_bsp_begin(void);
void sound_system_initialize(void);
void sound_system_dispose(void);
void sound_system_reset_for_map(void);
void sound_system_fade_out_and_stop_all(void);
void sound_update_locations(void);
void visibility_allocate_queries(void);
void visibility_free_queries(void);
void scenario_ramps_initialize(void);
void scenario_ramps_dispose(void);
void scenario_ramps_reset_for_map(void);
void cutscene_initialize(void);
void cutscene_state_reset(void);
void cutscene_state_stop(void);
void interface_start_parts(void);
void interface_initialize_for_new_map(void);
void interface_dispose_from_old_map(void);
void random_initialize(void);
void game_time_globals_allocate(void);
void game_time_globals_initialize(void);
void game_time_stop(void);
void window_manager_initialize();
void window_manager_dispose(void);
void window_manager_initialize_for_map();
void window_manager_dispose_old_map(void);
void players_allocate_state(void);
void players_clear_storage_references(void);
void players_reset_on_map_load(void);
void players_deactivate_on_map_unload(void);
void players_relocate_after_bsp_load();
void camera_effects_allocate(void);
void camera_effects_initialize(void);
void camera_initialize(void);
void camera_modes_reset(void);
void camera_clear_map_state(void);
void bink_playback_register_memory_callbacks(void);
void bink_playback_shutdown(void);
void game_engine_state_allocate(void);
void game_engine_set_up_for_map(void);
void game_engine_close_for_map(void);
void camera_observer_initialize(void);
void camera_observer_cameras_reset_all(void);
void camera_observer_cameras_enter_level_part(void);
void effects_pools_allocate(void);
void effects_dispose(void);
void effects_pools_make_valid(void);
void effects_dispose_from_old_map(void);
void effects_update_locations(void);
void callback_empty();
void contrails_pools_allocate(void);
void contrails_pools_forget(void);
void contrails_pools_make_valid(void);
void contrails_pools_make_invalid(void);
void contrails_update_locations(void);
void decals_allocate_pool(void);
void decals_free_vertex_memory(void);
void decals_initialize_for_new_map(void);
void decals_end_map(void);
void decals_update_locations(void);
void decals_leave_structure_bsp(void);
void __stdcall decals_render(long a, long b, long c);
void breakable_surface_initialize();
void breakable_surface_initialize_for_map();
void breakable_surface_initialize_for_bsp(void);
void breakable_surface_dispose_from_bsp(void);
void player_control_allocate_globals(void);
void player_control_reset_users(void);
void object_looping_sounds_initialize(void);
void object_looping_sounds_dispose(void);
void object_looping_sounds_initialize_for_new_map(void);
void object_looping_sounds_dispose_from_old_map(void);
void object_looping_sounds_initialize_for_new_structure_bsp(void);
void level_handle_tables_initialize(void);
void level_handle_tables_dispose(void);
void level_lists_rebuild(void);
void level_lists_invalidate();
void havok_allocate_simulation_resources(void);
void havok_release_simulation_resources(void);
void havok_scenery_map_clear(void);
void havok_start_structure_simulation();
void havok_stop_structure_simulation();
void ai_allocate_game_state(void);
void ai_free_position_owner_table(void);
void ai_reset_map_state(void);
void ai_dispose_from_old_map(void);
void ai_reassign_squads_and_flocks();
void ai_clear_structure_flocks(void);
void game_allegiance_globals_allocate(void);
void game_allegiances_reset_for_map(void);
void player_request_state_initialize(void);
void player_request_state_initialize_for_new_map(void);
void player_request_state_dispose_from_old_map(void);
void physics_globals_initialize(void);
void physics_globals_dispose(void);
void physics_globals_reset_for_map(void);
void kill_volumes_initialize(void);
void kill_volumes_dispose(void);
void kill_volumes_begin_map(void);
void kill_volumes_end_map(void);
void recorded_animation_allocate_pool(void);
void recorded_animation_map_begin(void);
void recorded_animation_map_end(void);
void hs_init(void);
void hs_map_begin(void);
void hs_map_end(void);
void script_nodes_dispose(void);
void sound_permutation_history_initialize(void);
void sound_permutation_history_dispose(void);
void sound_permutation_history_reset(void);
void machine_portals_initialize(void);
void machine_portals_initialize_for_bsp(void);
void machine_portals_dispose_from_bsp(void);
void physics_initialize_medium_masses(void);
void saved_game_storage_initialize(void);
void saved_game_on_map_unload(void);
void saved_game_storage_dispose(void);
void input_gamepad_state_initialize(void);
void player_input_clear_all(void);
void sound_class_fades_initialize(void);
void sound_class_fades_begin_map(void);
void sound_class_fades_end_map(void);
void sound_class_fades_dispose(void);
void rumble_allocate_player_states(void);
void rumble_reset_player_effects(void);
void rumble_stop_on_map_exit(void);
void player_betrayal_timers_initialize(void);
void sound_effect_tracks_allocate(void);
void sound_effect_tracks_reset(void);
void checkpoint_sequence_allocate(void);
void checkpoint_sequence_reset(void);

// The start and stop functions of every part of the game, called in this order to start and from the last to
// the first to stop. A row has the start and end of the program, of a map and of a structure bsp, then the
// functions for a coming change of the bsp, for new visible clusters and for new active clusters.
s_subsystem_callbacks const g_game_subsystem_callback_table[68] =
{
    { transport_layer_create, transport_dispose, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, static_memory_pool_mark_initialized, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { random_initialize, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { network_create_subsystems, network_shut_down_subsystems, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { saved_game_storage_initialize, saved_game_storage_dispose, callback_empty, saved_game_on_map_unload, NULL, NULL, NULL, NULL, NULL },
    { input_gamepad_state_initialize, player_input_clear_all, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { bink_playback_register_memory_callbacks, bink_playback_shutdown, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { level_handle_tables_initialize, level_handle_tables_dispose, level_lists_rebuild, level_lists_invalidate, NULL, NULL, NULL, NULL, NULL },
    { visibility_allocate_queries, visibility_free_queries, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { player_betrayal_timers_initialize, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { game_state_allocate_storage, game_state_release_storage, game_state_map_begin, callback_empty, game_state_bsp_begin, callback_empty, NULL, NULL, NULL },
    { game_time_globals_allocate, callback_empty, game_time_globals_initialize, game_time_stop, NULL, NULL, NULL, NULL, NULL },
    { game_allegiance_globals_allocate, callback_empty, game_allegiances_reset_for_map, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { players_allocate_state, players_clear_storage_references, players_reset_on_map_load, players_deactivate_on_map_unload, callback_empty, callback_empty, NULL, NULL, NULL },
    { player_control_allocate_globals, callback_empty, player_control_reset_users, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { player_request_state_initialize, callback_empty, player_request_state_initialize_for_new_map, player_request_state_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
    { game_engine_state_allocate, callback_empty, game_engine_set_up_for_map, game_engine_close_for_map, NULL, NULL, NULL, NULL, NULL },
    { simulation_initialize, simulation_dispose, simulation_begin_map, simulation_leave_map, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, particle_direction_cells_initialize_for_new_map, particle_direction_cells_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
    { physics_globals_initialize, physics_globals_dispose, physics_globals_reset_for_map, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { objects_system_create, objects_system_shut_down, objects_system_begin_map, objects_system_end_map, objects_enter_structure_bsp, objects_leave_structure_bsp, NULL, NULL, (t_subsystem_440dd8_callback_20)objects_update_active_clusters },
    { object_list_initialize, object_list_dispose, object_list_initialize_for_new_map, object_list_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
    { object_interpolated_values_initialize, object_interpolated_values_dispose, object_interpolated_values_open, object_interpolated_values_close, NULL, NULL, NULL, NULL, NULL },
    { kill_volumes_initialize, kill_volumes_dispose, kill_volumes_begin_map, kill_volumes_end_map, NULL, NULL, NULL, NULL, NULL },
    { render_device_initialize, render_device_dispose, render_map_begin, render_map_end, render_bsp_begin, render_bsp_end, NULL, NULL, NULL },
    { render_globals_setup, render_globals_teardown, render_reset_for_map, render_close_map_states, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { breakable_surface_initialize, callback_empty, breakable_surface_initialize_for_map, callback_empty, breakable_surface_initialize_for_bsp, breakable_surface_dispose_from_bsp, NULL, NULL, NULL },
    { camera_initialize, callback_empty, camera_modes_reset, camera_clear_map_state, NULL, NULL, NULL, NULL, NULL },
    { camera_observer_initialize, callback_empty, camera_observer_cameras_reset_all, callback_empty, camera_observer_cameras_enter_level_part, callback_empty, NULL, NULL, NULL },
    { decals_allocate_pool, decals_free_vertex_memory, decals_initialize_for_new_map, decals_end_map, decals_update_locations, decals_leave_structure_bsp, NULL, (t_subsystem_440dd8_callback_20)decals_render, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { contrails_pools_allocate, contrails_pools_forget, contrails_pools_make_valid, contrails_pools_make_invalid, contrails_update_locations, callback_empty, NULL, NULL, NULL },
    { effects_pools_allocate, effects_dispose, effects_pools_make_valid, effects_dispose_from_old_map, effects_update_locations, callback_empty, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, placement_visible_nodes_clear, callback_empty, NULL, NULL, NULL },
    { callback_empty, callback_empty, physics_initialize_medium_masses, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { sound_class_fades_initialize, sound_class_fades_dispose, sound_class_fades_begin_map, sound_class_fades_end_map, NULL, NULL, NULL, NULL, NULL },
    { sound_system_initialize, sound_system_dispose, sound_system_reset_for_map, sound_system_fade_out_and_stop_all, sound_update_locations, callback_empty, NULL, NULL, NULL },
    { sound_permutation_history_initialize, sound_permutation_history_dispose, sound_permutation_history_reset, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { object_looping_sounds_initialize, object_looping_sounds_dispose, object_looping_sounds_initialize_for_new_map, object_looping_sounds_dispose_from_old_map, object_looping_sounds_initialize_for_new_structure_bsp, callback_empty, NULL, NULL, NULL },
    { sound_effect_tracks_allocate, callback_empty, sound_effect_tracks_reset, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { rumble_allocate_player_states, callback_empty, rumble_reset_player_effects, rumble_stop_on_map_exit, NULL, NULL, NULL, NULL, NULL },
    { camera_effects_allocate, callback_empty, camera_effects_initialize, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { window_manager_initialize, window_manager_dispose, window_manager_initialize_for_map, window_manager_dispose_old_map, NULL, NULL, NULL, NULL, NULL },
    { interface_start_parts, callback_empty, interface_initialize_for_new_map, interface_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { cutscene_initialize, callback_empty, cutscene_state_reset, cutscene_state_stop, NULL, NULL, NULL, NULL, NULL },
    { hs_init, script_nodes_dispose, hs_map_begin, hs_map_end, NULL, NULL, NULL, NULL, NULL },
    { recorded_animation_allocate_pool, callback_empty, recorded_animation_map_begin, recorded_animation_map_end, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { object_placement_allocate_globals, callback_empty, object_placement_on_map_load, callback_empty, object_placement_on_bsp_load, callback_empty, (t_subsystem_440dd8_callback_18)object_placement_on_bsp_change, NULL, NULL },
    { ai_allocate_game_state, ai_free_position_owner_table, ai_reset_map_state, ai_dispose_from_old_map, ai_reassign_squads_and_flocks, ai_clear_structure_flocks, NULL, NULL, NULL },
    { havok_allocate_simulation_resources, havok_release_simulation_resources, havok_scenery_map_clear, callback_empty, havok_start_structure_simulation, havok_stop_structure_simulation, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, players_relocate_after_bsp_load, callback_empty, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
    { machine_portals_initialize, callback_empty, callback_empty, callback_empty, machine_portals_initialize_for_bsp, machine_portals_dispose_from_bsp, NULL, NULL, NULL },
    { scenario_ramps_initialize, scenario_ramps_dispose, scenario_ramps_reset_for_map, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
    { checkpoint_sequence_allocate, callback_empty, checkpoint_sequence_reset, callback_empty, NULL, NULL, NULL, NULL, NULL },
    { callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, callback_empty, NULL, NULL, NULL },
};

// Fills table slots that require a callback even when the subsystem has nothing to do.
// @retail 0x175f40
void callback_empty()
{
}
