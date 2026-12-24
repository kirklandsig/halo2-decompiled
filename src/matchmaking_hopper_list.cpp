// @flags /O2 /Gr /arch:SSE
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

extern wchar_t const g_matchmaking_hopper_download_filename[];
extern char const g_matchmaking_hopper_descriptions_path_literal[];
extern char const g_matchmaking_hopper_cache_filename[];

extern struct s_hopper_file_request_definition g_matchmaking_hopper_file_request;
/* retail's data at g_matchmaking_hopper_request (docs/online_logon_finish.md, Data) */
s_game_variant_globals g_matchmaking_hopper_request = { (dword)&g_matchmaking_hopper_file_request, 0, 4, 0, 0, NONE, { NONE, NONE, 0 }, NONE, 0, 0, 0x20000 };
s_surface_description g_matchmaking_hoppers[16];
// Gets the fewest players a game of the hopper needs.
// @retail 0x001932c0
long matchmaking_hopper_get_minimum_players(s_surface_description* p)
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

// Gets the most players a game of the hopper can hold.
// @retail 0x00193300
long matchmaking_hopper_get_player_capacity(s_surface_description* p)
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

// Gets the fewest players in a team of the hopper, or 1 if it has no teams.
// @retail 0x00193340
long matchmaking_hopper_minimum_team_size(s_surface_description* p)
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

// Gets the most players in a team of the hopper, or 1 if it has no teams.
// @retail 0x00193370
long matchmaking_hopper_maximum_team_size(s_surface_description* p)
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

// Gets the size of the largest party that makes up a team of its own, or 0 if the hopper has no such teams.
// @retail 0x001933a0
long matchmaking_hopper_maximum_party_team(s_surface_description* p)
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

// Gets the size of the smallest party that makes up a team of its own, or 0 if the hopper has no such teams.
// @retail 0x001933d0
long matchmaking_hopper_minimum_party_team(s_surface_description* p)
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

// Gets by how many players the teams of the hopper may differ.
// @retail 0x00193400
long matchmaking_hopper_get_maximum_imbalance(s_surface_description* p)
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

// Gets how many teams a game of the hopper has, or NONE if it has no teams.
// @retail 0x00193440
long matchmaking_hopper_get_team_count(s_surface_description* p)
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
// Tells whether the hopper limits how big a party may enter it.
// @retail 0x00193470
bool matchmaking_hopper_is_party_limited(s_surface_description* p)
{
	return p->type == 5 || p->type == 2 || p->type == 4;
}

// Tells whether a party of any size, up to the whole game, may enter the hopper.
// @retail 0x00193490
bool matchmaking_hopper_allows_any_party(s_surface_description* p)
{
	return p->type == 1 || p->type == 3;
}

// Tells whether the hopper matches teams, not single players.
// @retail 0x001934b0
bool matchmaking_hopper_has_teams(s_surface_description* p)
{
	return p->type == 5 || p->type == 3 || p->type == 4;
}

// Tells whether a party in the hopper can make up a team of its own.
// @retail 0x001934d0
bool matchmaking_hopper_has_party_teams(s_surface_description* p)
{
	return (p->type == 4 && p->teams.party_team_limits) || p->type == 5;
}

// Finds the lowest rating that the hopper still matches with the given one.
// @retail 0x1931a0
long matchmaking_hopper_lowest_matched_rating(long count, s_surface_description *p)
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

// Gets how long to wait before starting a game with this many players; none when it is full.
// @retail 0x1931d0
long matchmaking_hopper_get_start_delay(s_surface_description *p, long place)
{
	long last = matchmaking_hopper_get_player_capacity(p);
	long first = matchmaking_hopper_get_minimum_players(p);

	if (place < first || place > last)
		return 0x7fffffff;
	if (place == last)
		return 0;
	return p->start_delays[place - 1];
}

// Gets the most players a party may have to enter the hopper.
// @retail 0x193250
long matchmaking_hopper_maximum_party_size(s_surface_description *p)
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

bool matchmaking_hopper_verify_common(s_surface_description *p);
byte matchmaking_hopper_verify_players(s_surface_description *p);
byte matchmaking_hopper_verify_teams_party_limits(s_surface_description *p);
byte matchmaking_hopper_verify_teams(s_surface_description *p);
byte matchmaking_hopper_verify_teams_party_of_team(s_surface_description *p);
__declspec(noinline) bool matchmaking_hopper_is_valid(s_surface_description *p);

