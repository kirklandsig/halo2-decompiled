// @flags /O2 /Gr
/* Applies player membership and configuration changes to the simulation watcher's collection and to the
   game's players. The watcher follows who is in the session and puts each change into a tick of the game. Its collection
   is its own copy of who is in which slot. Leaving reserves a slot until removal. The game also checks the player's key.
   Start at simulation_player_collection_apply_update for the watcher. For the game, start at
   simulation_apply_tick_update in simulation_world_and_updates.cpp, which calls one function of this file for each
   type of change. */

#include "base_definitions.h"
#include <string.h>
#include "data_array.h"
#include "globals.h"
#include "simulation_view_records.h"
#include "simulation_player_updates.h"
#include "player_lifecycle.h"
#include "player_interaction.h"
#include "player_creation.h"
#include "game_option_records.h"
#include "player_datum.h"
#include "local_players.h"

enum
{
	k_player_machine_count = sizeof(((s_players_globals *)0)->machine_addresses) / sizeof(s_machine_address),
	k_last_team_index = k_variant_team_limit - 1
};

/* The start of a player update: the slot of the player and the key, 12 bytes that identify the player in any slot. */
struct s_simulation_player_identity
{
	long index;
	t_player_key key;
};

// Returns the player in a slot, or null if the slot is empty or out of range.
// Pass the slot number alone. A player handle also carries an identifier called a salt in its high 16 bits.
// The salt distinguishes successive occupants of the slot.
static inline s_player_datum *simulation_player_at_index(s_record_pool *pool, long index)
{
	s_player_datum *result = 0;
	if (index != NONE && index >= 0 && index < pool->high_water_index)
	{
		s_player_datum *player = (s_player_datum *)(pool->data + pool->size * index);
		if (player->identifier)
			result = player;
	}
	return result;
}

// Frees a departed player's slot and returns true if the key matches and the slot is freed.
// @retail 0x850c0
bool simulation_player_remove_if_left(const s_simulation_player_identity *identity)
{
	s_player_datum *player;
	long index = identity->index;
	player = simulation_player_at_index(g_player_records, index);
	bool result = false;
	if (player)
	{
		if (memcmp(player->key, identity->key, sizeof(player->key)) == 0 && player->connection.has_left)
		{
			player_release_slot(data_datum_index(g_player_records, index));
			result = true;
		}
	}
	return result;
}

// Empties the watcher's slots.
// @retail 0x84a90
void simulation_player_collection_clear(s_simulation_player_collection *collection)
{
	memset(collection, 0, sizeof(*collection));
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		s_simulation_watcher_player *player = &collection->players[i];
		player->has_left_game = false;
		player->time = NONE;
		player->controller_index = NONE;
		player->user_index = NONE;
	}
}

/* Advances to the next occupied player slot and returns false at the end. The iterator holds both the slot number and the
   player handle with its identifier in the high 16 bits. The same as data_datum_iterator_next, written out here to match
   the original's code. */
