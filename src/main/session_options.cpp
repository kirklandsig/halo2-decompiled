// @flags /O2 /arch:SSE /Gr
/* The game checks the map, simulation settings and roster before starting a session or loading a saved game.
   Start with session_options_are_valid for those checks. session_options_match compares saved
   options with those of the running game, including the rules for multiplayer.
   session_options_add_local_players builds a local roster from up to four controllers. */

#include "base_definitions.h"
#include "globals.h"
#include "network_session_records.h"
#include "game_option_records.h"
#include <string.h>
#include <stdlib.h>
#include <wchar.h>
#include "session_options.h"
#include "game_loop.h"
#include "ai_team_sides.h"
#include "campaign_players.h"

enum
{
	/* e_game_mode has no names for game modes 4 and 5. They are valid without players or a local machine. */
	_session_options_no_roster_required_4 = 4,
	_session_options_no_roster_required_5 = 5,
	k_session_options_type_count = 6,
	k_local_machine_mask = 1,
	k_local_player_id_fill = 0xff,
	k_option_sets_to_compare = 2,
	k_maximum_ticks_per_second = 300,
	k_maximum_scenario_bsps = 16
};

/* All zeros. The checks compare player IDs and machine addresses with it to find empty ones. */
byte g_network_empty_identifier[sizeof(s_session_player_id)];

/* Returns the length of a string, or maximum_length if it has no end within that many characters.
   The limit must be positive because the loop checks the first character before testing the limit. */
static inline dword string_length_bounded(const char *string, dword maximum_length)
{
	const char *end = string;
	dword length = 0;
	do
	{
		if (!*end++)
		{
			break;
		}
		length++;
	} while (length < maximum_length);
	return length;
}

/* Returns true if the map, simulation settings and roster meet the requirements for this type of game.
   Machine addresses and active player IDs must be unique. An active slot still counts toward the player limit
   after its player leaves and still needs a user slot (index) from 0 to 3 on its machine, but its machine address
   must then be empty.
   All other active players must belong to a machine in the roster. */
