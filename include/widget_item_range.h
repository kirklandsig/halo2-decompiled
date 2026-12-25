/* A widget item uses the first matching range in the UI globals to pick an icon for a value such as a
   player's level. */

#ifndef WIDGET_ITEM_RANGE_H
#define WIDGET_ITEM_RANGE_H

struct s_widget_item;

void __fastcall widget_item_set_value_range(long value, s_widget_item *item);

#endif
