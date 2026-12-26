/* Screens look up their contents by ID. Windows sharing a slot determine which screens cover
   others and how the background fades during a transition. */

#ifndef SCREEN_WIDGET_CORE_H
#define SCREEN_WIDGET_CORE_H

#include "base_definitions.h"

struct s_screen_definition;
class c_ui_screen;

/* Return NULL if the interface has no definition tag for this screen ID. */
s_screen_definition *__fastcall screen_get_definition(c_ui_screen *screen);

/* Screens use these blocks to look up values such as string handles. An out-of-range block or entry index
   gives zero. */
long __fastcall screen_definition_get_block_value(
	s_screen_definition *definition, long block_index, long index);

/* Return true if a lower-numbered channel uses the same window slot. */
bool __fastcall screen_lower_channel_window_in_use(c_ui_screen *screen);

/* For background tint, look behind this screen in the same slot. Submenus sit in front of the
   keyboard. Ignore the background channel and return false if the screen ignores underlying windows. */
bool __fastcall screen_has_underlying_window(c_ui_screen *screen);

/* Return the fraction of tint and blur to apply, clamped to 0 through 1. Use elapsed time when
   opening, remaining time when closing and full strength otherwise. */
real __fastcall screen_get_fade(c_ui_screen *screen);

#endif
