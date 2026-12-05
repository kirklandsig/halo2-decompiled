#ifndef TRIANGLE_TERMS_2F7B20_H
#define TRIANGLE_TERMS_2F7B20_H
#include "pair_agents_2eab70.h"
#include "shape_pair_queries.h"
#include <stddef.h>
#include <xmmintrin.h>

void __cdecl function_308910(__m128 const *corners, float *out);

// a shape whose three corners start at its 16th byte
struct triangle_2f7b20
{
	char field_0[0x10];
	__m128 corners[3];
};

class triangle_terms_2f7b20 : public c_shape_pair_queries
{
public:
	float terms[4];
	// eight indices that start out unset
	unsigned short indices[8];

	__forceinline triangle_terms_2f7b20(triangle_2f7b20 const **triangle, long arg_3) :
		c_shape_pair_queries(arg_3)
	{
		for (int i = 0; i < 8; i++)
		{
			indices[i] = 0xffff;
		}
		function_308910((*triangle)->corners, terms);
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2f7c40 *)this)->function_2f7c40(a, b, input, collector);
	}
	virtual void cleanup();

protected:
	void function_2f8330(void const *a, void const *b, void const *input, void *collector)
	{
		triangle_terms_2f7b20::get_penetrations(a, b, input, collector);
	}
	void function_2f7f10(void const *a, void const *b, void const *input, void *collector)
	{
		triangle_terms_2f7b20::get_closest_points(a, b, input, collector);
	}
	void function_2f7c40(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		triangle_terms_2f7b20::process_contacts(a, b, input, collector);
	}
};

// the same with the two shapes the other way round
class swapped_triangle_terms_2f7b20 : public triangle_terms_2f7b20
{
public:
	__forceinline swapped_triangle_terms_2f7b20(triangle_2f7b20 const **triangle, long arg_3) :
		triangle_terms_2f7b20(triangle, arg_3)
	{
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
};

typedef char assert_triangle_terms_offset[(offsetof(triangle_terms_2f7b20, terms) == offsetof(class_2f7c40, terms)) ? 1 : -1];
typedef char assert_triangle_ids_offset[(offsetof(triangle_terms_2f7b20, indices) == offsetof(class_2f7c40, ids)) ? 1 : -1];
typedef char assert_triangle_terms_size[(sizeof(triangle_terms_2f7b20) == sizeof(class_2f7c40)) ? 1 : -1];
#endif
