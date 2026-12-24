/* The storage cache holds built-in files and one table of hard disk profiles, variants and playlists.
   A separate table keeps signed-in profiles available when the game releases the cache. */

#ifndef SAVED_GAME_STORAGE_H
#define SAVED_GAME_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* The low four bits of a file index select the file type. These values also index the tables
   of storage names and localized labels. */
enum e_saved_game_type
{
	_saved_game_type_profile,
	_saved_game_type_slayer,
	_saved_game_type_king_of_the_hill,
	_saved_game_type_race,
	_saved_game_type_oddball,
	_saved_game_type_juggernaut,
	_saved_game_type_headhunter,
	_saved_game_type_capture_the_flag,
	_saved_game_type_assault,
	_saved_game_type_territories,
	_saved_game_type_playlist,

	k_saved_game_file_type_count,

	k_saved_game_file_first_variant_type = _saved_game_type_slayer,
	k_saved_game_file_last_variant_type = _saved_game_type_territories
};

/* Each entry stores the directory and up to 16 characters of the display name.
   The scan strips a recognized type prefix and records its language separately. */
struct s_saved_game_file_location
{
	char name[0x14];
	wchar_t display_name[0x12];
	long type;
	byte unknown3c;
	char language;
	byte unknown3e[2];
};
typedef char assert_saved_game_file_location_size[(sizeof(s_saved_game_file_location) == 0x40) ? 1 : -1];
typedef char assert_saved_game_file_location_type[(offsetof(s_saved_game_file_location, type) == 0x38) ? 1 : -1];

enum
{
	k_saved_game_builtin_file_count = 101,
	k_saved_game_location_count = 0x1000
};

/* Bit 21 of the file index marks a built-in profile (type 0) or variant held in memory. */
struct s_saved_game_builtin_file
{
	long type;
	byte data[0x1e0];
};
typedef char assert_saved_game_builtin_file_size[(sizeof(s_saved_game_builtin_file) == 0x1e4) ? 1 : -1];

struct s_saved_game_location_table
{
	long count;
	s_saved_game_file_location entries[k_saved_game_location_count];
};
typedef char assert_saved_game_location_table_size[(sizeof(s_saved_game_location_table) == 0x40004) ? 1 : -1];

/* The iterator walks one device. The caller advances the index after copying each location. */
struct s_saved_game_location_iterator
{
	s_saved_game_location_table *table;
	long index;
};

/* The copy fails past the last entry and leaves the destination unchanged. */
inline bool saved_game_location_iterator_get(s_saved_game_location_iterator *iterator, s_saved_game_file_location *location)
{
	bool result = false;

	if (iterator->index < iterator->table->count)
	{
		*location = iterator->table->entries[iterator->index];
		result = true;
	}
	return result;
}

/* The hard disk is memory unit zero. File indices carry the cache generation so a new cache
   can detect indices left over from the previous one. */
struct s_saved_game_storage_cache
{
	long builtin_file_count;
	s_saved_game_builtin_file builtin_files[k_saved_game_builtin_file_count];
	s_saved_game_location_table locations;
	long generation;
	byte copy_buffer[0x20000];
};
typedef char assert_saved_game_storage_cache_size[(sizeof(s_saved_game_storage_cache) == 0x6bf00) ? 1 : -1];
typedef char assert_saved_game_storage_cache_locations[(offsetof(s_saved_game_storage_cache, locations) == 0xbef8) ? 1 : -1];
typedef char assert_saved_game_storage_cache_generation[(offsetof(s_saved_game_storage_cache, generation) == 0x4befc) ? 1 : -1];
typedef char assert_saved_game_storage_cache_copy_buffer[(offsetof(s_saved_game_storage_cache, copy_buffer) == 0x4bf00) ? 1 : -1];

/* Before releasing the cache, the game saves the directory details for signed-in profiles on disk. */
struct s_saved_game_cached_profile
{
	void *file_index;
	byte location[0x40];
};

/* The file lock follows the fourth entry. After moving an entry, saved_game_forget_profile_index
   reads the count again from this table. */
