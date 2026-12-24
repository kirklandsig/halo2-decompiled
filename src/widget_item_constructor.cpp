// @flags /O1 /Gr
/* WIDGET_ITEM_CONSTRUCTOR.CPP: the widget item constructor */

#include "base_definitions.h"
#include "screen_widgets.h"

/* no optional field of the item is present */
// @retail 0x2b0149
s_widget_item::s_widget_item()
{
	flags = 0;
}