// Checks the hopper's common values and the limits of its type.
// @retail 0x1934f0
bool matchmaking_hopper_is_valid(s_surface_description *p)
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

// Tells whether the hoppers are loaded and the one at an index is usable.
// @retail 0x192db0
bool matchmaking_hopper_index_is_valid(long index)
{
	return matchmaking_hopper_valid(index);
}

// Tells whether the matchmaking hoppers are there to choose from.
// @retail 0x193f50
bool matchmaking_is_available(void)
{
	return matchmaking_hoppers_available();
}

bool pending_message_request_get_progress(s_pending_message_header *header, real *progress);

/* g_matchmaking_hopper_request starts with a pending message request (pending_message_requests.cpp) */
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

// Gets the value a player slot must have reached for the hopper to be listed, or 0.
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

// Tells whether the hopper is listed for every player, whatever value it asks for.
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

// Builds the reference to the hopper file on the cache drive.
// @retail 0x193fa0
void matchmaking_hopper_file_get_reference(s_file_path_record *file)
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

/* the hopper file ("multiplayer_hopper.dat"): the 16 hoppers, then one block
   per hopper */
/* one map of a hopper's map list (0x37c bytes) */
struct s_game_variant_map
{
	long unknown000;
	long map_id;
	char names[9][64];  /* UTF-16 text, the same name in each language */
	long weight;
	byte settings[0x130];
};

struct s_game_variant_block
{
	byte unknown0000[0x44];
	long map_count;
	s_game_variant_map maps[100];
};

struct s_game_variants_file
{
	s_surface_description variants[16];
	s_game_variant_block blocks[16];
};

/* size before buffer: the order the arguments are set up in */
PRIVATE inline bool file_write_sized(s_file_path_record *file, dword size, void const *buffer)
{
	return file_ref_write(file, size, buffer);
}

// @retail 0x193ff0
bool game_variants_file_write(s_game_variants_file *variants_file)
{
	bool result = false;
	s_file_path_record file;

	matchmaking_hopper_file_get_reference(&file);
	if (file_ref_create_on_disk(&file))
	{
		dword error;

		if (file_ref_open(&file, 2, &error))
		{
			if (file_write_sized(&file, sizeof(*variants_file), variants_file))
				result = true;
			file_ref_close(&file);
		}

		if (!result)
			file_ref_delete(&file);
		else
			memcpy(g_matchmaking_hoppers, variants_file->variants, sizeof(g_matchmaking_hoppers));
	}

	return result;
}

// @retail 0x1943d0
bool game_variant_block_read(long index, s_game_variant_block *block)
{
	bool result = false;

	if (matchmaking_hoppers_available() && matchmaking_hopper_is_valid(&g_matchmaking_hoppers[index]))
	{
		s_file_path_record file;
		dword error;

		matchmaking_hopper_file_get_reference(&file);
		if (file_ref_open(&file, 1, &error))
		{
			if (file_ref_seek(&file, sizeof(g_matchmaking_hoppers) + index * sizeof(s_game_variant_block), true) &&
				file_ref_read(&file, sizeof(*block), block, true))
			{
				result = true;
			}
			file_ref_close(&file);
		}
	}

	return result;
}

void utf8_string_to_utf16_string(const char *source, word *destination, long destination_count);

// @retail 0x1944c0
bool game_variant_get_name(long index, word *name)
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
bool game_variant_get_description(long index, word *description)
{
	bool result = false;

	if (matchmaking_hopper_valid(index))
	{
		utf8_string_to_utf16_string(g_matchmaking_hoppers[index].descriptions[get_current_language()], description, 0x80);
		result = true;
	}
	return result;
}

struct s_entry_c;
s_entry_c *level_find_multiplayer_map(long map_id);

