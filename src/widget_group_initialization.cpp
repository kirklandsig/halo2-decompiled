// @flags /O1 /Oi /Gr
// A widget group starts hidden. Initialization assigns fresh IDs to the group and its children.

#include "screen_widgets.h"
#include "record_pool.h"

// @retail 0x2afea0
void c_widget_group::initialize()
{
	c_ui_widget::initialize();
	is_visible = false;
}
