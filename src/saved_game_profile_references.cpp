// @flags /O2 /Gr
/* The retained list keeps one record per signed-in slot with a file index. Slots with NONE have no record.
   Removing a file index moves the last record into its place, so the order can change. */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include "saved_game_profile_references.h"

// @retail 0x2172a0
void saved_game_forget_profile_index(long file_index)
{
	long count = g_saved_game_storage_globals.table.count;
	long i;

	for (i = 0; i < count; i++)
	{
		long retained_index = (long)g_saved_game_storage_globals.table.entries[i].file_index;

		if (retained_index != NONE && retained_index == file_index)
		{
			long last = count - 1;

			if (i != last)
				g_saved_game_storage_globals.table.entries[i] = g_saved_game_storage_globals.table.entries[last];
			g_saved_game_storage_globals.table.count--;
			return;
		}
	}
}