// @retail 0x194660
long game_variant_check_maps(long index)
{
	s_game_variant_block block;
	long status = 0;

	if (matchmaking_hoppers_available())
	{
		if (game_variant_block_read(index, &block))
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

// @retail 0x192df0
long game_variant_get_map_status(long index)
{
	long status = 0;

	if (index != NONE)
	{
		if (matchmaking_hopper_valid(index))
		{
			s_surface_description *variant = &g_matchmaking_hoppers[index];

			if (matchmaking_hopper_is_valid(variant) && variant->map_status == 0)
				game_variant_check_maps(index);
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

// @retail 0x192eb0
bool game_variant_choose_map(long index, long *map_id, byte *settings)
{
	s_game_variant_block block;
	long weights[100];
	bool result = false;

	if (game_variant_block_read(index, &block))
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
/* The two short preset lists serve types 11 and 12, then type 2. */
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

void game_variant_build_matchmaking_preset(long preset, s_game_variant *variant);

/* sets or clears one bit of a flags word */
static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* memcpy, with its arguments set up source first, the order retail uses */
static __forceinline void *copy_bytes(void *destination, void const *source, long size)
{
	return memcpy(destination, source, size);
}

// Fills the map list of a built-in hopper from the tables of presets, maps and weights.
// @retail 0x193010
void matchmaking_hopper_build_default_maps(s_game_variant_block *block, long type)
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
        s_game_variant_map *map = &block->maps[i];
        char name[64];
        memset(name, 0, sizeof(name));
        for (dword j = 0; j < 11; j++)
        {
            if (g_matchmaking_hopper_map_name_table[j].map_id == map->map_id)
            {
                memcpy(name, g_matchmaking_hopper_map_name_table[j].name, sizeof(name));
                break;
            }
        }
        map->map_id = presets[i].map_id;
        /* the name in every language */
        char *names = map->names[0];
        memcpy(names, name, sizeof(name));
        copy_bytes(names + sizeof(name), names, 8 * sizeof(name));
        map->weight = presets[i].weight;
        game_variant_build_matchmaking_preset(presets[i].preset, (s_game_variant *)map->settings);
        flags_set_bit((dword *)(map->settings + 0x48), 4, false);
        flags_set_bit((dword *)(map->settings + 0x48), 5, false);
        *(long *)(map->settings + 0x58) = 0;
    }
    }
    else
    {
    block->maps[0].map_id = 30000;
    block->map_count = 1;
    game_variant_initialize_defaults((s_game_variant *)block->maps[0].settings, 4);
    *(long *)(block->maps[0].settings + 0x50) = 5;
    flags_set_bit((dword *)(block->maps[0].settings + 0x48), 4, false);
    }
}

struct s_built_variant;
void matchmaking_hopper_build_default(s_built_variant *variant, long index);

// @retail 0x1940d0
void game_variants_file_initialize(s_game_variants_file *variants_file)
{
	(void)&variants_file;
	s_surface_description variant;
	memset(variants_file, 0, sizeof(*variants_file));
	for (long i = 0; i < 16; i++)
	{
		matchmaking_hopper_build_default((s_built_variant *)&variant, i);
		if (matchmaking_hopper_is_valid(&variant))
		{
			variants_file->variants[i] = variant;
			matchmaking_hopper_build_default_maps(&variants_file->blocks[i], i);
		}
	}
}

extern s_physical_object *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);
void texture_cache_update_frame(void);
void texture_cache_take_back_block(long address);
double timing_ticks_to_seconds(__int64 ticks);
dword zlib_block_get_unpacked_size(void *data, dword size);
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

#include "texture_cache_allocation_retry.h"

static __forceinline s_game_variants_file *variants_buffer_allocate(void)
{
	s_game_variants_file *result = NULL;
	__int64 start = timing_read_timestamp_counter();
	if (g_texture_cache_physical_memory->page_count > 0)
	{
		long retries = 0;
		do
		{
			result = (s_game_variants_file *)texture_cache_borrow_memory(sizeof(*result), 0, 0, 0);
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

/* the result pending_message_request_finish recorded for a request's last message */
static inline short pending_request_last_result(s_pending_message_header const *header)
{
	return ((short const *)&header->last_operation_and_result)[1];
}

/* a received hopper file: decompressed into a fresh buffer and saved */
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
		if (data && size > 0 && zlib_block_get_unpacked_size(data, size) == sizeof(s_game_variants_file))
		{
			s_game_variants_file *file = variants_buffer_allocate();
			if (file)
			{
				long decompressed_size = 0;
				if (zlib_block_decompress(data, size, (byte *)file, &decompressed_size) && game_variants_file_write(file))
					result = true;
				texture_cache_take_back_block((long)file);
			}
		}
	}
	return result;
}

// @retail 0x194160
bool __stdcall game_variants_retry(s_pending_message_header *header)
{
	bool result = false;
	s_game_variants_file *file = variants_buffer_allocate();
	if (file)
	{
		game_variants_file_initialize(file);
		if (game_variants_file_write(file))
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
