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
#include "player_profile_storage.h"

/* Display names and full names count wide characters. Directory and path buffers count bytes. */
enum
{
	k_saved_game_name_length = 16,  /* excludes the terminator */
	k_saved_game_display_name_capacity = k_saved_game_name_length + 2,  /* terminator and one spare word */
	k_saved_game_full_name_capacity = 128,  /* localized type, separator, display name and terminator */
	k_saved_game_path_capacity = 256,
	k_saved_game_directory_capacity = 0x14,
	k_saved_game_copy_chunk_size = 0x20000,
	k_drive_root_capacity = 8  /* room for the drive letter, colon, backslash and terminator */
};

enum
{
	k_saved_game_builtin_file_count = 101,
	k_saved_game_location_count = 0x1000,
	k_saved_game_hard_disk = 0,

	/* The cache generation has nine bits in a file index. */
	k_saved_game_cache_generation_count = 512,

	k_saved_playlist_size = 0x15cb8,  /* bytes before the signature */
	k_saved_game_reserved_bytes = 0x11c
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
	k_saved_game_index_generation_mask = k_saved_game_cache_generation_count - 1
};

#define SAVED_GAME_INDEX_TYPE(file_index) ((file_index) & k_saved_game_index_type_mask)
#define SAVED_GAME_INDEX_UNIT(file_index) \
	(((file_index) >> k_saved_game_index_unit_shift) & k_saved_game_index_unit_mask)
#define SAVED_GAME_INDEX_SLOT(file_index) \
	(((file_index) >> k_saved_game_index_slot_shift) & k_saved_game_index_slot_mask)
#define SAVED_GAME_INDEX_IS_BUILTIN(file_index) ((bool)(((dword)(file_index) >> k_saved_game_index_builtin_bit) & 1))

/* The file task and g_saved_game_storage_globals.last_error record the reason for a failure.
   dialog_show_profile_storage_error and dialog_show_variant_storage_error choose their message by it. */
enum e_saved_game_error
{
	_saved_game_error_none = 0,
	/* The cached list or the count of all save directories has reached k_saved_game_location_count,
	   or every default name is taken. */
	_saved_game_error_too_many_files = 1,
	/* Too few free blocks, or a file that opened could not be written. */
	_saved_game_error_no_space = 2,
	/* The file opened, but its data could not be read or its signature does not match. */
	_saved_game_error_damaged = 3,
	/* Any other failure. Tasks start with it, so it stays if the file does not open. */
	_saved_game_error_failed = 4
};

enum
{
	k_saved_game_refresh_disk_flag = 1,
	/* A new cache asks for this. Nothing reads the second bit. */
	k_saved_game_refresh_all_flags = 3
};

/* Each entry stores the directory and up to k_saved_game_name_length characters of the display name.
   The scan strips a recognized type prefix and records its language separately. */
struct s_saved_game_file_location
{
	char name[k_saved_game_directory_capacity];  /* directory path from the drive */
	wchar_t display_name[k_saved_game_display_name_capacity];
	long type;  /* e_saved_game_type */
	byte unknown3c;
	char language;  /* e_language used when saving, or the prefix language on a scan. NONE if unmatched. */
	byte unknown3e[2];
};
CHECK_SIZE(s_saved_game_file_location, 0x40);
CHECK_OFFSET(s_saved_game_file_location, type, 0x38);

/* The menu cache stores the default profile and built-in variants in slots large enough for either. */
struct s_saved_game_builtin_file
{
	long type;  /* e_saved_game_type */
	byte data[k_saved_profile_size];
};
CHECK_SIZE(s_saved_game_builtin_file, 0x1e4);

/* The disk scan fills the cache in directory order. It uses plain entries where
   s_location_storage_table constructs each location. */
struct s_saved_game_location_table
{
	long count;
	s_saved_game_file_location entries[k_saved_game_location_count];

	bool full() const { return count == k_saved_game_location_count; }
	long new_index() { return count++; }
	s_saved_game_file_location *get(long index) { return &entries[index]; }
};
CHECK_SIZE(s_saved_game_location_table, 0x40004);

// The constructor in saved_game_catalog.cpp clears the directory and display names.
class c_location_record : public s_saved_game_file_location
{
public:
	c_location_record();
};

/* Allocation and catalog insertion use this view of s_saved_game_location_table so the
   cache can construct the entries and the catalog can assign a complete c_location_record. */
struct s_location_storage_table
{
	__forceinline s_location_storage_table() : count(0)
	{
	}

	long count;
	c_location_record entries[k_saved_game_location_count];
};
CHECK_SIZE(s_location_storage_table, sizeof(s_saved_game_location_table));

/* The iterator walks one device. The caller advances the index after copying each location. */
struct s_saved_game_location_iterator
{
	s_saved_game_location_table *table;
	long index;
};

/* Shared memory holds one cache. File indices carry its generation so signed-in players
   can recognize an old index when the cache returns. */
