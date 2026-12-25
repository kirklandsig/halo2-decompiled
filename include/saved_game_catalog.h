/* The catalog lists built-in and stored saves and manages game variants. */

#ifndef SAVED_GAME_CATALOG_H
#define SAVED_GAME_CATALOG_H

#include "base_definitions.h"
#include <stddef.h>

struct s_game_variant;
struct s_saved_game_read;

/* Checks whether a nonempty proposed name differs from the stored display name. */
bool __fastcall saved_game_has_name_change(long file_index, word const *name);

/* Decreases the slot and refreshes the generation when an earlier file on the same device was removed. */
long __fastcall saved_game_reindex_after_removal(long file_index, long removed_index);

/* Copies the display name of a built-in or stored file, leaving an empty string if unavailable. */
word *__fastcall saved_game_copy_file_title(long file_index, word *name);

/* Appends a default player profile with its localized name to the built-in file list. */
void __fastcall saved_game_add_default_profile(void);

/* Stores a game variant and its file type in the built-in file list if there is space. */
void __stdcall saved_game_add_builtin_variant(s_game_variant const *variant);

/* Lists files of a type on the hard disk and controller memory units, optionally including built-ins. NONE
   and 0xff skip memory units. The caller supplies the capacity and gets back the number listed. */
void __stdcall saved_game_list_by_type(
	long controller, long type, word *capacity, long *indices, bool include_cached);

/* Reads a game variant by file index and validates a copy so the loaded settings remain unchanged. */
bool __fastcall game_variant_load(long file_index, s_game_variant *variant);

/* Searches disk and built-in variants by name without regard to case and optionally loads the match. An
   empty name succeeds only if the caller supplies a variant to fill with defaults. */
bool __stdcall game_variant_find_by_name(word const *name, s_game_variant *variant, long *file_index);

/* Builds one of 28 named matchmaking variants by applying preset rules to the game type defaults. */
void __fastcall game_variant_build_matchmaking_preset(long preset, s_game_variant *variant);

/* Removes the cached location even if the device is unavailable or deletion fails. */
void __stdcall saved_game_file_remove_from_storage(long file_index);

/* Creates a hard disk save, writes its image, caches its location and returns its file index or -1. */
long __fastcall saved_game_file_allocate_disk_slot(long type, wchar_t const *display_name);

/* Starts a signed read of the auxiliary file header and body in a saved game directory. */
bool __stdcall saved_game_auxiliary_read_begin(
	long file_index, void *header, long header_size, void *body, long body_size, s_saved_game_read *task);

/* Starts a signed write of the auxiliary file header and body in a saved game directory. */
bool __stdcall saved_game_auxiliary_write_begin(
	long file_index, void const *header, long header_size, void const *body, long body_size,
	s_saved_game_read *task);

/* With no file selected, this succeeds immediately. Otherwise it validates the variant and saves a copy. */
bool __fastcall game_variant_store(s_game_variant *variant, long file_index);

#endif
