/* A screen gets its panes, text and bitmaps from a definition tag. */

#ifndef SCREEN_WIDGET_CORE_H
#define SCREEN_WIDGET_CORE_H

#include "base_definitions.h"

struct s_screen_definition;
class c_ui_screen;

/* Returns null if the interface has no definition tag for this screen ID. */
s_screen_definition *__fastcall screen_get_definition(c_ui_screen *screen);

/* Screens use these blocks to look up values such as string handles. An out-of-range block or entry index
   gives zero. */
long __fastcall screen_definition_get_block_value(
	s_screen_definition *definition, long block_index, long index);

/* Checks the same window index on lower channels in descending numerical order. */
bool __fastcall screen_lower_channel_window_in_use(c_ui_screen *screen);

/* For the background tint, the window checks channels after its own in the order 0, 1, 3, 2, 4, 5. Only
   windows with the same index count. */
bool __fastcall screen_higher_channel_window_in_use(c_ui_screen *screen);

/* The background tint and blur vary from 0 to 1 over one animation cycle. */
real __fastcall screen_get_fade(c_ui_screen *screen);

#endif
