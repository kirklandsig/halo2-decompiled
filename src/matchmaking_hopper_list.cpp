// @flags /O2 /Gr /arch:SSE
// Each matchmaking hopper defines who can play together, when a match can start and which maps
// and game variants the host can choose. The game caches the downloaded list or builds one from presets.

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
#include "timing_counters_and_fixups.h"
#include "zlib_block_compress.h"
#include "zlib_block_decompress.h"

extern struct s_hopper_file_request_definition g_matchmaking_hopper_file_request;
/* The request starts with a pending message header. Kind 4 borrows up to 128 KB for the download. */
enum { k_hopper_download_capacity = 0x20000 };
s_matchmaking_hopper_request g_matchmaking_hopper_request = { (dword)&g_matchmaking_hopper_file_request, 0, 4, 0, 0, NONE, { NONE, NONE, 0 }, NONE, 0, 0, k_hopper_download_capacity };
s_matchmaking_hopper g_matchmaking_hoppers[k_matchmaking_hopper_count];

// Hoppers for players set limits for the whole game, hoppers for teams set them per team.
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

// Both team size limits are one for games without teams.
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

// The size of a party that forms a team of its own. Both limits are zero when the hopper has no such teams.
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

// The greatest difference in size between the teams. Without party limits a flag allows one player.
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
		if (*(byte*)&hopper->teams.maximum_imbalance)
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

// Games without teams report NONE for the team count.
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

// @retail 0x00193470
bool matchmaking_hopper_is_party_limited(s_matchmaking_hopper *hopper)
{
	return hopper->type == _matchmaking_hopper_type_teams_party_of_team || hopper->type == _matchmaking_hopper_type_players_alone || hopper->type == _matchmaking_hopper_type_teams_party_limits;
}

// In these hoppers one party can fill the entire game.
// @retail 0x00193490
bool matchmaking_hopper_allows_any_party(s_matchmaking_hopper *hopper)
{
	return hopper->type == _matchmaking_hopper_type_players || hopper->type == _matchmaking_hopper_type_teams;
}

// @retail 0x001934b0
bool matchmaking_hopper_has_teams(s_matchmaking_hopper *hopper)
{
	return hopper->type == _matchmaking_hopper_type_teams_party_of_team || hopper->type == _matchmaking_hopper_type_teams || hopper->type == _matchmaking_hopper_type_teams_party_limits;
}

// @retail 0x001934d0
bool matchmaking_hopper_has_party_teams(s_matchmaking_hopper *hopper)
{
	return (hopper->type == _matchmaking_hopper_type_teams_party_limits && hopper->teams.party_team_limits) || hopper->type == _matchmaking_hopper_type_teams_party_of_team;
}

// The lowest rating that can meet a player with this one, from 0 to 127. The search works down while
// the upper limit of the next lower rating still includes it.
// @retail 0x1931a0
long matchmaking_hopper_lowest_matched_rating(long rating, s_matchmaking_hopper *hopper)
{
	long lowest = rating;

	while (lowest > 0)
	{
		long highest_matched = hopper->highest_matched_rating[lowest - 1];

		if (highest_matched < rating)
			break;
		lowest--;
	}
	return lowest;
}

/* a delay for a number of players that cannot start a game */
#define k_hopper_never_starts 0x7fffffff

// How long the host waits for more players, in milliseconds: not at all in a full game. Only a new high in player
// count restarts the host's timer.
// @retail 0x1931d0
long matchmaking_hopper_get_start_delay(s_matchmaking_hopper *hopper, long player_count)
{
	long capacity = matchmaking_hopper_get_player_capacity(hopper);
	long minimum = matchmaking_hopper_get_minimum_players(hopper);

	if (player_count < minimum || player_count > capacity)
		return k_hopper_never_starts;
	if (player_count == capacity)
		return 0;
	return hopper->start_delays[player_count - 1];
}

// The largest party that may join: a full game, one player, a set limit or a team.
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

// A hopper must pass the shared checks before the game reads the limits specific to its type.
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

// @retail 0x192db0
bool matchmaking_hopper_index_is_valid(long index)
{
	return matchmaking_hopper_valid(index);
}

