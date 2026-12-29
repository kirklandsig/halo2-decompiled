/* Three functions of profile_and_variant_screens.cpp that other files use. They open the settings of a
   game variant, open an Xbox Live message, and return to the menus when a campaign level fails to load.
   Nothing declared here opens a profile screen. */

#ifndef PROFILE_AND_VARIANT_SCREENS_H
#define PROFILE_AND_VARIANT_SCREENS_H

#include "base_definitions.h"

class c_ui_screen;
struct s_screen_parameters;

/* Opens one category of game variant settings for the controllers in the user_flags mask.
   category_id is a page number. For a group of pages, add the e_variant_settings_page_type offset
   to the group's first e_variant_settings_page number (settings_menu_rows.h).
   Lobby categories use the session variant. Others use the variant open in the rules editor.
   Pass a valid channel and window slot. If the window rejects the screen, the loader frees it
   before this function stores the category in it. */
void __stdcall variant_category_screen_open(long category_id, long channel, long window_slot, word user_flags);

/* Queues the Xbox Live message screen in the requested window and returns it, or null if allocation
   fails. If no window accepts the request, the screen is freed and the returned pointer is invalid. */
c_ui_screen *__stdcall message_display_screen_load(s_screen_parameters *parameters);

/* Leaves the party and match sessions after a load failure and always returns true to close the dialog.
   If window history cannot return to level selection, signs everyone out and requests the main menu. */
bool __stdcall campaign_load_failed_acknowledged(long unused);

#endif
