// @flags /O2 /Gr /arch:SSE
// The matchmaking hoppers, the playlists that players choose from: their rules, their file and their maps.
// A hopper defines who can play together, when a match can start and which maps and game variants the host can
// choose. The game saves the downloaded list on the cache drive. If the download fails, it builds and saves
// the built-in list.
// The rules of a single hopper come first, then the file on the cache drive, the draw of a map and the built-in list.
// Start at matchmaking_hopper_file_received and matchmaking_hopper_file_set_defaults, at the end.

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "language.h"
#include "real_math_types.h"
#include "files.h"
#include "pending_messages.h"
#include "matchmaking_hopper.h"
#include "game_variant_validation.h"
#include "physical_memory.h"

#include "matchmaking_hopper_list.h"
#include "online_matchmaking.h"
#include "file_search.h"
#include "pending_message_requests.h"
#include "unicode_strings.h"
#include "level_catalog.h"
#include "saved_game_catalog.h"
#include "matchmaking_hopper_defaults.h"
#include "texture_cache_bitmaps.h"
#include "xbox_texture_cache_update.h"
#include "timing_counters.h"
#include "zlib_block_compress.h"
#include "zlib_block_decompress.h"
#include "texture_cache_allocation_retry.h"
#include "online_storage.h"
#include "port_differences.h"

enum
{
	k_hopper_file_version = 4,
	k_hopper_download_capacity = 0x20000
};

/* The request for the online file with the hoppers. It starts idle and borrows room for the download from the
   texture cache. g_matchmaking_hopper_file_request, at the end, names the file and the functions that handle it. */
extern s_online_file_definition g_matchmaking_hopper_file_request;
s_pending_request g_matchmaking_hopper_request =
{
	&g_matchmaking_hopper_file_request, 0, 0, _pending_request_kind_borrowed_buffer, _pending_request_state_idle, 0, 0, NONE,
	{ NONE, NONE, 0 }, NONE, 0, 0, k_hopper_download_capacity
};
s_matchmaking_hopper g_matchmaking_hoppers[k_matchmaking_hopper_count];

// Gets the minimum number of players needed to start a game. For teams it multiplies the minimum
// team size by the number of teams.
// @retail 0x001932c0
long matchmaking_hopper_get_minimum_players(s_matchmaking_hopper *hopper)
{
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		return hopper->players.minimum_count;
	case _matchmaking_hopper_type_players_alone:
		return hopper->players.minimum_count;
	case _matchmaking_hopper_type_teams:
		return hopper->teams.minimum_size * hopper->teams.count;
	case _matchmaking_hopper_type_teams_party_limits:
		return hopper->teams.minimum_size * hopper->teams.count;
	case _matchmaking_hopper_type_teams_party_of_team:
		return hopper->teams.minimum_size * hopper->teams.count;
	default:
		__assume(0);
	}
}

// Gets the maximum number of players in a game. For teams it multiplies the maximum team size by the
// number of teams.
// @retail 0x00193300
long matchmaking_hopper_get_player_capacity(s_matchmaking_hopper *hopper)
{
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		return hopper->players.maximum_count;
	case _matchmaking_hopper_type_players_alone:
		return hopper->players.maximum_count;
	case _matchmaking_hopper_type_teams:
		break;
	case _matchmaking_hopper_type_teams_party_limits:
		break;
	case _matchmaking_hopper_type_teams_party_of_team:
		break;
	default:
		__assume(0);
	}
	return hopper->teams.maximum_size * hopper->teams.count;
}

// Gets the minimum number of players in a team, or one for games without teams.
// @retail 0x00193340
long matchmaking_hopper_minimum_team_size(s_matchmaking_hopper *hopper)
{
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		return 1;
	case _matchmaking_hopper_type_players_alone:
		return 1;
	case _matchmaking_hopper_type_teams:
		return hopper->teams.minimum_size;
	case _matchmaking_hopper_type_teams_party_limits:
		return hopper->teams.minimum_size;
	case _matchmaking_hopper_type_teams_party_of_team:
		return hopper->teams.minimum_size;
	default:
		__assume(0);
	}
}

// Gets the maximum number of players in a team, or one for games without teams.
// @retail 0x00193370
long matchmaking_hopper_maximum_team_size(s_matchmaking_hopper *hopper)
{
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		return 1;
	case _matchmaking_hopper_type_players_alone:
		return 1;
	case _matchmaking_hopper_type_teams:
		return hopper->teams.maximum_size;
	case _matchmaking_hopper_type_teams_party_limits:
		return hopper->teams.maximum_size;
	case _matchmaking_hopper_type_teams_party_of_team:
		return hopper->teams.maximum_size;
	default:
		__assume(0);
	}
}

