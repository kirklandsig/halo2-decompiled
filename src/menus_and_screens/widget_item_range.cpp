// @flags /O1 /Ob1 /Gr
/* A widget item uses the first matching range in the UI globals to pick an icon for a value such as
   a player's level. Both endpoints count. If no range matches, the group hides the icon. */

#include "screen_widgets.h"
#include "widget_item_range.h"
#include "ui_definition_lookups.h"
#include "settings_and_options_screens.h"

/* Sets the item's range to the first one that contains the player's level. Its index selects the icon's
   bitmap frame. If no range contains the level, the item loses its range flag.
   This function is compiled separately to match the original's code. */
// @retail 0x2b01a2
void widget_item_set_value_range(long player_level, s_widget_item *item)
{
	widget_item_set_range(item, (short)ui_definition_find_range(player_level));
}
