/* Lists and screens of the menus: the profile's settings (controls, appearance, voice, subtitles), the
   settings of game variants, the choice of campaign level, difficulty and map, the ranks of clan
   members and the messages received on Xbox Live. */

#ifndef PROFILE_AND_VARIANT_SCREENS_H
#define PROFILE_AND_VARIANT_SCREENS_H

#include "base_definitions.h"

class c_ui_screen;
struct s_screen_parameters;

/* Opens the settings for one category. */
void __stdcall variant_category_screen_open(long category_id, long channel, long window_slot, word user_flags);

c_ui_screen *__stdcall message_display_screen_load(s_screen_parameters *parameters);

/* Leaves both sessions after a load failure. If the menu cannot be reached through the window history,
   signs out all players and requests the main menu. */
bool __stdcall campaign_load_failed_acknowledged(long unused);

#endif
