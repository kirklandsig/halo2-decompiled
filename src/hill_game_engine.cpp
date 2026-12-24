#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "engine_peer.h"
#include "hill_and_territories.h"
#include "map_marker_lists.h"

// @flags /O2 /arch:SSE /Gr

/* HILL_GAME_ENGINE.CPP: the game engine whose vtable is at 0x45c878 (the third
   engine object at g_hill_engine): its slots 0..28, which multiplayer_mode_classes.h numbers
   v22..v50 (its slots from 30 on are c_game_engine_a's in
   hill_and_territories.cpp), and the helpers they use. The engine keeps a list of
   the distinct marker groups (marker types 11..18) to pick from at random,
   and its state (g_hill_game_state, defined by hill_and_territories.cpp) in the multiplayer
   globals at +0xfc. */

struct s_hill_state;
struct s_hill_polygon;
extern s_hill_state *g_hill_game_state;

/* the players (0x21c bytes) */
struct s_hill_player_view
{
	short identifier;
	byte unknown02[0x2c - 2];
	long object_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x1b8 - 0xc1];
	short time_inside;
	byte unknown1ba[0x21c - 0x1ba];
};

struct s_hill_game_options_view
{
	byte unknown00[0x1128];
	bool is_game_ending;
};

short g_hill_available_count;
short g_hill_available_indices[8];

void hill_reset_colors();
bool hill_has_player_in_bounds(long player_index, s_hill_polygon *polygon);

/* the engine object (g_hill_engine; the engine pointer array at g_kill_scoring_mode_engine points at it) */
c_hill_game_engine g_hill_engine;
/* the engine pointer that start-up (0x378500) copies into g_game_engine_table */
c_game_engine *g_game_engine_hill = &g_hill_engine;

static inline s_hill_player_view *player_get_2bd0(long player_index)
{
	return (s_hill_player_view *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_hill_player_view));
}

// Picks a hill from a random starting point, skipping the excluded hill, or returns -1 if none qualifies.
// @retail 0x2bd0b0
long hill_choose_next(long excluded)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	long result = NONE;

	*seed = *seed * 0x19660d + 0x3c6ef35f;
	short first = (short)(((*seed >> 16) * g_hill_available_count) >> 16);

	for (short i = 0; i < g_hill_available_count; i++)
	{
		short index = (short)((first + i) % g_hill_available_count);

		if (excluded != g_hill_available_indices[index])
		{
			result = g_hill_available_indices[index];
			break;
		}
	}
	return result;
}

// @retail 0x2bd140
bool c_hill_game_engine::v23()
{
	s_palette_source_globals *globals = g_scenario;
	byte *state = (byte *)g_multiplayer_match_state + 0xfc;

	g_hill_game_state = (s_hill_state *)state;
	memset(state, 0, 0x1dc);
	g_hill_available_count = 0;
	for (short i = 0; i < globals->marker_count; i++)
	{
		s_marker_entry const *const entry = &globals->marker_entries[i];
        s_marker_entry const *const *entry_reference = &entry;
        short type = (*entry_reference)->key_a;

		if (type >= 11 && type <= 18)
		{
			bool found = false;

			for (short j = 0; j < g_hill_available_count; j++)
			{
				if (g_hill_available_indices[j] == type - 11)
				{
					found = true;
					break;
				}
			}
			if (!found)
				g_hill_available_indices[g_hill_available_count++] = type - 11;
		}
	}
	hill_reset_colors();
	return true;
}

/* the state as v25 sets it */
struct s_hill_move_state
{
	byte unknown000[0x1a0];
	long hill_index;
	long time_to_move;
};

// @retail 0x2bd200
bool c_hill_game_engine::v25()
{
	s_hill_move_state *state = (s_hill_move_state *)g_hill_game_state;

	state->hill_index = 0;
	state->time_to_move = g_current_game_options->mode_setting * g_game_time_globals->ticks_per_second;
	((s_hill_polygon *)state)->hill_set(0);
	return true;
}

// @retail 0x2bd260
void c_hill_game_engine::v28(long a)
{
	s_event event;

	game_engine_event_initialize_inline(&event, 6, 0);
	event.a = a;
	game_engine_event_send_inline(&event);
}

void hill_marker(long local_player, s_hill_polygon *hill);
bool player_iterator_next(long *iterator);

/* a player iterator: the current player before the iterator (0x19f240) */
struct s_hill_player_iterator
{
	s_hill_player_view *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

/* whether the engine counts the two teams as friends */
static inline bool game_engine_teams_friendly_2bd0(short team, short other_team)
{
	bool result = false;
	c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	if (engine)
	{
		result = engine->p27(team, other_team);
	}
	return result;
}

/* the hill's marker, and in team games the markers of the other teams'
   players */
// @retail 0x2bd820
void c_hill_game_engine::v36(long local_player)
{
	long player_index = NONE;

	if (local_player != NONE)
	{
		player_index = g_local_player_assignments->entries[local_player];
	}
	hill_marker(local_player, (s_hill_polygon *)g_hill_game_state);
	if (player_index != NONE)
	{
		s_hill_player_view *player = player_get_2bd0(player_index);

		if (player->object_index != NONE)
		{
			s_hill_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.absolute_index = NONE;
			iterator.index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				long other = iterator.index;

				if (other != player_index && !game_engine_teams_friendly_2bd0(iterator.player->team, player->team))
				{
					s_marker_list list;

					if (player_marker_build(other, &list))
					{
						hud_marker_draw_list(&list);
					}
				}
			}
		}
	}
}