// Gets the size of the largest party that forms a team of its own, or zero when the hopper has no such teams.
// @retail 0x001933a0
long matchmaking_hopper_maximum_party_team(s_matchmaking_hopper *hopper)
{
	long result = 0;
	if (hopper->type == _matchmaking_hopper_type_teams_party_of_team)
	{
		result = hopper->teams.maximum_size;
	}
	else if (hopper->type == _matchmaking_hopper_type_teams_party_limits && hopper->teams.party_team_limits)
	{
		result = hopper->teams.party_team_maximum;
	}
	return result;
}

// Gets the size of the smallest party that forms a team of its own, or zero when the hopper has no such teams.
// @retail 0x001933d0
long matchmaking_hopper_minimum_party_team(s_matchmaking_hopper *hopper)
{
	long result = 0;
	if (hopper->type == _matchmaking_hopper_type_teams_party_of_team)
	{
		result = hopper->teams.minimum_size;
	}
	else if (hopper->type == _matchmaking_hopper_type_teams_party_limits && hopper->teams.party_team_limits)
	{
		result = hopper->teams.party_team_minimum;
	}
	return result;
}

// Gets the greatest allowed difference in size between the teams. Where any party can join a team, the low byte
// of maximum_imbalance is a flag that allows a difference of one player.
// @retail 0x00193400
long matchmaking_hopper_get_maximum_imbalance(s_matchmaking_hopper *hopper)
{
	long result = 0;
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		break;
	case _matchmaking_hopper_type_players_alone:
		break;
	case _matchmaking_hopper_type_teams:
		if ((byte)hopper->teams.maximum_imbalance)
		{
			result = 1;
		}
		break;
	case _matchmaking_hopper_type_teams_party_limits:
		result = hopper->teams.maximum_imbalance;
		break;
	case _matchmaking_hopper_type_teams_party_of_team:
		result = hopper->teams.maximum_imbalance;
		break;
	default:
		__assume(0);
	}
	return result;
}

// Gets the number of teams, or NONE for games without teams.
// @retail 0x00193440
long matchmaking_hopper_get_team_count(s_matchmaking_hopper *hopper)
{
	long result = NONE;
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		break;
	case _matchmaking_hopper_type_players_alone:
		break;
	case _matchmaking_hopper_type_teams:
		result = hopper->teams.count;
		break;
	case _matchmaking_hopper_type_teams_party_limits:
		result = hopper->teams.count;
		break;
	case _matchmaking_hopper_type_teams_party_of_team:
		result = hopper->teams.count;
		break;
	default:
		__assume(0);
	}
	return result;
}

// Returns true when the rules restrict party size. Players must join alone, obey explicit party limits
// or bring a party that forms a team of its own.
// @retail 0x00193470
bool matchmaking_hopper_is_party_limited(s_matchmaking_hopper *hopper)
{
	return hopper->type == _matchmaking_hopper_type_teams_party_of_team ||
		hopper->type == _matchmaking_hopper_type_players_alone ||
		hopper->type == _matchmaking_hopper_type_teams_party_limits;
}

// True when a party of any size can join, up to one that fills the entire game.
// @retail 0x00193490
bool matchmaking_hopper_allows_any_party(s_matchmaking_hopper *hopper)
{
	return hopper->type == _matchmaking_hopper_type_players || hopper->type == _matchmaking_hopper_type_teams;
}

// True for games with teams.
// @retail 0x001934b0
bool matchmaking_hopper_has_teams(s_matchmaking_hopper *hopper)
{
	return hopper->type == _matchmaking_hopper_type_teams_party_of_team ||
		hopper->type == _matchmaking_hopper_type_teams || hopper->type == _matchmaking_hopper_type_teams_party_limits;
}

// Returns true when the rules treat parties within the specified size limits as party teams.
// In a hopper with explicit party limits, smaller parties can join those teams too.
// @retail 0x001934d0
bool matchmaking_hopper_has_party_teams(s_matchmaking_hopper *hopper)
{
	return (hopper->type == _matchmaking_hopper_type_teams_party_limits && hopper->teams.party_team_limits) ||
		hopper->type == _matchmaking_hopper_type_teams_party_of_team;
}

// Finds the bottom of the continuous range of levels that can play with this player.
// The search stops at the first lower level whose upper limit excludes the player.
// @retail 0x1931a0
long matchmaking_hopper_lowest_matched_level(long level, s_matchmaking_hopper *hopper)
{
	long lowest = level;

	while (lowest > 0)
	{
		long highest_matched = hopper->highest_matched_level[lowest - 1];

		if (highest_matched < level)
			break;
		lowest--;
	}
	return lowest;
}

// Gets how long the host waits for more players, in milliseconds: not at all in a full game, and
// k_matchmaking_hopper_no_start for a count outside the player limits. Only a new high in player count restarts the
// host's timer.
// @retail 0x1931d0
long matchmaking_hopper_get_start_delay(s_matchmaking_hopper *hopper, long player_count)
{
	long capacity = matchmaking_hopper_get_player_capacity(hopper);
	long minimum = matchmaking_hopper_get_minimum_players(hopper);

	if (player_count < minimum || player_count > capacity)
		return k_matchmaking_hopper_no_start;
	if (player_count == capacity)
		return 0;
	return hopper->start_delays[player_count - 1];
}