// @retail 0x193f50
bool matchmaking_is_available(void)
{
	return matchmaking_hoppers_available();
}

/* State 1 includes time in the queue. The optional progress value runs from zero to one. */
// @retail 0x193f70
bool matchmaking_hopper_file_is_downloading(real *progress)
{
	bool result = false;

	if (g_matchmaking_hopper_request.count && g_matchmaking_hopper_request.state == 1)
	{
		result = true;
		if (progress)
		{
			pending_message_request_get_progress((s_pending_message_header *)&g_matchmaking_hopper_request, progress);
		}
	}
	return result;
}

// The menu compares this threshold with the controller's access level. An invalid hopper returns zero.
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

// This flag lets the menu list a hopper even when the player's access level is too low.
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
char const *g_matchmaking_hopper_descriptions_path = g_matchmaking_hopper_descriptions_path_literal;

// The cache drive holds the hopper descriptions and map lists in multiplayer_hopper.dat.
// @retail 0x193fa0
void matchmaking_hopper_file_get_reference(s_file_location *file)
{
	memset(file, 0, sizeof(*file));
	file->signature = FILE_REFERENCE_SIGNATURE;
	file->location = NONE;
	file_path_append_name(file->path, "n:\\");
	if (file->flags & 1)
	{
		file_path_string_cut_last_part(file->path);
	}
	file_path_append_name(file->path, g_matchmaking_hopper_filename);
	file->flags |= 1;
}

enum
{
	k_hopper_map_limit = 100,
	k_hopper_map_name_length = 32,
	k_named_multiplayer_map_count = 11,
	k_greatest_hopper_map_weight = 1000
};

/* A map with the rules to play on it (s_game_variant), and how often it is drawn in relation to the others */
struct s_matchmaking_hopper_map_entry
{
	long unknown000;
	long map_id;
	char names[k_matchmaking_hopper_language_count][k_hopper_map_name_length * sizeof(wchar_t)];
	long weight;
	byte settings[sizeof(s_game_variant)];
};
CHECK_SIZE(s_matchmaking_hopper_map_entry, 0x37c);

struct s_matchmaking_hopper_map_block
{
	byte unknown0000[0x44];
	long map_count;
	s_matchmaking_hopper_map_entry maps[k_hopper_map_limit];
};
CHECK_SIZE(s_matchmaking_hopper_map_block, k_matchmaking_hopper_map_block_size);

/* The file starts with all 16 hopper descriptions, followed by one fixed block per hopper. */
struct s_matchmaking_hopper_file
{
	s_matchmaking_hopper hoppers[k_matchmaking_hopper_count];
	s_matchmaking_hopper_map_block blocks[k_matchmaking_hopper_count];
};

/* The size comes before the buffer to match the original's code. */
PRIVATE inline bool file_write_sized(s_file_location *file, dword size, void const *buffer)
{
	return file_ref_write(file, size, buffer);
}

