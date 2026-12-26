/* Fills the list of saved profiles anew after a profile was edited or deleted. */

#ifndef PROFILE_LIST_REFRESH_H
#define PROFILE_LIST_REFRESH_H

/* Keeps the row number even if a different profile now occupies it. A missing focus becomes 0xffff after
   masking, so it selects the last row of a nonempty list. An empty list gives NONE. */
void __fastcall profile_list_refresh_keep_focus(void *profile_list);

#endif