// Gets the size of the largest party that may join: a full game, one player, a set limit or a team.
// @retail 0x193250
long matchmaking_hopper_maximum_party_size(s_matchmaking_hopper *hopper)
{
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		goto whole_game;
	case _matchmaking_hopper_type_players_alone:
		return 1;
	case _matchmaking_hopper_type_teams:
		goto whole_game;
	case _matchmaking_hopper_type_teams_party_limits:
		return hopper->teams.maximum_party_size;
	case _matchmaking_hopper_type_teams_party_of_team:
		return hopper->teams.maximum_size;
	default:
		__assume(0);
	}
whole_game:
	return matchmaking_hopper_get_player_capacity(hopper);
}

__declspec(noinline) bool matchmaking_hopper_is_valid(s_matchmaking_hopper *hopper);

// Returns true if the hopper passes the shared checks and the checks for its type.
// The game reads the limits specific to the type only after the shared checks pass.
// @retail 0x1934f0
bool matchmaking_hopper_is_valid(s_matchmaking_hopper *hopper)
{
	if (!matchmaking_hopper_verify_common(hopper))
	{
		return false;
	}
	switch (hopper->type)
	{
	case _matchmaking_hopper_type_players:
		return matchmaking_hopper_verify_players(hopper);
	case _matchmaking_hopper_type_players_alone:
		return matchmaking_hopper_verify_players(hopper);
	case _matchmaking_hopper_type_teams_party_limits:
		return matchmaking_hopper_verify_teams_party_limits(hopper);
	case _matchmaking_hopper_type_teams:
		return matchmaking_hopper_verify_teams(hopper);
	case _matchmaking_hopper_type_teams_party_of_team:
		return matchmaking_hopper_verify_teams_party_of_team(hopper);
	default:
		__assume(0);
	}
}

// Tells whether the slot has a usable hopper: an index from 0 to 15, an available list and valid rules.
// @retail 0x192db0
bool matchmaking_hopper_index_is_valid(long index)
{
	return matchmaking_hopper_valid(index);
}

// Tells whether the list of hoppers is there, either downloaded or built in.
// @retail 0x193f50
bool matchmaking_is_available(void)
{
	return matchmaking_hoppers_available();
}

/* Checks whether the hopper list is downloading, including time in the queue.
   The optional progress value runs from zero to one. */
// @retail 0x193f70
bool matchmaking_hopper_file_is_downloading(real *progress)
{
	bool result = false;

	if (g_matchmaking_hopper_request.kind && g_matchmaking_hopper_request.state == _pending_request_state_receiving)
	{
		result = true;
		if (progress)
		{
			pending_message_request_get_progress(&g_matchmaking_hopper_request, progress);
		}
	}
	return result;
}

// Gets the Bungie.net access level that every player needs for a hopper. An invalid hopper returns zero.
// The menu compares this threshold with the controller's access level.
// @retail 0x1945c0
long matchmaking_hopper_get_required_level(long index)
{
	long result = 0;

	if (matchmaking_hopper_valid(index))
	{
		result = g_matchmaking_hoppers[index].required_level;
	}
	return result;
}

// Tells whether the menu lists a hopper even when the player's access level is too low.
// @retail 0x194610
bool matchmaking_hopper_is_always_listed(long index)
{
	bool result = false;

	if (matchmaking_hopper_valid(index))
	{
		result = g_matchmaking_hoppers[index].is_always_listed;
	}
	return result;
}

char const *g_matchmaking_hopper_filename = g_matchmaking_hopper_cache_filename;
// No code in this source reads this path. The menu takes the descriptions from g_matchmaking_hoppers.
char const *g_matchmaking_hopper_descriptions_path = g_matchmaking_hopper_descriptions_path_literal;

// Fills in the path of multiplayer_hopper.dat on the cache drive. The file holds the rules and text of all hoppers
// and their map lists. The reference starts as the drive's directory and then becomes that of the file.
// @retail 0x193fa0
void matchmaking_hopper_file_get_reference(s_file_location *file)
{
	memset(file, 0, sizeof(*file));
	file->signature = FILE_REFERENCE_SIGNATURE;
	file->location = NONE;
	file_path_append_name(file->path, "n:\\");
	if (file->flags & _file_reference_flag_is_file)
	{
		file_path_string_cut_last_part(file->path);
	}
	file_path_append_name(file->path, g_matchmaking_hopper_filename);
	file->flags |= (long)_file_reference_flag_is_file;
}

enum
{
	k_named_multiplayer_map_count = 11,
	k_greatest_hopper_map_weight = 1000
};

