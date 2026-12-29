// @flags /O2 /arch:SSE /Gr
/* Finds the remote player whose name the HUD shows as the talker, for each local user.
   voice_update_talking_ticks tracks uninterrupted speech from remote players. Of the players audible for
   4 through 32766 ticks in a row, voice_get_recent_talker picks the one who began most recently.
   The team chat hint also needs such a talker. */

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include <string.h>
#include "voice_recent_talker.h"
#include "player_queries.h"
#include "data_array.h"
#include "player_slots.h"
#include "network_voice.h"

enum
{
	k_minimum_talking_ticks = 4,
	k_talking_ticks_limit = 0x7fff
};

// Returns the player with the shortest uninterrupted run of audible speech for this local user.
// Only runs of 4 through 32766 ticks qualify. Returns NONE if no player qualifies.
// @retail 0x162fd0
long voice_get_recent_talker(long user_index)
{
	s_data_datum_iterator iterator;
	long result = NONE;
	short shortest_run = k_talking_ticks_limit;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	// player_iterator_next takes the iterator storage as an array of longs.
	while (player_iterator_next((long *)&iterator))
	{
		long talking_ticks =
			g_game_engine_local_state.talking_ticks[user_index][iterator.datum_index & k_record_pool_index_mask];

		if (talking_ticks >= k_minimum_talking_ticks && talking_ticks < shortest_run)
		{
			shortest_run = (short)talking_ticks;
			result = iterator.datum_index;
		}
	}
	return result;
}

// Returns whether this listener receives the talker through the speakers or the headset.
static inline bool voice_listener_has_talker_route(long listener_index, long talker_index)
{
	dword speaker_mask = 0;

	if (g_voice_routing.settings.initialized)
		speaker_mask = g_voice_routing.settings.speaker_talker_masks[listener_index];

	dword headset_mask = 0;

	if (g_voice_routing.settings.initialized)
		headset_mask = g_voice_routing.settings.headset_talker_masks[listener_index];
	return ((speaker_mask | headset_mask) & (1 << talker_index)) != 0;
}

// Returns whether voice chat is running and this listener can hear the speaking player.
static inline bool voice_is_talker_audible(long listener_index, long talker_index)
{
	if (!g_voice_globals.initialized || !g_voice_xhv.initialized)
		return false;
	if (!voice_player_is_speaking(talker_index))
		return false;
	return voice_listener_has_talker_route(listener_index, talker_index);
}

/* Counts for each local user the ticks in a row that each player of another machine has been heard talking.
   The counts of silent players and of users without a player go back to 0. */
// @retail 0x162de0
void voice_update_talking_ticks(void)
{
	struct
	{
		dword talking;
		dword users;
		s_data_datum_iterator iterator;
	} state;
	long user_index;

	state.users = 0;

	// Players sharing a screen may hear different voices.
	for (user_index = local_player_next_inline(NONE); user_index != NONE; user_index = local_player_next_inline(user_index))
	{
		if (user_index != NONE)
		{
			long player_index = g_local_player_assignments->players_by_user[user_index];

			if (player_index != NONE)
			{
				long other_index;

				state.iterator.index = NONE;
				state.iterator.datum_index = NONE;
				state.talking = 0;
				state.iterator.data = g_player_records;
				while (player_iterator_next((long *)&state.iterator))
				{
					long talker = state.iterator.datum_index;

					if (talker != player_index && ((s_player_datum *)state.iterator.datum)->user_index == NONE)
					{
						if (voice_is_talker_audible(player_index & k_record_pool_index_mask,
							talker & k_record_pool_index_mask))
						{
							g_game_engine_local_state.talking_ticks[user_index][talker & k_record_pool_index_mask]++;
							state.talking |= 1 << (talker & k_record_pool_index_mask);
						}
					}
				}
				// One silent tick breaks a talker's run.
				for (other_index = 0; other_index < k_variant_player_limit; other_index++)
				{
					if (!((word)state.talking & (1 << other_index)))
					{
						g_game_engine_local_state.talking_ticks[user_index][other_index] = 0;
					}
				}
				state.users |= 1 << user_index;
			}
		}
	}
	// Forget every voice for listeners who left.
	short (*row)[k_variant_player_limit];

	for (user_index = 0, row = g_game_engine_local_state.talking_ticks; user_index < k_player_slot_count; user_index++, row++)
	{
		if (!((word)state.users & (1 << user_index)))
		{
			memset(row, 0, sizeof(*row));
		}
	}
}
