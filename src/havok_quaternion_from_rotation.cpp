// @flags /O2 /GL-
// Havok converts a rotation matrix stored in three columns of four floats to a quaternion.
// The first three components hold the vector part and the last holds the scalar.

#include "havok_components.h"
#include "havok_quaternions.h"
#include "havok_matrix_compare.h"
#include <math.h>

// Moving one column and one row advances five floats along the diagonal.
enum { k_havok_rotation_diagonal_stride = k_havok_matrix_lane_count + 1 };
#define HAVOK_ROTATION_DIAGONAL(axis) m[(axis) * k_havok_rotation_diagonal_stride]
#define HAVOK_ROTATION_ENTRY(column, row) m[(column) * k_havok_matrix_lane_count + (row)]

// Converts the rotation matrix to a quaternion. The trace is the sum of the three diagonal entries.
// For a positive trace the square root gives twice the scalar part. Otherwise the largest diagonal
// entry selects the vector component with the largest magnitude. Either choice keeps the divisor
// away from zero.
// @retail 0x2da2d0
void c_component_rotation::set(hkRotation const &rotation)
{
	// The flat views let both branches index components by axis. Each column starts four floats
	// after the previous one, so the diagonal is at 0, 5 and 10.
	float const *m = (float const *)&rotation;
	float *q = (float *)&value;
#if GAME_BUILD
	/* The PC version uses double precision for the trace, root and scale so that only the stored
	   components round to float, as in the original. */
	double const trace = (double)rotation.m_col0(0) + rotation.m_col1(1) + rotation.m_col2(2);
	if (trace > 0.0)
	{
		// The square root gives twice the scalar component.
		double const root = sqrt(trace + 1.0);
		double const scale = 0.5 / root;
		q[0] = (float)(((double)HAVOK_ROTATION_ENTRY(1, 2) - HAVOK_ROTATION_ENTRY(2, 1)) * scale);
		q[1] = (float)(((double)HAVOK_ROTATION_ENTRY(2, 0) - HAVOK_ROTATION_ENTRY(0, 2)) * scale);
		q[2] = (float)(((double)HAVOK_ROTATION_ENTRY(0, 1) - HAVOK_ROTATION_ENTRY(1, 0)) * scale);
		q[3] = (float)(root * 0.5);
	}
	else
	{
		// The largest diagonal selects the vector component furthest from zero.
		long const next[k_havok_matrix_columns] = {1, 2, 0};
		long i = 0;
		if (HAVOK_ROTATION_DIAGONAL(1) > HAVOK_ROTATION_DIAGONAL(0))
		{
			i = 1;
		}
		if (HAVOK_ROTATION_DIAGONAL(2) > HAVOK_ROTATION_DIAGONAL(i))
		{
			i = 2;
		}
		long const j = next[i];
		long const k = next[j];
		double const root = sqrt((double)HAVOK_ROTATION_DIAGONAL(i) -
			((double)HAVOK_ROTATION_DIAGONAL(j) + HAVOK_ROTATION_DIAGONAL(k)) + 1.0);
		double const scale = 0.5 / root;
		q[i] = (float)(root * 0.5);
		q[3] = (float)(((double)HAVOK_ROTATION_ENTRY(j, k) - HAVOK_ROTATION_ENTRY(k, j)) * scale);
		q[j] = (float)(((double)HAVOK_ROTATION_ENTRY(j, i) + HAVOK_ROTATION_ENTRY(i, j)) * scale);
		q[k] = (float)(((double)HAVOK_ROTATION_ENTRY(k, i) + HAVOK_ROTATION_ENTRY(i, k)) * scale);
	}
#else
	float const trace = rotation.m_col0(0) + rotation.m_col1(1) + rotation.m_col2(2);
	if (trace > 0.0f)
	{
		// The square root gives twice the scalar component.
		float const root = sqrtf(trace + 1.0f);
		float const scale = 0.5f / root;
		q[0] = (HAVOK_ROTATION_ENTRY(1, 2) - HAVOK_ROTATION_ENTRY(2, 1)) * scale;
		q[1] = (HAVOK_ROTATION_ENTRY(2, 0) - HAVOK_ROTATION_ENTRY(0, 2)) * scale;
		q[2] = (HAVOK_ROTATION_ENTRY(0, 1) - HAVOK_ROTATION_ENTRY(1, 0)) * scale;
		q[3] = root * 0.5f;
	}
	else
	{
		// The largest diagonal selects the vector component furthest from zero.
		long const next[k_havok_matrix_columns] = {1, 2, 0};
		long i = 0;
		if (HAVOK_ROTATION_DIAGONAL(1) > HAVOK_ROTATION_DIAGONAL(0))
		{
			i = 1;
		}
		if (HAVOK_ROTATION_DIAGONAL(2) > HAVOK_ROTATION_DIAGONAL(i))
		{
			i = 2;
		}
		long const j = next[i];
		long const k = next[j];
		float const root = sqrtf(HAVOK_ROTATION_DIAGONAL(i) -
			(HAVOK_ROTATION_DIAGONAL(j) + HAVOK_ROTATION_DIAGONAL(k)) + 1.0f);
		float const scale = 0.5f / root;
		q[i] = root * 0.5f;
		q[3] = (HAVOK_ROTATION_ENTRY(j, k) - HAVOK_ROTATION_ENTRY(k, j)) * scale;
		q[j] = (HAVOK_ROTATION_ENTRY(j, i) + HAVOK_ROTATION_ENTRY(i, j)) * scale;
		q[k] = (HAVOK_ROTATION_ENTRY(k, i) + HAVOK_ROTATION_ENTRY(i, k)) * scale;
	}
#endif
}

#undef HAVOK_ROTATION_ENTRY
#undef HAVOK_ROTATION_DIAGONAL