/* The file starts with the rules and text of all 16 hoppers, followed by one map block of fixed size per hopper. */
struct s_matchmaking_hopper_file
{
	s_matchmaking_hopper hoppers[k_matchmaking_hopper_count];
	s_matchmaking_hopper_map_block blocks[k_matchmaking_hopper_count];
};

/* Writes size bytes to the open file and returns true only if it writes them all.
   The size comes before the buffer to match the original's code. */
PRIVATE inline bool file_write_sized(s_file_location *file, dword size, void const *buffer)
{
	return file_ref_write(file, size, buffer);
}

// Saves the list on the cache drive and returns true on success. A successful write also replaces the list
// in memory. If opening or writing the new file fails, the game deletes it and keeps the old list in memory.
// @retail 0x193ff0
bool matchmaking_hopper_file_write(s_matchmaking_hopper_file *hopper_file)
{
	bool result = false;
	s_file_location file;

	matchmaking_hopper_file_get_reference(&file);
	if (file_ref_create_on_disk(&file))
	{
		dword error;

		if (file_ref_open(&file, _file_open_flag_write, &error))
		{
			if (file_write_sized(&file, sizeof(*hopper_file), hopper_file))
				result = true;
			file_ref_close(&file);
		}

		if (!result)
			file_ref_delete(&file);
		else
			memcpy(g_matchmaking_hoppers, hopper_file->hoppers, sizeof(g_matchmaking_hoppers));
	}

	return result;
}

// Reads one hopper's maps and game variants from the cache drive and returns true if the read succeeds
// and the build accepts the map count. The game keeps the hopper records in memory, including the cached map status.
// The caller must supply a slot from 0 to 15 to locate the corresponding map block on disk.
// The PC version rejects counts above k_hopper_map_limit. The original accepts any count.
// @retail 0x1943d0
bool matchmaking_hopper_read_map_block(long index, s_matchmaking_hopper_map_block *block)
{
	bool result = false;

	if (matchmaking_hoppers_available() && matchmaking_hopper_is_valid(&g_matchmaking_hoppers[index]))
	{
		s_file_location file;
		dword error;

		matchmaking_hopper_file_get_reference(&file);
		if (file_ref_open(&file, _file_open_flag_read, &error))
		{
			if (file_ref_seek(&file, sizeof(g_matchmaking_hoppers) + index * sizeof(s_matchmaking_hopper_map_block),
				true) &&
				file_ref_read(&file, sizeof(*block), block, true))
			{
				result = true PORT_AND(block->map_count <= k_hopper_map_limit); // the console takes any number of maps
			}
			file_ref_close(&file);
		}
	}

	return result;
}

// Copies the hopper's name in the current language for the menu and returns true for a valid slot.
// An invalid slot returns false and leaves the buffer unchanged.
// @retail 0x1944c0
bool matchmaking_hopper_get_name(long index, word *name)
{
	bool result = false;

	if (matchmaking_hopper_valid(index))
	{
		utf8_string_to_utf16_string(g_matchmaking_hoppers[index].names[get_current_language()], name,
			k_matchmaking_hopper_name_length);
		result = true;
	}
	return result;
}

// Copies the hopper's description in the current language for the menu and returns true for a valid slot.
// An invalid slot returns false and leaves the buffer unchanged.
// @retail 0x194540
bool matchmaking_hopper_get_description(long index, word *description)
{
	bool result = false;

	if (matchmaking_hopper_valid(index))
	{
		utf8_string_to_utf16_string(g_matchmaking_hoppers[index].descriptions[get_current_language()], description,
			k_matchmaking_hopper_description_length);
		result = true;
	}
	return result;
}

// Checks whether this machine has every map in the hopper. Stores and returns the map status.
// An unavailable hopper list gives unknown. An unreadable map block counts as missing maps.
// @retail 0x194660
long matchmaking_hopper_check_maps(long index)
{
	s_matchmaking_hopper_map_block block;
	long status = _hopper_map_status_unknown;

	if (matchmaking_hoppers_available())
	{
		if (matchmaking_hopper_read_map_block(index, &block))
		{
			status = _hopper_map_status_present;
			for (long i = 0; i < block.map_count; i++)
			{
				if (!level_find_multiplayer_map(block.maps[i].map_id))
					status = _hopper_map_status_missing;
			}
		}
		else
		{
			status = _hopper_map_status_missing;
		}
	}

	g_matchmaking_hoppers[index].map_status = status;
	return status;
}

// Gets the e_hopper_map_status of a hopper. An unknown status triggers a map check. An index of NONE gives unknown.
// @retail 0x192df0
long matchmaking_hopper_get_map_status(long index)
{
	long status = _hopper_map_status_unknown;

	if (index != NONE)
	{
		if (matchmaking_hopper_valid(index))
		{
			s_matchmaking_hopper *hopper = &g_matchmaking_hoppers[index];

			if (matchmaking_hopper_is_valid(hopper) && hopper->map_status == _hopper_map_status_unknown)
				matchmaking_hopper_check_maps(index);
			if (matchmaking_hopper_is_valid(hopper))
			{
				status = hopper->map_status;
				goto done;
			}
		}
		status = _hopper_map_status_invalid_hopper;
	}

done:
	return status;
}

