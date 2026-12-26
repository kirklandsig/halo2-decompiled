// @flags /O2 /Gr
// Carry the machines and player settings into the next campaign level.

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "game_option_records.h"
#include "game_options_players.h"
#include "player_datum.h"
#include "player_lifecycle.h"

/* Stores the machines and up to 16 players of the running game in the options of another one. The pool of
   players is read again for each player to match the original's code. */
// @retail 0x152450
void game_options_store_players(s_game_options *options)
{
	unsigned long count = 0;
	s_players_globals *source = (s_players_globals *)g_local_player_assignments;
	options->machine_mask = source->machine_valid_mask;
	memcpy(options->machines, source->machine_addresses, sizeof(options->machines));
	options->local_machine_valid = *(byte const *)&source->local_machine_valid;
	options->local_machine = source->local_machine_address;
	memset(options->players, 0, sizeof(options->players));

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

		s_session_player *entry = &options->players[count++];
		entry->active = true;
		entry->has_left_game = (bool)((player->flags >> (long)k_player_has_left_bit) & 1);
		entry->id = *(s_session_player_id const *)player->key;
		entry->machine = player->machine_address;
		entry->index = player->machine_user_index;
		entry->controller = player->machine_controller_index;
		/* the settings go from the name to the rating */
		memcpy(entry->name, &player->settings, sizeof(player->settings));
	}
}
