#ifndef SHAPE_PAIR_QUERIES_H
#define SHAPE_PAIR_QUERIES_H
#include "pair_query_2f4380.h"

struct hit_collector_2f88a0;

// The common eight-slot contact agent used for shape pairs in either order.
class __declspec(novtable) c_shape_pair_queries : public c_valued_pair_query
{
public:
	explicit c_shape_pair_queries(long value) : c_valued_pair_query(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector) = 0;
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector) = 0;
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		function_2fec10(a, b, input, collector, start);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector) = 0;
	virtual void cleanup() = 0;
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input) { function_2dae30(a, b, input); }
};
#endif
