/* The catalog lists built-in and stored saves, creates and deletes them, manages game variants (the rules of a
   multiplayer game) and queues reads and writes of the auxiliary file, which keeps the campaign's progress
   beside a profile. Start with saved_game_list_by_type to list saves or game_variant_find_by_name to find a
   variant. saved_game_storage.h tells how a file index is made up. */

#ifndef SAVED_GAME_CATALOG_H
#define SAVED_GAME_CATALOG_H

#include "base_definitions.h"
#include <stddef.h>

/* The room for a save's title in wide characters, with and without the zero that ends it. */
enum
{
	k_saved_game_title_capacity = 0x80,
	k_saved_game_title_length = k_saved_game_title_capacity - 1
};

/* A controller index that stands for no controller, as NONE does. */
enum { k_saved_game_no_controller = 0xff };

/* The matchmaking variants, by the names that g_matchmaking_ruleset_table gives them. */
enum e_matchmaking_preset
{
	_matchmaking_preset_slayer_duel = 0,
	_matchmaking_preset_rumble_slayer = 1,
	_matchmaking_preset_team_slayer = 2,
	_matchmaking_preset_rumble_rockets = 3,
	_matchmaking_preset_team_rockets = 4,
	_matchmaking_preset_rumble_shotguns = 5,
	_matchmaking_preset_pistols = 6,
	_matchmaking_preset_rifle_duel = 7,
	_matchmaking_preset_brutes = 8,
	_matchmaking_preset_sword_duel = 9,
	_matchmaking_preset_snipers = 10,
	_matchmaking_preset_elimination = 11,
	_matchmaking_preset_multi_flag = 12,
	_matchmaking_preset_classic_flag = 13,
	_matchmaking_preset_shotgun_flag = 14,
	_matchmaking_preset_one_flag = 15,
	_matchmaking_preset_one_flag_fast = 16,
	_matchmaking_preset_multi_bomb = 17,
	_matchmaking_preset_assault = 18,
	_matchmaking_preset_rapid_assault = 19,
	_matchmaking_preset_major_assault = 20,
	_matchmaking_preset_minor_assault = 21,
	_matchmaking_preset_crazy_king = 22,
	_matchmaking_preset_team_crazy_king = 23,
	_matchmaking_preset_oddball = 24,
	_matchmaking_preset_teamball = 25,
	_matchmaking_preset_three_plots = 26,
	_matchmaking_preset_land_grab = 27,

	k_matchmaking_preset_count = 28
};

struct s_game_variant;

/* Both auxiliary reads and writes use this view of s_saved_game_file_task. The caller keeps the
   task and the buffers in use until the job finishes. */
struct s_saved_game_file_task_view;

/* Appends a default profile with its localized name to the built-in file list if the cache exists and has room. */
void __fastcall saved_game_add_default_profile(void);

/* Stores a game variant and its file type in the built-in file list if there is space. */
void __stdcall saved_game_add_builtin_variant(s_game_variant const *variant);

/* Lists up to *capacity files of the requested e_saved_game_type in indices and replaces *capacity with the count,
   zero without a cache. Checks the hard disk and probes both memory unit slots of the selected
   controller (0 to 3). Only the hard disk is mounted. NONE and k_saved_game_no_controller skip
   memory units. Including built-ins sorts each group by file index, with stored saves first. */
void __stdcall saved_game_list_by_type(
	long controller, long type, word *capacity, long *indices, bool include_builtin);

/* Returns name with the built-in or stored title, or an empty string if unavailable. Supply
   k_saved_game_title_capacity wide characters. */
word *__fastcall saved_game_copy_file_title(long file_index, word *name);

/* Returns true if name differs from the file's display name, even in case alone. Returns false for a missing
   location or a null or empty name. */
bool __fastcall saved_game_has_name_change(long file_index, word const *name);

/* Creates a hard disk save of the given e_saved_game_type and caches its location.
   Only game variants get an image for the dashboard.
   Returns the file index or NONE on failure. If the cache exists, g_saved_game_storage_globals.last_error
   gets the result. */
long __fastcall saved_game_file_allocate_disk_slot(long type, wchar_t const *display_name);

/* Waits for storage and tries to delete the save. Drops its location from the active cache even if
   deletion fails. Without a cache it finds only retained profile indices. The game keeps locations for
   signed-in disk profiles and only indices for built-ins. Removing a save leaves the retained list unchanged.
   Skips NONE. */
void __stdcall saved_game_file_remove_from_storage(long file_index);

/* Returns the index with its slot decreased and generation refreshed if an earlier file on the same device was
   removed. Leaves built-ins and indices without a cache unchanged. */
long __fastcall saved_game_reindex_after_removal(long file_index, long removed_index);

/* Returns true if it queues a read of the auxiliary file in the save directory and a check of its
   final signature. Sizes are bytes. A null body keeps just the verified header.
   Returns false if the directory is unavailable or the job cannot be queued. */
bool __stdcall saved_game_auxiliary_read_begin(
	long file_index, void *header, long header_size, void *body, long body_size, s_saved_game_file_task_view *task);

/* Returns true if it queues a write of the auxiliary file and its signature in the save directory.
   Sizes are bytes. A null header reserves space only.
   Returns false if the directory is unavailable or the job cannot be queued. */
bool __stdcall saved_game_auxiliary_write_begin(
	long file_index, void const *header, long header_size, void const *body, long body_size,
	s_saved_game_file_task_view *task);

/* Reads a variant and returns true if the read succeeds and a copy passes validation.
   A failed validation leaves the settings as read. Returns false for file index NONE. */
bool __fastcall game_variant_load(long file_index, s_game_variant *variant);

/* Returns true if a name matches a disk or built-in variant and any requested load succeeds.
   The search ignores case and tries only the first match of each file type. With a variant buffer,
   a failed load continues the search at the next type. An empty name succeeds only with a buffer,
   which gets Slayer defaults. The optional index receives NONE without a match. */
bool __stdcall game_variant_find_by_name(word const *name, s_game_variant *variant, long *file_index);

/* Fills variant with a matchmaking preset: the defaults of its game type changed by the preset's own rules.
   preset must be an e_matchmaking_preset from zero through k_matchmaking_preset_count - 1. */
void __fastcall game_variant_build_matchmaking_preset(long preset, s_game_variant *variant);

/* Validates the variant in place, which resets it to Slayer defaults if a setting is invalid, writes a copy and
   returns whether that succeeded. For file index NONE returns true without touching the variant. */
bool __fastcall game_variant_store(s_game_variant *variant, long file_index);

#endif
