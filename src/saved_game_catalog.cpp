// The catalog lists built-in and stored saves and manages game variants.
// File indices pack the type into bits 0 to 3, the device into 4 to 7 and the slot into 8 to 20.
// Bit 21 marks built-in files. Bits 22 to 30 hold the cache generation.

#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_storage.h"
#include <string.h>

// @flags /O2 /Ob1 /Gr

class c_location_record
{
public:
	c_location_record();
	char path[0x14];
	word name[0x16];
};

struct s_location_record_table
{
	long count;
	c_location_record entries[0x1000];
};

extern void *g_saved_game_storage_cache;
bool saved_game_file_get_location(long file_index, void *location);

// @retail 0x215b40
c_location_record::c_location_record()
{
	path[0] = 0;
	name[0] = 0;
}

// Checks whether a nonempty proposed name differs from the stored display name.
// @retail 0x216060
bool saved_game_has_name_change(long file_index, word const *name)
{
	bool result = false;
	struct
	{
		char path[0x14];
		word name[0x16];
	} location;
	location.path[0] = 0;
	location.name[0] = 0;
	if (saved_game_file_get_location(file_index, &location) && name && name[0])
	{
		if (wcsncmp(location.name, name, 0x80))
			result = true;
	}
	return result;
}

// If the device list has room, appends the location and returns its slot through the output pointer.
// @retail 0x216990
bool saved_game_storage_add_location(long unit, c_location_record const *record, long *index)
{
	bool result = false;
	if (g_saved_game_storage_cache)
	{
		s_location_record_table *table = (s_location_record_table *)((byte *)g_saved_game_storage_cache + 0xbef8) + unit;
		if (table->count != 0x1000)
		{
			long slot = table->count++;
			table->entries[slot] = *record;
			*index = table->count - 1;
			result = true;
		}
	}
	return result;
}

// Removing a location shifts every later slot on the same device down by one.
// @retail 0x2169e0
void saved_game_storage_remove_location(long file_index)
{
	if (g_saved_game_storage_cache)
	{
		long unit = (file_index >> 4) & 0xf;
		long index = (file_index >> 8) & 0x1fff;
		s_saved_game_location_table *table = &saved_game_storage_get_cache()->locations + unit;
		long count = table->count;
		long bounded_index = index < 0 ? 0 : index > count - 1 ? count - 1 : index;
		if (bounded_index == index)
		{
			if (index < count - 1)
			{
				s_saved_game_file_location *location = &table->entries[index];
				memmove(location, location + 1, (count - index - 1) * sizeof(s_saved_game_file_location));
			}
			table->count--;
		}
	}
}

// Decreases the slot and refreshes the generation when an earlier file on the same device was removed.
// @retail 0x217300
long saved_game_reindex_after_removal(long file_index, long removed_index)
{
	if (!((bool)(((dword)file_index >> 21) & 1)))
	{
		void *storage = g_saved_game_storage_cache;
		if (storage)
		{
			long unit = (file_index >> 4) & 0xf;
			long removed_unit = (removed_index >> 4) & 0xf;
			if (removed_unit == unit)
			{
				long index = (file_index >> 8) & 0x1fff;
				long removed = (removed_index >> 8) & 0x1fff;
				if (index > removed)
				{
					long generation = *(long *)((byte *)storage + 0x4befc);
					file_index = (file_index & 0xf) | ((unit & 0xf) << 4) |
						(((index - 1) & 0x1fff) << 8) | ((generation & 0x1ff) << 22);
				}
			}
		}
	}
	return file_index;
}

struct s_cached_location_entry
{
	long type;
	byte data[0x1e0];
};

struct s_cached_location_table
{
	long count;
	s_cached_location_entry entries[1];
};

PRIVATE __forceinline word *copy_location_name(word *destination, word const *source)
{
	wcsncpy(destination, source, 0x7f);
	destination[0x7f] = 0;
	return destination;
}

