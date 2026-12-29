// @flags /O2 /Gr
/* Three tests that can keep a dead player from respawning. The player may be out of lives or have to wait
   for a place under the living player limit. Team balancing can impose a second limit based on the smallest team.
   Both checks use the slot to break ties between players who died on the same tick. The record
   lookups stay separate from that comparison to match the original code. player_iterator_next
   takes the iterator as an array of longs. */

#include "game_engine_respawn_rules.h"
#include "game_engine_shared_rules.h"
#include "game_engine_team_lookup.h"
#include "game_variant_validation.h"
#include "player_queries.h"
#include <string.h>

enum
{
	k_minimum_team_places = 2
};

// Returns whether a player is dead with no lives left, in a game with limited lives.
// @retail 0x15db30
bool player_is_out_of_lives(long player_index)
{
	bool result = false;

	if (g_current_game->lives_per_round > 0)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);

		if (player->unit_index == NONE && player->remaining_life_count == 0)
			result = true;
	}
	return result;
}

// Tells whether a dead player must wait for a place under living_player_limit. Only teammates compete
// in team games. After living players, those with lives left take places in order of death, with lower
// player slots first on ties. This check ignores the player's own lives.
// @retail 0x15d770
bool player_respawn_is_queued(long player_index)
{
	s_record_pool *players = g_player_records;
	long player_slot = player_index & k_player_slot_mask;
	s_player_datum *player = (s_player_datum *)(players->data + (player_index & k_player_slot_mask) * sizeof(s_player_datum));
	bool result = false;

	if (g_current_game->living_player_limit > 0 && player->unit_index == NONE)
	{
		s_player_iterator iterator;
		long living_count = 0;

		result = true;

		// Living players already occupy places under the limit.
		iterator.data = players;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			s_player_datum *other = iterator.player;

			if ((!game_engine_is_team_variant() || player->team == other->team) &&
				other->unit_index != NONE && other != player)
			{
				living_count++;
			}
		}

		if (g_current_game->living_player_limit > living_count)
		{
			long open_places = g_current_game->living_player_limit - living_count;
			long ahead_in_queue = 0;

			// Only players with lives left can be ahead of us in the queue.
			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				s_player_datum *other = iterator.player;

				if ((!game_engine_is_team_variant() || player->team == other->team) &&
					other->unit_index == NONE && other != player &&
					!player_is_out_of_lives(iterator.datum_index) &&
					other->death_round_ticks <= player->death_round_ticks &&
					(other->death_round_ticks != player->death_round_ticks ||
						player_slot >= (iterator.datum_index & k_player_slot_mask)))
				{
					ahead_in_queue++;
				}
			}

			if (ahead_in_queue < open_places)
				result = false;
		}
	}
	return result;
}

// Tells whether team balancing holds up a player's respawn. The player must have a valid team.
// For each team that has players, the function counts the living ones and the dead ones with lives left whom
// player_respawn_is_queued does not hold up. The smallest count is the number of places on every team, but
// never less than two. Balancing delays respawns only on teams whose count exceeds that limit.
// Living teammates take places first, then those with lives left in death order, even those queued.
// @retail 0x15d920
bool player_respawn_is_balance_limited(long player_index)
{
	s_record_pool *players = g_player_records;
	long player_slot = player_index & k_player_slot_mask;
	s_player_datum *player = (s_player_datum *)(players->data + (player_index & k_player_slot_mask) * sizeof(s_player_datum));
	bool result = false;
	if ((bool)((g_current_game->rule_flags >> _variant_respawn_balance_bit) & 1))
	{
		if (game_engine_is_team_variant())
		{
			if (player->unit_index == NONE)
			{
				result = true;

				// Count each team's living players and those allowed through its respawn queue.
				char eligible_players[k_variant_team_limit];
				memset(eligible_players, 0, sizeof(eligible_players));
				s_player_iterator iterator;
				iterator.data = players;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					s_player_datum *other = iterator.player;
					if (other->team != NONE && (other->unit_index != NONE ||
						!player_is_out_of_lives(iterator.datum_index) && !player_respawn_is_queued(iterator.datum_index)))
						eligible_players[other->team]++;
				}

				// Ignore empty teams. Even a one-player team leaves room for two opponents.
				long minimum = k_variant_player_limit;
				for (long team = 0; team < k_variant_team_limit; team++)
				{
					if (game_engine_team_has_players(team) && minimum > eligible_players[team])
						minimum = eligible_players[team];
				}
				if (minimum <= k_minimum_team_places)
					minimum = k_minimum_team_places;

				// Decide who gets the available places in death order, breaking ties by player slot.
				if (minimum < eligible_players[player->team])
				{
					long living_count = 0;
					long ahead_in_queue = 0;
					iterator.data = g_player_records;
					iterator.index = NONE;
					iterator.datum_index = NONE;
					while (player_iterator_next((long *)&iterator))
					{
						s_player_datum *other = iterator.player;
						if (player->team == other->team && other != player)
						{
							if (other->unit_index == NONE && player_is_out_of_lives(iterator.datum_index))
								continue;
							if (other->unit_index != NONE)
								living_count++;
							else if (other->death_round_ticks <= player->death_round_ticks &&
								(other->death_round_ticks != player->death_round_ticks ||
									player_slot >= (iterator.datum_index & k_player_slot_mask)))
								ahead_in_queue++;
						}
					}

					long open_places = minimum - living_count;
					if (open_places > 0 && ahead_in_queue < open_places)
						result = false;
				}
				else
					result = false;
			}
		}
	}
	return result;
}