// A successful write replaces the in-memory list. If opening or writing the new file fails,
// the game deletes it and keeps the old list in memory.
// @retail 0x193ff0
bool matchmaking_hopper_file_write(s_matchmaking_hopper_file *hopper_file)
{
	bool result = false;
	s_file_location file;

	matchmaking_hopper_file_get_reference(&file);
	if (file_ref_create_on_disk(&file))
	{
		dword error;

		if (file_ref_open(&file, 2, &error))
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

// Only the hopper descriptions stay in memory. The caller must supply a slot from 0 to 15
// to locate the corresponding map block on disk.
// @retail 0x1943d0
bool matchmaking_hopper_read_map_block(long index, s_matchmaking_hopper_map_block *block)
{
	bool result = false;

	if (matchmaking_hoppers_available() && matchmaking_hopper_is_valid(&g_matchmaking_hoppers[index]))
	{
		s_file_location file;
		dword error;

		matchmaking_hopper_file_get_reference(&file);
		if (file_ref_open(&file, 1, &error))
		{
			if (file_ref_seek(&file, sizeof(g_matchmaking_hoppers) + index * sizeof(s_matchmaking_hopper_map_block), true) &&
				file_ref_read(&file, sizeof(*block), block, true))
			{
				result = true;
			}
			file_ref_close(&file);
		}
	}

	return result;
}

/* the room for a name and a description in the menus */
enum
{
	k_hopper_shown_name_length = 0x10,
	k_hopper_shown_description_length = 0x80
};

// The menu reads the hopper name and description in the current language.
// @retail 0x1944c0
bool matchmaking_hopper_get_name(long index, word *name)
{
	bool result = false;

	if (matchmaking_hopper_valid(index))
	{
		utf8_string_to_utf16_string(g_matchmaking_hoppers[index].names[get_current_language()], name, k_hopper_shown_name_length);
		result = true;
	}
	return result;
}

// @retail 0x194540
bool matchmaking_hopper_get_description(long index, word *description)
{
	bool result = false;

	if (matchmaking_hopper_valid(index))
	{
		utf8_string_to_utf16_string(g_matchmaking_hoppers[index].descriptions[get_current_language()], description, k_hopper_shown_description_length);
		result = true;
	}
	return result;
}

// The cached status is 0 before a check, 1 if every map is present and 2 if a map is missing
// or the map block cannot be read.
// @retail 0x194660
long matchmaking_hopper_check_maps(long index)
{
	s_matchmaking_hopper_map_block block;
	long status = 0;

	if (matchmaking_hoppers_available())
	{
		if (matchmaking_hopper_read_map_block(index, &block))
		{
			status = 1;
			for (long i = 0; i < block.map_count; i++)
			{
				if (!level_find_multiplayer_map(block.maps[i].map_id))
					status = 2;
			}
		}
		else
		{
			status = 2;
		}
	}

	g_matchmaking_hoppers[index].map_status = status;
	return status;
}

// The first query checks the maps. An index of NONE returns 0. Other invalid choices return 3.
// @retail 0x192df0
long matchmaking_hopper_get_map_status(long index)
{
	long status = 0;

	if (index != NONE)
	{
		if (matchmaking_hopper_valid(index))
		{
			s_matchmaking_hopper *hopper = &g_matchmaking_hoppers[index];

			if (matchmaking_hopper_is_valid(hopper) && hopper->map_status == 0)
				matchmaking_hopper_check_maps(index);
			if (matchmaking_hopper_is_valid(hopper))
			{
				status = hopper->map_status;
				goto done;
			}
		}
		status = 3;
	}

done:
	return status;
}

static inline short random_range(dword *seed, short lower, short upper)
{
	return (short)(lower + ((random_next(seed) * (upper - lower)) >> 16));
}

// The host draws a map and its game settings together. Missing maps get no weight and each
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
			long choice = random_range(&g_random_seeds->seed, 1, (short)(total + 1));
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

/* This wrapper sets up the source first to match the original's code. */
static __forceinline void *copy_bytes(void *destination, void const *source, long size)
{
	return memcpy(destination, source, size);
}

/* Rules that the built-in list turns off: bits of s_game_variant::rule_flags (e_variant_rule_bit in
   game_variant_fields.cpp) */
enum
{
	_variant_tiebreaker_bit = 4,
	_variant_optional_team_bit = 5
};

/* the one choice of a slot without a list */
enum
{
	k_default_hopper_map_id = 30000,
	k_default_hopper_flag_score = 5
};

// Chooses the maps and rules of the hopper in a slot by a list of weighted combinations. The built-in hoppers fill
// slots 0 to 6 only; the lists for slots 11 to 15 stay unused. A slot without a list gets one game of capture the
// flag.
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
	else if (slot == _default_hopper_solo || slot == 13)
	{
		presets = g_matchmaking_solo_map_table;
		count = (long)(sizeof(g_matchmaking_solo_map_table) / sizeof(g_matchmaking_solo_map_table[0]));
	}
	else if (slot == _default_hopper_small_team || slot == _default_hopper_unrestricted_team || slot == 14 || slot == _default_hopper_small_whole_team)
	{
		presets = g_matchmaking_small_team_map_table;
		count = (long)(sizeof(g_matchmaking_small_team_map_table) / sizeof(g_matchmaking_small_team_map_table[0]));
	}
	else if (slot == _default_hopper_large_team || slot == 15 || slot == _default_hopper_large_whole_team)
	{
		presets = g_matchmaking_large_team_map_table;
		count = (long)(sizeof(g_matchmaking_large_team_map_table) / sizeof(g_matchmaking_large_team_map_table[0]));
	}
	else if (slot == 11 || slot == 12)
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
			char *names = map->names[0];
			memcpy(names, name, sizeof(name));
			copy_bytes(names + sizeof(name), names, (k_matchmaking_hopper_language_count - 1) * sizeof(name));
			map->weight = presets[i].weight;
			game_variant_build_matchmaking_preset(presets[i].preset, (s_game_variant *)map->settings);
			flags_set_bit(&((s_game_variant *)map->settings)->rule_flags, _variant_tiebreaker_bit, false);
			flags_set_bit(&((s_game_variant *)map->settings)->rule_flags, _variant_optional_team_bit, false);
			((s_game_variant *)map->settings)->unknown58 = 0;
		}
	}
	else
	{
		block->maps[0].map_id = k_default_hopper_map_id;
		block->map_count = 1;
		game_variant_initialize_defaults((s_game_variant *)block->maps[0].settings, _variant_defaults_capture_the_flag);
		((s_game_variant *)block->maps[0].settings)->score_limit = k_default_hopper_flag_score;
		flags_set_bit(&((s_game_variant *)block->maps[0].settings)->rule_flags, _variant_tiebreaker_bit, false);
	}
}

