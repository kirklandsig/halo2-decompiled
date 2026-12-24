// @flags /O2 /Gr
#include "base_definitions.h"
#include "globals.h"
#include <string.h>

struct s_player_bytes6
{
	byte data[6];
};

struct s_player_bytes12
{
	byte data[12];
};

struct s_player_settings_source
{
	short salt;
	byte flags;
	byte unknown03;
	s_player_bytes12 identifier;
	byte unknown10[4];
	s_player_bytes6 address;
	byte unknown1a[2];
	short local_user_slot;
	byte unknown1e[2];
	long gamepad_index;
	byte unknown24[0x44 - 0x24];
	byte settings[0x90];
};

struct s_player_settings_entry
{
	bool valid;
	bool flag;
	short local_user_slot;
	long gamepad_index;
	s_player_bytes6 address;
	s_player_bytes12 identifier;
	byte unknown1a[2];
	byte settings[0x90];
	byte unknownac[0xe4 - 0xac];
};

struct s_player_settings_globals
{
	byte unknown00[0x2c];
	long occupied_machine_slots;
	byte settings[0x60];
	byte has_local_machine;
	s_player_bytes6 address;
};

struct s_player_settings_snapshot
{
	byte unknown00[0x268];
	long occupied_machine_slots;
	byte settings[0x60];
	byte has_local_machine;
	s_player_bytes6 address;
	byte unknown2d3;
	s_player_settings_entry players[16];
};

/* Retail reloads the players pool after the bitmap iteration. Reading the
   pool into a local before the find, and using that local for both the find
   and the record lookup, gives that reload; never read g_player_records through a
   volatile pointer (it takes the global's address, and 13 matches were lost
   that way). */
// @retail 0x152450
void game_options_store_players(s_player_settings_snapshot *snapshot)
{
	unsigned long count = 0;
	s_player_settings_globals *source = (s_player_settings_globals *)g_local_player_assignments;
	snapshot->occupied_machine_slots = source->occupied_machine_slots;
	memcpy(snapshot->settings, source->settings, sizeof(snapshot->settings));
	snapshot->has_local_machine = source->has_local_machine;
	snapshot->address = source->address;
	memset(snapshot->players, 0, sizeof(snapshot->players));

	long index = NONE;
	for (;;)
	{
		s_record_pool *players = g_player_records;
		long next = data_find_index(players, index + 1);
		if (next == NONE)
			break;
		s_player_settings_source *player = (s_player_settings_source *)(players->data + players->size * next);
		index = next;
		if (!player || count >= 16)
			break;

		s_player_settings_entry *entry = &snapshot->players[count++];
		entry->valid = true;
		entry->flag = (bool)((player->flags >> 1) & 1);
		entry->identifier = player->identifier;
		entry->address = player->address;
		entry->local_user_slot = player->local_user_slot;
		entry->gamepad_index = player->gamepad_index;
		memcpy(entry->settings, player->settings, sizeof(entry->settings));
	}
}