// Copies the display name of a built-in or stored file, leaving an empty string if unavailable.
// @retail 0x215b50
word *saved_game_copy_file_title(long file_index, word *name)
{
	word *result = name;
	s_cached_location_table *files = (s_cached_location_table *)g_saved_game_storage_cache;
	name[0] = 0;
	if (files && (bool)(((dword)file_index >> 21) & 1))
	{
		long type = file_index & 0xf;
		long index = (file_index >> 8) & 0x1fff;
		long bounded_index = index < 0 ? 0 : index > files->count - 1 ? files->count - 1 : index;
		if (bounded_index == index)
		{
			s_cached_location_entry *entry = &files->entries[index];
			if (type == 0)
			{
				return copy_location_name(result, (word *)(entry->data + 8));
			}
			else
			{
				long bounded_type = type < 1 ? 1 : type > 9 ? 9 : type;
				if (bounded_type == type)
				{
					return copy_location_name(result, (word *)(entry->data + 4));
				}
			}
		}
	}
	else
	{
		struct
		{
			char path[0x14];
			word name[0x16];
		} location;
		location.path[0] = 0;
		location.name[0] = 0;
		if (saved_game_file_get_location(file_index, &location))
		{
			return copy_location_name(result, location.name);
		}
	}
	return result;
}

struct s_player_profile;
void player_profile_clear_to_defaults(s_player_profile *profile);
const word *saved_game_storage_get_default_profile_name(long language);

// Appends a default player profile with its localized name to the built-in file list.
// @retail 0x216760
void saved_game_add_default_profile(void)
{
	if (g_saved_game_storage_cache && ((s_cached_location_table *)g_saved_game_storage_cache)->count != 0x65)
	{
		s_cached_location_entry entry;
		word name[0x100];
		entry.type = 0;
		name[0] = 0;
		word const *default_name = saved_game_storage_get_default_profile_name(g_saved_game_storage_globals.language);
		word const *const *name_reference = &default_name;
		wcsncpy(name, *name_reference, 0xff);
		name[0xff] = 0;
		player_profile_clear_to_defaults((s_player_profile *)entry.data);
		wcsncpy((word *)(entry.data + 8), name, 0x1f);
		((word *)(entry.data + 8))[0x1f] = 0;
		s_cached_location_table *files = (s_cached_location_table *)g_saved_game_storage_cache;
		long index = files->count++;
		files->entries[index] = entry;
	}
}

long saved_game_file_type_from_variant(s_game_variant *variant);

// Stores a game variant and its file type in the built-in file list if there is space.
// @retail 0x217080
void __stdcall saved_game_add_builtin_variant(s_game_variant const *variant)
{
	s_game_variant const *const *variant_reference = &variant;
	if (g_saved_game_storage_cache && ((s_cached_location_table *)g_saved_game_storage_cache)->count != 0x65)
	{
		// The union is written this way to match the original's code.
		union
		{
			s_cached_location_entry entry;
			unsigned __int64 words[0x1e8 / 8];
		} value;
		s_cached_location_table *files = (s_cached_location_table *)g_saved_game_storage_cache;
		*(s_game_variant *)value.entry.data = **variant_reference;
		value.entry.type = saved_game_file_type_from_variant((s_game_variant *)value.entry.data);
		long index = files->count;
		files->count = index + 1;
		files->entries[index] = value.entry;
	}
}

#include "array_sort.h"
bool memory_unit_get_drive_letter(long memory_unit, char *drive_letter);

// Sorts stored files before built-ins and orders each group by file index.
// @retail 0x2163d0
bool __stdcall saved_game_compare_file_indices(long first, long second, void const *context)
{
	bool result;
	dword first_cached = (dword)first >> 21;
	dword second_cached = (dword)second >> 21;
	if (!((first_cached ^ second_cached) & 1))
		result = first > second;
	else
		result = (bool)((byte)first_cached & 1);
	return result;
}

// Lists files of a type on the hard disk and controller memory units, optionally including built-ins.
// NONE and 0xff skip memory units. The caller supplies the capacity and gets back the number listed.
// @retail 0x215900
void __stdcall saved_game_list_by_type(long controller, long type, word *capacity, long *indices, bool include_cached)
{
	long count;
	if (g_saved_game_storage_cache)
	{
		count = 0;
		long units = controller == NONE || controller == 0xff ? 1 : 3;
		long unit = 0;
		for (long pass = 0; pass < units && count < *capacity; pass++)
		{
			char drive_letter;
			if (memory_unit_get_drive_letter(unit, &drive_letter))
			{
				s_saved_game_location_iterator iterator;
				iterator.table = &saved_game_storage_get_cache()->locations + unit;
				iterator.index = 0;
				do
				{
					s_saved_game_file_location location;
					if (!saved_game_location_iterator_get(&iterator, &location))
						break;
					long current = iterator.index++;
					if (location.type == type)
					{
						indices[count++] = (((((saved_game_storage_get_cache()->generation & 0x1ff) << 14) | (current & 0x1fff)) << 4 | (unit & 0xf)) << 4) | (type & 0xf);
					}
				} while (count < *capacity);
			}
			switch (controller)
			{
			case 0: unit = pass + 1; break;
			case 1: unit = pass + 3; break;
			case 2: unit = pass + 5; break;
			case 3: unit = pass + 7; break;
			case NONE:
			case 0xff: unit++; break;
			default: __assume(0); break;
			}
		}
		if (include_cached)
		{
			s_cached_location_table *files = (s_cached_location_table *)g_saved_game_storage_cache;
			long index = 0;
			long cached_count = files->count;
			for (; count < *capacity && index < cached_count; index++)
			{
				if (files->entries[index].type == type)
				{
					long generation = *(long *)((byte *)files + 0x4befc);
					indices[count++] = (type & 0xf) | ((index & 0x1fff) << 8) |
						(1 << 21) | ((generation & 0x1ff) << 22);
				}
			}
			c_array_sorter sorter;
			sorter.sort_4byte(indices, count, saved_game_compare_file_indices, NULL);
		}
	}
	else
	{
		count = 0;
	}
	*capacity = (word)count;
}

