// @flags /O2 /Gr
/* The players as the simulation watcher knows them: building its collection of 16 players from the game, and
   carrying out player updates (a player joins, leaves, is removed, changes slots or settings) on the
   collection and on the players of the game. An update names its player by slot and key; the players of the
   game change only when the key matches. */

#include "base_definitions.h"
#include <string.h>
#include "data_array.h"
#include "globals.h"
#include "simulation_view_records.h"

/* a player of the game (g_player_records, 0x21c bytes), as the collection reads it */
struct s_simulation_player_datum
{
	short salt;
	word flag0 : 1;
	word has_left : 1;
	word unknown02 : 14;
	dword key[3];
	long time;
	s_machine_address machine;
	short machine_index;
	short controller_index;
	byte unknown1e[2];
	long owner_gamepad_index;
	long local_controller_index;
	short user_index;
	byte unknown2a[0xd4 - 0x2a];
	dword configuration[0x24];
	byte unknown164[0x21c - 0x164];
};

/* the start of a player update: the slot of the player and its key */
struct s_simulation_player_identity
{
	long index;
	dword key[3];
};

/* The player in a slot, or null when the slot is empty or does not exist. */
static inline s_simulation_player_datum *simulation_player_at_index(s_record_pool *data, long index)
{
	s_simulation_player_datum *result = 0;
	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		s_simulation_player_datum *player = (s_simulation_player_datum *)(data->data + data->size * index);
		if (player->salt)
			result = player;
	}
	return result;
}

void player_release_slot(long player_index);

// Frees the slot of the player of an update, if the key matches and the player has left the game.
// @retail 0x850c0
bool simulation_player_remove_if_left(const s_simulation_player_identity *identity)
{
	s_simulation_player_datum *player;
	long index = identity->index;
	player = simulation_player_at_index(g_player_records, index);
	bool result = false;
	if (player)
	{
		if (memcmp(player->key, identity->key, sizeof(player->key)) == 0 && player->has_left)
		{
			player_release_slot(data_datum_index(g_player_records, index));
			result = true;
		}
	}
	return result;
}

// Empties a player collection.
// @retail 0x84a90
void simulation_player_collection_clear(s_simulation_player_collection *collection)
{
	memset(collection, 0, sizeof(*collection));
	for (long i = 0; i < 16; i++)
	{
		s_simulation_owner_player *player = &collection->players[i];
		player->has_left_game = false;
		player->time = NONE;
		player->gamepad_index = NONE;
		player->controller_index = NONE;
	}
}

