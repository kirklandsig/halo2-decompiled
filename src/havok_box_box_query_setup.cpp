// @flags /O2 /GL-
// Havok (third-party physics library): sets up the query of a pair of boxes, which finds the deepest contact
// of the pair or keeps its saved contacts up to date (src/havok_box_pair_collision.cpp).
#include <xmmintrin.h>

// The sizes here are not points: from and to are the half extents of the first and the second box, grown_from
// and grown_to the same with the contact distance added. radius is that contact distance, and tolerance the
// least length the cross product of two edges must have for them not to count as parallel.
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
	__m128 from;
	__m128 to;
	__m128 grown_from;
	__m128 grown_to;
	float radius;
	float tolerance;

	c_havok_box_box_query(long a, long b, long c, long d, long e, long f, __m128 const &from_, long g, __m128 const &to_, float radius_);
};

// Takes the two bodies, the collision input, the contact manager, the contact output and each box's transform
// with its half extents. An overlap test or a closest-point query passes 0 for the input, manager and output.
// @retail 0x2ef260
c_havok_box_box_query::c_havok_box_box_query(long a, long b, long c, long d, long e, long f, __m128 const &from_, long g, __m128 const &to_, float radius_)
	: first_body(a), second_body(b), collision_input(c), contact_manager(d), contact_output(e), first_transform(f), second_transform(g)
{
	_mm_store_ps((float *)&from, from_);
	_mm_store_ps((float *)&to, to_);
	radius = radius_;
	tolerance = 0.01f;
	__m128 grow = _mm_set_ss(radius_);
	grow = _mm_shuffle_ps(grow, grow, 0);
	grown_from = _mm_add_ps(grow, from);
	grown_to = _mm_add_ps(grow, to);
}
