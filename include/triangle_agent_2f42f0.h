#ifndef TRIANGLE_AGENT_2F42F0_H
#define TRIANGLE_AGENT_2F42F0_H
// Havok (third-party physics library): the object kept for a pair of shapes
// one of which is a triangle: the triangle's edge and area measures, and
// three indices that start out unset.
#include "pair_agents_2eab70.h"
#include "shape_pair_queries.h"
#include <stddef.h>
#include <xmmintrin.h>
#include "pair_agent_2ed170.h"

struct triangle_measures_308a50
{
	float inverse_edge_lengths[3];
	float inverse_double_area;
	float double_area;
};

void __cdecl function_308a50(__m128 const *vertices, triangle_measures_308a50 *measures);

// a shape whose three corners start at its 16th byte
struct triangle_2f42f0
{
	char field_0[0x10];
	__m128 vertices[3];
};

class triangle_agent_2f42f0 : public c_shape_pair_queries
{
public:
	unsigned short field_c;
	unsigned short field_e;
	unsigned short field_10;
	triangle_measures_308a50 measures;

	__forceinline triangle_agent_2f42f0(triangle_2f42f0 const **triangle, long arg_3) :
		c_shape_pair_queries(arg_3)
	{
		field_c = 0xffff;
		field_e = 0xffff;
		field_10 = 0xffff;
		function_308a50((*triangle)->vertices, &measures);
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2f63d0 *)this)->function_2f63d0(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2f4f00 *)this)->function_2f4f00(a, b, input, collector);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2f4440 *)this)->function_2f4440(a, b, input, collector);
	}
	virtual void cleanup();

protected:
	void function_2f63d0(void const *a, void const *b, void const *input, void *collector)
	{
		triangle_agent_2f42f0::get_penetrations(a, b, input, collector);
	}
	void function_2f4f00(void const *a, void const *b, void const *input, void *collector)
	{
		triangle_agent_2f42f0::get_closest_points(a, b, input, collector);
	}
	void function_2f4440(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		triangle_agent_2f42f0::process_contacts(a, b, input, collector);
	}
};

// the same with the two shapes the other way round
class swapped_triangle_agent_2f42f0 : public triangle_agent_2f42f0
{
public:
	__forceinline swapped_triangle_agent_2f42f0(triangle_2f42f0 const **triangle, long arg_3) :
		triangle_agent_2f42f0(triangle, arg_3)
	{
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
};

typedef char assert_triangle_measures_offset[(offsetof(triangle_agent_2f42f0, measures) == 0x14) ? 1 : -1];
typedef char assert_triangle_agent_size[(sizeof(triangle_agent_2f42f0) == 0x28) ? 1 : -1];
#endif