/* Draws a whole number from lower up to the one before upper. */
static inline short random_range(dword *seed, short lower, short upper)
{
	return (short)(lower + ((random_next(seed) * (upper - lower)) >> 16));
}

// Draws a map and its game settings for the match host and returns true if it fills both outputs.
// A failed read or draw leaves both outputs unchanged. Missing maps get no weight and each
// available entry gets a weight from 1 to 1000. The draw casts the total plus one to a signed
// 16-bit limit, so totals above 32766 can distort the choice.
// @retail 0x192eb0
bool matchmaking_hopper_choose_map(long index, long *map_id, byte *settings)
{
	s_matchmaking_hopper_map_block block;
	long weights[k_hopper_map_limit];
	bool result = false;

	if (matchmaking_hopper_read_map_block(index, &block))
	{
		/* the weights of the maps that this machine has */
		long selected = NONE;
		long total = 0;
		long i;

		for (i = 0; i < block.map_count; i++)
		{
			long weight = 0;

			if (level_find_multiplayer_map(block.maps[i].map_id))
			{
				weight = block.maps[i].weight;
				if (weight < 1)
					weight = 1;
				else if (weight > k_greatest_hopper_map_weight)
					weight = k_greatest_hopper_map_weight;
			}
			total += weight;
			weights[i] = weight;
		}

		if (total > 0)
		{
			/* the first map at which their sum reaches a random number */
			long choice = random_range(&g_random_seeds->local_seed, 1, (short)(total + 1));
			long sum = 0;

			for (i = 0; i < block.map_count && selected == NONE; i++)
			{
				sum += weights[i];
				if (sum >= choice)
					selected = i;
			}

			if (selected >= 0 && selected < block.map_count)
			{
				*map_id = block.maps[selected].map_id;
				memcpy(settings, block.maps[selected].settings, sizeof(block.maps[selected].settings));
				result = true;
			}
		}
	}

	return result;
}

/* The maps by the numbers that their entries in the level catalog have */
enum e_multiplayer_map
{
	_multiplayer_map_cyclotron = 10,
	_multiplayer_map_midship = 20,
	_multiplayer_map_zanzibar = 30,
	_multiplayer_map_waterworks = 40,
	_multiplayer_map_lockout = 50,
	_multiplayer_map_burial_mounds = 60,
	_multiplayer_map_colossus = 70,
	_multiplayer_map_ascension = 80,
	_multiplayer_map_battle_creek = 100,
	_multiplayer_map_coagulation = 110,
	_multiplayer_map_headlong = 800
};

struct s_hopper_map_name
{
	long map_id;
	wchar_t name[k_hopper_map_name_length];
};

extern s_hopper_map_name const g_matchmaking_hopper_map_name_table[k_named_multiplayer_map_count] =
{
	{ _multiplayer_map_lockout, L"Lockout" },
	{ _multiplayer_map_midship, L"Midship" },
	{ _multiplayer_map_cyclotron, L"Cyclotron" },
	{ _multiplayer_map_zanzibar, L"Zanzibar" },
	{ _multiplayer_map_waterworks, L"Waterworks" },
	{ _multiplayer_map_ascension, L"Ascension" },
	{ _multiplayer_map_colossus, L"Colossus" },
	{ _multiplayer_map_burial_mounds, L"Burial Mounds" },
	{ _multiplayer_map_coagulation, L"Coagulation" },
	{ _multiplayer_map_battle_creek, L"Battle Creek" },
	{ _multiplayer_map_headlong, L"Headlong" },
};

/* A choice of the built-in list: the rules, the map and how often it is drawn in relation to the others */
struct s_hopper_default_map
{
	long preset; /* an e_matchmaking_preset */
	long map_id;
	long weight;
};