struct s_saved_game_storage_cache
{
	long builtin_file_count;
	s_saved_game_builtin_file builtin_files[k_saved_game_builtin_file_count];
	s_saved_game_location_table locations;
	long generation;  /* wraps every k_saved_game_cache_generation_count allocations */
	byte copy_buffer[k_saved_game_copy_chunk_size];  /* shared by rename tasks under the file lock */
};
CHECK_SIZE(s_saved_game_storage_cache, 0x6bf00);
CHECK_OFFSET(s_saved_game_storage_cache, locations, 0xbef8);
CHECK_OFFSET(s_saved_game_storage_cache, generation, 0x4befc);
CHECK_OFFSET(s_saved_game_storage_cache, copy_buffer, 0x4bf00);

/* Before releasing the cache, the game saves the directory details for signed-in profiles on disk. */
struct s_saved_game_cached_profile
{
	void *file_index;  /* packed file index stored here as a pointer */
	s_saved_game_file_location location;  /* directory saved when the cache is released */
};

/* Storage keeps one entry per signed-in profile. Removing one moves the last entry into its place. */
struct s_saved_game_profile_cache
{
	long count;
	s_saved_game_cached_profile entries[k_local_player_limit];
};
CHECK_SIZE(s_saved_game_profile_cache, 0x114);

/* During a rename only a different thread can update the locked location. The lock blocks
   changes to other locations. The worker sets free after the copy, before writing the main save. */
struct s_saved_game_file_lock
{
	bool free;
	long file_index;
	dword thread;
};
CHECK_SIZE(s_saved_game_file_lock, 0xc);

/* Storage keeps these settings, signed-in profile locations and the rename lock across cache changes. */
struct s_saved_game_storage_globals
{
	byte reserved[k_saved_game_reserved_bytes];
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
	/* The map's string list determines which type prefixes to use. NONE disables all prefixes. */
	long type_names_index;
	long next_cache_generation;  /* assigned at the next allocation, initially 123 */
	s_saved_game_profile_cache table;
	s_saved_game_file_lock file_lock;
	/* New files use this language for their names. */
	long language;
};
CHECK_SIZE(s_saved_game_storage_globals, 0x254);
CHECK_OFFSET(s_saved_game_storage_globals, table, 0x130);
CHECK_OFFSET(s_saved_game_storage_globals, file_lock, 0x244);

/* Both startup and shutdown clear this record. Startup then sets the initialization flag. */
struct s_saved_game_initialization_state
{
	dword field_0;
	bool is_initialized;
};

/* Slot allocation, file removal and checks for available names use the same formatted name. */
struct s_saved_game_name
{
	word text[k_saved_game_full_name_capacity];

	/* Always returns true. Omits the prefix for language NONE or a missing type label. */
	bool fill(long type, word const *display_name, long language)
	{
		return saved_game_format_display_name(type, text, display_name, language);
	}
};

/* The cache is NULL outside the shared memory stage. */
extern void *g_saved_game_storage_cache;
extern s_saved_game_storage_globals g_saved_game_storage_globals;
extern s_saved_game_initialization_state g_saved_game_storage_initialization;

/* The copy fails past the last entry and leaves the destination unchanged. */
inline bool saved_game_location_iterator_get(
	s_saved_game_location_iterator *iterator, s_saved_game_file_location *location)
{
	bool result = false;

	if (iterator->index < iterator->table->count)
	{
		*location = iterator->table->entries[iterator->index];
		result = true;
	}
	return result;
}

inline s_saved_game_storage_cache *saved_game_storage_get_cache(void)
{
	return (s_saved_game_storage_cache *)g_saved_game_storage_cache;
}

/* Tries to create the save directory, selects the current language and requests a disk scan. */
void saved_game_storage_initialize(void);

/* Runs a requested disk scan once storage is initialized and the cache is available. */
void saved_game_storage_update(void);

/* Writes size bytes and keeps sound playing while waiting. A different nonempty display name requests
   a rename first. Returns false if queuing or writing fails. Only a failed task sets last_error here. */
bool saved_game_file_write_synchronous(long file_index, void *buffer, long size, wchar_t *display_name);

/* Returns true if the path exists or creating it succeeds. */
bool __stdcall saved_game_storage_ensure_directory(char const *path);

/* Removes the cached entry and shifts later slots down. Leaves the file on disk.
   Does nothing without a cache or if the slot lies outside the listing. */
void saved_game_storage_remove_location(long file_index);

/* Returns the data file name inside the save directory, or "unknown" for an invalid type. */
const char *saved_game_type_get_storage_name(long type);

/* Returns the string ID for the localized type prefix, or zero for an invalid type. */
long saved_game_type_get_name_id(long type);

/* Writes SaveImage.xbx in the variant's directory. Returns true without writing for other types. */
bool saved_game_file_write_save_image(long type, s_saved_game_file_location *location);

/* The built-in profile name and the type labels below use e_language. Portuguese and unrecognized
   languages use the English text. */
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

#endif
