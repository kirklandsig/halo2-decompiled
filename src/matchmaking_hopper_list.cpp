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
s_matchmaking_hopper_request g_matchmaking_hopper_request = { (dword)&g_matchmaking_hopper_file_request, 0, 4, 0, 0, NONE, { NONE, NONE, 0 }, NONE, 0, 0, 0x20000 };
s_matchmaking_hopper g_matchmaking_hoppers[16];

// Types 1 and 2 set limits for the whole game. Types 3 through 5 set limits per team.
// @retail 0x001932c0
long matchmaking_hopper_get_minimum_players(s_matchmaking_hopper* p)
{
	switch (p->type)
	{
	case 1:
		return p->players.minimum_count;
	case 2:
		return p->players.minimum_count;
	case 3:
		return p->teams.minimum_size * p->teams.count;
	case 4:
		return p->teams.minimum_size * p->teams.count;
	case 5:
		return p->teams.minimum_size * p->teams.count;
	default:
		__assume(0);
	}
}

// @retail 0x00193300
long matchmaking_hopper_get_player_capacity(s_matchmaking_hopper* p)
{
	switch (p->type)
	{
	case 1:
		return p->players.maximum_count;
	case 2:
		return p->players.maximum_count;
	case 3:
		break;
	case 4:
		break;
	case 5:
		break;
	default:
		__assume(0);
	}
	return p->teams.maximum_size * p->teams.count;
}

// Both team size limits are one for games without teams.
// @retail 0x00193340
long matchmaking_hopper_minimum_team_size(s_matchmaking_hopper* p)
{
	switch (p->type)
	{
	case 1:
		return 1;
	case 2:
		return 1;
	case 3:
		return p->teams.minimum_size;
	case 4:
		return p->teams.minimum_size;
	case 5:
		return p->teams.minimum_size;
	default:
		__assume(0);
	}
}

// @retail 0x00193370
long matchmaking_hopper_maximum_team_size(s_matchmaking_hopper* p)
{
	switch (p->type)
	{
	case 1:
		return 1;
	case 2:
		return 1;
	case 3:
		return p->teams.maximum_size;
	case 4:
		return p->teams.maximum_size;
	case 5:
		return p->teams.maximum_size;
	default:
		__assume(0);
	}
}

// A party forms a team of its own in type 5 and optionally in type 4. Both limits are zero
// when the hopper has no such teams.
// @retail 0x001933a0
long matchmaking_hopper_maximum_party_team(s_matchmaking_hopper* p)
{
	long result = 0;
	if (p->type == 5)
	{
		result = p->teams.maximum_size;
	}
	else if (p->type == 4 && p->teams.party_team_limits)
	{
		result = p->teams.party_team_maximum;
	}
	return result;
}

// @retail 0x001933d0
long matchmaking_hopper_minimum_party_team(s_matchmaking_hopper* p)
{
	long result = 0;
	if (p->type == 5)
	{
		result = p->teams.minimum_size;
	}
	else if (p->type == 4 && p->teams.party_team_limits)
	{
		result = p->teams.party_team_minimum;
	}
	return result;
}

// Type 3 uses a flag to allow a difference of one player. Types 4 and 5 store the allowed difference.
// @retail 0x00193400
long matchmaking_hopper_get_maximum_imbalance(s_matchmaking_hopper* p)
{
	long result = 0;
	switch (p->type)
	{
	case 1:
		break;
	case 2:
		break;
	case 3:
		if (*(byte*)&p->teams.maximum_imbalance)
		{
			result = 1;
		}
		break;
	case 4:
		result = p->teams.maximum_imbalance;
		break;
	case 5:
		result = p->teams.maximum_imbalance;
		break;
	default:
		__assume(0);
	}
	return result;
}

// Games without teams report NONE for the team count.
// @retail 0x00193440
long matchmaking_hopper_get_team_count(s_matchmaking_hopper* p)
{
	long result = NONE;
	switch (p->type)
	{
	case 1:
		break;
	case 2:
		break;
	case 3:
		result = p->teams.count;
		break;
	case 4:
		result = p->teams.count;
		break;
	case 5:
		result = p->teams.count;
		break;
	default:
		__assume(0);
	}
	return result;
}

