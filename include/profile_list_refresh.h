/* Keeping the same row selected when a player edits or deletes a saved profile. */

#ifndef PROFILE_LIST_REFRESH_H
#define PROFILE_LIST_REFRESH_H

/* Rebuilds the profile list and selects the old row number, even if the profile there changed.
   A missing or out-of-range selection goes to the last row. An empty list has no selection. */
void __fastcall profile_list_refresh_keep_focus(void *profile_list);

#endif
