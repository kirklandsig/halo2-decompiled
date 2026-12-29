/* Estimates how much room a save needs and checks whether the saved game drive has it, in blocks of 16 KB.
   Also gives the save type for the match engine of a game variant. */

#ifndef SAVED_GAME_STORAGE_BLOCKS_H
#define SAVED_GAME_STORAGE_BLOCKS_H

struct s_game_variant;

/* Returns the save type for the variant's engine. Requires one of the seven playable engines. */
long __fastcall saved_game_file_type_from_variant(s_game_variant *variant);

/* Returns how many 16 KB blocks a file needs: size_bytes and six disk clusters, rounded up to whole blocks. */
long __fastcall saved_game_file_size_in_blocks(long size_bytes);

/* Returns how many 16 KB blocks a save of an e_saved_game_type needs. Profiles, variants and playlists each have
   one size. */
long __fastcall saved_game_file_type_size_in_blocks(long type);

/* Returns true if the drive reports at least this many free 16 KB blocks. */
bool __fastcall saved_game_storage_has_free_blocks(long blocks);

#endif