extern s_hopper_default_map const g_matchmaking_team_slayer_map_table[5] =
{
	{ _matchmaking_preset_team_slayer, _multiplayer_map_cyclotron, 8 },
	{ _matchmaking_preset_team_slayer, _multiplayer_map_waterworks, 4 },
	{ _matchmaking_preset_team_slayer, _multiplayer_map_lockout, 6 },
	{ _matchmaking_preset_team_slayer, _multiplayer_map_zanzibar, 1 },
	{ _matchmaking_preset_team_rockets, _multiplayer_map_cyclotron, 1 },
};
extern s_hopper_default_map const g_matchmaking_duel_map_table[6] =
{
	{ _matchmaking_preset_slayer_duel, _multiplayer_map_lockout, 16 },
	{ _matchmaking_preset_slayer_duel, _multiplayer_map_ascension, 12 },
	{ _matchmaking_preset_slayer_duel, _multiplayer_map_midship, 6 },
	{ _matchmaking_preset_rifle_duel, _multiplayer_map_lockout, 2 },
	{ _matchmaking_preset_sword_duel, _multiplayer_map_lockout, 1 },
	{ _matchmaking_preset_sword_duel, _multiplayer_map_midship, 1 },
};
extern s_hopper_default_map const g_matchmaking_solo_map_table[14] =
{
	{ _matchmaking_preset_rumble_slayer, _multiplayer_map_cyclotron, 16 },
	{ _matchmaking_preset_rumble_slayer, _multiplayer_map_lockout, 14 },
	{ _matchmaking_preset_rumble_slayer, _multiplayer_map_colossus, 12 },
	{ _matchmaking_preset_rumble_slayer, _multiplayer_map_ascension, 10 },
	{ _matchmaking_preset_rumble_slayer, _multiplayer_map_ascension, 3 },
	{ _matchmaking_preset_rumble_rockets, _multiplayer_map_lockout, 1 },
	{ _matchmaking_preset_rumble_shotguns, _multiplayer_map_lockout, 1 },
	{ _matchmaking_preset_rumble_shotguns, _multiplayer_map_midship, 1 },
	{ _matchmaking_preset_rumble_rockets, _multiplayer_map_cyclotron, 1 },
	{ _matchmaking_preset_rumble_rockets, _multiplayer_map_colossus, 1 },
	{ _matchmaking_preset_oddball, _multiplayer_map_lockout, 1 },
	{ _matchmaking_preset_oddball, _multiplayer_map_ascension, 1 },
	{ _matchmaking_preset_oddball, _multiplayer_map_ascension, 1 },
	{ _matchmaking_preset_crazy_king, _multiplayer_map_ascension, 1 },
};
extern s_hopper_default_map const g_matchmaking_small_team_map_table[24] =
{
	{ _matchmaking_preset_one_flag, _multiplayer_map_zanzibar, 10 },
	{ _matchmaking_preset_classic_flag, _multiplayer_map_colossus, 6 },
	{ _matchmaking_preset_rapid_assault, _multiplayer_map_burial_mounds, 5 },
	{ _matchmaking_preset_team_crazy_king, _multiplayer_map_ascension, 5 },
	{ _matchmaking_preset_minor_assault, _multiplayer_map_coagulation, 4 },
	{ _matchmaking_preset_teamball, _multiplayer_map_lockout, 3 },
	{ _matchmaking_preset_teamball, _multiplayer_map_colossus, 3 },
	{ _matchmaking_preset_assault, _multiplayer_map_zanzibar, 3 },
	{ _matchmaking_preset_minor_assault, _multiplayer_map_midship, 3 },
	{ _matchmaking_preset_three_plots, _multiplayer_map_midship, 3 },
	{ _matchmaking_preset_three_plots, _multiplayer_map_lockout, 3 },
	{ _matchmaking_preset_team_slayer, _multiplayer_map_cyclotron, 2 },
	{ _matchmaking_preset_team_slayer, _multiplayer_map_lockout, 2 },
	{ _matchmaking_preset_one_flag_fast, _multiplayer_map_cyclotron, 2 },
	{ _matchmaking_preset_one_flag_fast, _multiplayer_map_burial_mounds, 2 },
	{ _matchmaking_preset_classic_flag, _multiplayer_map_battle_creek, 2 },
	{ _matchmaking_preset_team_slayer, _multiplayer_map_colossus, 2 },
	{ _matchmaking_preset_classic_flag, _multiplayer_map_midship, 1 },
	{ _matchmaking_preset_shotgun_flag, _multiplayer_map_midship, 1 },
	{ _matchmaking_preset_one_flag_fast, _multiplayer_map_lockout, 1 },
	{ _matchmaking_preset_rapid_assault, _multiplayer_map_cyclotron, 1 },
	{ _matchmaking_preset_three_plots, _multiplayer_map_colossus, 1 },
	{ _matchmaking_preset_three_plots, _multiplayer_map_ascension, 1 },
	{ _matchmaking_preset_one_flag_fast, _multiplayer_map_ascension, 1 },
};
extern s_hopper_default_map const g_matchmaking_large_team_map_table[12] =
{
	{ _matchmaking_preset_one_flag, _multiplayer_map_headlong, 8 },
	{ _matchmaking_preset_assault, _multiplayer_map_headlong, 4 },
	{ _matchmaking_preset_one_flag, _multiplayer_map_zanzibar, 4 },
	{ _matchmaking_preset_one_flag, _multiplayer_map_waterworks, 3 },
	{ _matchmaking_preset_multi_flag, _multiplayer_map_waterworks, 3 },
	{ _matchmaking_preset_major_assault, _multiplayer_map_coagulation, 2 },
	{ _matchmaking_preset_land_grab, _multiplayer_map_zanzibar, 2 },
	{ _matchmaking_preset_land_grab, _multiplayer_map_headlong, 2 },
	{ _matchmaking_preset_multi_bomb, _multiplayer_map_waterworks, 1 },
	{ _matchmaking_preset_assault, _multiplayer_map_zanzibar, 1 },
	{ _matchmaking_preset_major_assault, _multiplayer_map_waterworks, 1 },
	{ _matchmaking_preset_land_grab, _multiplayer_map_colossus, 1 },
};

