// @flags /O1 /Gr
/* Four small methods that many lists of the menus have in common. The original keeps one copy of each for all
   of these lists. Here each is written out for one list, and the others repeat it in their class, most of
   them in user_interface_lists.h. */

#include "base_definitions.h"
#include "main_globals.h"
#include "ui_widget_base.h"
#include "dialog_screens.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "record_pool.h"

/* The 44 lists that share this method keep their row widgets at offset 0x88. */
// @retail 0x19b516
void *c_legalese_acceptance_list::get_item_data()
{
	return items;
}

/* Six lists show up to five rows at a time. */
// @retail 0x230612
long c_main_menu_list::get_item_count()
{
	return sizeof(items) / sizeof(items[0]);
}

/* Three lists have sixteen row widgets each. */
// @retail 0x232d3f
long c_matchmaking_list::get_item_count()
{
	return sizeof(items) / sizeof(items[0]);
}

/* Five lists use the base class for navigation and selection. */
// @retail 0x230f31
bool c_xbox_live_menu_list::handle_event(s_widget_event *event)
{
	return c_ui_item_list::handle_event(event);
}
