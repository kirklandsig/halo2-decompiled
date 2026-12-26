#ifndef HAVOK_BOX_PAIR_QUERY_H
#define HAVOK_BOX_PAIR_QUERY_H

#include <xmmintrin.h>

class c_havok_box_contact_manifold;
class c_havok_box_contact_found;
struct s_havok_box_box_contact;

// The half extents already include each box's rounding radius. The overlap test compares
// separation against contact_tolerance. The expanded bounds serve the corner tests.
class c_havok_box_box_query
{
public:
	long first_body;
	long second_body;
	long collision_input;
	long contact_manager;
	long contact_output;
	long first_transform;
	long second_transform;
	__m128 first_extents;
	__m128 second_extents;
	__m128 first_bounds;
	__m128 second_bounds;
	float contact_tolerance;
	float minimum_length;  // Minimum length of the cross product used for an edge contact.
	char unknown68[0x110 - 0x68];

	c_havok_box_box_query(long first_body_in, long second_body_in, long collision_input_in,
		long contact_manager_in, long contact_output_in,
		long first_transform_in, __m128 const &first_extents_in,
		long second_transform_in, __m128 const &second_extents_in, float contact_tolerance_in);
	void havok_box_update_contact_manifold(c_havok_box_contact_manifold *manifold);
	c_havok_box_contact_found *havok_box_find_deepest_contact(c_havok_box_contact_found *found, s_havok_box_box_contact *contact);
	char havok_box_compute_deepest_contact(s_havok_box_box_contact *contact);
};

#endif
