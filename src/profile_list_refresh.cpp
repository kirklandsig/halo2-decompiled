#include "base_definitions.h"
#include "screen_widgets.h"
#include "data_array.h"

// @flags /O1 /Gr

void profile_list_rebuild(void *p);

/* Rebuilds the list while keeping its focused slot in range. */
// @retail 0x24a150
void profile_list_refresh_keep_focus(void *p)
{
	c_ui_item_list *list = (c_ui_item_list *)p;
	long index = list->get_focused_datum() & 0xffff;
	profile_list_rebuild(p);
	if (index < 0)
		index = 0;
	else if (index > list->data->actual_count - 1)
		index = list->data->actual_count - 1;
	list->select_datum(index_to_datum_index(list->data, index));
}
