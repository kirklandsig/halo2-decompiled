/* The storage cache holds built-in files and one table of hard disk profiles, variants and playlists.
   A separate table keeps signed-in profiles available when the game releases the cache. */

#ifndef SAVED_GAME_STORAGE_H
#define SAVED_GAME_STORAGE_H

#include "saved_game_variant_types.h"
#include <stddef.h>
#include "base_definitions.h"
#include "languages.h"
#include "saved_game_file_names.h"
#include "layout_checks.h"

/* The most characters of a save's name, without the 0 that ends it, and the room for the path of a save's directory
   or file. */
enum
{
	k_saved_game_name_length = 16,
	k_saved_game_path_capacity = 256,
	k_saved_game_directory_capacity = 0x14,
	k_saved_game_copy_chunk_size = 0x20000,
	k_drive_root_capacity = 8 /* a drive's letter, colon and backslash */
};

/* Each entry stores the directory and up to k_saved_game_name_length characters of the display name.
   The scan strips a recognized type prefix and records its language separately. */
struct s_saved_game_file_location
{
	char name[k_saved_game_directory_capacity];
	wchar_t display_name[0x12];
	long type;
	byte unknown3c;
	char language;
	byte unknown3e[2];
};
CHECK_SIZE(s_saved_game_file_location, 0x40);
CHECK_OFFSET(s_saved_game_file_location, type, 0x38);

enum
{
	k_saved_game_builtin_file_count = 101,
	k_saved_game_location_count = 0x1000,
	k_saved_game_hard_disk = 0,

	/* The cache generation has nine bits in a file index. */
	k_saved_game_cache_generation_count = 512,

	k_saved_playlist_size = 0x15cb8
};

/* A file index packs the save type into bits 0 to 3, the storage device into bits 4 to 7 (0 is the hard
   disk), the slot in the device's table into bits 8 to 20 and the cache generation into bits 22 to 30.
   Bit 21 marks a built-in profile or variant, whose slot is its place among the built-in files. */
enum
{
	k_saved_game_index_type_mask = 0xf,
	k_saved_game_index_unit_shift = 4,
	k_saved_game_index_unit_mask = 0xf,
	k_saved_game_index_slot_shift = 8,
	k_saved_game_index_slot_mask = 0x1fff,
	k_saved_game_index_builtin_bit = 21,
	k_saved_game_index_generation_shift = 22,
	k_saved_game_index_generation_mask = 0x1ff
};

#define SAVED_GAME_INDEX_TYPE(file_index) ((file_index) & k_saved_game_index_type_mask)
#define SAVED_GAME_INDEX_UNIT(file_index) (((file_index) >> k_saved_game_index_unit_shift) & k_saved_game_index_unit_mask)
#define SAVED_GAME_INDEX_SLOT(file_index) (((file_index) >> k_saved_game_index_slot_shift) & k_saved_game_index_slot_mask)
#define SAVED_GAME_INDEX_IS_BUILTIN(file_index) ((bool)(((dword)(file_index) >> k_saved_game_index_builtin_bit) & 1))

/* Why the last save or load failed: g_saved_game_storage_globals.last_error and the state of a file task.
   dialog_show_profile_storage_error and dialog_show_variant_storage_error choose their message by it. */
enum e_saved_game_error
{
	_saved_game_error_none = 0,
	/* The device holds the most saves that the game can list, or every default name is taken. */
	_saved_game_error_too_many_files = 1,
	/* Too few free blocks, or a file that opened could not be written. */
	_saved_game_error_no_space = 2,
	/* The file opened, but its data could not be read or its signature does not match. */
	_saved_game_error_damaged = 3,
	/* Any other failure. Tasks start with it, so it stays if the file does not open. */
	_saved_game_error_failed = 4
};

/* A built-in profile (type 0) or variant held in memory. */
struct s_saved_game_builtin_file
{
	long type;
	byte data[0x1e0];
};
CHECK_SIZE(s_saved_game_builtin_file, 0x1e4);

struct s_saved_game_location_table
{
	long count;
	s_saved_game_file_location entries[k_saved_game_location_count];
};
CHECK_SIZE(s_saved_game_location_table, 0x40004);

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
	byte copy_buffer[k_saved_game_copy_chunk_size];
};
CHECK_SIZE(s_saved_game_storage_cache, 0x6bf00);
CHECK_OFFSET(s_saved_game_storage_cache, locations, 0xbef8);
CHECK_OFFSET(s_saved_game_storage_cache, generation, 0x4befc);
CHECK_OFFSET(s_saved_game_storage_cache, copy_buffer, 0x4bf00);

/* Before releasing the cache, the game saves the directory details for signed-in profiles on disk. */
struct s_saved_game_cached_profile
{
	void *file_index;
	byte location[0x40];
};

/* The file lock follows the fourth entry. After moving an entry, saved_game_forget_profile_index
   reads the count again from this table. */
enum { k_retained_profile_limit = 4 }; /* one for each local player */
struct s_saved_game_profile_cache
{
	long count;
	s_saved_game_cached_profile entries[k_retained_profile_limit];
};
CHECK_SIZE(s_saved_game_profile_cache, 0x114);

/* The lock records the file and owning thread. saved_game_file_acquire_lock returns
   the address of the free flag. */
struct s_saved_game_file_lock
{
	bool free;
	long file_index;
	dword thread;
};
CHECK_SIZE(s_saved_game_file_lock, 0xc);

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
	/* k_saved_game_refresh_disk_flag requests a fresh list of files on the hard disk. */
	long refresh_flags;
	/* e_saved_game_error */
	long last_error;
	/* NONE means that no map string list supplies the file type names. */
	long type_names_index;
	long next_cache_generation;
	s_saved_game_profile_cache table;
	s_saved_game_file_lock file_lock;
	/* New files use this language for their names. */
	long language;
};
CHECK_SIZE(s_saved_game_storage_globals, 0x254);
CHECK_OFFSET(s_saved_game_storage_globals, table, 0x130);
CHECK_OFFSET(s_saved_game_storage_globals, file_lock, 0x244);
extern s_saved_game_storage_globals g_saved_game_storage_globals;

enum
{
	k_saved_game_refresh_disk_flag = 1,
	/* A new cache asks for this. Nothing reads the second bit. */
	k_saved_game_refresh_all_flags = 3
};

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
bool saved_game_file_write_synchronous(long file_index, void *buffer, long size, wchar_t *display_name);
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

/* the room for a save's name after its localized type and the separator */
enum { k_saved_game_full_name_capacity = 128 };

/* Slot allocation, file removal and checks for available names use the same formatted name. */
struct s_saved_game_name
{
	word text[k_saved_game_full_name_capacity];

	bool fill(long type, word const *display_name, long language)
	{
		return saved_game_format_display_name(type, text, display_name, language);
	}
};

#endif
