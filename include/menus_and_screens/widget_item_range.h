/* A player's level selects the frame of a menu icon. */

#ifndef WIDGET_ITEM_RANGE_H
#define WIDGET_ITEM_RANGE_H

struct s_widget_item;

/* Use the first range containing the level, including both endpoints. No match clears the range flag. */
void __fastcall widget_item_set_value_range(long player_level, s_widget_item *item);

#endif
