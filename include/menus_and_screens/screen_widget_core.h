/* What screens and windows share: the lookup of a screen's definition by its ID, the checks for screens in front of
   or behind a window, and the strength of the background tint and blur as a screen opens and closes. */

#ifndef SCREEN_WIDGET_CORE_H
#define SCREEN_WIDGET_CORE_H

#include "base_definitions.h"

struct s_screen_definition;
class c_ui_screen;

/* Returns the screen's definition, or NULL if the interface has no definition tag for its screen ID. */
s_screen_definition *__fastcall screen_get_definition(c_ui_screen *screen);

/* Returns a value from the value blocks of a screen definition. Each block is a list of values that the screen's
   code looks up by position, for example the string handle of a label. block_index selects the block and index
   the value in it. Both count from zero. The result is zero if either is out of range.
   The definition must be non-NULL. */
long __fastcall screen_definition_get_block_value(
	s_screen_definition *definition, long block_index, long index);

/* Return true if a lower-numbered channel has a current or queued screen in the same window slot.
   Lower channel numbers in e_window_channel sit in front of this screen. */
bool __fastcall screen_lower_channel_window_in_use(c_ui_screen *screen);

/* Tells the tint and blur whether a current or queued screen lies behind this one in the same slot.
   The test counts the keyboard as behind a submenu even though the keyboard is drawn last
   of the two. It skips the background channel. A screen that ignores underlying windows gives false. */
bool __fastcall screen_has_underlying_window(c_ui_screen *screen);

/* Return the fraction of tint and blur to apply, clamped to 0 through 1. Use elapsed time when
   opening, remaining time when closing and full strength otherwise. A closing animation
   of zero duration gives full strength. */
real __fastcall screen_get_fade(c_ui_screen *screen);

#endif
