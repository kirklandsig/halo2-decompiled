/* Drops an object's entry from the table of lit objects if it is for another level of detail, so that
   light_transfer_light_object can light the object anew. This serves a split screen with full detail
   (split_screen_detail.h), where a window can show an object at another level of detail than an earlier window did.
   The table has at most one entry for an object, made for one level of detail.
   fullscreen_passes.cpp includes this header behind the table and find_light_transfer_entry.
   Nothing here is in the original game or in its matching build. */

#ifndef LIGHT_TRANSFER_OTHER_DETAIL_H
#define LIGHT_TRANSFER_OTHER_DETAIL_H

#if GAME_BUILD

/* Takes an object's entry out of the table and returns true if the entry is for another level of detail. The last entry
   fills the gap. The object must be in the table. */
static bool light_transfer_forget_other_detail(long object_index, long detail_level)
{
	s_light_transfer_entry *entry = &g_light_transfer_objects[find_light_transfer_entry(object_index)];

	if (entry->detail_level == detail_level)
		return false;
	*entry = g_light_transfer_objects[--g_light_transfer_entry_count];
	return true;
}

#endif

#endif
