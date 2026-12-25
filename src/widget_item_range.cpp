// @flags /O1 /Ob1 /Gr
/* A widget item uses the first matching range in the UI globals to pick an icon for a value such as
   a player's level. Both endpoints count. If no range matches, the group hides the icon. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "widget_item_range.h"
#include "ui_definition_lookups.h"
#include "settings_and_options_screens.h"
#include "record_pool.h"

/* This function is compiled separately to match the original's code. */
// @retail 0x2b01a2
void widget_item_set_value_range(long value, s_widget_item *item)
{
	widget_item_set_range(item, (short)ui_definition_find_range(value));
}
