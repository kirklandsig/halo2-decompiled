// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "pair_agents_2eab70.h"
#include "pair_agent_2ed170.h"
#include "pair_symmetry.h"
#include <stddef.h>
#include "side_swap_collectors_2eb1d0.h"

void __cdecl function_2ead90(void const *a, void const *b, void const *input, void *collector);

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2eb5b0
void __cdecl function_2eb5b0(void const *a, void const *b, void const *input, void *collector)
{
	swapped_collector_2eb1d0 swapped(collector);
	function_2ead90(b, a, input, &swapped);
}

struct description_2ecc80;
struct hits_2ed460;
struct query_2ed2a0;
class typed_2ecd80;

class class_2ecc80
{
public:
	void function_2ed460(long other, description_2ecc80 const *description, long input, hits_2ed460 **hits);
};

class swapped_2ed4e0 : public class_2ecc80
{
public:
	void function_2ed4e0(typed_2ecd80 **other, description_2ecc80 const *description,
		query_2ed2a0 const *query, void *collector, void *start);
};

class class_2ecc60_object;
class class_2ecc60
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	long field_8;
	class_2ecc60_object *object;
	void function_2ecc60();
};

typedef char assert_pair_child_offset[(offsetof(swapped_pair_agent_2ed170, result) ==
	offsetof(class_2ecc60, object)) ? 1 : -1];

void swapped_pair_agent_2ed170::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((class_2ecf20 *)this)->function_2ed3a0(a, b, input, collector);
}

void swapped_pair_agent_2ed170::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((class_2ece10 *)this)->function_2ed400(a, b, input, collector);
}

void swapped_pair_agent_2ed170::cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((swapped_2ed4e0 *)this)->function_2ed4e0((typed_2ecd80 **)a, (description_2ecc80 const *)b,
		(query_2ed2a0 const *)input, collector, start);
}

void swapped_pair_agent_2ed170::process_contacts(void const *a, void const *b, void const *input, void *hits)
{
	((class_2ecc80 *)this)->function_2ed460((long)a, (description_2ecc80 const *)b, (long)input, (hits_2ed460 **)hits);
}

void swapped_pair_agent_2ed170::cleanup()
{
	((class_2ecc60 *)this)->function_2ecc60();
}

void swapped_pair_agent_2ed170::is_symmetric(bool *result)
{
	query_31bc80::function_31bc80(result);
}

void swapped_pair_agent_2ed170::update_filter(void const *a, void const *b, void *input)
{
	((class_2ed030 *)this)->function_2ed4c0(a, b, input);
}
