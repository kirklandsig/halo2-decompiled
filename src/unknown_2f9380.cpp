// @flags /O2 /GL- /GX
// Havok (third-party physics library): the implicit destructor of a reference-counted
// object holding an array of pointers, which frees the array's storage
// unless the top bit of its capacity says it does not own it.
#include "parts_agent_2f8ff0.h"
#include "reference_counted_2d88a0.h"
#include "pair_agents_2eab70.h"
#include "side_swap_collectors_2eb1d0.h"
#include "swapped_query_2ed2a0.h"

// @retail 0x2f9380 destructor parts_agent_2f8ff0
// @retail 0x2f9500 deleting parts_agent_2f8ff0
// @retail 0x2f9620 deleting swapped_parts_agent_2f9660
// @retail 0x2f9650 destructor swapped_parts_agent_2f9660

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
// @retail 0x2f9530
void class_2fec10::function_2f9530(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	query_2ed2a0 const *query = (query_2ed2a0 const *)input;
	query_2ed2a0 swapped;
	swap_query_2ed2a0(&swapped, query);
	swapped_collector_2ed2a0 first(query->direction, collector);
	if (second_collector)
	{
		swapped_collector_2ed2a0 second(query->direction, second_collector);
		function_2fec10(b, a, &swapped, &first, &second);
	}
	else
	{
		function_2fec10(b, a, &swapped, &first, 0);
	}
}
