// @flags /O2 /Gr
/* Removes an old profile index from the list of signed-in profiles that the game retains across save cache
   releases. Player slots call this when they replace or clear a profile's file index. After a cache change,
   saved_game_refresh_profile_index calls it before it adds the profile's new index, if it found one.
   Each signed-in slot with a file index has one record. Removal moves the last record into its place. */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include "saved_game_profile_references.h"

// @retail 0x2172a0
void saved_game_forget_profile_index(long file_index)
{
	long count = g_saved_game_storage_globals.signed_in_profiles.count;
	long i;

	for (i = 0; i < count; i++)
	{
		long retained_index = (long)g_saved_game_storage_globals.signed_in_profiles.entries[i].file_index;

		if (retained_index != NONE && retained_index == file_index)
		{
			long last = count - 1;

			if (i != last)
				g_saved_game_storage_globals.signed_in_profiles.entries[i] =
					g_saved_game_storage_globals.signed_in_profiles.entries[last];
			g_saved_game_storage_globals.signed_in_profiles.count--;
			return;
		}
	}
}
