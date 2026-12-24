// @flags /O2 /GL-
// Havok (third-party physics library): a query's input: six values, two
// points with a value between them, a radius, a tolerance, and the two
// points grown by the radius.
#include <xmmintrin.h>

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

// Tests a box pair for the deepest contact or updates its saved manifold of face and edge contacts.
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
