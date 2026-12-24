// @flags /O1 /Oi /Gr
// The step of a widget group that gives it and its children new ids.

#include "screen_widgets.h"

// Gives the group and its children new ids and hides the group.
// @retail 0x2afea0
void c_widget_group::v1()
{
	c_ui_widget::v1();
	is_visible = false;
}
