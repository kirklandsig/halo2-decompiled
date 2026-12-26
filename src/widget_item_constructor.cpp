// @flags /O1 /Gr
/* The constructor of s_widget_item, the record of what a group of widgets shows for a list item or player. */

#include "screen_widgets.h"

// The group ignores all optional values until their flags are set.
// @retail 0x2b0149
s_widget_item::s_widget_item()
{
	flags = 0;
}
