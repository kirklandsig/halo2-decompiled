// @flags /O2 /GL-
// A copy of six vectors, one at a time.
#include <xmmintrin.h>

struct s_havok_placement_vectors
{
	__m128 rows[6];

	s_havok_placement_vectors(const s_havok_placement_vectors &other);
};

// Holds six vectors, as many as the motion bounds and transform of a body placement.
// @retail 0x2e7d80
s_havok_placement_vectors::s_havok_placement_vectors(const s_havok_placement_vectors &other)
{
	rows[0] = other.rows[0];
	rows[1] = other.rows[1];
	rows[2] = other.rows[2];
	rows[3] = other.rows[3];
	rows[4] = other.rows[4];
	rows[5] = other.rows[5];
}
