// @flags /O2 /Gr
/* Carries the players and machines of the running game over into the options of the next one, as when a
   campaign goes on to its next level. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "game_options_players.h"

struct s_player_bytes6
{
	byte data[6];
};

struct s_player_bytes12
{
	byte data[12];
};

/* the start of a player in g_player_records */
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

/* A player in the options of a game (0xe4 bytes). flag is set for a player who has left the game. */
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

/* The machines of the running game, in g_local_player_assignments. occupied_machine_slots has a bit for
   each of the 16 addresses of 6 bytes in settings; address is that of the local machine. */
struct s_player_settings_globals
{
	byte unknown00[0x2c];
	long occupied_machine_slots;
	byte settings[0x60];
	byte has_local_machine;
	s_player_bytes6 address;
};

/* the options of a game, with the same machine fields and the players */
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

/* Stores the machines and up to 16 players of the running game in the options of another one. The pool of
   players is read again for each player to match the original's code. */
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