bool saved_game_file_read_blocking(long file_index, void *buffer, long size);
bool game_variant_validate_or_reset(s_game_variant *variant);

// Reads a game variant by file index and validates a copy so the loaded settings remain unchanged.
// @retail 0x212bc0
bool game_variant_load(long file_index, s_game_variant *variant)
{
	bool result = false;
	if (file_index != NONE && saved_game_file_read_blocking(file_index, variant, sizeof(*variant)))
	{
		// The union is written this way to match the original's code.
		union
		{
			s_game_variant value;
			unsigned __int64 words[0x130 / 8];
		} copy;
		copy.value = *variant;
		result = game_variant_validate_or_reset(&copy.value);
	}
	return result;
}

// Searches disk and built-in variants by name without regard to case and optionally loads the match.
// An empty name succeeds only if the caller supplies a variant to fill with defaults.
// @retail 0x212c20
bool __stdcall game_variant_find_by_name(word const *name, s_game_variant *variant, long *file_index)
{
	bool result = false;
	if (file_index)
		*file_index = NONE;
	if (name[0])
	{
		for (long type = 1; type <= 9 && !result; type++)
		{
			word candidate[0x80];
			long indices[0x1000];
			long capacity = 0x1000;
			saved_game_list_by_type(0xff, type, (word *)&capacity, indices, true);
			for (long index = 0; index < (word)capacity; index++)
			{
				word const *candidate_name = saved_game_copy_file_title(indices[index], candidate);
				if (!_wcsicmp(candidate_name, name))
				{
					result = true;
					if (variant)
						result = game_variant_load(indices[index], variant);
					if (result && file_index)
						*file_index = indices[index];
					break;
				}
			}
		}
	}
	else if (variant)
	{
		variant_defaults_initialize(variant, 0);
		result = true;
	}
	return result;
}

struct s_matchmaking_ruleset_entry { word const *name; long index; long type; };
PRIVATE s_matchmaking_ruleset_entry const g_matchmaking_ruleset_table[28] =
{
    { L"Slayer Duel", 0, 0 },
    { L"Rumble Slayer", 1, 0 },
    { L"Team Slayer", 2, 0 },
    { L"Rumble Rockets", 3, 0 },
    { L"Team Rockets", 4, 0 },
    { L"Rumble Shotguns", 5, 0 },
    { L"Pistols", 6, 0 },
    { L"Rifle Duel", 7, 0 },
    { L"Brutes", 8, 0 },
    { L"Sword Duel", 9, 0 },
    { L"Snipers", 10, 0 },
    { L"Elimination", 11, 0 },
    { L"Multi Flag CTF", 12, 4 },
    { L"Classic CTF", 13, 4 },
    { L"Shotgun CTF", 14, 4 },
    { L"1 Flag CTF", 15, 4 },
    { L"1 Flag CTF Fast", 16, 4 },
    { L"Multi Bomb", 17, 5 },
    { L"Assault", 18, 5 },
    { L"Rapid Assault", 19, 5 },
    { L"Major Assault", 20, 5 },
    { L"Minor Assault", 21, 5 },
    { L"Crazy King", 22, 3 },
    { L"Team Crazy King", 23, 3 },
    { L"Oddball", 24, 1 },
    { L"Teamball", 25, 1 },
    { L"Three Plots", 26, 6 },
    { L"Land Grab", 27, 6 },
};

