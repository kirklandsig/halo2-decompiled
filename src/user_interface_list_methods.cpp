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

/* Every list keeps its item widgets at the same offset, 0x88, so one copy serves 44 lists. */
// @retail 0x19b516
void *c_legalese_acceptance_list::get_item_data()
{
	return items;
}

/* six lists have 5 item widgets */
// @retail 0x230612
long c_main_menu_list::get_item_count()
{
	return 5;
}

/* three lists have 16 item widgets */
// @retail 0x232d3f
long c_matchmaking_list::get_item_count()
{
	return 0x10;
}

/* five lists leave their events to the class that all lists are based on */
// @retail 0x230f31
bool c_xbox_live_menu_list::v10(s_widget_event *event)
{
	return c_ui_item_list::v10(event);
}
