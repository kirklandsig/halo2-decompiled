// @flags /O2 /GL-
// Havok (third-party physics library): sets up the query of a pair of boxes, which finds the deepest contact
// of the pair or keeps its saved contacts up to date (src/havok_box_pair_collision.cpp).
#include <xmmintrin.h>

// The half extents include rounding and the contact tolerance expands both boxes for the overlap test.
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

	c_havok_box_box_query(long a, long b, long c, long d, long e, long f, __m128 const &first_extents_in, long g, __m128 const &second_extents_in, float contact_tolerance_in);
};

// Takes the two bodies, the collision input, the contact manager, the contact output and each box's transform
// with its half extents. An overlap test or a closest-point query passes 0 for the input, manager and output.
// @retail 0x2ef260
c_havok_box_box_query::c_havok_box_box_query(long a, long b, long c, long d, long e, long f, __m128 const &first_extents_in, long g, __m128 const &second_extents_in, float contact_tolerance_in)
	: first_body(a), second_body(b), collision_input(c), contact_manager(d), contact_output(e), first_transform(f), second_transform(g)
{
	_mm_store_ps((float *)&first_extents, first_extents_in);
	_mm_store_ps((float *)&second_extents, second_extents_in);
	contact_tolerance = contact_tolerance_in;
	tolerance = 0.01f;
	__m128 grow = _mm_set_ss(contact_tolerance_in);
	grow = _mm_shuffle_ps(grow, grow, 0);
	first_bounds = _mm_add_ps(grow, first_extents);
	second_bounds = _mm_add_ps(grow, second_extents);
}
