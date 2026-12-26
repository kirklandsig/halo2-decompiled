/* The interface reports save sizes and free space in 16 KB blocks on the saved game drive. */

#ifndef SAVED_GAME_STORAGE_BLOCKS_H
#define SAVED_GAME_STORAGE_BLOCKS_H

struct s_game_variant;

/* Returns the save type for the variant's engine. Requires one of the seven playable engines. */
long __fastcall saved_game_file_type_from_variant(s_game_variant *variant);

/* Adds six disk clusters to size_bytes, then rounds up to whole 16 KB blocks. */
long __fastcall saved_game_file_size_in_blocks(long size_bytes);

/* Type zero selects the profile size, types 1 through 9 use the variant size and higher types use the
   playlist size. */
long __fastcall saved_game_file_type_size_in_blocks(long type);

/* Returns true if the drive reports at least this many free 16 KB blocks. */
bool __fastcall saved_game_storage_has_free_blocks(long blocks);

#endif