static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* Copies bytes like memcpy. This wrapper sets up the source first to match the original's code. */
static __forceinline void *copy_bytes(void *destination, void const *source, long size)
{
	return memcpy(destination, source, size);
}

/* Slots for which matchmaking_hopper_build_default_maps has a list, although matchmaking_hopper_build_default has
   no hopper for them. */
enum
{
	_spare_hopper_team_slayer_first = 11,
	_spare_hopper_team_slayer_second,
	_spare_hopper_solo_maps,
	_spare_hopper_small_team_maps,
	_spare_hopper_large_team_maps
};

/* the one choice of a slot without a list */
enum
{
	k_default_hopper_map_id = 30000,
	k_default_hopper_flag_score = 5
};

// Builds the weighted list of maps and game variants for a hopper slot. A slot without a list gets one game of
// capture the flag. matchmaking_hopper_file_initialize asks only for slots with a built-in hopper, 0 through 6,
// so the lists of the spare slots 11 to 15 and that single game never reach the built-in file.
// @retail 0x193010
void matchmaking_hopper_build_default_maps(s_matchmaking_hopper_map_block *block, long slot)
{
	s_hopper_default_map const *presets = NULL;
	long count = 0;
	memset(block, 0, sizeof(*block));
	if (slot == _default_hopper_duel)
	{
		presets = g_matchmaking_duel_map_table;
		count = (long)(sizeof(g_matchmaking_duel_map_table) / sizeof(g_matchmaking_duel_map_table[0]));
	}
	else if (slot == _default_hopper_solo || slot == _spare_hopper_solo_maps)
	{
		presets = g_matchmaking_solo_map_table;
		count = (long)(sizeof(g_matchmaking_solo_map_table) / sizeof(g_matchmaking_solo_map_table[0]));
	}
	else if (slot == _default_hopper_small_team || slot == _default_hopper_unrestricted_team ||
		slot == _spare_hopper_small_team_maps || slot == _default_hopper_small_whole_team)
	{
		presets = g_matchmaking_small_team_map_table;
		count = (long)(sizeof(g_matchmaking_small_team_map_table) / sizeof(g_matchmaking_small_team_map_table[0]));
	}
	else if (slot == _default_hopper_large_team || slot == _spare_hopper_large_team_maps ||
		slot == _default_hopper_large_whole_team)
	{
		presets = g_matchmaking_large_team_map_table;
		count = (long)(sizeof(g_matchmaking_large_team_map_table) / sizeof(g_matchmaking_large_team_map_table[0]));
	}
	else if (slot == _spare_hopper_team_slayer_first || slot == _spare_hopper_team_slayer_second)
	{
		presets = g_matchmaking_team_slayer_map_table;
		count = (long)(sizeof(g_matchmaking_team_slayer_map_table) / sizeof(g_matchmaking_team_slayer_map_table[0]));
	}
	if (presets)
	{
		block->map_count = count;
		for (long i = 0; i < count; i++)
		{
			s_matchmaking_hopper_map_entry *map = &block->maps[i];
			char name[sizeof(map->names[0])];
			memset(name, 0, sizeof(name));
			/* The lookup uses the cleared map ID before the preset supplies it. No name matches zero,
			   so the name stays blank in all nine languages. */
			for (dword j = 0; j < k_named_multiplayer_map_count; j++)
			{
				if (g_matchmaking_hopper_map_name_table[j].map_id == map->map_id)
				{
					memcpy(name, g_matchmaking_hopper_map_name_table[j].name, sizeof(name));
					break;
				}
			}
			map->map_id = presets[i].map_id;
			/* The destination of copy_bytes starts one name into its source. Copied from front to back, the
			   first name repeats in the other languages. */
			char *names = map->names[0];
			memcpy(names, name, sizeof(name));
			copy_bytes(names + sizeof(name), names, (k_language_count - 1) * sizeof(name));
			map->weight = presets[i].weight;

			/* After building the preset, the game turns off the tiebreaker and optional teams.
			   It also restores menu setting 0x0e to its default of zero. Its effect on play is unknown. */
			game_variant_build_matchmaking_preset(presets[i].preset, &map->variant);
			flags_set_bit(&map->variant.rule_flags, _variant_tiebreaker_bit, false);
			flags_set_bit(&map->variant.rule_flags, _variant_optional_team_bit, false);
			map->variant.menu_setting_0e = 0;
		}
	}
	else
	{
		block->maps[0].map_id = k_default_hopper_map_id;
		block->map_count = 1;
		game_variant_initialize_defaults(&block->maps[0].variant, _variant_defaults_capture_the_flag);
		block->maps[0].variant.score_limit = k_default_hopper_flag_score;
		flags_set_bit(&block->maps[0].variant.rule_flags, _variant_tiebreaker_bit, false);
	}
}

