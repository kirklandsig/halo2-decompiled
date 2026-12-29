// The catalog lists built-in and stored saves. It adds built-in profiles and variants to the catalog
// and creates and deletes saves on disk. It loads, stores and builds game variants (the rules of a
// multiplayer game), including matchmaking presets. It also queues reads and writes of the auxiliary
// file, which keeps the campaign's progress beside a profile.
// Start at saved_game_list_by_type for the catalog or game_variant_find_by_name for a variant.
// saved_game_storage.h tells how a file index is made up.

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_storage.h"
#include <string.h>

#include "saved_game_catalog.h"
#include "saved_game_locations.h"
#include "player_profile_storage.h"
#include "saved_game_storage_blocks.h"
#include "input_gamepads.h"
#include "saved_game_file_reads.h"
#include "bit_vector.h"
#include "sound_playback.h"
#include "async.h"
#include "saved_game_directory_scan.h"
#include "saved_game_file_names.h"
#include "string_append.h"
#include "saved_game_file_tasks.h"

// @flags /O2 /Ob1 /Gr

// Starts a location with an empty directory and display name and leaves the other fields unset.
// @retail 0x215b40
c_location_record::c_location_record()
{
	directory[0] = 0;
	display_name[0] = 0;
}

// Returns true if a nonempty proposed name differs from the file's display name, even in case alone.
// @retail 0x216060
bool saved_game_has_name_change(long file_index, word const *name)
{
	bool result = false;
	s_saved_game_file_location location;
	location.directory[0] = 0;
	location.display_name[0] = 0;
	if (saved_game_file_get_location(file_index, &location) && name && name[0])
	{
		if (wcsncmp(location.display_name, name, k_saved_game_title_capacity))
			result = true;
	}
	return result;
}

// Returns true if it adds the location to the device's list and writes its slot to index.
// Returns false if the cache is absent or the list is full. unit is the device number.
// The cache has a list only for the hard disk, number 0.
// @retail 0x216990
bool saved_game_storage_add_location(long unit, c_location_record const *record, long *index)
{
	bool result = false;
	if (g_saved_game_storage_cache)
	{
		// This view of the list takes a c_location_record as a whole.
		s_location_storage_table *table =
			(s_location_storage_table *)&((s_saved_game_storage_cache *)g_saved_game_storage_cache)->locations + unit;
		if (table->count != k_saved_game_location_count)
		{
			long slot = table->count++;
			table->entries[slot] = *record;
			*index = table->count - 1;
			result = true;
		}
	}
	return result;
}