static inline bool player_iterator_next(s_data_datum_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long index = data_find_index(pool, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		datum = pool->data + pool->size * index;
		iterator->index = index;
		iterator->datum_index = (((s_player_datum *)datum)->identifier << k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		datum = 0;
	}
	iterator->datum = datum;
	return datum != 0;
}

// Adds every player of the game to an empty collection. One who has left keeps only the key and the time.
// @retail 0x84ad0
void simulation_player_collection_build(s_simulation_player_collection *collection)
{
	s_data_datum_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;

	while (player_iterator_next(&iterator))
	{
		s_player_datum *datum = (s_player_datum *)iterator.datum;
		long player_index = iterator.datum_index & k_player_slot_mask;
		s_simulation_watcher_player *player = &collection->players[player_index];

		collection->player_mask |= 1 << player_index;
		memcpy(player->key, datum->key, sizeof(player->key));
		if (datum->connection.has_left)
		{
			player->has_left_game = true;
			player->time = datum->leave_time;
			memset(&player->machine, 0, sizeof(player->machine));
			player->controller_index = NONE;
			player->user_index = NONE;
		}
		else
		{
			player->has_left_game = false;
			player->time = NONE;
			player->machine = datum->machine_address;
			player->controller_index = datum->machine_controller_index;
			player->user_index = datum->machine_user_index;
			memcpy(player->configuration, &datum->submitted_settings, sizeof(player->configuration));
		}
	}
}

// Applies one change of a player to the watcher's collection.
// @retail 0x84c90
void simulation_player_collection_apply_update(s_simulation_player_collection *collection, const s_simulation_player_update *update)
{
	s_simulation_watcher_player *player = &collection->players[update->player_index];

	switch (update->type)
	{
	case _player_change_leave:
		player->has_left_game = true;
		player->time = g_game_time_globals->game_time;
		memset(&player->machine, 0, sizeof(player->machine));
		player->user_index = NONE;
		player->controller_index = NONE;
		break;
	case _player_change_swap:
	{
		// Move identities and departure times. The machine, controls and settings stay with the slot.
		long other_index = update->other_player_index;
		s_simulation_watcher_player *other = &collection->players[other_index];
		bool player_present = (collection->player_mask & (1 << update->player_index)) != 0;
		bool player_left = player->has_left_game;
		bool other_left = other->has_left_game;
		long player_time = player->time;
		long other_time = other->time;

		if (collection->player_mask & (1 << other_index))
			collection->player_mask |= 1 << update->player_index;
		else
			collection->player_mask &= ~(1 << update->player_index);
		memcpy(player->key, update->other_key, sizeof(player->key));
		player->has_left_game = other_left;
		player->time = other_time;

		if (player_present)
			collection->player_mask |= 1 << update->other_player_index;
		else
			collection->player_mask &= ~(1 << update->other_player_index);
		memcpy(other->key, update->key, sizeof(other->key));
		other->has_left_game = player_left;
		other->time = player_time;
		break;
	}
	case _player_change_remove:
		collection->player_mask &= ~(1 << update->player_index);
		memset(player->key, 0, sizeof(player->key));
		player->has_left_game = false;
		player->time = NONE;
		break;
	case _player_change_add:
		// Rejoining clears the departure time. A new slot also needs the player key.
		if (collection->player_mask & (1 << update->player_index))
		{
			player->has_left_game = false;
			player->time = NONE;
		}
		else
		{
			collection->player_mask |= 1 << update->player_index;
			memcpy(player->key, update->key, sizeof(player->key));
			if (update->has_left_game)
			{
				player->has_left_game = true;
				player->time = g_game_time_globals->game_time;
			}
		}
		player->machine = update->machine;
		player->user_index = update->user_index;
		player->controller_index = update->controller_index;
		// Joining also installs the submitted settings.
	case _player_change_configuration:
		memcpy(player->configuration, update->configuration, sizeof(player->configuration));
		break;
	default:
		__assume(0);
	}
}

/* Fills update with a swap of two slots, either of which may be empty, and applies it to the collection. An empty slot
   has an all-zero key in the update. The caller puts the update in the tick, so that the game makes the same swap.
   Machine, controls and settings stay with each slot. */
// @retail 0x84e90
void simulation_player_collection_swap(s_simulation_player_collection *collection, long player_index,
	s_simulation_player_update *update, long other_index)
{
	update->type = _player_change_swap;
	update->player_index = player_index;
	if (collection->player_mask & (1 << player_index))
		memcpy(update->key, collection->players[player_index].key, sizeof(update->key));
	else
		memset(update->key, 0, sizeof(update->key));
	update->other_player_index = other_index;
	if (collection->player_mask & (1 << other_index))
		memcpy(update->other_key, collection->players[other_index].key, sizeof(update->other_key));
	else
		memset(update->other_key, 0, sizeof(update->other_key));
	simulation_player_collection_apply_update(collection, update);
}

// Gets the mask of the players in the collection that have not left the game.
// @retail 0x84be0
dword simulation_player_collection_get_active_mask(const s_simulation_player_collection *collection)
{
	dword mask = 0;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		if (collection->player_mask & (1 << i))
		{
			if (!collection->players[i].has_left_game)
				mask |= 1 << i;
			else
				mask &= ~(1 << i);
		}
	}
	return mask;
}

