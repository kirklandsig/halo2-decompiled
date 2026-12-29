// @flags /O2 /GL-
// A linear cast copies the placement so it can move the copy without moving the body.
// The first two vectors hold the previous and current centers of mass of a moving body or the
// bounds of a placed query volume. The last four hold the transform.

#include "physlib_pair_linear_cast.h"

// @retail 0x2e7d80
s_physlib_placement_vectors::s_physlib_placement_vectors(const s_physlib_placement_vectors &other)
{
	rows[0] = other.rows[0];
	rows[1] = other.rows[1];
	rows[2] = other.rows[2];
	rows[3] = other.rows[3];
	rows[4] = other.rows[4];
	rows[5] = other.rows[5];
}
