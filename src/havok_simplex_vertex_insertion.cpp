// @flags /O2 /GL-
// Havok (third-party physics library): adding a vertex to a simplex of up to
// four: the difference of its two points into the owner's array, and both
// points into the simplex.
#include <xmmintrin.h>

struct s_havok_simplex_support_vertex
{
	__m128 first;
	__m128 second;
	__m128 third;
};

struct s_havok_support_simplex
{
	__m128 first[4];
	__m128 second[4];
	int count;
};

class c_havok_simplex_builder
{
public:
	char unknown0[0x48];
	s_havok_support_simplex *simplex;
	char unknown4c[4];
	__m128 *differences;

	void add(s_havok_simplex_support_vertex const *vertex);
};

// @retail 0x309200
void c_havok_simplex_builder::add(s_havok_simplex_support_vertex const *vertex)
{
	differences[simplex->count] = _mm_sub_ps(vertex->first, vertex->third);
	simplex->first[simplex->count] = vertex->first;
	simplex->second[simplex->count] = vertex->second;
	simplex->count++;
}
