// @flags /O2 /Ob1 /Gr
/* The interface reports save sizes and checks free space in 16 KB blocks on the saved game drive. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "input_gamepads.h"
#include "saved_game_storage.h"
#include "player_profile_storage.h"
#include <xtl.h>
#include "game_variant_validation.h"
#include "saved_game_storage_blocks.h"
#include "string_format_and_virtual_memory.h"

enum
{
	k_saved_game_block_shift = 14,
	k_saved_game_block_size = 1 << k_saved_game_block_shift,
	k_saved_game_overhead_clusters = 6
};

/* The engine number in a variant differs from the file type stored in its index. */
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

/* If the drive is unavailable, the letter is zero and the function returns false. */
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

/* The estimate adds six disk clusters to the file size before rounding up to whole 16 KB blocks. */
// @retail 0x216c70
long saved_game_file_size_in_blocks(long size_bytes)
{
	char root[k_drive_root_capacity];

	saved_game_drive_root(root, sizeof(root));
	return (size_bytes + (long)XGetDiskClusterSize(root) * k_saved_game_overhead_clusters +
		k_saved_game_block_size - 1) / k_saved_game_block_size;
}

// Estimates how many disk blocks a profile, game variant or playlist needs, including storage overhead.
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

/* The space check fails if the drive cannot report its available bytes. */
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
