// @flags /O1 /Oi /Gr
// Initialization assigns fresh IDs to the group and its children, then hides the group.
// widget_populate_item_groups shows it when there is an item for it.

#include "screen_widgets.h"

// @retail 0x2afea0
void c_widget_group::initialize()
{
	c_ui_widget::initialize();
	is_visible = false;
}
