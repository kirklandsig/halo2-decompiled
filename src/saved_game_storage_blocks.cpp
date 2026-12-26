// @flags /O2 /Ob1 /Gr
/* Estimates how much room a save needs and checks whether the saved game drive has it, in blocks of 16 KB.
   Also gives the save type for the match engine of a game variant. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "input_gamepads.h"
#include "saved_game_storage.h"
#include "player_profile_storage.h"
#include <xtl.h>
#include "game_variant_validation.h"
#include "saved_game_storage_blocks.h"
#include "string_format.h"

enum
{
	k_saved_game_block_shift = 14,
	k_saved_game_block_size = 1 << k_saved_game_block_shift,
	k_saved_game_overhead_clusters = 6
};

/* Returns the save type (e_saved_game_type) for a variant's match engine (e_match_engine). The two are numbered
   differently. The variant must have one of the seven playable engines, or the result is undefined. */
// @retail 0x216a50
long saved_game_file_type_from_variant(s_game_variant *variant)
{
	switch (variant->engine_type)
	{
	case _match_engine_capture_the_flag:
		return _saved_game_type_capture_the_flag;
	case _match_engine_assault:
		return _saved_game_type_assault;
	case _match_engine_slayer:
		return _saved_game_type_slayer;
	case _match_engine_oddball:
		return _saved_game_type_oddball;
	case _match_engine_king_of_the_hill:
		return _saved_game_type_king_of_the_hill;
	case _match_engine_territories:
		return _saved_game_type_territories;
	case _match_engine_juggernaut:
		return _saved_game_type_juggernaut;
	default:
		__assume(0);
	}
}

/* Writes u, the letter of the saved game drive, and returns whether the drive is mounted. Without the drive the
   letter is zero. */
static inline bool saved_game_drive_get_letter(char *letter)
{
	if (g_input_globals.saved_game_drive.is_hard_disk_mounted)
	{
		*letter = 'u';
	}
	else
	{
		*letter = 0;
	}
	return TEST_FIELD_BIT(g_input_globals.saved_game_drive.is_hard_disk_mounted);
}

/* Writes the root path of the saved game drive, or an empty string without the drive. maximum_count is the size
   of root in characters. */
static inline void saved_game_drive_root(char *root, long maximum_count)
{
	char letter;

	if (saved_game_drive_get_letter(&letter))
	{
		string_format_bounded(root, maximum_count, "%c:\\", letter);
	}
	else
	{
		root[0] = 0;
	}
}

/* Returns how many 16 KB blocks a file of size_bytes needs. The estimate adds six disk clusters of overhead
   before it rounds up to whole blocks. */
// @retail 0x216c70
long saved_game_file_size_in_blocks(long size_bytes)
{
	char root[k_drive_root_capacity];

	saved_game_drive_root(root, sizeof(root));
	return (size_bytes + (long)XGetDiskClusterSize(root) * k_saved_game_overhead_clusters +
		k_saved_game_block_size - 1) / k_saved_game_block_size;
}

// Returns how many 16 KB blocks a profile, game variant or playlist needs, including storage overhead.
// Keep the size calculation here. The original compiler calls only the block conversion.
// @retail 0x216c40
long saved_game_file_type_size_in_blocks(long type)
{
	long size_bytes;

	if (type != _saved_game_type_profile)
	{
		size_bytes = type > k_saved_game_file_last_variant_type ? k_saved_playlist_size : sizeof(s_game_variant);
	}
	else
	{
		size_bytes = sizeof(s_player_profile);
	}
	return saved_game_file_size_in_blocks(size_bytes);
}

/* Returns true if the saved game drive has at least this many free 16 KB blocks. Returns false if the drive
   cannot report its available bytes. */
// @retail 0x216ce0
bool saved_game_storage_has_free_blocks(long blocks)
{
	long bytes = blocks << k_saved_game_block_shift;
	char root[k_drive_root_capacity];
	ULARGE_INTEGER available;
	ULARGE_INTEGER total;
	ULARGE_INTEGER free;

	saved_game_drive_root(root, sizeof(root));
	return GetDiskFreeSpaceExA(root, &available, &total, &free) && available.QuadPart >= bytes;
}
