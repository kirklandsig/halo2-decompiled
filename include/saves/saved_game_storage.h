/* Saved profiles, game variants and playlists: how a file index names one, where the game keeps the list of them
   and how it writes them. Start with the layout of a file index below, then see s_saved_game_storage_cache.
   The cache holds built-in files and one table of hard disk profiles, variants and playlists.
   A separate table keeps the file indices of signed-in profiles and their disk locations when the game
   releases the cache. */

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
	k_saved_game_directory_capacity = 0x14,  /* a save's directory path from the drive */
	k_saved_game_copy_chunk_size = 0x20000,  /* bytes that a rename copies at once from the auxiliary file, which holds a profile's saved campaign */
	k_drive_root_capacity = 8  /* room for the drive letter, colon, backslash and terminator */
};

enum
{
	k_saved_game_builtin_file_count = 101,  /* the most that the cache holds */
	k_saved_game_location_count = 0x1000,  /* the most saves that the list of a device holds */
	k_saved_game_hard_disk = 0,  /* a device number. 1 through 8 are memory units. */

	/* The cache generation has nine bits in a file index. */
	k_saved_game_cache_generation_count = 512,

	k_saved_playlist_size = 0x15cb8,  /* bytes before the signature */
	k_saved_game_reserved_bytes = 0x11c
};

/* A file index packs the save type into bits 0 to 3, the storage device into bits 4 to 7 (0 is the hard
   disk), the slot in the device's table into bits 8 to 20 and the cache generation into bits 22 to 30.
   The generation is a number that changes with each new cache.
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

/* These codes describe save errors in a file task and in g_saved_game_storage_globals.last_error.
   Check the task's succeeded flag to tell whether it worked. A failed rename copy can leave the error at
   _saved_game_error_none. A successful auxiliary read leaves it at _saved_game_error_failed.
   dialog_show_profile_storage_error and dialog_show_variant_storage_error use the code to choose a message. */
enum e_saved_game_error
{
	_saved_game_error_none = 0,
	/* The cached list or the count of all save directories has reached k_saved_game_location_count,
		   or every numbered name that the game proposes, from Halo0001 on, is taken. */
	_saved_game_error_too_many_files = 1,
	/* Too few free blocks, or a file that opened could not be written. */
	_saved_game_error_no_space = 2,
	/* The file opened, but the game could not read its data, calculate or read its signature,
	   or match the two signatures. */
	_saved_game_error_damaged = 3,
	/* The main save did not open, or a new save could not be created although enough blocks are free.
	   The worker, the thread that runs file tasks, sets this error before it tries to read or write the
	   main save. It stays if the file does not open. A failed signed read or write of the auxiliary file
	   also gives this error. A failed auxiliary copy during a rename leaves the task error at
	   _saved_game_error_none. */
	_saved_game_error_failed = 4
};

/* Bits of s_saved_game_storage_globals::refresh_flags. */
enum
{
	k_saved_game_refresh_disk_flag = 1,
	/* A new cache asks for this. Nothing reads the second bit. */
	k_saved_game_refresh_all_flags = 3
};

/* Where a save lies on its device and how the menus show it. An entry stores the directory and up to
   k_saved_game_name_length characters of the display name.
   The scan strips a recognized type prefix and records its language separately. */
struct s_saved_game_file_location
{
	char directory[k_saved_game_directory_capacity];  /* directory path from the drive */
	wchar_t display_name[k_saved_game_display_name_capacity];
	long type;  /* e_saved_game_type */
	byte unknown3c;
	char language;  /* e_language used when saving, or the prefix language on a scan. NONE if unmatched. */
	byte unknown3e[2];
};
CHECK_SIZE(s_saved_game_file_location, 0x40);
CHECK_OFFSET(s_saved_game_file_location, directory, 0);
CHECK_OFFSET(s_saved_game_file_location, type, 0x38);

/* A built-in file, which exists only in the save cache: the default profile or a variant. The data has room for
   either. */
struct s_saved_game_builtin_file
{
	long type;  /* e_saved_game_type */
	byte data[k_saved_profile_size];
};
CHECK_SIZE(s_saved_game_builtin_file, 0x1e4);

/* The saves on one device, in the order the disk scan finds their directories. The entries are plain, where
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

/* Walks the saves of one device. The caller advances the index after copying each location. */
struct s_saved_game_location_iterator
{
	s_saved_game_location_table *table;
	long index;
};

/* The save cache: every file the menus can offer, and a buffer for renames. There is one cache, and only in the
   shared memory stage, which serves the menus, multiplayer and distributed campaigns (e_game_memory_stage).
   File indices carry its generation, a number that changes with each new cache, so that an old index can be
   recognized when the cache returns. */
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

/* The file index of a signed-in profile. Before releasing the cache, the game copies the location
   of a disk profile here. A built-in profile has only an index. */
