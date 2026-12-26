// @flags /O2 /arch:SSE /Gr
/* The game checks session settings and the roster. It compares the map name and game rules
   when checking whether two sets of options match.
   A local game builds its roster from up to four controllers. */

#include "base_definitions.h"
#include "globals.h"
#include "network_session_records.h"
#include <string.h>
#include <stdlib.h>
#include <wchar.h>
#include "session_options.h"
#include "game_loop.h"
#if GAME_BUILD // how many players a campaign on one screen takes
#include "campaign_players.h"
#endif

#define MAXIMUM_CONTROLLERS 4

enum
{
	k_session_options_type_count = 6,       /* e_game_loop_state, and two more kinds that need no players */
	k_maximum_updates_per_second = 300,
	k_maximum_scenario_bsps = 16
};

byte g_network_empty_identifier[12];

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

/* Machines and active player IDs must be unique. An active slot still counts toward the player limit
   after its player leaves, but its machine address must then be empty. All other active players
   must belong to a machine in the roster. */
// @retail 0x138180
bool __stdcall session_options_are_valid(const s_session_options *options)
{
	bool result;
	if (options->type >= 0 && options->type < k_session_options_type_count &&
		options->simulation_mode >= 0 && options->simulation_mode < k_last_network_simulation_mode + 1 &&
		options->updates_per_second > 0 && options->updates_per_second <= k_maximum_updates_per_second &&
		string_length_bounded(options->name, sizeof(options->name)) > 0 &&
		options->starting_bsp_index >= 0 && options->starting_bsp_index < k_maximum_scenario_bsps)
	{
		long count = 0;
		dword mask = options->machine_mask;
		bool ok = (mask & ~(dword)((1 << MAXIMUM_PLAYERS_PER_SESSION) - 1)) == 0;
		for (long machine_index = 0; machine_index < MAXIMUM_PLAYERS_PER_SESSION; machine_index++)
		{
			if ((1 << machine_index) & mask)
			{
				for (long j = machine_index + 1; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
				{
					if ((1 << j) & mask)
					{
						ok = ok && memcmp(&options->machines[machine_index], &options->machines[j], sizeof(s_session_machine)) != 0;
					}
				}
			}
		}

		for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
		{
			if (options->players[player_index].active)
			{
				count++;
				bool unique = ok && options->players[player_index].index >= 0 && options->players[player_index].index < MAXIMUM_CONTROLLERS && memcmp(&options->players[player_index].id, g_network_empty_identifier, sizeof(options->players[player_index].id)) != 0;
				for (long j = player_index + 1; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
				{
					if (options->players[j].active)
					{
						unique = unique && memcmp(&options->players[player_index].id, &options->players[j].id, sizeof(options->players[player_index].id)) != 0;
					}
				}
				if (options->players[player_index].has_left_game)
				{
					ok = unique && memcmp(&options->players[player_index].machine, g_network_empty_identifier, sizeof(options->players[player_index].machine)) == 0;
				}
				else
				{
					long found = NONE;
					for (long m = 0; m < MAXIMUM_PLAYERS_PER_SESSION; m++)
					{
						if (((1 << m) & mask) && memcmp(&options->players[player_index].machine, &options->machines[m], sizeof(s_session_machine)) == 0)
						{
							found = m;
							break;
						}
					}
					ok = unique && found != NONE;
				}
			}
		}

		switch (options->type)
		{
		case _game_state_campaign:
			ok = ok && options->selected_difficulty >= _game_difficulty_easy && options->selected_difficulty < _game_difficulty_legendary + 1;
			if (options->is_cooperative)
			{
#if GAME_BUILD /* three or four on one screen, where the player asks for them */
				ok = ok && count > 1 && count <= port_campaign_players();
#else
				ok = ok && count > 1 && count <= 2;
#endif
			}
			else
			{
				ok = ok && count == 1;
			}
			result = ok && options->local_machine_valid;
			break;
		case _game_state_multiplayer:
			result = ok && count >= 1 && count <= MAXIMUM_PLAYERS_PER_SESSION && options->local_machine_valid;
			break;
		case _game_loop_state_main_menu:
			result = ok && count >= 1 && options->local_machine_valid;
			break;
		case 4:
		case 5:
			result = ok;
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

// Two games must agree on the map, session type, tick rate and occupied local player indices.
// Campaign games also compare difficulty and co-op play. Multiplayer games compare the rules.
// @retail 0x1384a0
bool __stdcall session_options_match(const s_session_options *a, const s_session_options *b)
{
	if (strcmp(a->name, b->name) == 0 && a->type == b->type && a->updates_per_second == b->updates_per_second)
	{
		dword masks[2];
		for (long k = 0; k < 2; k++)
		{
			const s_session_options *options = k == 0 ? a : b;
			masks[k] = 0;
			if (options->local_machine_valid)
			{
				for (long j = 0; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
				{
					const s_session_player *player = &options->players[j];
					if (player->active && !player->has_left_game && memcmp(&player->machine, &options->local_machine, sizeof(s_session_machine)) == 0)
					{
						masks[k] |= 1 << (byte)player->index;
					}
				}
			}
		}
		if (masks[0] == masks[1])
		{
			bool equal = true;
			switch (a->type)
			{
			case _game_state_campaign:
				equal = a->is_cooperative == b->is_cooperative && a->selected_difficulty == b->selected_difficulty;
				break;
			case _game_state_multiplayer:
				equal = memcmp(a->multiplayer_rules, b->multiplayer_rules, sizeof(a->multiplayer_rules)) == 0;
				break;
			}
			return equal;
		}
	}
	return false;
}

// Empty slots sort last even though NONE is less than any controller index.
// @retail 0x138600
int __cdecl controller_index_compare(const void *a, const void *b)
{
	short x = *(const short *)a;
	short y = *(const short *)b;
	if (x == NONE && y != NONE)
	{
		return 1;
	}
	if (y == NONE && x != NONE)
	{
		return -1;
	}
	if (x > y)
	{
		return 1;
	}
	return x < y ? -1 : 0;
}

static inline long controller_index_next(long index)
{
	long next = NONE;
	if (index >= 0 && index < MAXIMUM_CONTROLLERS - 1)
	{
		next = index + 1;
	}
	return next;
}

// The game picks connected controllers first and fills any remaining places with unused indices.
// It sorts the chosen indices before assigning players to slots on the local machine.
// @retail 0x138640
void __stdcall session_options_add_local_players(long count, s_session_options *options)
{
	options->machine_mask = 1;
	memset(&options->machines[0], 0, sizeof(s_session_machine));
	options->local_machine = options->machines[0];
	options->local_machine_valid = true;

	long order[MAXIMUM_CONTROLLERS];
	bool used[MAXIMUM_CONTROLLERS];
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
	qsort(order, MAXIMUM_CONTROLLERS, sizeof(long), controller_index_compare);

	memset(options->players, 0, sizeof(options->players));
	for (long i = 0; i < count; i++)
	{
		options->players[i].active = true;
		options->players[i].has_left_game = false;
		options->players[i].machine = options->local_machine;
		options->players[i].controller = order[i];
		options->players[i].index = (short)i;
		memset(&options->players[i].id, 0, sizeof(options->players[i].id));
		options->players[i].id.index = (byte)i;
		options->players[i].id.unknown1 = 0xff;
		options->players[i].id.unknown2 = 0xff;
		options->players[i].id.unknown3 = 0xff;
		wcsncpy(options->players[i].name, L"", k_session_player_name_length - 1);
		options->players[i].name[k_session_player_name_length - 1] = 0;
		memset(options->players[i].appearance, 0, sizeof(options->players[i].appearance));
		if (options->type == _game_state_multiplayer)
		{
			options->players[i].team_index = (byte)i;
		}
		else
		{
			options->players[i].team_index = 1;
		}
	}
}
