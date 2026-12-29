/* The sphere contact welder uses this temporary array to discard redundant triangle contacts.
   It records a candidate for each triangle it tests, even when the sphere misses. */

#ifndef HAVOK_TRIANGLE_CONTACT_STACK_H
#define HAVOK_TRIANGLE_CONTACT_STACK_H

#include "havok_referenced_objects.h"
#include "layout_checks.h"
#include <xmmintrin.h>

class c_havok_triangle_part_agent;
class c_havok_sphere_weld_shape;

struct s_havok_triangle_contact_vector
{
	__m128 value;

	s_havok_triangle_contact_vector() {}
	s_havok_triangle_contact_vector(s_havok_triangle_contact_vector const &other) : value(other.value) {}
	void operator=(s_havok_triangle_contact_vector const &other)
	{
		value = other.value;
	}
};

// One triangle that the sphere may touch. The fourth component of the point holds the signed separation
// for a hit. A miss leaves it at k_real_max so the miss sorts after all hits.
// The welder stores the result of havok_sphere_triangle_get_contact in contact_kind.
// The values of e_havok_sphere_triangle_contact are 0 for a miss, 1 for a face hit and 2 for an edge
// or vertex hit. The welder sets contact_kind to 0 for a redundant contact.
// agent keeps the contact ID of the sphere and this triangle. key finds the triangle in its collection.
// part is the triangle's shape. It can lie in a buffer that the next triangle reuses, so the welder
// gets the shape again by its key when it needs it later.
struct s_havok_triangle_contact_candidate
{
	s_havok_triangle_contact_vector point;
	s_havok_triangle_contact_vector normal;
	c_havok_triangle_part_agent *agent;
	c_havok_sphere_weld_shape const *part;
	long key;
	long contact_kind;
};

CHECK_SIZE(s_havok_triangle_contact_candidate, 0x30);

// An array of candidates that can grow. size counts the candidates in use. The high bit of capacity_and_flags
// marks borrowed storage, which the destructor does not release. The low 31 bits count slots, including unused ones.
struct s_havok_triangle_contact_array
{
	s_havok_triangle_contact_candidate *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_triangle_contact_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_triangle_contact_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_triangle_contact_candidate), k_havok_array_block_tag);
		}
	}
};

// The allocator's stack provides the initial storage for the 48-byte candidates.
struct s_havok_triangle_contact_stack : s_havok_triangle_contact_array
{
	s_havok_triangle_contact_candidate *stack_block;
	long stack_capacity;

	s_havok_triangle_contact_stack(long capacity);
	~s_havok_triangle_contact_stack();
};

#endif
