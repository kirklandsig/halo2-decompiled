// @flags /O1 /Ob1 /Gr
/* WIDGET_ITEM_RANGE.CPP: a widget item helper that retail keeps out of line
   in all its callers (its own file, with /Ob1) */

#include "base_definitions.h"
#include "screen_widgets.h"

long ui_definition_find_range(long value);
void widget_item_set_range(s_widget_item *item, short value);

/* sets the item's range: the user interface globals' range that holds the
   value */
// @retail 0x2b01a2
void widget_item_set_value_range(long value, s_widget_item *item)
{
	widget_item_set_range(item, (short)ui_definition_find_range(value));
}