// Builds the whole built-in file. Its hoppers fill slots 0 through 6. Unused slots and their map blocks stay empty.
// @retail 0x1940d0
void matchmaking_hopper_file_initialize(s_matchmaking_hopper_file *hopper_file)
{
	// Taking the address here matches the original's code.
	(void)&hopper_file;
	s_matchmaking_hopper hopper;
	memset(hopper_file, 0, sizeof(*hopper_file));
	for (long i = 0; i < k_matchmaking_hopper_count; i++)
	{
		matchmaking_hopper_build_default((s_built_hopper *)&hopper, i);
		if (matchmaking_hopper_is_valid(&hopper))
		{
			hopper_file->hoppers[i] = hopper;
			matchmaking_hopper_build_default_maps(&hopper_file->blocks[i], i);
		}
	}
}

// Borrows memory from the texture cache for a whole hopper file, downloaded or built in. Returns NULL if the cache
// has no pages or the time runs out. The caller must give the block back with texture_cache_take_back_block.
// The first k_texture_cache_borrow_maximum_updates failures update the cache. Later ones check the time since the
// start and give up after k_texture_cache_borrow_timeout_seconds.
static __forceinline s_matchmaking_hopper_file *matchmaking_hopper_file_allocate(void)
{
	s_matchmaking_hopper_file *result = NULL;
	__int64 start = timing_read_timestamp_counter();
	if (g_texture_cache_physical_memory->page_count > 0)
	{
		long retries = 0;
		do
		{
			result = (s_matchmaking_hopper_file *)texture_cache_borrow_memory(sizeof(*result), 0, 0, 0);
			if (result)
				break;
			if (retries < k_texture_cache_borrow_maximum_updates)
			{
				retries++;
				texture_cache_update_frame();
				continue;
			}
			__int64 elapsed = timing_read_timestamp_counter() - start;
			if (elapsed < 0)
				elapsed = 0;
			if (!((real)timing_ticks_to_seconds(elapsed) < k_texture_cache_borrow_timeout_seconds))
				break;
			D3DDevice_KickPushBuffer();
			D3DDevice_IsBusy();
			SwitchToThread();
		}
		while (!result);
	}
	return result;
}

/* Returns how the request's last transfer ended. It is a helper of its own to match the original's code. */
static inline short pending_request_last_result(s_pending_request const *request)
{
	return request->last_result;
}

/* Unpacks the downloaded hopper list and returns true if it saves the list on the cache drive.
   The game checks the expected unpacked size before borrowing space from the texture cache. */
// @retail 0x194260
bool __stdcall matchmaking_hopper_file_received(s_pending_request *request)
{
	bool result = false;
	if (request->kind && (request->flags & _pending_request_has_data_flag) && pending_request_last_result(request) == _pending_message_result_succeeded)
	{
		byte *data = NULL;
		if (request->data && (dword)request->size > sizeof(s_online_file_header))
			data = (byte *)request->data + (long)sizeof(s_online_file_header);
		dword size = request->size - (long)sizeof(s_online_file_header);
		if (data && size > 0 && zlib_block_get_unpacked_size(data, size) == sizeof(s_matchmaking_hopper_file))
		{
			s_matchmaking_hopper_file *file = matchmaking_hopper_file_allocate();
			if (file)
			{
				long decompressed_size = 0;
				if (zlib_block_decompress(data, size, (byte *)file, &decompressed_size) &&
					matchmaking_hopper_file_write(file))
					result = true;
				texture_cache_take_back_block((long)file);
			}
		}
	}
	return result;
}

// Writes the built-in list to the cache drive after a failed download and returns true on success.
// @retail 0x194160
bool __stdcall matchmaking_hopper_file_set_defaults(s_pending_request *request)
{
	bool result = false;
	s_matchmaking_hopper_file *file = matchmaking_hopper_file_allocate();
	if (file)
	{
		matchmaking_hopper_file_initialize(file);
		if (matchmaking_hopper_file_write(file))
			result = true;
		texture_cache_take_back_block((long)file);
	}
	return result;
}

s_online_file_definition g_matchmaking_hopper_file_request =
{
	_online_storage_owner_game, g_matchmaking_hopper_download_filename, k_hopper_file_version, NULL,
	matchmaking_hopper_file_set_defaults, NULL, matchmaking_hopper_file_received
};
