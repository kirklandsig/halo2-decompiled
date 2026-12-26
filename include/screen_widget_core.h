/* Screens look up their panes and text by ID. Windows sharing a slot check which screens
   lie behind them. Opening and closing animations control the background tint and blur. */

#ifndef SCREEN_WIDGET_CORE_H
#define SCREEN_WIDGET_CORE_H

#include "base_definitions.h"

struct s_screen_definition;
class c_ui_screen;

/* Return NULL if the interface has no definition tag for this screen ID. */
s_screen_definition *__fastcall screen_get_definition(c_ui_screen *screen);

/* The definition must be non-NULL. Return entry index from block block_index, or zero if either
   index is out of range. Both indices start at zero. Entries can be string handles. */
long __fastcall screen_definition_get_block_value(
	s_screen_definition *definition, long block_index, long index);

/* Return true if a lower-numbered channel has a current or queued screen in the same window slot. */
bool __fastcall screen_lower_channel_window_in_use(c_ui_screen *screen);

/* For tint and blur, look for a current or queued screen behind this one in the same slot.
   This test counts the keyboard as behind a submenu even though the keyboard is drawn last
   of the two. Skip the background channel. Return false if the screen ignores underlying windows. */
bool __fastcall screen_has_underlying_window(c_ui_screen *screen);

/* Return the fraction of tint and blur to apply, clamped to 0 through 1. Use elapsed time when
   opening, remaining time when closing and full strength otherwise. A closing animation
   of zero duration gives full strength. */
real __fastcall screen_get_fade(c_ui_screen *screen);

#endif
