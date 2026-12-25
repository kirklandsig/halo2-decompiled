// @flags /O2 /Gr
/* A dead player may be out of lives or have to wait for a place under the living player limit.
   Team balancing can impose a second limit based on the smallest team. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "engine_peer.h"
#include "game_engine_respawn_rules.h"
#include "player_queries.h"
#include "game_engine_team_lookup.h"

/* A player, as the respawn checks see it. last_death_time is the time of the last death, in ticks since the
   start of the round. */
struct s_respawn_player
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x1ac - 0xc1];
	short remaining_life_count;
	byte unknown1ae[0x1b4 - 0x1ae];
	long last_death_time;
	byte unknown1b8[0x21c - 0x1b8];
};

/* the iterator of player_iterator_next */
struct s_respawn_player_iterator
{
	s_respawn_player *player;
	s_record_pool *data;
	long datum_index;
	long index;
};

static inline s_respawn_player *respawn_player_get(long player_index)
{
	return (s_respawn_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_respawn_player));
}

static inline bool game_engine_is_team_variant()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
	return result;
}

// Returns whether a player is dead with no lives left, in a game with limited lives.
// @retail 0x15db30
bool player_is_out_of_lives(long player_index)
{
	bool result = false;

	if (g_current_game_options->lives_per_round > 0)
	{
		s_respawn_player *player = respawn_player_get(player_index);

		if (player->unit_index == NONE && player->remaining_life_count == 0)
			result = true;
	}
	return result;
}

// Living players take places under living_player_limit first. Dead players with lives left take the
// remaining places in order of death, with lower player indices first on ties. In a team game only
// teammates compete for these places. Returns true if the player must wait.
// @retail 0x15d770
bool player_respawn_is_queued(long player_index)
{
	s_record_pool *players = g_player_records;
	long absolute_index = player_index & 0xffff;
	s_respawn_player *player = (s_respawn_player *)(players->data + (player_index & 0xffff) * sizeof(s_respawn_player));
	bool result = false;

	if (g_current_game_options->living_player_limit > 0 && player->unit_index == NONE)
	{
		s_respawn_player_iterator iterator;
		long living_count = 0;

		result = true;

		iterator.data = players;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			s_respawn_player *other = iterator.player;

			if ((!game_engine_is_team_variant() || player->team == other->team) &&
				other->unit_index != NONE && other != player)
			{
				living_count++;
			}
		}

		if (g_current_game_options->living_player_limit > living_count)
		{
			long needed_count = g_current_game_options->living_player_limit - living_count;
			long waiting_count = 0;

			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				s_respawn_player *other = iterator.player;

				if ((!game_engine_is_team_variant() || player->team == other->team) &&
					other->unit_index == NONE && other != player &&
					!player_is_out_of_lives(iterator.datum_index) &&
					other->last_death_time <= player->last_death_time &&
					(other->last_death_time != player->last_death_time || absolute_index >= (iterator.datum_index & 0xffff)))
				{
					waiting_count++;
				}
			}

			if (waiting_count < needed_count)
				result = false;
		}
	}
	return result;
}

/* the game options; bit 14 of flags asks for even teams */
struct s_respawn_options
{
	byte unknown00[0x184];
	dword flags;
};

// With team balancing on, count living players and those able to respawn under living_player_limit.
// The smallest count among teams with players sets the cap, with a minimum of two. On larger teams,
// living players and then teammates with lives left in death order take priority, even those queued.
// @retail 0x15d920
bool player_respawn_is_balance_limited(long player_index)
{
	s_record_pool *players = g_player_records;
	long index = player_index & 0xffff;
	s_respawn_player *player = (s_respawn_player *)(players->data + (player_index & 0xffff) * sizeof(s_respawn_player));
	bool result = false;
	if ((bool)((((s_respawn_options *)g_current_game_options)->flags >> 14) & 1))
	{
		if (game_engine_is_team_variant())
		{
			if (player->unit_index == NONE)
			{
				result = true;
				char counts[8];
				memset(counts, 0, sizeof(counts));
				s_respawn_player_iterator iterator;
				iterator.data = players;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					s_respawn_player *other = iterator.player;
					if (other->team != NONE && (other->unit_index != NONE ||
						!player_is_out_of_lives(iterator.datum_index) && !player_respawn_is_queued(iterator.datum_index)))
						counts[other->team]++;
				}
				long minimum = 16;
				for (long team = 0; team < 8; team++)
				{
					if (game_engine_team_has_players(team) && minimum > counts[team])
						minimum = counts[team];
				}
				if (minimum <= 2)
					minimum = 2;
				if (minimum < counts[player->team])
				{
					long living_count = 0;
					long waiting_count = 0;
					iterator.data = g_player_records;
					iterator.index = NONE;
					iterator.datum_index = NONE;
					while (player_iterator_next((long *)&iterator))
					{
						s_respawn_player *other = iterator.player;
						if (player->team == other->team && other != player)
						{
							if (other->unit_index == NONE && player_is_out_of_lives(iterator.datum_index))
								continue;
							if (other->unit_index != NONE)
								living_count++;
							else if (other->last_death_time <= player->last_death_time &&
								(other->last_death_time != player->last_death_time || index >= (iterator.datum_index & 0xffff)))
								waiting_count++;
						}
					}
					long needed = minimum - living_count;
					if (needed > 0 && waiting_count < needed)
						result = false;
				}
				else
					result = false;
			}
		}
	}
	return result;
}
