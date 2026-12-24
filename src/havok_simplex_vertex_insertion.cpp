// @flags /O2 /GL-
// The simplex holds up to four pairs of support points in their own shape frames.
// The builder keeps their differences in the first shape's frame for the next search step.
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

// The third vector is the second point transformed into the first shape's frame.
// @retail 0x309200
void c_havok_simplex_builder::add(s_havok_simplex_support_vertex const *vertex)
{
	differences[simplex->count] = _mm_sub_ps(vertex->first, vertex->third);
	simplex->first[simplex->count] = vertex->first;
	simplex->second[simplex->count] = vertex->second;
	simplex->count++;
}