// Removes a file's location from the save cache and shifts later slots on the same device down by one.
// A built-in index removes the corresponding disk slot.
// @retail 0x2169e0
void saved_game_storage_remove_location(long file_index)
{
	if (g_saved_game_storage_cache)
	{
		long unit = SAVED_GAME_INDEX_UNIT(file_index);
		long index = SAVED_GAME_INDEX_SLOT(file_index);
		s_saved_game_location_table *table = &saved_game_storage_get_cache()->locations + unit;
		long count = table->count;
		// A slot is in range if limiting it to the list leaves it unchanged.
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

// Returns the file's index after another file is removed. Built-in indices stay unchanged.
// Without a cache the index also stays unchanged. Otherwise, if the removed file came earlier on
// the same device, the slot goes down by one and the generation is refreshed.
// @retail 0x217300
long saved_game_reindex_after_removal(long file_index, long removed_index)
{
	if (!SAVED_GAME_INDEX_IS_BUILTIN(file_index))
	{
		s_saved_game_storage_cache *storage = (s_saved_game_storage_cache *)g_saved_game_storage_cache;
		if (storage)
		{
			long unit = SAVED_GAME_INDEX_UNIT(file_index);
			long removed_unit = SAVED_GAME_INDEX_UNIT(removed_index);
			if (removed_unit == unit)
			{
				long index = SAVED_GAME_INDEX_SLOT(file_index);
				long removed = SAVED_GAME_INDEX_SLOT(removed_index);
				if (index > removed)
				{
					long generation = storage->generation;
					file_index = SAVED_GAME_INDEX_TYPE(file_index) |
						((unit & k_saved_game_index_unit_mask) << k_saved_game_index_unit_shift) |
						(((index - 1) & k_saved_game_index_slot_mask) << k_saved_game_index_slot_shift) |
						((generation & k_saved_game_index_generation_mask) << k_saved_game_index_generation_shift);
				}
			}
		}
	}
	return file_index;
}

// Copies at most k_saved_game_title_length characters of a name, ends the copy with a zero and returns it.
PRIVATE __forceinline word *copy_location_name(word *destination, word const *source)
{
	wcsncpy(destination, source, k_saved_game_title_length);
	destination[k_saved_game_title_length] = 0;
	return destination;
}

// Copies the display name of a built-in or stored file into name and returns it. The string is empty if the
// file is unavailable.
// @retail 0x215b50
word *saved_game_copy_file_title(long file_index, word *name)
{
	word *result = name;
	s_saved_game_storage_cache *files = (s_saved_game_storage_cache *)g_saved_game_storage_cache;
	name[0] = 0;
	if (files && SAVED_GAME_INDEX_IS_BUILTIN(file_index))
	{
		long type = SAVED_GAME_INDEX_TYPE(file_index);
		long index = SAVED_GAME_INDEX_SLOT(file_index);
		long bounded_index = index < 0 ? 0 : index > files->builtin_file_count - 1 ? files->builtin_file_count - 1 :
			index;
		if (bounded_index == index)
		{
			s_saved_game_builtin_file *entry = &files->builtin_files[index];
			if (type == _saved_game_type_profile)
			{
				return copy_location_name(result, ((s_player_profile *)entry->data)->name_words);
			}
			else
			{
				long bounded_type = type < k_saved_game_file_first_variant_type ? k_saved_game_file_first_variant_type :
					type > k_saved_game_file_last_variant_type ? k_saved_game_file_last_variant_type : type;
				if (bounded_type == type)
				{
					return copy_location_name(result, (word *)((s_game_variant *)entry->data)->name);
				}
			}
		}
	}
	else
	{
		s_saved_game_file_location location;
		location.directory[0] = 0;
		location.display_name[0] = 0;
		if (saved_game_file_get_location(file_index, &location))
		{
			return copy_location_name(result, location.display_name);
		}
	}
	return result;
}

/* The most characters of a localized default name and of a player profile's name, without the 0 that ends them. */
enum { k_default_name_length = 255 };
enum { k_profile_name_length = sizeof(((s_player_profile *)0)->name_words) / sizeof(word) - 1 };

// Appends a default player profile with its localized name to the built-in file list.
// @retail 0x216760
void saved_game_add_default_profile(void)
{
	if (g_saved_game_storage_cache &&
		((s_saved_game_storage_cache *)g_saved_game_storage_cache)->builtin_file_count != k_saved_game_builtin_file_count)
	{
		s_saved_game_builtin_file entry;
		word name[k_default_name_length + 1];
		entry.type = _saved_game_type_profile;
		name[0] = 0;
		word const *default_name = saved_game_storage_get_default_profile_name(g_saved_game_storage_globals.language);
		// Taking the address keeps the pointer on the stack, to match the original's code.
		word const *const *name_reference = &default_name;
		wcsncpy(name, *name_reference, k_default_name_length);
		name[k_default_name_length] = 0;
		player_profile_clear_to_defaults((s_player_profile *)entry.data);
		wcsncpy(((s_player_profile *)entry.data)->name_words, name, k_profile_name_length);
		((s_player_profile *)entry.data)->name_words[k_profile_name_length] = 0;
		s_saved_game_storage_cache *files = (s_saved_game_storage_cache *)g_saved_game_storage_cache;
		long index = files->builtin_file_count++;
		files->builtin_files[index] = entry;
	}
}

// Stores a game variant and its file type in the built-in file list if there is space.
// @retail 0x217080
void __stdcall saved_game_add_builtin_variant(s_game_variant const *variant)
{
	// Taking the address keeps the argument on the stack, to match the original's code.
	s_game_variant const *const *variant_reference = &variant;
	if (g_saved_game_storage_cache &&
		((s_saved_game_storage_cache *)g_saved_game_storage_cache)->builtin_file_count != k_saved_game_builtin_file_count)
	{
		// The union gives the entry eight-byte alignment.
		union
		{
			s_saved_game_builtin_file entry;
			unsigned __int64 words[(sizeof(s_saved_game_builtin_file) + 7) / 8];
		} value;
		s_saved_game_storage_cache *files = (s_saved_game_storage_cache *)g_saved_game_storage_cache;
		*(s_game_variant *)value.entry.data = **variant_reference;
		value.entry.type = saved_game_file_type_from_variant((s_game_variant *)value.entry.data);
		long index = files->builtin_file_count;
		files->builtin_file_count = index + 1;
		files->builtin_files[index] = value.entry;
	}
}

#include "array_sort.h"

// Tells the sort whether the first file belongs after the second. Stored files come before built-ins, and
// each group runs from the lowest file index to the highest. context is unused.
// @retail 0x2163d0
bool __stdcall saved_game_compare_file_indices(long first, long second, void const *context)
{
	bool result;
	dword first_generation_and_builtin_bit = (dword)first >> k_saved_game_index_builtin_bit;
	dword second_generation_and_builtin_bit = (dword)second >> k_saved_game_index_builtin_bit;
	if (!((first_generation_and_builtin_bit ^ second_generation_and_builtin_bit) & 1))
		result = first > second;
	else
		result = (bool)((byte)first_generation_and_builtin_bit & 1);
	return result;
}

// Lists files of a type on the hard disk, optionally including built-ins. Also probes controller memory units.
// NONE and k_saved_game_no_controller skip memory units. The caller supplies the capacity and gets back the number listed.
// @retail 0x215900
void __stdcall saved_game_list_by_type(long controller, long type, word *capacity, long *indices, bool include_builtin)
{
	long count;
	if (g_saved_game_storage_cache)
	{
		count = 0;
		// Probe the hard disk first, then the controller's two sockets. Only the hard disk has a cache table.
		// The input system never mounts a memory unit, so no socket gets as far as a table.
		long units = controller == NONE || controller == k_saved_game_no_controller ? 1 : 3;
		long unit = k_saved_game_hard_disk;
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
					{
						break;
					}
					long current = iterator.index++;
					if (location.type == type)
					{
						// The generation, slot, device and type go where saved_game_storage.h places them.
						indices[count++] =
							(((((saved_game_storage_get_cache()->generation & k_saved_game_index_generation_mask) <<
								(k_saved_game_index_generation_shift - k_saved_game_index_slot_shift)) |
							(current & k_saved_game_index_slot_mask)) <<
								(k_saved_game_index_slot_shift - k_saved_game_index_unit_shift) |
							(unit & k_saved_game_index_unit_mask)) << k_saved_game_index_unit_shift) |
							SAVED_GAME_INDEX_TYPE(type);
					}
				}
				while (count < *capacity);
			}
			// Each controller has two memory units, counted from 1.
			switch (controller)
			{
			case 0:
				unit = pass + 1;
				break;
			case 1:
				unit = pass + 3;
				break;
			case 2:
				unit = pass + 5;
				break;
			case 3:
				unit = pass + 7;
				break;
			case NONE:
			case k_saved_game_no_controller:
				unit++;
				break;
			default:
				__assume(0);
				break;
			}
		}
		if (include_builtin)
		{
			s_saved_game_storage_cache *files = (s_saved_game_storage_cache *)g_saved_game_storage_cache;
			long index = 0;
			long builtin_count = files->builtin_file_count;
			for (; count < *capacity && index < builtin_count; index++)
			{
				if (files->builtin_files[index].type == type)
				{
					long generation = files->generation;
					indices[count++] = SAVED_GAME_INDEX_TYPE(type) |
						((index & k_saved_game_index_slot_mask) << k_saved_game_index_slot_shift) |
						(1 << k_saved_game_index_builtin_bit) |
						((generation & k_saved_game_index_generation_mask) << k_saved_game_index_generation_shift);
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

// Reads a game variant by file index and returns true if the read succeeds and the settings are valid.
// The check runs on a copy because it resets invalid settings, so variant keeps them as read.
// @retail 0x212bc0
bool game_variant_load(long file_index, s_game_variant *variant)
{
	bool result = false;
	if (file_index != NONE && saved_game_file_read_blocking(file_index, variant, sizeof(*variant)))
	{
		// The union gives the copy eight-byte alignment.
		union
		{
			s_game_variant value;
			unsigned __int64 words[sizeof(s_game_variant) / 8];
		} copy;
		copy.value = *variant;
		result = game_variant_validate_or_reset(&copy.value);
	}
	return result;
}

// Returns true if a name matches a disk or built-in variant and any requested load succeeds.
// The search ignores case. A failed load skips other matches of the same type.
// An empty name succeeds only if the caller supplies a variant to fill with Slayer defaults.
// @retail 0x212c20
bool __stdcall game_variant_find_by_name(word const *name, s_game_variant *variant, long *file_index)
{
	bool result = false;
	if (file_index)
		*file_index = NONE;
	if (name[0])
	{
		for (long type = k_saved_game_file_first_variant_type; type <= k_saved_game_file_last_variant_type &&
			!result; type++)
		{
			word candidate[k_saved_game_title_capacity];
			long indices[k_saved_game_location_count];
			// The list reads and updates only the low word of capacity.
			long capacity = k_saved_game_location_count;
			saved_game_list_by_type(k_saved_game_no_controller, type, (word *)&capacity, indices, true);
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
		variant_defaults_initialize(variant, _variant_defaults_slayer);
		result = true;
	}
	return result;
}

/* One of the hill's own rules (engine_flags): only a single team or a lone player on the hill scores. */
enum { _variant_hill_needs_sole_control_bit = 0 };

/* The choice that leaves a vehicle out. Its value depends on how many choices a kind of placement offers. */
enum
{
	_first_or_second_vehicle_none = 7,
	_third_to_fifth_vehicle_none = 4,
	_sixth_or_seventh_vehicle_none = 6
};

/* A matchmaking preset: the variant's name and the game type whose default rules it starts from. */
struct s_matchmaking_ruleset_entry
{
	word const *name;
	/* e_matchmaking_preset. Nothing reads it. */
	long index;
	/* e_variant_defaults */
	long type;
};

PRIVATE s_matchmaking_ruleset_entry const g_matchmaking_ruleset_table[k_matchmaking_preset_count] =
{
	{ L"Slayer Duel", _matchmaking_preset_slayer_duel, _variant_defaults_slayer },
	{ L"Rumble Slayer", _matchmaking_preset_rumble_slayer, _variant_defaults_slayer },
	{ L"Team Slayer", _matchmaking_preset_team_slayer, _variant_defaults_slayer },
	{ L"Rumble Rockets", _matchmaking_preset_rumble_rockets, _variant_defaults_slayer },
	{ L"Team Rockets", _matchmaking_preset_team_rockets, _variant_defaults_slayer },
	{ L"Rumble Shotguns", _matchmaking_preset_rumble_shotguns, _variant_defaults_slayer },
	{ L"Pistols", _matchmaking_preset_pistols, _variant_defaults_slayer },
	{ L"Rifle Duel", _matchmaking_preset_rifle_duel, _variant_defaults_slayer },
	{ L"Brutes", _matchmaking_preset_brutes, _variant_defaults_slayer },
	{ L"Sword Duel", _matchmaking_preset_sword_duel, _variant_defaults_slayer },
	{ L"Snipers", _matchmaking_preset_snipers, _variant_defaults_slayer },
	{ L"Elimination", _matchmaking_preset_elimination, _variant_defaults_slayer },
	{ L"Multi Flag CTF", _matchmaking_preset_multi_flag, _variant_defaults_capture_the_flag },
	{ L"Classic CTF", _matchmaking_preset_classic_flag, _variant_defaults_capture_the_flag },
	{ L"Shotgun CTF", _matchmaking_preset_shotgun_flag, _variant_defaults_capture_the_flag },
	{ L"1 Flag CTF", _matchmaking_preset_one_flag, _variant_defaults_capture_the_flag },
	{ L"1 Flag CTF Fast", _matchmaking_preset_one_flag_fast, _variant_defaults_capture_the_flag },
	{ L"Multi Bomb", _matchmaking_preset_multi_bomb, _variant_defaults_assault },
	{ L"Assault", _matchmaking_preset_assault, _variant_defaults_assault },
	{ L"Rapid Assault", _matchmaking_preset_rapid_assault, _variant_defaults_assault },
	{ L"Major Assault", _matchmaking_preset_major_assault, _variant_defaults_assault },
	{ L"Minor Assault", _matchmaking_preset_minor_assault, _variant_defaults_assault },
	{ L"Crazy King", _matchmaking_preset_crazy_king, _variant_defaults_king_of_the_hill },
	{ L"Team Crazy King", _matchmaking_preset_team_crazy_king, _variant_defaults_king_of_the_hill },
	{ L"Oddball", _matchmaking_preset_oddball, _variant_defaults_oddball },
	{ L"Teamball", _matchmaking_preset_teamball, _variant_defaults_oddball },
	{ L"Three Plots", _matchmaking_preset_three_plots, _variant_defaults_territories },
	{ L"Land Grab", _matchmaking_preset_land_grab, _variant_defaults_territories },
};

// Builds one of the named matchmaking variants by applying preset rules to the game type defaults.
// All times are in seconds. A score limit of 0 disables the score target.
// The round limit is the number of a rule and not a number of rounds. The default, _variant_single_round, plays one.
// Menu setting 0x0f ranges from 0 through 16. Its effect is unknown.
// The Snipers preset puts the sniper rifle and the weapon in slot 13 of the multiplayer weapon list
// on the map. The code does not identify that weapon. Starting weapons have numbers of their own
// (e_starting_weapon_setting), which are not the slots of that list.
// @retail 0x212f40
void game_variant_build_matchmaking_preset(long preset, s_game_variant *variant)
{
	s_matchmaking_ruleset_entry const *entry = &g_matchmaking_ruleset_table[preset];
	word const *source = entry->name;
	game_variant_initialize_defaults(variant, entry->type);
	wchar_t *name = variant->name;
	wcsncpy(name, source, k_variant_name_limit);
	name[k_variant_name_limit] = 0;
	variant->living_player_limit = k_variant_player_limit;
	variant->menu_setting_0f = k_variant_setting_0f_limit;
	switch (preset)
	{
	case _matchmaking_preset_slayer_duel:
		variant->score_limit = 10;
		break;
	case _matchmaking_preset_team_slayer:
		dword_flag_set(&variant->rule_flags, _variant_teams_bit, true);
		break;
	case _matchmaking_preset_rifle_duel:
		variant->score_limit = 10;
		variant->map_pickup_palette = _weapon_set_rifles;
		variant->primary_starting_weapon = _starting_weapon_rifle;
		variant->secondary_starting_weapon = _starting_weapon_pistol;
		variant->third_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fourth_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fifth_vehicle_choice = _third_to_fifth_vehicle_none;
		break;
	case _matchmaking_preset_rumble_rockets:
	case _matchmaking_preset_team_rockets:
		dword_flag_set(&variant->rule_flags, _variant_teams_bit, preset == _matchmaking_preset_team_rockets);
		variant->round_time_limit = 360;
		variant->map_pickup_palette = _weapon_set_rockets;
		dword_flag_set(&variant->rule_flags, _variant_motion_sensor_bit, false);
		variant->suicide_penalty_time = 0;
		variant->primary_starting_weapon = _starting_weapon_rocket_launcher;
		variant->secondary_starting_weapon = _starting_weapon_none;
		break;
	case _matchmaking_preset_rumble_shotguns:
		variant->third_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fourth_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fifth_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->round_time_limit = 360;
		variant->map_pickup_palette = _weapon_set_shotguns;
		variant->primary_starting_weapon = _starting_weapon_shotgun;
		variant->secondary_starting_weapon = _starting_weapon_none;
		variant->sixth_vehicle_choice = _sixth_or_seventh_vehicle_none;
		variant->seventh_vehicle_choice = _sixth_or_seventh_vehicle_none;
		break;
	case _matchmaking_preset_sword_duel:
		variant->map_pickup_palette = _weapon_set_swords;
		variant->score_limit = 10;
		variant->primary_starting_weapon = _starting_weapon_sword;
		variant->secondary_starting_weapon = _starting_weapon_none;
		variant->shield_mode = _variant_triple_shields;
		variant->first_vehicle_choice = _first_or_second_vehicle_none;
		variant->second_vehicle_choice = _first_or_second_vehicle_none;
		variant->third_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fourth_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fifth_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->sixth_vehicle_choice = _sixth_or_seventh_vehicle_none;
		variant->seventh_vehicle_choice = _sixth_or_seventh_vehicle_none;
		break;
	case _matchmaking_preset_pistols:
		variant->map_pickup_palette = _weapon_set_pistol_pair;
		variant->primary_starting_weapon = _starting_weapon_pistol;
		variant->secondary_starting_weapon = _starting_weapon_none;
		break;
	case _matchmaking_preset_brutes:
		variant->map_pickup_palette = _weapon_set_brute;
		variant->primary_starting_weapon = _starting_weapon_brute;
		variant->secondary_starting_weapon = _starting_weapon_none;
		break;
	case _matchmaking_preset_snipers:
		variant->map_pickup_palette = _weapon_set_sniper_and_slot_13;
		dword_flag_set(&variant->rule_flags, _variant_motion_sensor_bit, false);
		variant->secondary_starting_weapon = _starting_weapon_pistol;
		variant->primary_starting_weapon = _starting_weapon_sniper_rifle;
		variant->first_vehicle_choice = _first_or_second_vehicle_none;
		variant->second_vehicle_choice = _first_or_second_vehicle_none;
		variant->third_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fourth_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fifth_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->sixth_vehicle_choice = _sixth_or_seventh_vehicle_none;
		variant->seventh_vehicle_choice = _sixth_or_seventh_vehicle_none;
		break;
	case _matchmaking_preset_elimination:
		variant->score_limit = 0;
		variant->round_limit = _first_to_three_rounds;
		variant->starting_lives = 1;
		break;
	case _matchmaking_preset_rumble_slayer:
		variant->round_time_limit = 360;
		break;
	case _matchmaking_preset_oddball:
		variant->round_time_limit = 360;
		break;
	case _matchmaking_preset_teamball:
		dword_flag_set(&variant->rule_flags, _variant_teams_bit, true);
		variant->team_respawn_mode = _variant_respawn_with_teammate;
		variant->respawn_time = 10;
		break;
	case _matchmaking_preset_crazy_king:
		variant->team_respawn_mode = _variant_respawn_with_teammate;
		variant->round_time_limit = 360;
		break;
	case _matchmaking_preset_team_crazy_king:
		dword_flag_set(&variant->rule_flags, _variant_teams_bit, true);
		variant->team_respawn_mode = _variant_respawn_with_teammate;
		variant->respawn_time = 10;
		variant->engine_flags |= 1 << _variant_hill_needs_sole_control_bit;
		variant->score_limit = 60;
		break;
	case _matchmaking_preset_classic_flag:
		variant->engine_flags |= (1 << _variant_touch_return_bit) | (1 << _variant_home_flag_bit);
		break;
	case _matchmaking_preset_shotgun_flag:
		variant->engine_flags |= (1 << _variant_touch_return_bit) | (1 << _variant_home_flag_bit);
		variant->map_pickup_palette = _weapon_set_shotguns;
		variant->primary_starting_weapon = _starting_weapon_shotgun;
		variant->secondary_starting_weapon = _starting_weapon_none;
		variant->third_vehicle_choice = _third_to_fifth_vehicle_none;
		variant->fifth_vehicle_choice = _third_to_fifth_vehicle_none;
		break;
	case _matchmaking_preset_one_flag:
		variant->round_limit = _play_four_rounds;
		variant->round_time_limit = 180;
		variant->score_limit = 1;
		variant->flag.objective_mode = _variant_one_team_objective;
		break;
	case _matchmaking_preset_one_flag_fast:
		variant->round_limit = _play_four_rounds;
		variant->round_time_limit = 120;
		variant->respawn_time = 5;
		variant->score_limit = 1;
		variant->suicide_penalty_time = 5;
		variant->flag.objective_mode = _variant_one_team_objective;
		variant->flag.reset_time = 15;
		break;
	case _matchmaking_preset_assault:
		variant->round_limit = _play_four_rounds;
		variant->score_limit = 1;
		variant->round_time_limit = 180;
		variant->flag.objective_mode = _variant_one_team_objective;
		break;
	case _matchmaking_preset_rapid_assault:
		variant->round_limit = _play_four_rounds;
		variant->respawn_time = 5;
		variant->round_time_limit = 120;
		variant->score_limit = 1;
		variant->suicide_penalty_time = 5;
		variant->flag.objective_mode = _variant_one_team_objective;
		variant->flag.reset_time = 20;
		break;
	case _matchmaking_preset_minor_assault:
		variant->flag.objective_mode = _variant_neutral_objective;
		variant->flag.bomb_arming_time = 10;
		break;
	case _matchmaking_preset_multi_flag:
		variant->round_time_limit = 720;
		break;
	case _matchmaking_preset_multi_bomb:
		variant->round_time_limit = 720;
		break;
	case _matchmaking_preset_major_assault:
		variant->flag.objective_mode = _variant_neutral_objective;
		variant->flag.bomb_arming_time = 10;
		variant->round_time_limit = 720;
		break;
	case _matchmaking_preset_three_plots:
		dword_flag_set(&variant->rule_flags, _variant_teams_bit, true);
		variant->team_respawn_mode = _variant_respawn_with_teammate;
		variant->suicide_penalty_time = 5;
		variant->territories.neutralization_time = 3;
		variant->score_limit = 180;
		break;
	case _matchmaking_preset_land_grab:
		dword_flag_set(&variant->rule_flags, _variant_teams_bit, true);
		variant->round_time_limit = 720;
		variant->territories.territory_count = 5;
		variant->team_respawn_mode = _variant_respawn_with_teammate;
		break;
	}
}

#include <xtl.h>

// Returns true if it copies the path of a stored file's directory after waiting for storage.
// path holds k_saved_game_path_capacity bytes. Returns false for a built-in or unknown file.
// @retail 0x2160b0
bool saved_game_get_directory(long file_index, char *path)
{
	bool result = false;
	if (!SAVED_GAME_INDEX_IS_BUILTIN(file_index))
	{
		s_saved_game_file_location location;
		location.directory[0] = 0;
		location.display_name[0] = 0;
		async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
		if (saved_game_file_get_location(file_index, &location))
		{
			strncpy(path, location.directory, k_saved_game_path_capacity);
			path[k_saved_game_path_capacity - 1] = 0;
			result = true;
		}
	}
	return result;
}

// Waits for storage and tries to delete the save from its device.
// Removes the location from the active cache even if the device is unavailable or deletion fails.
// Without a cache it finds only retained profile indices. The game keeps locations for signed-in disk profiles
// and only indices for built-ins. Removing a save leaves the retained list unchanged. Skips NONE and unknown files.
// @retail 0x215e60
void __stdcall saved_game_file_remove_from_storage(long file_index)
{
	if (file_index != NONE)
	{
		async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
		long unit = SAVED_GAME_INDEX_UNIT(file_index);
		// The location has four more bytes behind it here, as in s_saved_game_read_location.
		struct
		{
			s_saved_game_file_location location;
			byte unused_after_location[4];
			s_saved_game_name name;
		} save_record;
		s_saved_game_file_location &location = save_record.location;
		location.directory[0] = 0;
		location.display_name[0] = 0;
		if (saved_game_file_get_location(file_index, &location))
		{
			if (!SAVED_GAME_INDEX_IS_BUILTIN(file_index))
			{
				char root[k_drive_root_capacity] = "";
				char drive;
				if (memory_unit_get_drive_letter(unit, &drive))
				{
					save_record.name.text[0] = 0;
					long type = SAVED_GAME_INDEX_TYPE(file_index);
					// Taking a reference keeps the type on the stack, to match the original's code.
					long const &type_reference = type;
					save_record.name.fill(type_reference, location.display_name, location.language);
					XDeleteSaveGame(saved_game_storage_get_root(unit, root, k_drive_root_capacity),
						save_record.name.text);
				}
			}
			saved_game_storage_remove_location(file_index);
		}
	}
}

#include "files.h"

// Creates a hard disk save with an empty data file, caches its location and returns its file index or NONE.
// A variant also gets SaveImage.xbx, the picture that the console's own menu shows for it.
// If the cache exists, g_saved_game_storage_globals.last_error gets the result.
// @retail 0x215c00
long saved_game_file_allocate_disk_slot(long type, wchar_t const *display_name)
{
	long result = NONE;
	async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
	if (g_saved_game_storage_cache)
	{
		// Unrecognized directories count against the disk limit even though the catalog omits them.
		long count = saved_game_storage_count_directories(k_saved_game_hard_disk);
		if ((!g_saved_game_storage_cache ||
			((s_saved_game_storage_cache *)g_saved_game_storage_cache)->locations.count < k_saved_game_location_count) &&
			count < k_saved_game_location_count)
		{
			// index holds the language until saved_game_storage_add_location replaces it with the new slot.
			long index = g_saved_game_storage_globals.language;
			s_saved_game_name name;
			name.text[0] = 0;
			if (name.fill(type, display_name, index))
			{
				char directory[k_saved_game_path_capacity] = "";
				char root[k_drive_root_capacity];
				saved_game_storage_get_root(k_saved_game_hard_disk, root, k_drive_root_capacity);
				if (!XCreateSaveGame(root, name.text, CREATE_NEW, k_saved_game_no_flags, directory, sizeof(directory)))
				{
					struct
					{
						s_saved_game_file_location location;
						byte unused_after_location[4];
					} new_entry;
					s_saved_game_file_location &location = new_entry.location;
					memset(&location, 0, sizeof(location));
					char path[k_saved_game_path_capacity];
					path[0] = 0;
					wcsncpy(location.display_name, display_name, k_saved_game_name_length);
					location.display_name[k_saved_game_name_length] = 0;
					location.type = type;
					location.language = (char)index;
					strncpy(location.directory, directory, sizeof(location.directory));
					location.directory[sizeof(location.directory) - 1] = 0;
					saved_game_compose_file_path(location.directory, path, type);
					// An s_file_location whose handle and position are joined in state, to match the original's code.
					struct
					{
						dword signature;
						word flags;
						short location;
						char path[k_saved_game_path_capacity];
						__int64 state;
					} file;
					// The image writer reads only the directory, which is the first field of a location. The new
					// directory's buffer can stand in for one.
					if (file_ref_create((s_file_location *)&file, false, path) &&
						file_ref_create_on_disk((s_file_location *)&file) &&
						saved_game_file_write_save_image(type, (s_saved_game_file_location *)directory) &&
						saved_game_storage_add_location(k_saved_game_hard_disk,
							(c_location_record const *)&location, &index))
					{
						// The device bits stay 0, which is the hard disk.
						long generation = ((s_saved_game_storage_cache *)g_saved_game_storage_cache)->generation;
						result = (((generation & k_saved_game_index_generation_mask) <<
							(k_saved_game_index_generation_shift - k_saved_game_index_slot_shift) |
							(index & k_saved_game_index_slot_mask)) << k_saved_game_index_slot_shift) |
							SAVED_GAME_INDEX_TYPE(type);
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
					g_saved_game_storage_globals.last_error =
						saved_game_storage_has_free_blocks(saved_game_file_type_size_in_blocks(type)) ?
						_saved_game_error_failed : _saved_game_error_no_space;
				else
					g_saved_game_storage_globals.last_error = _saved_game_error_none;
			}
		}
		else
		{
			g_saved_game_storage_globals.last_error = _saved_game_error_too_many_files;
		}
	}
	return result;
}

struct s_saved_game_file_task_view;

// Returns true if it queues a read of the auxiliary file's header and body in a save's directory.
// The task computes a signature from both parts. It fails if the signature differs from the one
// stored immediately after them. The file's name is misspelled on the disk too.
// @retail 0x2174b0
bool __stdcall saved_game_auxiliary_read_begin(long file_index, void *header, long header_size, void *body,
	long body_size, s_saved_game_file_task_view *task)
{
	bool result = false;
	char path[k_saved_game_path_capacity];
	path[0] = 0;
	if (saved_game_get_directory(file_index, path))
	{
		string_append_suffix(path, "auxilary.bin");
		result = signed_file_read_begin(path, header, header_size, body, body_size, false,
			(s_saved_game_file_task *)task);
	}
	return result;
}

// Returns true if it queues a write of the auxiliary file's header, body and signature in a save's directory.
// A NULL header reserves space and ignores the body.
// @retail 0x217520
bool __stdcall saved_game_auxiliary_write_begin(long file_index, void const *header, long header_size, void const *body,
	long body_size, s_saved_game_file_task_view *task)
{
	bool result = false;
	char path[k_saved_game_path_capacity];
	path[0] = 0;
	if (saved_game_get_directory(file_index, path))
	{
		string_append_suffix(path, "auxilary.bin");
		result = signed_file_write_begin(path, (void *)header, header_size, (void *)body, body_size, false,
			(s_saved_game_file_task *)task);
	}
	return result;
}

// Validates the variant in place, saves a copy and returns whether the write succeeds.
// If the variant's name is not empty and differs from the save's display name, this also requests a rename.
// With a file index of NONE, returns true immediately.
// @retail 0x212ec0
bool game_variant_store(s_game_variant *variant, long file_index)
{
	// Taking the address keeps the file index on the stack, to match the original's code.
	long const *selected_file = &file_index;
	bool success = true;
	if (*selected_file != NONE)
	{
		// A failed check replaces the caller's variant with Slayer defaults, which are then saved.
		game_variant_validate_or_reset(variant);

		// The union gives the copy eight-byte alignment.
		union
		{
			s_game_variant variant;
			unsigned __int64 words[sizeof(s_game_variant) / 8];
		} copy;
		copy.variant = *variant;
		success = saved_game_file_write_synchronous(*selected_file, &copy.variant, sizeof(copy), variant->name);
	}
	return success;
}