struct s_saved_game_profile_cache
{
	long count;
	s_saved_game_cached_profile entries[4];
};
typedef char assert_55c160_size[(sizeof(s_saved_game_profile_cache) == 0x114) ? 1 : -1];

/* The lock records the file and owning thread. saved_game_file_acquire_lock returns
   the address of the free flag. */
struct s_saved_game_file_lock
{
	bool free;
	long file_index;
	dword thread;
};
typedef char assert_saved_game_file_lock_size[(sizeof(s_saved_game_file_lock) == 0xc) ? 1 : -1];

/* The cache pointer stays NULL until saved_game_cache_allocate runs. */
extern void *g_saved_game_storage_cache;

/* saved_game_storage_initialize clears this entire structure at once. */
struct s_saved_game_storage_globals
{
	/* The game leaves the first 0x11c bytes unused. */
	byte reserved[0x11c];
	/* Shutdown waits for storage to become idle. */
	bool is_idle;
	bool is_initialized;
	/* Memory setup sets this flag and disposal clears it. Nothing reads it. */
	byte is_memory_active;
	/* This flag stays set from cache release until player_slots_refresh_profile_indices finishes. */
	byte has_retained_locations;
	/* Bit zero requests a fresh list of files on the hard disk. */
	long refresh_flags;
	long last_error;
	/* NONE means that no map string list supplies the file type names. */
	long type_names_index;
	long next_cache_generation;
	s_saved_game_profile_cache table;
	s_saved_game_file_lock file_lock;
	/* New files use this language for their names. */
	long language;
};
typedef char assert_saved_game_storage_globals_size[(sizeof(s_saved_game_storage_globals) == 0x254) ? 1 : -1];
typedef char assert_saved_game_storage_globals_table[(offsetof(s_saved_game_storage_globals, table) == 0x130) ? 1 : -1];
typedef char assert_saved_game_storage_globals_file_lock[(offsetof(s_saved_game_storage_globals, file_lock) == 0x244) ? 1 : -1];
extern s_saved_game_storage_globals g_saved_game_storage_globals;



/* Both startup and shutdown clear this record. Startup then sets the initialization flag. */
struct s_saved_game_initialization_state
{
	dword field_0;
	bool is_initialized;
};
extern s_saved_game_initialization_state g_saved_game_storage_initialization;

inline s_saved_game_storage_cache *saved_game_storage_get_cache(void)
{
	return (s_saved_game_storage_cache *)g_saved_game_storage_cache;
}

void saved_game_storage_initialize(void);
void saved_game_storage_update(void);
bool saved_game_file_read_synchronous(long file_index, void *buffer, long size, wchar_t *display_name);
bool __stdcall saved_game_storage_ensure_directory(char const *path);
void saved_game_storage_remove_location(long file_index);
const char *saved_game_type_get_storage_name(long type);
long saved_game_type_get_name_id(long type);
bool saved_game_file_write_save_image(long type, s_saved_game_file_location *location);
wchar_t const *saved_game_storage_get_default_profile_name(long language);
wchar_t const *saved_game_type_get_profile_name(long language);
wchar_t const *saved_game_type_get_slayer_name(long language);
wchar_t const *saved_game_type_get_king_of_the_hill_name(long language);
wchar_t const *saved_game_type_get_race_name(long language);
wchar_t const *saved_game_type_get_oddball_name(long language);
wchar_t const *saved_game_type_get_juggernaut_name(long language);
wchar_t const *saved_game_type_get_headhunter_name(long language);
wchar_t const *saved_game_type_get_capture_the_flag_name(long language);
wchar_t const *saved_game_type_get_assault_name(long language);
wchar_t const *saved_game_type_get_territories_name(long language);
wchar_t const *saved_game_type_get_playlist_name(long language);

/* When a localized type name is available, the game prefixes the display name with
   that label and the separator ": ". */
bool saved_game_format_display_name(long type, wchar_t *name, wchar_t const *display_name, long language);

/* Slot allocation, file removal and checks for available names use the same formatted name. */
struct s_saved_game_name
{
	word text[128];

	bool fill(long type, word const *display_name, long language)
	{
		return saved_game_format_display_name(type, text, display_name, language);
	}
};

#endif