// The built-in list fills slots 0 through 6. Unused slots and their map blocks stay empty.
// @retail 0x1940d0
void matchmaking_hopper_file_initialize(s_matchmaking_hopper_file *hopper_file)
{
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

extern s_page_cache_allocator *g_texture_cache_physical_memory;

#include "texture_cache_allocation_retry.h"

// The uncompressed file borrows space from the texture cache. After 90 cache updates, retries
// continue only until one second has passed since the first attempt.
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
			if (retries < 90)
			{
				retries++;
				texture_cache_update_frame();
				continue;
			}
			__int64 elapsed = timing_read_timestamp_counter() - start;
			if (elapsed < 0)
				elapsed = 0;
			if (!((real)timing_ticks_to_seconds(elapsed) < 1.0f))
				break;
			D3DDevice_KickPushBuffer();
			D3DDevice_IsBusy();
			SwitchToThread();
		}
		while (!result);
	}
	return result;
}

/* pending_message_request_finish stores the result in the upper 16 bits of last_operation_and_result. */
static inline short pending_request_last_result(s_pending_message_header const *header)
{
	return ((short const *)&header->last_operation_and_result)[1];
}

/* The compressed list follows a 16-byte header. The game checks the expected size before borrowing
   space to unpack and save it. */
// @retail 0x194260
bool __stdcall game_variants_received(s_pending_message_header *header)
{
	bool result = false;
	if (header->kind && (header->flags & 2) && pending_request_last_result(header) == 1)
	{
		byte *data = NULL;
		if (header->data && (dword)header->size > 16)
			data = (byte *)header->data + 16;
		dword size = header->size - 16;
		if (data && size > 0 && zlib_block_get_unpacked_size(data, size) == sizeof(s_matchmaking_hopper_file))
		{
			s_matchmaking_hopper_file *file = matchmaking_hopper_file_allocate();
			if (file)
			{
				long decompressed_size = 0;
				if (zlib_block_decompress(data, size, (byte *)file, &decompressed_size) && matchmaking_hopper_file_write(file))
					result = true;
				texture_cache_take_back_block((long)file);
			}
		}
	}
	return result;
}

// If the download fails, the request can still supply the built-in list through the same cache file.
// @retail 0x194160
bool __stdcall game_variants_retry(s_pending_message_header *header)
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

struct s_hopper_file_request_definition
{
	long unknown00;
	const wchar_t *filename;
	long version;
	struct
	{
		long unknown00;
		bool (__stdcall *handler)(s_pending_message_header *header);
	} handlers[2];
};

s_hopper_file_request_definition g_matchmaking_hopper_file_request =
{
	0, g_matchmaking_hopper_download_filename, 4,
	{ { 0, game_variants_retry }, { 0, game_variants_received } }
};