// Returns true if the key matches an active player and marks that player as having left the game.
// @retail 0x84f30
bool simulation_player_leave_if_present(const s_simulation_player_identity *identity)
{
	s_player_datum *player;
	long index = identity->index;
	player = simulation_player_at_index(g_player_records, index);
	bool result = false;
	if (player)
	{
		if (memcmp(player->key, identity->key, sizeof(player->key)) == 0 && !player->connection.has_left)
		{
			player_leave_game(data_datum_index(g_player_records, index));
			result = true;
		}
	}
	return result;
}

// Returns true if it swaps the two player slots. Each slot must be empty or hold a player who has left.
// Both keys must match the update. An empty slot has an all-zero key. Two empty slots return false.
// @retail 0x84fb0
bool simulation_player_swap_slots(const s_simulation_player_update *update)
{
	long first_index = update->player_index;
	s_player_datum *first = simulation_player_at_index(g_player_records, first_index);
	long second_index = update->other_player_index;
	s_player_datum *second = simulation_player_at_index(g_player_records, second_index);
	bool result = false;
	if ((first || second) && (!first || (first->flags & k_player_has_left_flag)) &&
		(!second || (second->flags & k_player_has_left_flag)))
	{
		t_player_key first_key;
		t_player_key second_key;
		if (first)
			memcpy(first_key, first->key, sizeof(first_key));
		else
			memset(first_key, 0, sizeof(first_key));
		if (second)
			memcpy(second_key, second->key, sizeof(second_key));
		else
			memset(second_key, 0, sizeof(second_key));
		if (!memcmp(first_key, update->key, sizeof(first_key)) &&
			!memcmp(second_key, update->other_key, sizeof(second_key)))
		{
			players_swap_slots(first_index, second_index);
			result = true;
		}
	}
	return result;
}

// Applies new settings and returns true if the slot still holds the player named by the key.
// The update carries the settings as 32-bit words. The update is read through a pointer to the
// parameter to match the original's code.
// @retail 0x854c0
bool __stdcall simulation_player_set_configuration(const s_simulation_player_update *update)
{
	const s_simulation_player_update *const *update_reference = &update;
	update = *update_reference;
	s_record_pool *pool = g_player_records;
	long index = update->player_index;
	s_player_datum *player = simulation_player_at_index(pool, index);
	bool result = false;
	if (player && !memcmp(player->key, update->key, sizeof(player->key)))
	{
		player_set_configuration(data_datum_index(pool, index), (s_player_settings_block const *)update->configuration);
		result = true;
	}
	return result;
}

/* What player_create and player_rejoin take: an s_session_player, under the same names, but with its properties as one
   configuration block that the simulation copies whole. Keep this view packed because the stack alignment decides how the
   record is cleared. */
#pragma pack(push, 1)
struct s_player_creation_record
{
	bool active;
	bool has_left_game;
	short index; /* user slot on the machine, 0 to 3 or NONE */
	long controller; /* controller on the machine, 0 to 3 or NONE */
	s_machine_address machine;
	t_player_key id; /* the player's key */
	byte unknown1a[2];
	union
	{
		dword configuration[k_player_configuration_words];
		s_player_settings_block settings;
	};
	byte loadouts[k_loadout_representation_count * sizeof(s_player_loadout)];
};
#pragma pack(pop)

CHECK_SIZE(s_player_creation_record, sizeof(s_session_player));
CHECK_OFFSET(s_player_creation_record, configuration, 0x1c);
CHECK_OFFSET(s_player_creation_record, settings, 0x1c);

// Sets the team of a player who is added or readmitted. NONE, for a player without a team, stays. In a team game the team is
// clamped to the valid range. Otherwise the player's slot is the team, so that each player has a separate one.
static inline void creation_record_set_team(char *team, const s_simulation_player_update *update)
{
	char team_index = *team;
	if (team_index == NONE)
		return;
	if (g_current_game->variant_flags.teams_enabled)
	{
		if (team_index < 0)
		{
			*team = 0;
			return;
		}
		if (team_index > k_last_team_index)
		{
			*team = k_last_team_index;
			return;
		}
	}
	else
		team_index = (char)update->player_index;
	*team = team_index;
}

