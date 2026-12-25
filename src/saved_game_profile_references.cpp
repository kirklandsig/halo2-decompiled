// @flags /O2 /Gr
/* The retained list keeps one 0x44-byte record per signed-in profile across cache changes.
   Removing a file index moves the last record into its place, so the order can change. */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include <string.h>
#include "saved_game_profile_references.h"

// @retail 0x2172a0
void saved_game_forget_profile_index(long handle)
{
	long count = g_saved_game_storage_globals.table.count;
	long i;

	for (i = 0; i < count; i++)
	{
		long entry = (long)g_saved_game_storage_globals.table.entries[i].file_index;

		if (entry != NONE && entry == handle)
		{
			long last = count - 1;

			if (i != last)
				g_saved_game_storage_globals.table.entries[i] = g_saved_game_storage_globals.table.entries[last];
			g_saved_game_storage_globals.table.count--;
			return;
		}
	}
}