void dword_flag_set(dword *flags, long bit, bool value);

// Builds one of 28 named matchmaking variants by applying preset rules to the game type defaults.
// @retail 0x212f40
void game_variant_build_matchmaking_preset(long preset, s_game_variant *variant)
{
    s_matchmaking_ruleset_entry const *entry = &g_matchmaking_ruleset_table[preset];
    word const *source = entry->name;
    game_variant_initialize_defaults(variant, entry->type);
    wchar_t *name = variant->name;
    wcsncpy(name, source, 31);
    name[31] = 0;
    variant->living_player_limit = 16;
    variant->unknown74 = 16;
    switch (preset)
    {
    case 0: variant->score_limit = 10; break;
    case 2: dword_flag_set(&variant->rule_flags, 0, true); break;
    case 7:
        variant->score_limit = 10; variant->map_pickup_palette = 11; variant->primary_starting_weapon = 13; variant->secondary_starting_weapon = 4;
        variant->third_vehicle_choice = 4; variant->fourth_vehicle_choice = 4; variant->fifth_vehicle_choice = 4;
        break;
    case 3:
    case 4:
        dword_flag_set(&variant->rule_flags, 0, preset == 4);
        variant->round_time_limit = 360;
        variant->map_pickup_palette = 2;
        dword_flag_set(&variant->rule_flags, 1, false);
        variant->suicide_penalty_time = 0;
        variant->primary_starting_weapon = 8;
        variant->secondary_starting_weapon = 1;
        break;
    case 5:
        variant->third_vehicle_choice = 4; variant->fourth_vehicle_choice = 4; variant->fifth_vehicle_choice = 4;
        variant->round_time_limit = 360; variant->map_pickup_palette = 3; variant->primary_starting_weapon = 9; variant->secondary_starting_weapon = 1;
        variant->sixth_vehicle_choice = 6; variant->seventh_vehicle_choice = 6;
        break;
    case 9:
        variant->map_pickup_palette = 4; variant->score_limit = 10; variant->primary_starting_weapon = 17; variant->secondary_starting_weapon = 1;
        variant->shield_mode = 2; variant->first_vehicle_choice = 7; variant->second_vehicle_choice = 7; variant->third_vehicle_choice = 4;
        variant->fourth_vehicle_choice = 4; variant->fifth_vehicle_choice = 4; variant->sixth_vehicle_choice = 6; variant->seventh_vehicle_choice = 6;
        break;
    case 6: variant->map_pickup_palette = 14; variant->primary_starting_weapon = 4; variant->secondary_starting_weapon = 1; break;
    case 8: variant->map_pickup_palette = 5; variant->primary_starting_weapon = 11; variant->secondary_starting_weapon = 1; break;
    case 10:
        variant->map_pickup_palette = 12; dword_flag_set(&variant->rule_flags, 1, false); variant->secondary_starting_weapon = 4; variant->primary_starting_weapon = 10;
        variant->first_vehicle_choice = 7; variant->second_vehicle_choice = 7; variant->third_vehicle_choice = 4; variant->fourth_vehicle_choice = 4;
        variant->fifth_vehicle_choice = 4; variant->sixth_vehicle_choice = 6; variant->seventh_vehicle_choice = 6;
        break;
    case 11: variant->score_limit = 0; variant->round_limit = 5; variant->starting_lives = 1; break;
    case 1: variant->round_time_limit = 360; break;
    case 24: variant->round_time_limit = 360; break;
    case 25: dword_flag_set(&variant->rule_flags, 0, true); variant->team_respawn_mode = 0; variant->respawn_time = 10; break;
    case 22: variant->team_respawn_mode = 0; variant->round_time_limit = 360; break;
    case 23:
        dword_flag_set(&variant->rule_flags, 0, true); variant->team_respawn_mode = 0; variant->respawn_time = 10;
        variant->engine_flags |= 1; variant->score_limit = 60;
        break;
    case 13: variant->engine_flags |= 12; break;
    case 14:
        variant->engine_flags |= 12; variant->map_pickup_palette = 3; variant->primary_starting_weapon = 9; variant->secondary_starting_weapon = 1;
        variant->third_vehicle_choice = 4; variant->fifth_vehicle_choice = 4;
        break;
    case 15:
        variant->round_limit = 2; variant->round_time_limit = 180; variant->score_limit = 1; variant->flag.objective_mode = 1;
        break;
    case 16:
        variant->round_limit = 2; variant->round_time_limit = 120; variant->respawn_time = 5; variant->score_limit = 1;
        variant->suicide_penalty_time = 5; variant->flag.objective_mode = 1; variant->flag.reset_time = 15;
        break;
    case 18:
        variant->round_limit = 2; variant->score_limit = 1; variant->round_time_limit = 180; variant->flag.objective_mode = 1;
        break;
    case 19:
        variant->round_limit = 2; variant->respawn_time = 5; variant->round_time_limit = 120; variant->score_limit = 1;
        variant->suicide_penalty_time = 5; variant->flag.objective_mode = 1; variant->flag.reset_time = 20;
        break;
    case 21: variant->flag.objective_mode = 2; variant->flag.bomb_arming_time = 10; break;
    case 12: variant->round_time_limit = 720; break;
    case 17: variant->round_time_limit = 720; break;
    case 20: variant->flag.objective_mode = 2; variant->flag.bomb_arming_time = 10; variant->round_time_limit = 720; break;
    case 26:
        dword_flag_set(&variant->rule_flags, 0, true); variant->team_respawn_mode = 0; variant->suicide_penalty_time = 5;
        variant->territories.neutralization_time = 3; variant->score_limit = 180;
        break;
    case 27:
        dword_flag_set(&variant->rule_flags, 0, true); variant->round_time_limit = 720; variant->territories.territory_count = 5; variant->team_respawn_mode = 0;
        break;
    }
}

