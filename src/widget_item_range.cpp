// @flags /O1 /Ob1 /Gr
/* Sets which range icon a widget item shows for a value such as a player's level. The function has a file and
   flags of its own to match the original's code, which never inlines it. */

#include "base_definitions.h"
#include "screen_widgets.h"

long ui_definition_find_range(long value);
void widget_item_set_range(s_widget_item *item, short value);

/* Gives the item the range of the user interface globals that holds the value. A value in no
   range takes the icon away. */
// @retail 0x2b01a2
void widget_item_set_value_range(long value, s_widget_item *item)
{
	widget_item_set_range(item, (short)ui_definition_find_range(value));
}
