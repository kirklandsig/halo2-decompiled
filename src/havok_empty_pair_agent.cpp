// @flags /O2 /GL-
// Havok (third-party physics library): an object whose pointer at +8 starts
// empty.

#include "empty_pair_agent.h"

void function_175f40();

class class_2ed7b0_listener;
class class_2ed7b0
{
public:
	virtual ~class_2ed7b0() {}
	virtual void function_2ed7b0(long a, long b, long c, class_2ed7b0_listener *listener);
	virtual void function_2ed7f0(long a, long b, long c, long d);
	virtual void function_2ed800(long a, long b, long c, long d, long e);
};

// @retail 0x301a50
holder_301a50::holder_301a50()
{
}

void holder_301a50::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((class_2ed7b0 *)this)->class_2ed7b0::function_2ed7f0((long)a, (long)b, (long)input, (long)collector);
}

void holder_301a50::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((class_2ed7b0 *)this)->class_2ed7b0::function_2ed7f0((long)a, (long)b, (long)input, (long)collector);
}

void holder_301a50::cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((class_2ed7b0 *)this)->class_2ed7b0::function_2ed800((long)a, (long)b, (long)input, (long)collector, (long)start);
}

void holder_301a50::process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
{
	((class_2ed7b0 *)this)->class_2ed7b0::function_2ed7f0((long)a, (long)b, (long)input, (long)collector);
}

void holder_301a50::cleanup()
{
	function_175f40();
}
