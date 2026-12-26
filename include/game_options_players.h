/* Carries the players and machines of the running game over into the options of the next one, as when a
   campaign goes on to its next level. */

#ifndef GAME_OPTIONS_PLAYERS_H
#define GAME_OPTIONS_PLAYERS_H

#include "globals.h"
#include "player_datum.h"
#include "simulation_world_and_updates.h"

// The key follows a six-byte machine address in the options, so it has byte alignment.
struct s_player_key_bytes
{
	byte bytes[sizeof(((s_player_datum *)0)->key)];
};

struct s_player_settings_entry
{
	bool active;
	bool has_left;
	short local_user_slot;
	long gamepad_index;
	s_machine_address machine;
	s_player_key_bytes key;
	byte unknown1a[2];
	byte settings[sizeof(s_player_settings_block)];
	byte unknownac[0xe4 - 0xac];
};
CHECK_SIZE(s_player_settings_entry, 0xe4);
CHECK_OFFSET(s_player_settings_entry, key, 0xe);
CHECK_OFFSET(s_player_settings_entry, settings, 0x1c);

// The level transition copies the mask and flag as a signed long and a byte.
// Map setup reads them as a bit mask and a boolean.
struct s_player_settings_snapshot
{
	byte unknown00[0x268];
	union
	{
		long occupied_machine_slots;
		dword machine_valid_mask;
	};
	s_machine_address machines[k_machine_mask_bits];
	union
	{
		byte local_machine_flag;
		bool has_local_machine;
	};
	s_machine_address local_machine;
	byte unknown2d3;
	s_player_settings_entry players[k_variant_player_limit];
};
CHECK_OFFSET(s_player_settings_snapshot, players, 0x2d4);

void __fastcall game_options_store_players(s_player_settings_snapshot *snapshot);

#endif
