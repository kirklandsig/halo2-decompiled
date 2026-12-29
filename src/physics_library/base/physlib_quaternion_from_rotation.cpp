// @flags /O2 /GL-
// The physics library converts a rotation matrix stored in three columns of four floats to a
// quaternion. The first three components hold the vector part and the last holds the scalar.

#include "physlib_components.h"
#include "physlib_quaternions.h"
#include "physlib_matrix_compare.h"
#include "float_rounding.h"
#include <math.h>

// Moving one column and one row advances five floats along the diagonal.
enum { k_physlib_rotation_diagonal_stride = k_physlib_matrix_lane_count + 1 };
#define PHYSLIB_ROTATION_DIAGONAL(axis) m[(axis) * k_physlib_rotation_diagonal_stride]
#define PHYSLIB_ROTATION_ENTRY(column, row) m[(column) * k_physlib_matrix_lane_count + (row)]

// Converts the rotation matrix to a quaternion. The trace is the sum of the three diagonal entries.
// For a positive trace the square root gives twice the scalar part. Otherwise the largest diagonal
// entry selects the vector component with the largest magnitude. Either choice keeps the divisor
// away from zero.
// @retail 0x2da2d0
void c_component_rotation::set(s_physlib_rotation const &rotation)
{
	// The flat views let both branches index components by axis. Each column starts four floats
	// after the previous one, so the diagonal is at 0, 5 and 10.
	float const *m = (float const *)&rotation;
	float *q = (float *)&value;
	unrounded_real const trace = PORT_UNROUNDED(rotation.m_col0(0)) + rotation.m_col1(1) + rotation.m_col2(2);
	if (trace > 0.0f)
	{
		// The square root gives twice the scalar component.
		unrounded_real const root = unrounded_sqrtf(trace + 1.0f);
		unrounded_real const scale = 0.5f / root;
		q[0] = (PORT_UNROUNDED(PHYSLIB_ROTATION_ENTRY(1, 2)) - PHYSLIB_ROTATION_ENTRY(2, 1)) * scale;
		q[1] = (PORT_UNROUNDED(PHYSLIB_ROTATION_ENTRY(2, 0)) - PHYSLIB_ROTATION_ENTRY(0, 2)) * scale;
		q[2] = (PORT_UNROUNDED(PHYSLIB_ROTATION_ENTRY(0, 1)) - PHYSLIB_ROTATION_ENTRY(1, 0)) * scale;
		q[3] = root * 0.5f;
	}
	else
	{
		// The largest diagonal selects the vector component furthest from zero.
		long const next[k_physlib_matrix_columns] = {1, 2, 0};
		long i = 0;
		if (PHYSLIB_ROTATION_DIAGONAL(1) > PHYSLIB_ROTATION_DIAGONAL(0))
		{
			i = 1;
		}
		if (PHYSLIB_ROTATION_DIAGONAL(2) > PHYSLIB_ROTATION_DIAGONAL(i))
		{
			i = 2;
		}
		long const j = next[i];
		long const k = next[j];
		unrounded_real const root = unrounded_sqrtf(PORT_UNROUNDED(PHYSLIB_ROTATION_DIAGONAL(i)) -
			(PORT_UNROUNDED(PHYSLIB_ROTATION_DIAGONAL(j)) + PHYSLIB_ROTATION_DIAGONAL(k)) + 1.0f);
		unrounded_real const scale = 0.5f / root;
		q[i] = root * 0.5f;
		q[3] = (PORT_UNROUNDED(PHYSLIB_ROTATION_ENTRY(j, k)) - PHYSLIB_ROTATION_ENTRY(k, j)) * scale;
		q[j] = (PORT_UNROUNDED(PHYSLIB_ROTATION_ENTRY(j, i)) + PHYSLIB_ROTATION_ENTRY(i, j)) * scale;
		q[k] = (PORT_UNROUNDED(PHYSLIB_ROTATION_ENTRY(k, i)) + PHYSLIB_ROTATION_ENTRY(i, k)) * scale;
	}
}

#undef PHYSLIB_ROTATION_ENTRY
#undef PHYSLIB_ROTATION_DIAGONAL