// Returns true if it adds a player to an empty slot or readmits the player who left it.
// An occupied slot must hold a departed player with the same key. No other slot may have that key.
// An active player needs a known machine, a user slot from 0 to 3 and a controller from 0 to 3.
// Departed players need none of the three. A rejected update returns false.
// @retail 0x85140
bool __stdcall simulation_player_add_or_rejoin(const s_simulation_player_update *update)
{
	// The extra pointer to the parameter matches the original's code.
	const s_simulation_player_update *const *update_reference = &update;
	update = *update_reference;
	s_record_pool *pool = g_player_records;
	long index = update->player_index;
	s_player_datum *existing = simulation_player_at_index(pool, index);
	// The result stays on the stack across the early returns to match the original's code.
	volatile bool result = false;
	long machine_index = NONE;

	// Only active players need a machine and valid input slots.
	if (!update->has_left_game &&
		(update->user_index < 0 || update->user_index >= k_local_player_limit ||
			update->controller_index < 0 || update->controller_index >= k_local_player_limit))
		return result;
	if (!update->has_left_game)
	{
		// The global is named for the start of the record it points to, which also lists the machines in the game.
		const s_players_globals *game_players = (const s_players_globals *)g_local_player_assignments;
		dword mask = game_players->machine_valid_mask;
		s_machine_address machines[k_player_machine_count];
		memcpy(machines, game_players->machine_addresses, sizeof(machines));
		for (long i = 0; i < k_player_machine_count; i++)
		{
			if ((mask & (1 << i)) && !memcmp(&update->machine, &machines[i], sizeof(s_machine_address)))
			{
				machine_index = i;
				break;
			}
		}
		if (machine_index == NONE)
			return result;
	}

	// Reject duplicate identities even when the other player has left.
	s_record_pool_iterator iterator;
	s_player_datum *player;
	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if ((short)iterator.datum_index != index &&
			!memcmp(player->key, update->key, sizeof(player->key)))
			return result;
	}

	// Reject a user slot or controller that another player on the same machine already has. As in the original, this
	// reads user_index and controller_index, which are NONE for players on remote machines, so it finds no conflict
	// with them. Their slots in the session are in machine_user_index and machine_controller_index.
	if (!update->has_left_game)
	{
		iterator.data = g_player_records;
		iterator.index = NONE;
		while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
		{
			if (player->machine_index == machine_index && (short)iterator.datum_index != index &&
				(player->user_index == update->user_index || player->controller_index == update->controller_index))
				return result;
		}
	}

	// A departed player reserves the slot without occupying a controller.
	s_player_creation_record record;
	memset(&record, 0, sizeof(record));
	bool has_left = update->has_left_game;
	record.active = true;
	record.has_left_game = has_left;
	if (!has_left)
	{
		record.machine = update->machine;
		record.index = (short)update->user_index;
		record.controller = update->controller_index;
	}
	else
	{
		record.index = NONE;
		record.controller = NONE;
	}
	memcpy(record.id, update->key, sizeof(record.id));
	memcpy(record.configuration, update->configuration, sizeof(record.configuration));
	creation_record_set_team(&record.settings.team_index, update);

	// Reuse an occupied slot only for its returning player.
	if (!existing)
	{
		if (player_create(index, (s_session_player const *)&record) != NONE)
			result = true;
	}
	else if (!memcmp(existing->key, record.id, sizeof(record.id)) && existing->connection.has_left)
	{
		long player_handle = NONE;
		// existing->identifier is read as a short to match the original's code.
		// A direct field access widens it to four bytes.
		if (index != NONE)
			player_handle = (*(short *)(pool->data + pool->size * index +
				(long)offsetof(s_player_datum, identifier)) << k_record_pool_salt_shift) | index;
		player_rejoin(player_handle, (s_session_player const *)&record);
		result = true;
	}
	return result;
}
