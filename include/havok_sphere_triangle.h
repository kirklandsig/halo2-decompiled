#ifndef TRIANGLE_TERMS_2F0E70_H
#define TRIANGLE_TERMS_2F0E70_H
// Havok (third-party physics library): the object kept for a pair of shapes
// one of which is a triangle, holding the contact id its owner hands out and
// the terms that solve for a point's weights in the triangle's plane, either
// way round. Retail's tables are 0x412d48 and, with the two shapes the other
// way round, 0x412d68; slots 1, 2 and 4 are the class's own, the rest come
// from the shared single-contact base. The factories are in havok_sphere_triangle_creation.cpp.
#include "single_contact_pair.h"
#include <stddef.h>
#include <xmmintrin.h>

void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

// a shape whose three corners start at its 16th byte
struct s_havok_sphere_query_triangle
{
	char field_0[0x10];
	__m128 corners[3];
};

class c_havok_sphere_triangle_agent : public c_single_contact_pair
{
public:
	unsigned short id;
	float terms[4];

	__forceinline c_havok_sphere_triangle_agent(s_havok_sphere_query_triangle const **triangle, long arg_3) :
		c_single_contact_pair(arg_3)
	{
		id = 0xffff;
		havok_triangle_prepare_barycentric_terms((*triangle)->corners, terms);
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

// the same with the two shapes the other way round
class c_havok_triangle_sphere_agent : public c_havok_sphere_triangle_agent
{
public:
	__forceinline c_havok_triangle_sphere_agent(s_havok_sphere_query_triangle const **triangle, long arg_3) :
		c_havok_sphere_triangle_agent(triangle, arg_3)
	{
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

typedef char assert_triangle_terms_2f0e70_owner[(offsetof(c_havok_sphere_triangle_agent, owner) == 0x8) ? 1 : -1];
typedef char assert_triangle_terms_2f0e70_id[(offsetof(c_havok_sphere_triangle_agent, id) == 0xc) ? 1 : -1];
typedef char assert_triangle_terms_2f0e70_terms[(offsetof(c_havok_sphere_triangle_agent, terms) == 0x10) ? 1 : -1];
typedef char assert_triangle_terms_2f0e70_size[(sizeof(c_havok_sphere_triangle_agent) == 0x20) ? 1 : -1];
#endif
