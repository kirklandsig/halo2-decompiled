// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new object for a pair of
// shapes whose first holds a number of parts (0x2f8ff0).
#include "lane_b_flip_collectors.h"
#include "parts_agent_2f8ff0.h"

// @retail 0x2f93e0
parts_agent_2f8ff0 *__cdecl function_2f93e0(parts_description_2f8ff0 const *description, typed_2ed170 **other, dispatcher_2ed170 **dispatcher, long arg_3)
{
	return new parts_agent_2f8ff0(description, other, dispatcher, arg_3);
}

struct body_2f89b0;
class collector_2f89b0;

typedef lane_b_flip_point_collector flipped_hit_collector_2f9440;

// the rays query with the two sides the other way round, its hits passed on
// as seen from the other side
// @retail 0x2f9440
void swapped_parts_agent_2f9660::get_closest_points(body_2f89b0 const *b, body_2f89b0 const *a, void const *input, collector_2f89b0 *collector)
{
	flipped_hit_collector_2f9440 flipped(collector);
	function_2f89b0(a, b, input, (collector_2f89b0 *)&flipped);
}