struct s_saved_game_cached_profile
{
	void *file_index;  /* packed file index stored here as a pointer */
	s_saved_game_file_location location;  /* directory saved when the cache is released */
};

/* The signed-in profiles that have a file, one entry each. Removing one moves the last entry into its place. */
struct s_saved_game_profile_cache
{
	long count;
	s_saved_game_cached_profile entries[k_local_player_limit];
};
CHECK_SIZE(s_saved_game_profile_cache, 0x114);

/* The lock that renames share, with the file being renamed and the thread that asked for it.
   While the lock is held, saved_game_file_set_location accepts updates only for that file and only
   from a different thread. The worker sets free after the copy, before writing the main save. */
struct s_saved_game_file_lock
{
	bool free;
	long file_index;
	dword thread;
};
CHECK_SIZE(s_saved_game_file_lock, 0xc);

/* The state of saved game storage that outlives the cache: settings, signed-in profile locations and the
   rename lock. */
struct s_saved_game_storage_globals
{
	byte reserved[k_saved_game_reserved_bytes];  /* cleared at startup and not used by any code here */
	/* Shutdown, saved_game_get_directory, saved_game_file_allocate_disk_slot and
	   saved_game_file_remove_from_storage wait for this flag when they need it.
	   Startup sets it and nothing clears it afterward, so these waits end at once. */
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
	s_saved_game_profile_cache signed_in_profiles;
	s_saved_game_file_lock file_lock;
	/* New files use this language for their names. */
	long language;
};
CHECK_SIZE(s_saved_game_storage_globals, 0x254);
CHECK_OFFSET(s_saved_game_storage_globals, signed_in_profiles, 0x130);
CHECK_OFFSET(s_saved_game_storage_globals, file_lock, 0x244);

/* Whether storage has been started. Both startup and shutdown clear this record. Startup then sets the flag.
   Nothing reads the record. The game tests is_initialized in s_saved_game_storage_globals. */
struct s_saved_game_initialization_state
{
	dword unknown00;
	bool is_initialized;
};

/* The full name of a save, which XCreateSaveGame and XDeleteSaveGame find it by: a prefix for the type, if the
   map has one, and the display name. */
struct s_saved_game_name
{
	word text[k_saved_game_full_name_capacity];

	/* Builds the full name from the display name and a type prefix in the given language and always returns true.
	   Omits the prefix for language NONE or a missing type label. */
	bool fill(long type, word const *display_name, long language)
	{
		return saved_game_format_display_name(type, text, display_name, language);
	}
};

/* The s_saved_game_storage_cache, or NULL outside the shared memory stage. Some code casts it in place instead of
   calling saved_game_storage_get_cache. Changing one form for the other can change the machine code, so both
   stand. */
extern void *g_saved_game_storage_cache;
extern s_saved_game_storage_globals g_saved_game_storage_globals;
extern s_saved_game_initialization_state g_saved_game_storage_initialization;

/* Copies the location that the iterator has reached and returns true. Past the last entry returns false and
   leaves location unchanged. */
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

/* Returns the save cache with its type, or NULL without one. */
inline s_saved_game_storage_cache *saved_game_storage_get_cache(void)
{
	return (s_saved_game_storage_cache *)g_saved_game_storage_cache;
}

/* Starts saved game storage in the current language and requests a disk scan.
   Tries to create n:\sgf, the directory for hdmu.map, a file that no code here opens.
   The saves themselves use the saved game drive. */
void saved_game_storage_initialize(void);

/* Runs a requested disk scan once storage is initialized and the cache is available. */
void saved_game_storage_update(void);

/* Writes size bytes and returns true only if the write finishes successfully.
   Sound keeps playing during the wait. A different nonempty display name requests a rename first.
   Failure to queue or write returns false. Only a failed task sets last_error here. */
bool saved_game_file_write_synchronous(long file_index, void *buffer, long size, wchar_t *display_name);

/* Returns true if the path exists or creating it succeeds. */
bool __stdcall saved_game_storage_ensure_directory(char const *path);

/* Removes the entry from the device's cached list and shifts later slots down. Leaves the file on disk.
   A built-in index removes the corresponding disk slot.
   Does nothing without a cache or if the slot lies outside the listing. */
void saved_game_storage_remove_location(long file_index);

/* Returns the data file name inside the save directory, or "unknown" for an invalid type. */
const char *saved_game_type_get_storage_name(long type);

/* Returns the string ID for the localized type prefix, or zero for an invalid type. */
long saved_game_type_get_name_id(long type);

/* Returns true if it successfully writes and closes SaveImage.xbx in a variant's directory or the save
   needs no image. Only variants get an image. */
bool saved_game_file_write_save_image(long type, s_saved_game_file_location *location);

/* These functions return the built-in profile's name and the label of each save type in an e_language.
   Portuguese and unrecognized languages use the English text. */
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
