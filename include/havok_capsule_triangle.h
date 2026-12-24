#ifndef HAVOK_CAPSULE_TRIANGLE_H
#define HAVOK_CAPSULE_TRIANGLE_H
// Havok (third-party physics library): the agents kept for a capsule and a triangle, in either order. An
// agent holds the ids of up to three contacts and the measures of the triangle, which are worked out once.
#include "havok_agent_queries.h"
#include "shape_pair_queries.h"
#include <stddef.h>
#include <xmmintrin.h>
#include "havok_transform_agent.h"

// The scale factors of a triangle. Edge i lies opposite corner i. The double area is the length of the cross
// product of two edges.
struct s_havok_triangle_measures
{
	float inverse_edge_lengths[3];
	float inverse_double_area;
	float double_area;
};

void __cdecl havok_triangle_get_normalization_factors(__m128 const *vertices, s_havok_triangle_measures *measures);

// a triangle shape, of which only the three corners are used here
struct s_havok_capsule_query_triangle
{
	char field_0[0x10];
	__m128 vertices[3];
};

// The agent of a capsule and a triangle, in that order. A contact id of 0xffff means that there is no
// contact.
class c_havok_capsule_triangle_agent : public c_shape_pair_queries
{
public:
	unsigned short first_contact_id;
	unsigned short second_contact_id;
	unsigned short third_contact_id;
	s_havok_triangle_measures measures;

	__forceinline c_havok_capsule_triangle_agent(s_havok_capsule_query_triangle const **triangle, long manager) :
		c_shape_pair_queries(manager)
	{
		first_contact_id = 0xffff;
		second_contact_id = 0xffff;
		third_contact_id = 0xffff;
		havok_triangle_get_normalization_factors((*triangle)->vertices, &measures);
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_capsule_triangle_overlap *)this)->havok_capsule_triangle_agent_penetrations(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_capsule_triangle_distance *)this)->havok_capsule_triangle_agent_closest(a, b, input, collector);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_capsule_triangle_update *)this)->havok_capsule_triangle_agent_update(a, b, input, collector);
	}
	virtual void cleanup();

protected:
	// The same queries for c_havok_triangle_capsule_agent, which overrides the virtual functions and calls
	// these with the two sides exchanged.
	void havok_capsule_triangle_agent_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		c_havok_capsule_triangle_agent::get_penetrations(a, b, input, collector);
	}
	void havok_capsule_triangle_agent_closest(void const *a, void const *b, void const *input, void *collector)
	{
		c_havok_capsule_triangle_agent::get_closest_points(a, b, input, collector);
	}
	void havok_capsule_triangle_agent_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		c_havok_capsule_triangle_agent::process_contacts(a, b, input, collector);
	}
};

// The agent of a triangle and a capsule, in that order. Its queries exchange the two sides and turn the
// results back.
class c_havok_triangle_capsule_agent : public c_havok_capsule_triangle_agent
{
public:
	__forceinline c_havok_triangle_capsule_agent(s_havok_capsule_query_triangle const **triangle, long manager) :
		c_havok_capsule_triangle_agent(triangle, manager)
	{
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

typedef char assert_triangle_measures_offset[(offsetof(c_havok_capsule_triangle_agent, measures) == 0x14) ? 1 : -1];
typedef char assert_triangle_agent_size[(sizeof(c_havok_capsule_triangle_agent) == 0x28) ? 1 : -1];
#endif