// @retail 0x00193470
bool matchmaking_hopper_is_party_limited(s_matchmaking_hopper* p)
{
	return p->type == 5 || p->type == 2 || p->type == 4;
}

// In these hoppers one party can fill the entire game.
// @retail 0x00193490
bool matchmaking_hopper_allows_any_party(s_matchmaking_hopper* p)
{
	return p->type == 1 || p->type == 3;
}

// @retail 0x001934b0
bool matchmaking_hopper_has_teams(s_matchmaking_hopper* p)
{
	return p->type == 5 || p->type == 3 || p->type == 4;
}

// @retail 0x001934d0
bool matchmaking_hopper_has_party_teams(s_matchmaking_hopper* p)
{
	return (p->type == 4 && p->teams.party_team_limits) || p->type == 5;
}

// The count parameter is a rating from 0 to 127. The search works down from that rating while
// the upper limit of the next lower rating still includes it.
// @retail 0x1931a0
long matchmaking_hopper_lowest_matched_rating(long count, s_matchmaking_hopper *p)
{
	long index = count;

	while (index > 0)
	{
		long value = p->highest_matched_rating[index - 1];

		if (value < count)
			break;
		index--;
	}
	return index;
}

// The place parameter is the player count. Only a new high in player count restarts the host's
// delay timer. The delay is in milliseconds, with zero for a full game and 0x7fffffff for a
// count outside the hopper's limits.
// @retail 0x1931d0
long matchmaking_hopper_get_start_delay(s_matchmaking_hopper *p, long place)
{
	long last = matchmaking_hopper_get_player_capacity(p);
	long first = matchmaking_hopper_get_minimum_players(p);

	if (place < first || place > last)
		return 0x7fffffff;
	if (place == last)
		return 0;
	return p->start_delays[place - 1];
}

// Type 2 admits solo players only. Type 4 sets a separate party cap and type 5 caps a party at one team.
// @retail 0x193250
long matchmaking_hopper_maximum_party_size(s_matchmaking_hopper *p)
{
	switch (p->type)
	{
	case 1:
		goto upper_place;
	case 2:
		return 1;
	case 3:
		goto upper_place;
	case 4:
		return p->teams.maximum_party_size;
	case 5:
		return p->teams.maximum_size;
	default:
		__assume(0);
	}
upper_place:
	return matchmaking_hopper_get_player_capacity(p);
}

__declspec(noinline) bool matchmaking_hopper_is_valid(s_matchmaking_hopper *p);

