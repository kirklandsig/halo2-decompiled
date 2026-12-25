/* The list of saved profiles, from which a controller signs in or picks a profile to edit, and the screen
   that shows the focused profile's settings and appearance beside that list. */

#ifndef PROFILE_SELECT_SCREEN_H
#define PROFILE_SELECT_SCREEN_H

class c_profile_selection_list_base;

/* Rebuilds the rows and clears the profile cache. Sign-in includes built-in profiles and skips those in
   use. The first row offers to create a profile unless the machine is in a party it has not begun to
   leave. */
void __fastcall profile_list_rebuild(void *profile_list);

/* Focuses the profile that this controller used last, if the list has it. */
void __fastcall profile_list_focus_preferred(c_profile_selection_list_base *profile_list);

#endif
