// @flags /O1 /Gr
/* The constructor of s_widget_item, the record of what a group of widgets shows for a list item or player. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "record_pool.h"

/* Starts with every optional field marked absent; the fields themselves are left unset. */
// @retail 0x2b0149
s_widget_item::s_widget_item()
{
	flags = 0;
}
