// Collision agents for a multisphere and a triangle cache the triangle's barycentric terms
// and keep a contact ID for each sphere.

#ifndef HAVOK_MULTISPHERE_TRIANGLE_H
#define HAVOK_MULTISPHERE_TRIANGLE_H
#include "havok_agent_queries.h"
#include "shape_pair_queries.h"
#include <stddef.h>
#include <xmmintrin.h>

void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

// The three corners begin at byte offset 16.
struct s_havok_multisphere_triangle_corners
{
	char field_0[0x10];
	__m128 corners[3];
};

class c_havok_multisphere_triangle_agent : public c_shape_pair_queries
{
public:
	float terms[4];
	// Each of the eight slots holds a contact ID or 0xffff if the sphere has no contact.
	unsigned short indices[8];

	__forceinline c_havok_multisphere_triangle_agent(s_havok_multisphere_triangle_corners const **triangle, long manager) :
		c_shape_pair_queries(manager)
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

// This agent handles pairs with the triangle first.
class c_havok_triangle_multisphere_agent : public c_havok_multisphere_triangle_agent
{
public:
	__forceinline c_havok_triangle_multisphere_agent(s_havok_multisphere_triangle_corners const **triangle, long manager) :
		c_havok_multisphere_triangle_agent(triangle, manager)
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
