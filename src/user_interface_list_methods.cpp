// @flags /O1 /Gr
/* USER_INTERFACE_LIST_METHODS.CPP: four small virtual methods that several
   list widgets' vtables share (retail folded the identical bodies: 0x19b516,
   the address of the items at +0x88, sits in 44 vtables, 0x230612 in six,
   0x232d3f in three and 0x230f31 in five). Each is defined once, on one of the
   lists whose vtable holds it; the other lists declare the same body inline,
   and the linker folds them onto this one. */

#include "base_definitions.h"
#include "main_globals.h"
#include "ui_widget_base.h"
#include "dialog_screens.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"

/* the items, which every list keeps at +0x88 */
// @retail 0x19b516
void *c_legalese_acceptance_list::get_item_data()
{
	return items;
}

/* a constant 5 */
// @retail 0x230612
long c_main_menu_list::get_item_count()
{
	return 5;
}

/* a constant 16 */
// @retail 0x232d3f
long c_matchmaking_list::get_item_count()
{
	return 0x10;
}

/* passes the event to the list base's own handler */
// @retail 0x230f31
bool c_xbox_live_menu_list::v10(s_widget_event *event)
{
	return c_ui_item_list::v10(event);
}
