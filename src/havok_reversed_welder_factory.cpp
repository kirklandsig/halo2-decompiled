// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a kind of bounded object
// (which takes the value as its fourth argument).
#include "bounded_pair_queries.h"

class bounded_2fa070 : public c_reversed_bounded_wrapper
{
public:
	bounded_2fa070(long value_) : c_reversed_bounded_wrapper(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2eab70 *)this)->function_2f9d40(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2ea830 *)this)->function_2f9dc0(a, b, input, collector);
	}
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((class_2ea530 *)this)->function_2f9f20(a, b, input, collector, start);
	}
	virtual void process_collision(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2fa2f0 *)this)->function_2faa60(a, b, input, collector);
	}
};

// @retail 0x2fa070
bounded_2fa070 *__cdecl function_2fa070(long arg_0, long arg_1, long arg_2, long value)
{
	return new bounded_2fa070(value);
}
