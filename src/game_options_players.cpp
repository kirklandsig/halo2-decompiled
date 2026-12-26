// @flags /O2 /Gr
// Carry the machines and player settings into the next campaign level.

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "game_options_players.h"
#include "player_lifecycle.h"

/* Stores the machines and up to 16 players of the running game in the options of another one. The pool of
   players is read again for each player to match the original's code. */
// @retail 0x152450
void game_options_store_players(s_player_settings_snapshot *snapshot)
{
	unsigned long count = 0;
	s_players_globals *source = (s_players_globals *)g_local_player_assignments;

	// Keep the signed mask and the full byte of the local machine flag when copying.
	snapshot->occupied_machine_slots = *(long *)&source->machine_valid_mask;
	memcpy(snapshot->machines, source->machine_addresses, sizeof(snapshot->machines));
	snapshot->local_machine_flag = *(byte *)&source->local_machine_valid;
	snapshot->local_machine = source->local_machine_address;
	memset(snapshot->players, 0, sizeof(snapshot->players));

	long previous_slot = NONE;
	for (;;)
	{
		s_record_pool *players = g_player_records;
		long slot = data_find_index(players, previous_slot + 1);
		if (slot == NONE)
			break;
		s_player_datum *player = (s_player_datum *)(players->data + players->size * slot);
		previous_slot = slot;
		if (!player || count >= k_variant_player_limit)
			break;

		s_player_settings_entry *entry = &snapshot->players[count++];
		entry->active = true;
		entry->has_left = (bool)((player->flags >> (long)k_player_has_left_bit) & 1);
		entry->key = *(s_player_key_bytes *)player->key;
		entry->machine = player->machine_address;
		entry->local_user_slot = player->machine_user_index;
		entry->gamepad_index = player->machine_controller_index;
		memcpy(entry->settings, &player->settings, sizeof(entry->settings));
	}
}
