// @flags /O1 /Gr
/* Fills the list of saved profiles anew after a profile was edited or deleted. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "data_array.h"
#include "profile_list_refresh.h"
#include "profile_select_screen.h"

/* Rebuilds the profile list and keeps the row number even if a different profile now occupies it.
   A missing focus becomes 0xffff after masking, so it selects the last row of a nonempty list. An empty list gives NONE. */
// @retail 0x24a150
void profile_list_refresh_keep_focus(void *profile_selection)
{
	c_ui_item_list *list = (c_ui_item_list *)profile_selection;
	long row_index = list->get_focused_datum() & k_record_pool_index_mask;
	profile_list_rebuild(profile_selection);
	// The mask makes the lower bound check redundant, but the original clamps both ends.
	if (row_index < 0)
		row_index = 0;
	else if (row_index > list->data->actual_count - 1)
		row_index = list->data->actual_count - 1;
	list->select_datum(index_to_datum_index(list->data, row_index));
}
