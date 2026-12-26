// @flags /O2 /Ob0 /Gr
/* The place of a transparent material in the order of drawing. Inlining is disabled to match the original's code. */

#include "base_definitions.h"
#include "pending_messages.h"
#include "network_message_types.h"

/* Returns the sort type of an item in the transparent queue (render_queue.cpp) from the lowest two flags of
   its material: 0 with both, 1 with the first only, 2 with the second only, 3 with neither. */
// @retail 0x40e10
inline long render_sort_type_from_flags(bool is_compound, bool material_bit_1)
{
	long result = 3;
	if (is_compound)
		result = material_bit_1 ? 0 : 1;
	else if (material_bit_1)
		result = 2;
	return result;
}
