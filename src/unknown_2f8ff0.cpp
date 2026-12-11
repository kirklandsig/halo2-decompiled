// @flags /O2 /GL- /GX
// Havok (third-party physics library): the object kept for a pair of shapes
// whose first holds a number of parts: one cleared flag per part.
#include "parts_agent_2f8ff0.h"

// @retail 0x2f8ff0
parts_agent_2f8ff0::parts_agent_2f8ff0(parts_description_2f8ff0 const *description, typed_2ed170 **other, dispatcher_2ed170 **dispatcher, long arg_3) :
	c_ray_pair_storage(arg_3)
{
	long count = description->shape->part_count;
	parts.resize(count);
	for (long i = 0; i < count; i++)
	{
		parts.data[i].flag = 0;
	}
}

class class_2ed7b0_listener;
class class_2ed7b0
{
public:
	virtual ~class_2ed7b0() {}
	virtual void function_2ed7b0(long a, long b, long c, class_2ed7b0_listener *listener);
	virtual void function_2ed7f0(long a, long b, long c, long d);
	virtual void function_2ed800(long a, long b, long c, long d, long e);
};

// Both part-pair orders use the same four-argument empty query.
void parts_agent_2f8ff0::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((class_2ed7b0 *)this)->class_2ed7b0::function_2ed7f0((long)a, (long)b, (long)input, (long)collector);
}
