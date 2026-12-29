// @flags /O1 /Gr
// Small methods that menu lists share. They return a list's row widgets, count them and handle events.
// A list can hold more entries than it has row widgets. get_item_count counts the widgets.
// The original shares one copy of each identical method across the lists. Each stands here under the name of
// one of those lists.

#include "screen_widgets.h"
#include "user_interface_lists.h"

// @retail 0x19b516
void *c_legalese_acceptance_list::get_item_data()
{
	return items;
}

// @retail 0x230612
long c_main_menu_list::get_item_count()
{
	return NUMBEROF(items);
}

// @retail 0x232d3f
long c_matchmaking_list::get_item_count()
{
	return NUMBEROF(items);
}

// Returns true if the base list class handles the event.
// @retail 0x230f31
bool c_xbox_live_menu_list::handle_event(s_widget_event *event)
{
	return c_ui_item_list::handle_event(event);
}
