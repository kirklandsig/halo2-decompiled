// @flags /O2 /Ob0 /Gr
/* The place of a transparent material in the order of drawing. Inlining is disabled to match the original's code. */

#include "base_definitions.h"
#include "pending_messages.h"
#include "network_message_types.h"

/* Returns the sort type of an item in the transparent queue (render_queue.cpp) from the lowest two flags of
   its material: 0 with both, 1 with the first only, 2 with the second only, 3 with neither. Lower types draw
   first. The first flag, is_compound, is k_material_is_compound_flag in geometry_materials.h. */
// @retail 0x40e10
inline long render_sort_type_from_flags(bool is_compound, bool has_second_sort_flag)
{
	long result = 3;
	if (is_compound)
		result = has_second_sort_flag ? 0 : 1;
	else if (has_second_sort_flag)
		result = 2;
	return result;
}