// @retail 0x138180
bool __stdcall session_options_are_valid(const s_game_options *options)
{
	bool result;
	// Check the map and simulation settings before walking the roster.
	if (options->game_mode >= 0 && options->game_mode < k_session_options_type_count &&
		options->simulation_mode >= 0 && options->simulation_mode < k_last_network_simulation_mode + 1 &&
		options->ticks_per_second > 0 && options->ticks_per_second <= k_maximum_ticks_per_second &&
		string_length_bounded(options->map_path, sizeof(options->map_path)) > 0 &&
		options->starting_bsp_index >= 0 && options->starting_bsp_index < k_maximum_scenario_bsps)
	{
		// Every occupied machine slot needs a distinct address.
		long player_count = 0;
		dword machine_mask = options->machine_mask;
		bool valid = (machine_mask & ~(dword)((1 << MAXIMUM_PLAYERS_PER_SESSION) - 1)) == 0;
		for (long machine_index = 0; machine_index < MAXIMUM_PLAYERS_PER_SESSION; machine_index++)
		{
			if ((1 << machine_index) & machine_mask)
			{
				for (long j = machine_index + 1; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
				{
					if ((1 << j) & machine_mask)
					{
						valid = valid &&
							memcmp(&options->machines[machine_index],
								&options->machines[j], sizeof(s_machine_address)) != 0;
					}
				}
			}
		}

		// Count players who left too. Their slots keep the ID but lose the machine address.
		for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
		{
			if (options->players[player_index].active)
			{
				player_count++;
				bool player_valid = valid &&
					options->players[player_index].machine_user_index >= 0 &&
					options->players[player_index].machine_user_index < MAXIMUM_PLAYERS_PER_MACHINE &&
					memcmp(&options->players[player_index].id,
						g_network_empty_identifier, sizeof(options->players[player_index].id)) != 0;
				for (long j = player_index + 1; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
				{
					if (options->players[j].active)
					{
						player_valid = player_valid &&
							memcmp(&options->players[player_index].id,
								&options->players[j].id, sizeof(options->players[player_index].id)) != 0;
					}
				}
				if (options->players[player_index].has_left_game)
				{
					valid = player_valid &&
						memcmp(&options->players[player_index].machine,
							g_network_empty_identifier, sizeof(options->players[player_index].machine)) == 0;
				}
				else
				{
					long machine_slot = NONE;
					for (long machine_index = 0; machine_index < MAXIMUM_PLAYERS_PER_SESSION; machine_index++)
					{
						if (((1 << machine_index) & machine_mask) &&
							memcmp(&options->players[player_index].machine,
								&options->machines[machine_index], sizeof(s_machine_address)) == 0)
						{
							machine_slot = machine_index;
							break;
						}
					}
					valid = player_valid && machine_slot != NONE;
				}
			}
		}

		// Apply the player limits and local machine requirements for this kind of game.
		switch (options->game_mode)
		{
		case _game_mode_campaign_level:
			valid = valid &&
				options->selected_difficulty >= _game_difficulty_easy &&
				options->selected_difficulty < _game_difficulty_legendary + 1;
			if (options->is_cooperative)
			{
				valid = valid && player_count > 1 && player_count <= CAMPAIGN_PLAYER_LIMIT;
			}
			else
			{
				valid = valid && player_count == 1;
			}
			result = valid && options->local_machine_valid;
			break;
		case _game_mode_multiplayer:
			result = valid &&
				player_count >= 1 &&
				player_count <= MAXIMUM_PLAYERS_PER_SESSION &&
				options->local_machine_valid;
			break;
		case _game_mode_main_menu:
			result = valid && player_count >= 1 && options->local_machine_valid;
			break;
		case _session_options_no_roster_required_4:
		case _session_options_no_roster_required_5:
			result = valid;
			break;
		default:
			result = false;
			break;
		}
	}
	else
	{
		result = false;
	}
	return result;
}

// Tells whether two sets of options stand for the same game, such as a saved one and the running one. They must agree
// on the map, game mode, tick rate and occupied user slots on the local machine. Campaign games also compare
// difficulty and co-op play. Multiplayer games compare the rules.
// @retail 0x1384a0
bool __stdcall session_options_match(const s_game_options *first, const s_game_options *second)
{
	if (strcmp(first->map_path, second->map_path) == 0 &&
		first->game_mode == second->game_mode &&
		first->ticks_per_second == second->ticks_per_second)
	{
		// Each bit identifies a slot on the local machine. Controller numbers, player IDs
		// and the order of players in the session roster can differ.
		dword local_player_masks[k_option_sets_to_compare];
		for (long set_index = 0; set_index < k_option_sets_to_compare; set_index++)
		{
			const s_game_options *options = set_index == 0 ? first : second;
			local_player_masks[set_index] = 0;
			if (options->local_machine_valid)
			{
				for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
				{
					const s_session_player *player = &options->players[player_index];
					if (player->active &&
						!player->has_left_game &&
						memcmp(&player->machine,
							&options->local_machine, sizeof(s_machine_address)) == 0)
					{
						local_player_masks[set_index] |= 1 << (byte)player->machine_user_index;
					}
				}
			}
		}
		if (local_player_masks[0] == local_player_masks[1])
		{
			bool equal = true;
			switch (first->game_mode)
			{
			case _game_mode_campaign_level:
				equal = first->is_cooperative == second->is_cooperative &&
					first->selected_difficulty == second->selected_difficulty;
				break;
			case _game_mode_multiplayer:
				equal = memcmp(first->multiplayer_rules,
						second->multiplayer_rules, sizeof(first->multiplayer_rules)) == 0;
				break;
			}
			return equal;
		}
	}
	return false;
}

// Compares two controller indices for qsort. Empty slots sort last even though NONE is less than any controller index.
// @retail 0x138600
int __cdecl controller_index_compare(const void *left, const void *right)
{
	// The sort steps through longs, but the comparison reads only the low short.
	short left_index = *(const short *)left;
	short right_index = *(const short *)right;
	if (left_index == NONE && right_index != NONE)
	{
		return 1;
	}
	if (right_index == NONE && left_index != NONE)
	{
		return -1;
	}
	if (left_index > right_index)
	{
		return 1;
	}
	return left_index < right_index ? -1 : 0;
}

// Returns the next controller index, or NONE after the last one.
static inline long controller_index_next(long index)
{
	long next = NONE;
	if (index >= 0 && index < k_maximum_gamepads - 1)
	{
		next = index + 1;
	}
	return next;
}

// Replaces the roster with count players on this machine. Connected controllers come first and unused indices fill
// any remaining places. The chosen indices are sorted before the players get their slots.
// @retail 0x138640
void __stdcall session_options_add_local_players(long count, s_game_options *options)
{
	options->machine_mask = k_local_machine_mask;
	memset(&options->machines[0], 0, sizeof(s_machine_address));
	options->local_machine = options->machines[0];
	options->local_machine_valid = true;

	long order[k_maximum_gamepads];
	bool used[k_maximum_gamepads];
	long index;
	for (index = 0; index != NONE; index = controller_index_next(index))
	{
		used[index] = false;
		order[index] = NONE;
	}

	for (long i = 0; i < count; i++)
	{
		long controller = NONE;
		for (index = 0; index != NONE; index = controller_index_next(index))
		{
			if (g_input_globals.gamepads[(short)index] && !used[index])
			{
				controller = index;
				break;
			}
		}
		if (controller == NONE)
		{
			controller = 0;
		}
		if (used[controller])
		{
			for (index = 0; index != NONE; index = controller_index_next(index))
			{
				if (!used[index])
				{
					controller = index;
					break;
				}
			}
		}
		order[i] = controller;
		used[controller] = true;
	}
	qsort(order, k_maximum_gamepads, sizeof(long), controller_index_compare);

	// Assign local slots in the sorted order, with one team per multiplayer slot.
	memset(options->players, 0, sizeof(options->players));
	for (long i = 0; i < count; i++)
	{
		options->players[i].active = true;
		options->players[i].has_left_game = false;
		options->players[i].machine = options->local_machine;
		options->players[i].controller = order[i];
		options->players[i].machine_user_index = (short)i;
		// The three fill bytes keep even slot zero distinct from an empty ID.
		memset(&options->players[i].id, 0, sizeof(options->players[i].id));
		options->players[i].id.slot_index = (byte)i;
		options->players[i].id.local_id_fill_1 = k_local_player_id_fill;
		options->players[i].id.local_id_fill_2 = k_local_player_id_fill;
		options->players[i].id.local_id_fill_3 = k_local_player_id_fill;
		wcsncpy(options->players[i].name, L"", k_session_player_name_length - 1);
		options->players[i].name[k_session_player_name_length - 1] = 0;
		memset(options->players[i].appearance, 0, sizeof(options->players[i].appearance));
		if (options->game_mode == _game_mode_multiplayer)
		{
			options->players[i].team_index = (byte)i;
		}
		else
		{
			options->players[i].team_index = k_ai_player_team;
		}
	}
}
