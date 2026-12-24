// @flags /O2 /arch:SSE /Gr
/* King of the Hill tracks who stands inside the active hill and how long each player stays.
   The host announces changes of control and moves the hill when the variant's timer expires.
   The polygon and scoring rules are in hill_and_territories.cpp. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "engine_peer.h"
#include "hill_and_territories.h"
#include "map_marker_lists.h"

struct s_hill_state;
struct s_hill_polygon;
extern s_hill_state *g_hill_game_state;

/* Each 0x21c-byte player record holds a hill timer. Team scoring can reset it to one tick. */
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

/* The original hill engine table starts at 0x45c878. Its first 29 slots correspond to v22 through v50. */
c_hill_game_engine g_hill_engine;
/* Startup puts this pointer in slot 4 of g_game_engine_table. */
c_game_engine *g_game_engine_hill = &g_hill_engine;

static inline s_hill_player_view *player_get_2bd0(long player_index)
{
	return (s_hill_player_view *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_hill_player_view));
}

// The deterministic seed picks a starting slot. The search wraps around, skips the excluded hill
// and returns -1 if the map offers no other hill.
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

// Clears the hill state at offset 0xfc in the match. Marker types 11 through 18 map to hill
// indices 0 through 7. Each index enters the list once, in order of first appearance.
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
        /* The extra indirection matches the original's code. */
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

/* The move timer follows the polygon and the eight team counters in g_hill_game_state. */
struct s_hill_move_state
{
	byte unknown000[0x1a0];
	long hill_index;
	long time_to_move;
};

// Each round starts at hill zero. The move interval is in seconds, with zero for a fixed hill.
// @retail 0x2bd200
bool c_hill_game_engine::v25()
{
	s_hill_move_state *state = (s_hill_move_state *)g_hill_game_state;

	state->hill_index = 0;
	state->time_to_move = g_current_game_options->mode_setting * g_game_time_globals->ticks_per_second;
	((s_hill_polygon *)state)->hill_set(0);
	return true;
}

// Sends the opening announcement only to the player whose machine just became ready.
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

/* player_iterator_next writes the current player just before the record pool iterator. */
struct s_hill_player_iterator
{
	s_hill_player_view *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

/* Despite the helper's name, p27 returns true for enemies. */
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

/* Draws the hill marker for this view. A local player with a unit also sees teammate markers. */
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

// The timer advances inside the hill and resets to zero outside it or when the game ends.
// Clients (mode 4) keep it at zero and get the occupant mask from the host.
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

// Each bit of the input selects a player slot. Occupants on the same team share one output bit.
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

/* Announces sole control or a change from sole control to a contested hill.
   No announcement plays if the same teams remain or everyone leaves. */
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

// Only complete pairs of markers can form the closed ring, with at least two pairs required.
// @retail 0x2bd240
void c_hill_game_engine::v35(long unused)
{
    long count = *(long *)((byte *)g_hill_game_state + 0x60);
    if (count >= 4 && !(count & 1))
        hill_queue_ring((s_hill_polygon *)g_hill_game_state);
}

void __stdcall game_engine_globals_mark_changed(dword mask);
void hill_update_scores();

// Scores the current occupants before moving the hill. The host marks changes to the player mask
// with 0x40 and requests a hill update with 0x20 even if the timer finds no other hill.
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
                /* The timer write precedes the hill index read to match the original's code. */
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