/* The same as data_datum_iterator_next, written out here to match the original's code. */
static inline bool player_iterator_next(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_find_index(data, iterator->index + 1);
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

// Adds every player of the game to an empty collection. One who has left keeps only the key and the time.
// @retail 0x84ad0
void simulation_player_collection_build(s_simulation_player_collection *collection)
{
	s_data_datum_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;

	while (player_iterator_next(&iterator))
	{
		s_simulation_player_datum *datum = (s_simulation_player_datum *)iterator.datum;
		long player_index = iterator.datum_index & 0xffff;
		s_simulation_owner_player *player = &collection->players[player_index];

		collection->player_mask |= 1 << player_index;
		memcpy(player->key, datum->key, sizeof(player->key));
		if (datum->has_left)
		{
			player->has_left_game = true;
			player->time = datum->time;
			memset(&player->machine, 0, sizeof(player->machine));
			player->gamepad_index = NONE;
			player->controller_index = NONE;
		}
		else
		{
			player->has_left_game = false;
			player->time = NONE;
			player->machine = datum->machine;
			player->gamepad_index = datum->owner_gamepad_index;
			player->controller_index = datum->controller_index;
			memcpy(player->configuration, datum->configuration, sizeof(player->configuration));
		}
	}
}

// Carries out an update on a collection: a player left (type 0), two slots were swapped (1), a player was
// removed (2), was added or came back (3), or has a new configuration (4). Type 3 goes on into type 4,
// because an added player brings a configuration too. A swap leaves machine, controller and configuration
// where they are.
// @retail 0x84c90
void simulation_player_collection_apply_update(s_simulation_player_collection *collection, const s_simulation_player_update *update)
{
	s_simulation_owner_player *player = &collection->players[update->player_index];

	switch (update->type)
	{
	case 0:
		player->has_left_game = true;
		player->time = g_game_time_globals->game_time;
		memset(&player->machine, 0, sizeof(player->machine));
		player->controller_index = NONE;
		player->gamepad_index = NONE;
		break;
	case 1:
	{
		long other_index = update->other_player_index;
		s_simulation_owner_player *other = &collection->players[other_index];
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
	case 2:
		collection->player_mask &= ~(1 << update->player_index);
		memset(player->key, 0, sizeof(player->key));
		player->has_left_game = false;
		player->time = NONE;
		break;
	case 3:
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
		player->controller_index = update->controller_index;
		player->gamepad_index = update->gamepad_index;
	case 4:
		memcpy(player->configuration, update->configuration, sizeof(player->configuration));
		break;
	default:
		__assume(0);
	}
}

/* Makes the update that swaps two slots, which may be empty, and carries it out on the collection. */
// @retail 0x84e90
void simulation_player_collection_swap(s_simulation_player_collection *collection, long player_index, s_simulation_player_update *update, long other_index)
{
	update->type = 1;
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
	for (long i = 0; i < 16; i++)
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

void player_leave_game(long player_index);

// Marks the player of an update as having left the game, if the key matches and the player is still in it.
// @retail 0x84f30
bool simulation_player_leave_if_present(const s_simulation_player_identity *identity)
{
	s_simulation_player_datum *player;
	long index = identity->index;
	player = simulation_player_at_index(g_player_records, index);
	bool result = false;
	if (player)
	{
		if (memcmp(player->key, identity->key, sizeof(player->key)) == 0 && !player->has_left)
		{
			player_leave_game(data_datum_index(g_player_records, index));
			result = true;
		}
	}
	return result;
}

void players_swap_slots(long first, long second);

// Swaps two player slots whose players have left or that are empty, if both keys match the update. The key
// of an empty slot is all zeros. False if both are empty.
// @retail 0x84fb0
bool simulation_player_swap_slots(const s_simulation_player_update *update)
{
 long first_index = update->player_index;
 s_simulation_player_datum *first = simulation_player_at_index(g_player_records, first_index);
 long second_index = update->other_player_index;
 s_simulation_player_datum *second = simulation_player_at_index(g_player_records, second_index);
 bool result = false;
 if ((first || second) && (!first || (*(byte *)((byte *)first + 2) & 2)) &&
  (!second || (*(byte *)((byte *)second + 2) & 2)))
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

void __stdcall player_set_configuration(long player_index, const dword *configuration);

// Gives the player of an update its new configuration, if the key matches. The update is read through a
// pointer to the parameter to match the original's code.
// @retail 0x854c0
bool __stdcall simulation_player_set_configuration(const s_simulation_player_update *update)
{
 const s_simulation_player_update *const *update_reference = &update;
 update = *update_reference;
 s_record_pool *data = g_player_records;
 long index = update->player_index;
 s_simulation_player_datum *player = simulation_player_at_index(data, index);
 bool result = false;
 if (player && !memcmp(player->key, update->key, sizeof(player->key)))
 {
  player_set_configuration(data_datum_index(data, index), update->configuration);
  result = true;
 }
 return result;
}

#pragma pack(push, 1)
/* what a new player starts with */
struct s_player_creation_record
{
 bool active;
 bool has_left;
 short controller_index;
 long gamepad_index;
 s_machine_address machine;
 dword key[3];
 byte unknown1a[2];
 dword configuration[0x24];
 byte unknownac[0xe4 - 0xac];
};
#pragma pack(pop)

/* the machines of the game (g_local_player_assignments): a mask of those present and their addresses */
struct s_player_machine_table
{
 byte unknown00[0x2c];
 dword mask;
 s_machine_address machines[16];
};

long player_create(long player_index, const s_player_creation_record *record);
void __stdcall player_rejoin(long player_index, const s_player_creation_record *record);

/* Settles the team of a new player's record: limited to the eight teams in a team game, the index of the
   player otherwise. A record without a team (-1) keeps none. */
static inline void creation_record_set_team(char *team, const s_simulation_player_update *update)
{
 char value = *team;
 if (value == NONE)
  return;
 if (g_current_game_options->variant_flags.bit0)
 {
  if (value < 0)
  {
   *team = 0;
   return;
  }
  if (value > 7)
  {
   *team = 7;
   return;
  }
 }
 else
  value = (char)update->player_index;
 *team = value;
}

// Adds the player of an update to the game, or brings back the player of its slot who left. False if the
// controller is out of range, the machine is not in the game, another slot has a player with the same key,
// another player of the machine uses the controller, or the slot is taken. A player who has left already is
// added without a machine and controller. The update is read through a pointer to the parameter to match the
// original's code.
// @retail 0x85140
bool __stdcall simulation_player_add_or_rejoin(const s_simulation_player_update *update)
{
 const s_simulation_player_update *const *update_reference = &update;
 update = *update_reference;
 s_record_pool *data = g_player_records;
 long index = update->player_index;
 s_simulation_player_datum *existing = simulation_player_at_index(data, index);
 volatile bool result = false;
 long machine_index = NONE;
 if (!update->has_left_game &&
  (update->controller_index < 0 || update->controller_index >= 4 ||
   update->gamepad_index < 0 || update->gamepad_index >= 4))
  return result;
 if (!update->has_left_game)
 {
  const s_player_machine_table *table = (const s_player_machine_table *)g_local_player_assignments;
  dword mask = table->mask;
  s_machine_address machines[16];
  memcpy(machines, table->machines, sizeof(machines));
  for (long i = 0; i < 16; i++)
   if ((mask & (1 << i)) && !memcmp(&update->machine, &machines[i], sizeof(s_machine_address)))
   {
    machine_index = i;
    break;
   }
  if (machine_index == NONE)
   return result;
 }
 s_record_pool_iterator iterator;
 s_simulation_player_datum *player;
 iterator.data = g_player_records;
 iterator.index = NONE;
 while ((player = (s_simulation_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
 {
  if ((short)iterator.datum_index != index &&
   !memcmp(player->key, update->key, sizeof(player->key)))
   return result;
 }
 if (!update->has_left_game)
 {
  iterator.data = g_player_records;
  iterator.index = NONE;
  while ((player = (s_simulation_player_datum *)data_iterator_next_inlined(&iterator)) != 0)
  {
   if (player->machine_index == machine_index && (short)iterator.datum_index != index &&
    (player->user_index == update->controller_index || player->local_controller_index == update->gamepad_index))
    return result;
  }
 }
 s_player_creation_record record;
 memset(&record, 0, sizeof(record));
 bool special = update->has_left_game;
 record.active = true;
 record.has_left = special;
 if (!special)
 {
  record.machine = update->machine;
  record.controller_index = (short)update->controller_index;
  record.gamepad_index = update->gamepad_index;
 }
 else
 {
  record.controller_index = NONE;
  record.gamepad_index = NONE;
 }
 memcpy(record.key, update->key, sizeof(record.key));
 memcpy(record.configuration, update->configuration, sizeof(record.configuration));
 creation_record_set_team((char *)record.configuration + 0x7c, update);
 if (!existing)
 {
  if (player_create(index, &record) != NONE)
   result = true;
 }
 else if (!memcmp(existing->key, record.key, sizeof(record.key)) && existing->has_left)
 {
  long datum = NONE;
  if (index != NONE)
   datum = (((short *)(data->data + data->size * index))[0] << 16) | index;
  player_rejoin(datum, &record);
  result = true;
 }
 return result;
}
