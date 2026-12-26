// @flags /O2 /GL-
// Havok (third-party physics library): sets up the query of a pair of boxes, which finds the deepest contact
// of the pair or keeps its saved contacts up to date (src/havok_box_pair_collision.cpp).
#include <xmmintrin.h>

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
	float tolerance;

	c_havok_box_box_query(long first_body_in, long second_body_in, long collision_input_in,
		long contact_manager_in, long contact_output_in,
		long first_transform_in, __m128 const &first_extents_in,
		long second_transform_in, __m128 const &second_extents_in, float contact_tolerance_in);
};

// Takes the two bodies, the collision input, the contact manager, the contact output and each box's transform
// with its half extents. An overlap test or a closest-point query passes 0 for the input, manager and output.
// @retail 0x2ef260
c_havok_box_box_query::c_havok_box_box_query(long first_body_in, long second_body_in, long collision_input_in,
	long contact_manager_in, long contact_output_in,
	long first_transform_in, __m128 const &first_extents_in,
	long second_transform_in, __m128 const &second_extents_in, float contact_tolerance_in)
	: first_body(first_body_in), second_body(second_body_in), collision_input(collision_input_in),
	contact_manager(contact_manager_in), contact_output(contact_output_in),
	first_transform(first_transform_in), second_transform(second_transform_in)
{
	_mm_store_ps((float *)&first_extents, first_extents_in);
	_mm_store_ps((float *)&second_extents, second_extents_in);
	contact_tolerance = contact_tolerance_in;
	// havok_box_find_edge_contact rejects shorter cross products of half the first edge
	// with the full second edge.
	tolerance = 0.01f;
	__m128 grow = _mm_set_ss(contact_tolerance_in);
	grow = _mm_shuffle_ps(grow, grow, 0);
	first_bounds = _mm_add_ps(grow, first_extents);
	second_bounds = _mm_add_ps(grow, second_extents);
}
