/* The interface reports save sizes and free space in 16 KB blocks on the saved game drive. */

#ifndef SAVED_GAME_STORAGE_BLOCKS_H
#define SAVED_GAME_STORAGE_BLOCKS_H

struct s_game_variant;

/* The engine number in a variant differs from the file type stored in its index. */
long __fastcall saved_game_file_type_from_variant(s_game_variant *variant);

/* The estimate adds six disk clusters to the file size before rounding up to whole 16 KB blocks. */
long __fastcall saved_game_file_size_in_blocks(long size);

/* Type zero selects the profile size, types 1 through 9 use the variant size and higher types use the
   playlist size. */
long __fastcall saved_game_file_type_size_in_blocks(long type);

/* The space check fails if the drive cannot report its available bytes. */
bool __fastcall saved_game_storage_has_free_blocks(long blocks);

#endif