// A hopper must pass the shared checks before the game reads the limits specific to its type.
// @retail 0x1934f0
bool matchmaking_hopper_is_valid(s_matchmaking_hopper *p)
{
	if (!matchmaking_hopper_verify_common(p))
	{
		return false;
	}
	switch (p->type)
	{
	case 1:
		return matchmaking_hopper_verify_players(p);
	case 2:
		return matchmaking_hopper_verify_players(p);
	case 4:
		return matchmaking_hopper_verify_teams_party_limits(p);
	case 3:
		return matchmaking_hopper_verify_teams(p);
	case 5:
		return matchmaking_hopper_verify_teams_party_of_team(p);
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

/* Each map entry occupies 0x37c bytes and pairs a map with the rules to play on it. */
struct s_matchmaking_hopper_map_entry
{
	long unknown000;
	long map_id;
	char names[9][64];  /* Each language has room for 32 UTF-16 code units. */
	long weight;
	byte settings[0x130];
};

struct s_matchmaking_hopper_map_block
{
	byte unknown0000[0x44];
	long map_count;
	s_matchmaking_hopper_map_entry maps[100];
};

/* The file starts with all 16 hopper descriptions, followed by one fixed block per hopper. */
struct s_matchmaking_hopper_file
{
	s_matchmaking_hopper hoppers[16];
	s_matchmaking_hopper_map_block blocks[16];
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

// The menu reads the hopper name and description in the current language. Its UTF-16 buffers
// hold 16 and 128 code units respectively.
// @retail 0x1944c0
bool matchmaking_hopper_get_name(long index, word *name)
{
	bool result = false;

	if (matchmaking_hopper_valid(index))
	{
		utf8_string_to_utf16_string(g_matchmaking_hoppers[index].names[get_current_language()], name, 0x10);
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
		utf8_string_to_utf16_string(g_matchmaking_hoppers[index].descriptions[get_current_language()], description, 0x80);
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
			s_matchmaking_hopper *variant = &g_matchmaking_hoppers[index];

			if (matchmaking_hopper_is_valid(variant) && variant->map_status == 0)
				matchmaking_hopper_check_maps(index);
			if (matchmaking_hopper_is_valid(variant))
			{
				status = variant->map_status;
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
	long weights[100];
	bool result = false;

	if (matchmaking_hopper_read_map_block(index, &block))
	{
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
				else if (weight > 1000)
					weight = 1000;
			}
			total += weight;
			weights[i] = weight;
		}

		if (total > 0)
		{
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

struct s_hopper_map_name
{
    long map_id;
    char name[64];
};

extern s_hopper_map_name const g_matchmaking_hopper_map_name_table[11] = {
    { 50, { 76, 0, 111, 0, 99, 0, 107, 0, 111, 0, 117, 0, 116, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 20, { 77, 0, 105, 0, 100, 0, 115, 0, 104, 0, 105, 0, 112, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 10, { 67, 0, 121, 0, 99, 0, 108, 0, 111, 0, 116, 0, 114, 0, 111, 0, 110, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 30, { 90, 0, 97, 0, 110, 0, 122, 0, 105, 0, 98, 0, 97, 0, 114, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 40, { 87, 0, 97, 0, 116, 0, 101, 0, 114, 0, 119, 0, 111, 0, 114, 0, 107, 0, 115, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 80, { 65, 0, 115, 0, 99, 0, 101, 0, 110, 0, 115, 0, 105, 0, 111, 0, 110, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 70, { 67, 0, 111, 0, 108, 0, 111, 0, 115, 0, 115, 0, 117, 0, 115, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 60, { 66, 0, 117, 0, 114, 0, 105, 0, 97, 0, 108, 0, 32, 0, 77, 0, 111, 0, 117, 0, 110, 0, 100, 0, 115, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 110, { 67, 0, 111, 0, 97, 0, 103, 0, 117, 0, 108, 0, 97, 0, 116, 0, 105, 0, 111, 0, 110, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 100, { 66, 0, 97, 0, 116, 0, 116, 0, 108, 0, 101, 0, 32, 0, 67, 0, 114, 0, 101, 0, 101, 0, 107, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 800, { 72, 0, 101, 0, 97, 0, 100, 0, 108, 0, 111, 0, 110, 0, 103, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
};

struct s_hopper_default_map { long preset; long map_id; long weight; };

/* Slots 11 and 12 share the team slayer presets. Slot 2 uses the duel presets. */
extern s_hopper_default_map const g_matchmaking_team_slayer_map_table[5] = {
    { 2, 10, 8 },
    { 2, 40, 4 },
    { 2, 50, 6 },
    { 2, 30, 1 },
    { 4, 10, 1 },
};
extern s_hopper_default_map const g_matchmaking_duel_map_table[6] = {
    { 0, 50, 16 },
    { 0, 80, 12 },
    { 0, 20, 6 },
    { 7, 50, 2 },
    { 9, 50, 1 },
    { 9, 20, 1 },
};
extern s_hopper_default_map const g_matchmaking_solo_map_table[14] = {
    { 1, 10, 16 },
    { 1, 50, 14 },
    { 1, 70, 12 },
    { 1, 80, 10 },
    { 1, 80, 3 },
    { 3, 50, 1 },
    { 5, 50, 1 },
    { 5, 20, 1 },
    { 3, 10, 1 },
    { 3, 70, 1 },
    { 24, 50, 1 },
    { 24, 80, 1 },
    { 24, 80, 1 },
    { 22, 80, 1 },
};
extern s_hopper_default_map const g_matchmaking_small_team_map_table[24] = {
    { 15, 30, 10 },
    { 13, 70, 6 },
    { 19, 60, 5 },
    { 23, 80, 5 },
    { 21, 110, 4 },
    { 25, 50, 3 },
    { 25, 70, 3 },
    { 18, 30, 3 },
    { 21, 20, 3 },
    { 26, 20, 3 },
    { 26, 50, 3 },
    { 2, 10, 2 },
    { 2, 50, 2 },
    { 16, 10, 2 },
    { 16, 60, 2 },
    { 13, 100, 2 },
    { 2, 70, 2 },
    { 13, 20, 1 },
    { 14, 20, 1 },
    { 16, 50, 1 },
    { 19, 10, 1 },
    { 26, 70, 1 },
    { 26, 80, 1 },
    { 16, 80, 1 },
};
extern s_hopper_default_map const g_matchmaking_large_team_map_table[12] = {
    { 15, 800, 8 },
    { 18, 800, 4 },
    { 15, 30, 4 },
    { 15, 40, 3 },
    { 12, 40, 3 },
    { 20, 110, 2 },
    { 27, 30, 2 },
    { 27, 800, 2 },
    { 17, 40, 1 },
    { 18, 30, 1 },
    { 20, 40, 1 },
    { 27, 70, 1 },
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

// Here type is the hopper slot. It selects a list of weighted map and rule combinations.
// Slots without a list get one game of Capture the Flag with a score limit of five.
// @retail 0x193010
void matchmaking_hopper_build_default_maps(s_matchmaking_hopper_map_block *block, long type)
{
    s_hopper_default_map const *presets = NULL;
    long count = 0;
    memset(block, 0, sizeof(*block));
    if (type == 2)
    {
        presets = g_matchmaking_duel_map_table;
        count = 6;
    }
    else if (type == 0 || type == 13)
    {
        presets = g_matchmaking_solo_map_table;
        count = 14;
    }
    else if (type == 1 || type == 6 || type == 14 || type == 4)
    {
        presets = g_matchmaking_small_team_map_table;
        count = 24;
    }
    else if (type == 3 || type == 15 || type == 5)
    {
        presets = g_matchmaking_large_team_map_table;
        count = 12;
    }
    else if (type == 11 || type == 12)
    {
        presets = g_matchmaking_team_slayer_map_table;
        count = 5;
    }
    if (presets)
    {
    block->map_count = count;
    for (long i = 0; i < count; i++)
    {
        s_matchmaking_hopper_map_entry *map = &block->maps[i];
        char name[64];
        memset(name, 0, sizeof(name));
        /* The lookup uses the cleared map ID before the preset supplies it. No name matches zero,
           so the name stays blank in all nine languages. */
        for (dword j = 0; j < 11; j++)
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
        copy_bytes(names + sizeof(name), names, 8 * sizeof(name));
        map->weight = presets[i].weight;
        game_variant_build_matchmaking_preset(presets[i].preset, (s_game_variant *)map->settings);
        /* Matchmaking presets disable the tiebreaker and the option to play without a team. */
        flags_set_bit((dword *)(map->settings + 0x48), 4, false);
        flags_set_bit((dword *)(map->settings + 0x48), 5, false);
        *(long *)(map->settings + 0x58) = 0;
    }
    }
    else
    {
    block->maps[0].map_id = 30000;
    block->map_count = 1;
    game_variant_initialize_defaults((s_game_variant *)block->maps[0].settings, _variant_defaults_capture_the_flag);
    *(long *)(block->maps[0].settings + 0x50) = 5;
    flags_set_bit((dword *)(block->maps[0].settings + 0x48), 4, false);
    }
}

// The built-in list fills slots 0 through 6. Unused slots and their map blocks stay empty.
// @retail 0x1940d0
void matchmaking_hopper_file_initialize(s_matchmaking_hopper_file *hopper_file)
{
	(void)&hopper_file;
	s_matchmaking_hopper variant;
	memset(hopper_file, 0, sizeof(*hopper_file));
	for (long i = 0; i < 16; i++)
	{
		matchmaking_hopper_build_default((s_built_variant *)&variant, i);
		if (matchmaking_hopper_is_valid(&variant))
		{
			hopper_file->hoppers[i] = variant;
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
