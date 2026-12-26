/* Opening game variant settings and Xbox Live messages, and returning to the menus
   when a campaign level fails to load. */

#ifndef PROFILE_AND_VARIANT_SCREENS_H
#define PROFILE_AND_VARIANT_SCREENS_H

#include "base_definitions.h"

class c_ui_screen;
struct s_screen_parameters;

/* Opens one category (e_variant_settings_page) for the controllers in the user_flags mask.
   Lobby categories use the session variant.
   Other categories use the variant being edited. */
void __stdcall variant_category_screen_open(long category_id, long channel, long window_slot, word user_flags);

/* Queues the message screen in the requested window and returns it, or null if allocation fails. */
c_ui_screen *__stdcall message_display_screen_load(s_screen_parameters *parameters);

/* Leaves both sessions after a load failure and always returns true to close the dialog.
   If window history cannot return to level selection, signs everyone out and requests the main menu. */
bool __stdcall campaign_load_failed_acknowledged(long unused);

#endif
