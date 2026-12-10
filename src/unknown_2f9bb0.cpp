// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a kind of bounded object
// (which takes the value as its fourth argument).
#include "bounded_pair_queries.h"

class bounded_2f9bb0 : public c_bounded_pair_queries
{
public:
	bounded_2f9bb0(long value_) : c_bounded_pair_queries(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2eab70 *)this)->function_2fab30(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2ea830 *)this)->function_2fabb0(a, b, input, collector);
	}
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((class_2ea530 *)this)->function_2f9740(a, b, input, collector, start);
	}
	virtual void process_collision(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2fa2f0 *)this)->function_2fa2f0(a, b, input, collector);
	}
	virtual void update_filter(description_2e9210 const *a, typed_2e9210 **b, context_2e9210 const *context)
	{
		function_2fac30((typed_2e9210 **)a, (description_2e9210 const *)b, context);
	}
};

// @retail 0x2f9bb0
bounded_2f9bb0 *__cdecl function_2f9bb0(long arg_0, long arg_1, long arg_2, long value)
{
	return new bounded_2f9bb0(value);
}