// @retail 0x2bd2c0
void c_hill_game_engine::v37(long player_index)
{
	s_hill_player_view *player = player_get_2bd0(player_index);

	if (player->object_index != NONE &&
		!((s_hill_game_options_view *)g_current_game_options)->is_game_ending &&
		g_current_game_options->mode != 4 &&
		hill_has_player_in_bounds(player_index, (s_hill_polygon *)g_hill_game_state))
	{
		player->time_inside++;
	}
	else
	{
		player->time_inside = 0;
	}
}

// Returns a mask of teams represented by active players in the supplied player mask.
// @retail 0x2bd330
long hill_get_team_mask(word player_mask)
{
	s_record_pool *players = g_player_records;
	long team_mask = 0;

	for (long i = 0; i < 16; i++)
	{
		if (player_mask & (1 << i))
		{
			if (i != NONE && i >= 0 && i < players->high_water_index)
			{
				s_hill_player_view *player = (s_hill_player_view *)(players->data + players->size * i);

				if (player->identifier != 0 && player->team != NONE)
					team_mask |= 1 << player->team;
			}
		}
	}
	return team_mask;
}

bool player_iterator_next_with_unit(long *iterator);
bool game_engine_is_team_game();

/* announces a change of the teams on the hill: one team alone on it, or a
   team that was alone there joined by others */
// @retail 0x2bd460
void hill_announce_control_change(long before_players, long after_players)
{
	word before = (word)hill_get_team_mask((word)before_players);
	word after = (word)hill_get_team_mask((word)after_players);

	if (before != after && after)
	{
		if (!((after - 1) & after))
		{
			s_hill_player_iterator iterator;
			long player_index = NONE;
			s_event event;

			iterator.data = g_player_records;
			iterator.absolute_index = NONE;
			iterator.index = NONE;
			while (player_iterator_next_with_unit((long *)&iterator))
			{
				if (iterator.player->time_inside && iterator.player->team != NONE &&
					(after & (1 << iterator.player->team)))
				{
					player_index = iterator.index;
					break;
				}
			}
			game_engine_event_initialize_inline(&event, 6, game_engine_is_team_game() ? 5 : 1);
			if (player_index != NONE)
			{
				event.cause_player_index = player_index;
				event.cause_team = player_get_2bd0(player_index)->team;
			}
			game_engine_event_send_inline(&event);
		}
		if (((after - 1) & after) && before && !((before - 1) & before))
		{
			word added = before ^ after;

			if (added)
			{
				s_hill_player_iterator iterator;
				long player_index = NONE;
				s_event event;

				iterator.data = g_player_records;
				iterator.absolute_index = NONE;
				iterator.index = NONE;
				while (player_iterator_next_with_unit((long *)&iterator))
				{
					if (iterator.player->time_inside && iterator.player->team != NONE &&
						(added & (1 << iterator.player->team)))
					{
						player_index = iterator.index;
						break;
					}
				}
				game_engine_event_initialize_inline(&event, 6, game_engine_is_team_game() ? 6 : 2);
				if (player_index != NONE)
				{
					game_engine_event_set_cause_player(player_index, &event);
				}
				game_engine_event_send(&event);
			}
		}
	}
}

void hill_queue_ring(s_hill_polygon *hill);

// @retail 0x2bd240
void c_hill_game_engine::v35(long unused)
{
    long count = *(long *)((byte *)g_hill_game_state + 0x60);
    if (count >= 4 && !(count & 1))
        hill_queue_ring((s_hill_polygon *)g_hill_game_state);
}

void __stdcall game_engine_globals_mark_changed(dword mask);
void hill_update_scores();

// @retail 0x2bd680
void c_hill_game_engine::v40()
{
    if (!((s_hill_game_options_view *)g_current_game_options)->is_game_ending && g_current_game_options->mode != 4)
    {
        s_hill_player_iterator iterator;
        word occupants = 0;
        iterator.data = g_player_records;
        iterator.absolute_index = NONE;
        iterator.index = NONE;
        while (player_iterator_next_with_unit((long *)&iterator))
        {
            if (iterator.player->time_inside)
                occupants |= 1 << (byte)iterator.index;
        }
        word previous = *(word *)((byte *)g_hill_game_state + 0x1a8);
        if (occupants != previous)
        {
            hill_announce_control_change(previous, occupants);
            *(word *)((byte *)g_hill_game_state + 0x1a8) = occupants;
            game_engine_globals_mark_changed(0x40);
        }
        hill_update_scores();
        if (g_current_game_options->mode_setting)
        {
            s_hill_move_state *state = (s_hill_move_state *)g_hill_game_state;
            if (--state->time_to_move <= 0)
            {
                /* Keep the timer store before the following state read. */
                *(volatile long *)&state->time_to_move = g_current_game_options->mode_setting * g_game_time_globals->ticks_per_second;
                long next = hill_choose_next(*(volatile long *)&state->hill_index);
                if (next == NONE)
                    goto changed;
                for (;;)
                {
                    ((s_hill_polygon *)state)->hill_set(next);
                    long count = ((s_hill_polygon *)state)->count;
                    if (count >= 4 && !(count & 1))
                        break;
                    next = hill_choose_next(state->hill_index);
                    if (next == NONE)
                        goto changed;
                }
                if (state->hill_index != next)
                {
                    s_event event;
                    game_engine_event_initialize_inline(&event, 6, 4);
                    game_engine_event_send(&event);
                    ((s_hill_move_state *)g_hill_game_state)->hill_index = next;
                }
            changed:
                game_engine_globals_mark_changed(0x20);
            }
        }
    }
}