#include <xtl.h>

void sound_system_update_while_waiting(void);
void async_wait_until_done(bool volatile *done, bool idle);

// Waits for storage to be ready and copies the directory path for a file on a device.
// @retail 0x2160b0
bool saved_game_get_directory(long file_index, char *path)
{
    bool result = false;
    if (!((bool)(((dword)file_index >> 21) & 1)))
    {
        struct
        {
            char path[0x14];
            word name[0x16];
        } location;
        location.path[0] = 0;
        location.name[0] = 0;
        async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
        if (saved_game_file_get_location(file_index, &location))
        {
            strncpy(path, location.path, 0x100);
            path[0xff] = 0;
            result = true;
        }
    }
    return result;
}

char *saved_game_storage_get_root(long memory_unit, char *buffer, short capacity);
bool saved_game_format_display_name(long type, wchar_t *name, wchar_t const *display_name, long language);

// Removes the cached location even if the device is unavailable or deletion fails.
// @retail 0x215e60
void __stdcall saved_game_file_remove_from_storage(long file_index)
{
    if (file_index != NONE)
    {
        async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
        long unit = (file_index >> 4) & 15;
        struct
        {
            s_saved_game_file_location location;
            byte unknown40[4];
            s_saved_game_name name;
        } save_record;
        s_saved_game_file_location &location = save_record.location;
        location.name[0] = 0;
        location.display_name[0] = 0;
        if (saved_game_file_get_location(file_index, &location))
        {
            if (!((bool)(((dword)file_index >> 21) & 1)))
            {
                char root[8] = "";
                char drive;
                if (memory_unit_get_drive_letter(unit, &drive))
                {
                    save_record.name.text[0] = 0;
                    long type = file_index & 15;
                    long const &kept = type;
                    save_record.name.fill(kept, location.display_name, location.language);
                    XDeleteSaveGame(saved_game_storage_get_root(unit, root, 8), save_record.name.text);
                }
            }
            saved_game_storage_remove_location(file_index);
        }
    }
}

#include "files.h"

long saved_game_storage_count_directories(long memory_unit);
bool saved_game_compose_file_path(const char *directory, char *path, long type);
s_file_path_record *file_ref_create(s_file_path_record *file, bool replace, const char *name);
bool saved_game_file_write_save_image(long type, s_saved_game_file_location *location);
long saved_game_file_type_size_in_blocks(long type);
bool saved_game_storage_has_free_blocks(long blocks);

