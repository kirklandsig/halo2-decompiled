// @flags /O2 /Ob1 /Gr
/* The interface reports save sizes and free space in 16 KB blocks on the saved game drive. */

#include "base_definitions.h"
#include "input_gamepads.h"
#include <xtl.h>
#include "screen_widgets.h"
#include "saved_game_storage_blocks.h"
#include "string_format_and_virtual_memory.h"
#include "record_pool.h"

/* The engine number in a variant differs from the file type stored in its index. */
// @retail 0x216a50
long saved_game_file_type_from_variant(s_game_variant *variant)
{
	switch (variant->engine_type)
	{
	case 1:
		return 7;
	case 9:
		return 8;
	case 2:
		return 1;
	case 3:
		return 4;
	case 4:
		return 2;
	case 8:
		return 9;
	case 7:
		return 5;
	default:
		__assume(0);
	}
}

/* If the drive is unavailable, the letter is zero and the function returns false. */
static inline bool saved_game_drive_get_letter(char *letter)
{
	if (g_input_globals.saved_game_drive.utility_drive)
	{
		*letter = 'u';
	}
	else
	{
		*letter = 0;
	}
	return TEST_FIELD_BIT(g_input_globals.saved_game_drive.utility_drive);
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
long saved_game_file_size_in_blocks(long size)
{
	char root[8];

	saved_game_drive_root(root, sizeof(root));
	return (size + (long)XGetDiskClusterSize(root) * 6 + 0x3fff) / 0x4000;
}

/* Type zero selects the profile size, types 1 through 9 use the variant size and higher types
   use the playlist size. */
// @retail 0x216c40
long saved_game_file_type_size_in_blocks(long type)
{
	long size;

	if (type)
	{
		size = type > 9 ? 0x15cb8 : 0x130;
	}
	else
	{
		size = 0x1e0;
	}
	return saved_game_file_size_in_blocks(size);
}

/* The space check fails if the drive cannot report its available bytes. */
// @retail 0x216ce0
bool saved_game_storage_has_free_blocks(long blocks)
{
	long bytes = blocks << 14;
	char root[8];
	ULARGE_INTEGER available;
	ULARGE_INTEGER total;
	ULARGE_INTEGER free;

	saved_game_drive_root(root, sizeof(root));
	return GetDiskFreeSpaceExA(root, &available, &total, &free) && available.QuadPart >= bytes;
}
