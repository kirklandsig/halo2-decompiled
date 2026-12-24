// Sphere and triangle agents keep a single contact ID and cache the triangle's
// barycentric terms for repeated queries in either shape order.
#ifndef HAVOK_SPHERE_TRIANGLE_H
#define HAVOK_SPHERE_TRIANGLE_H
#include "single_contact_pair.h"
#include <stddef.h>
#include <xmmintrin.h>

void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

// The three corners begin 16 bytes into the triangle shape.
struct s_havok_sphere_query_triangle
{
	char field_0[0x10];
	__m128 corners[3];
};

// The virtual tables start at 0x412d48 for sphere first and 0x412d68 for triangle first.
// Each agent supplies slots 1, 2 and 4 and inherits the rest from c_single_contact_pair.
class c_havok_sphere_triangle_agent : public c_single_contact_pair
{
public:
	unsigned short id;
	float terms[4];

	__forceinline c_havok_sphere_triangle_agent(s_havok_sphere_query_triangle const **triangle, long contact_owner) :
		c_single_contact_pair(contact_owner)
	{
		id = 0xffff;
		havok_triangle_prepare_barycentric_terms((*triangle)->corners, terms);
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

// The dispatcher uses this agent when the triangle comes first.
class c_havok_triangle_sphere_agent : public c_havok_sphere_triangle_agent
{
public:
	__forceinline c_havok_triangle_sphere_agent(s_havok_sphere_query_triangle const **triangle, long contact_owner) :
		c_havok_sphere_triangle_agent(triangle, contact_owner)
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