// Creates a hard disk save, writes its image, caches its location and returns its file index or -1.
// @retail 0x215c00
long saved_game_file_allocate_disk_slot(long type, wchar_t const *display_name)
{
    long result = NONE;
    async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
    if (g_saved_game_storage_cache)
    {
        long count = saved_game_storage_count_directories(0);
        if ((!g_saved_game_storage_cache || *(long *)((byte *)g_saved_game_storage_cache + 0xbef8) < 0x1000) && count < 0x1000)
        {
            long index = g_saved_game_storage_globals.language;
            s_saved_game_name name;
            name.text[0] = 0;
            if (name.fill(type, display_name, index))
            {
                char directory[256] = "";
                char root[8];
                saved_game_storage_get_root(0, root, 8);
                if (!XCreateSaveGame(root, name.text, 1, 0, directory, sizeof(directory)))
                {
                    struct
                    {
                        s_saved_game_file_location location;
                        byte unknown40[4];
                    } new_entry;
                    s_saved_game_file_location &location = new_entry.location;
                    memset(&location, 0, sizeof(location));
                    char path[256];
                    path[0] = 0;
                    wcsncpy(location.display_name, display_name, 16);
                    location.display_name[16] = 0;
                    location.type = type;
                    location.language = (char)index;
                    strncpy(location.name, directory, sizeof(location.name));
                    location.name[sizeof(location.name) - 1] = 0;
                    saved_game_compose_file_path(location.name, path, type);
                    struct
                    {
                        dword signature;
                        word flags;
                        short location;
                        char path[256];
                        __int64 state;
                    } file;
                    if (file_ref_create((s_file_path_record *)&file, false, path) &&
                        file_ref_create_on_disk((s_file_path_record *)&file) &&
                        saved_game_file_write_save_image(type, (s_saved_game_file_location *)directory) &&
                        saved_game_storage_add_location(0, (c_location_record const *)&location, &index))
                    {
                        long generation = *(long *)((byte *)g_saved_game_storage_cache + 0x4befc);
                        result = (((generation & 0x1ff) << 14 | (index & 0x1fff)) << 8) | (type & 15);
                    }
                    else
                    {
                        s_saved_game_name remove_name;
                        remove_name.text[0] = 0;
                        remove_name.fill(type, display_name, location.language);
                        XDeleteSaveGame(root, remove_name.text);
                    }
                }
                if (result == NONE)
                    g_saved_game_storage_globals.last_error = saved_game_storage_has_free_blocks(saved_game_file_type_size_in_blocks(type)) ? 4 : 2;
                else
                    g_saved_game_storage_globals.last_error = 0;
            }
        }
        else
        {
            g_saved_game_storage_globals.last_error = 1;
        }
    }
    return result;
}

struct s_saved_game_read;
struct s_saved_game_file_task;
char *string_append_suffix(char *path, const char *suffix);
bool signed_file_read_begin(const char *path, void *header, dword header_size, void *body, dword body_size, bool non_roamable, s_saved_game_file_task *task);
bool signed_file_write_begin(const char *path, void *header, dword header_size, void *body, dword body_size, bool non_roamable, s_saved_game_file_task *task);

// Starts a signed read of the auxiliary file header and body in a saved game directory.
// @retail 0x2174b0
bool __stdcall saved_game_auxiliary_read_begin(long file_index, void *header, long header_size, void *body, long body_size, s_saved_game_read *task)
{
    bool result = false;
    char path[256];
    path[0] = 0;
    if (saved_game_get_directory(file_index, path))
    {
        string_append_suffix(path, "auxilary.bin");
        result = signed_file_read_begin(path, header, header_size, body, body_size, false, (s_saved_game_file_task *)task);
    }
    return result;
}

// Starts a signed write of the auxiliary file header and body in a saved game directory.
// @retail 0x217520
bool __stdcall saved_game_auxiliary_write_begin(long file_index, void const *header, long header_size, void const *body, long body_size, s_saved_game_read *task)
{
    bool result = false;
    char path[256];
    path[0] = 0;
    if (saved_game_get_directory(file_index, path))
    {
        string_append_suffix(path, "auxilary.bin");
        result = signed_file_write_begin(path, (void *)header, header_size, (void *)body, body_size, false, (s_saved_game_file_task *)task);
    }
    return result;
}

bool saved_game_file_read_synchronous(long file_index, void *buffer, long size, wchar_t *display_name);

// With no file selected, this succeeds immediately. Otherwise it validates the variant and saves a copy.
// @retail 0x212ec0
bool game_variant_store(s_game_variant *variant, long file_index)
{
    long const *selected_file = &file_index;
    bool success = true;
    if (*selected_file != NONE)
    {
        game_variant_validate_or_reset(variant);
        // The union is written this way to match the original's code.
        union
        {
            s_game_variant motion_sample;
            unsigned __int64 field_8[0x130 / 8];
        } copy;
        copy.motion_sample = *variant;
        // Despite its name, saved_game_file_read_synchronous waits for a write.
        success = saved_game_file_read_synchronous(*selected_file, &copy.motion_sample, sizeof(copy), variant->name);
    }
    return success;
}
