#ifndef HAVOK_MULTISPHERE_TRIANGLE_H
#define HAVOK_MULTISPHERE_TRIANGLE_H
#include "havok_agent_queries.h"
#include "shape_pair_queries.h"
#include <stddef.h>
#include <xmmintrin.h>

void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

// a shape whose three corners start at its 16th byte
struct s_havok_multisphere_triangle_corners
{
	char field_0[0x10];
	__m128 corners[3];
};

class c_havok_multisphere_triangle_agent : public c_shape_pair_queries
{
public:
	float terms[4];
	// eight indices that start out unset
	unsigned short indices[8];

	__forceinline c_havok_multisphere_triangle_agent(s_havok_multisphere_triangle_corners const **triangle, long arg_3) :
		c_shape_pair_queries(arg_3)
	{
		for (int i = 0; i < 8; i++)
		{
			indices[i] = 0xffff;
		}
		havok_triangle_prepare_barycentric_terms((*triangle)->corners, terms);
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_multisphere_update_view *)this)->havok_multisphere_triangle_agent_update(a, b, input, collector);
	}
	virtual void cleanup();

protected:
	void havok_multisphere_triangle_test_overlap(void const *a, void const *b, void const *input, void *collector)
	{
		c_havok_multisphere_triangle_agent::get_penetrations(a, b, input, collector);
	}
	void havok_multisphere_triangle_collect_contacts(void const *a, void const *b, void const *input, void *collector)
	{
		c_havok_multisphere_triangle_agent::get_closest_points(a, b, input, collector);
	}
	void havok_multisphere_triangle_agent_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		c_havok_multisphere_triangle_agent::process_contacts(a, b, input, collector);
	}
};

// the same with the two shapes the other way round
class c_havok_triangle_multisphere_agent : public c_havok_multisphere_triangle_agent
{
public:
	__forceinline c_havok_triangle_multisphere_agent(s_havok_multisphere_triangle_corners const **triangle, long arg_3) :
		c_havok_multisphere_triangle_agent(triangle, arg_3)
	{
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

typedef char assert_triangle_terms_offset[(offsetof(c_havok_multisphere_triangle_agent, terms) == offsetof(c_havok_multisphere_update_view, terms)) ? 1 : -1];
typedef char assert_triangle_ids_offset[(offsetof(c_havok_multisphere_triangle_agent, indices) == offsetof(c_havok_multisphere_update_view, ids)) ? 1 : -1];
typedef char assert_triangle_terms_size[(sizeof(c_havok_multisphere_triangle_agent) == sizeof(c_havok_multisphere_update_view)) ? 1 : -1];
#endif
