#ifndef TRIANGLE_TERMS_2F0E70_H
#define TRIANGLE_TERMS_2F0E70_H
// Havok (third-party physics library): the object kept for a pair of shapes
// one of which is a triangle, holding the contact id its owner hands out and
// the terms that solve for a point's weights in the triangle's plane, either
// way round. Retail's tables are 0x412d48 and, with the two shapes the other
// way round, 0x412d68; slots 1, 2 and 4 are the class's own, the rest come
// from the shared single-contact base. The factories are in unknown_2f0e70.cpp.
#include "single_contact_pair.h"
#include <stddef.h>
#include <xmmintrin.h>

void __cdecl function_308910(__m128 const *corners, float *out);

// a shape whose three corners start at its 16th byte
struct triangle_2f0e70
{
	char field_0[0x10];
	__m128 corners[3];
};

class triangle_terms_2f0e70 : public c_single_contact_pair
{
public:
	unsigned short id;
	float terms[4];

	__forceinline triangle_terms_2f0e70(triangle_2f0e70 const **triangle, long arg_3) :
		c_single_contact_pair(arg_3)
	{
		id = 0xffff;
		function_308910((*triangle)->corners, terms);
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
};

// the same with the two shapes the other way round
class swapped_triangle_terms_2f0e70 : public triangle_terms_2f0e70
{
public:
	__forceinline swapped_triangle_terms_2f0e70(triangle_2f0e70 const **triangle, long arg_3) :
		triangle_terms_2f0e70(triangle, arg_3)
	{
	}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
};

typedef char assert_triangle_terms_2f0e70_owner[(offsetof(triangle_terms_2f0e70, owner) == 0x8) ? 1 : -1];
typedef char assert_triangle_terms_2f0e70_id[(offsetof(triangle_terms_2f0e70, id) == 0xc) ? 1 : -1];
typedef char assert_triangle_terms_2f0e70_terms[(offsetof(triangle_terms_2f0e70, terms) == 0x10) ? 1 : -1];
typedef char assert_triangle_terms_2f0e70_size[(sizeof(triangle_terms_2f0e70) == 0x20) ? 1 : -1];
#endif
