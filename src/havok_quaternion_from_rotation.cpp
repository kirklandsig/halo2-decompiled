// @flags /O2 /GL-
// Havok converts a rotation matrix stored in three columns of four floats to a quaternion.
// The first three components hold the vector part and the last holds the scalar.

#include "havok_components.h"
#include "havok_quaternions.h"
#include <math.h>

// A positive trace gives the scalar part first. Otherwise the largest diagonal entry gives
// the vector component with the largest magnitude, which keeps the divisor away from zero.
// @retail 0x2da2d0
void c_component_rotation::set(hkRotation const &rotation)
{
	// Each column starts four floats after the previous one.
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
		q[0] = (float)(((double)m[6] - m[9]) * scale);
		q[1] = (float)(((double)m[8] - m[2]) * scale);
		q[2] = (float)(((double)m[1] - m[4]) * scale);
		q[3] = (float)(root * 0.5);
	}
	else
	{
		// The largest diagonal selects the vector component furthest from zero.
		long const next[3] = {1, 2, 0};
		long i = 0;
		if (m[5] > m[0])
		{
			i = 1;
		}
		if (m[10] > m[i * 5])
		{
			i = 2;
		}
		long const j = next[i];
		long const k = next[j];
		double const root = sqrt((double)m[i * 5] - ((double)m[j * 5] + m[k * 5]) + 1.0);
		double const scale = 0.5 / root;
		q[i] = (float)(root * 0.5);
		q[3] = (float)(((double)m[j * 4 + k] - m[k * 4 + j]) * scale);
		q[j] = (float)(((double)m[j * 4 + i] + m[i * 4 + j]) * scale);
		q[k] = (float)(((double)m[k * 4 + i] + m[i * 4 + k]) * scale);
	}
#else
	float const trace = rotation.m_col0(0) + rotation.m_col1(1) + rotation.m_col2(2);
	if (trace > 0.0f)
	{
		// The square root gives twice the scalar component.
		float const root = sqrtf(trace + 1.0f);
		float const scale = 0.5f / root;
		q[0] = (m[6] - m[9]) * scale;
		q[1] = (m[8] - m[2]) * scale;
		q[2] = (m[1] - m[4]) * scale;
		q[3] = root * 0.5f;
	}
	else
	{
		// The largest diagonal selects the vector component furthest from zero.
		long const next[3] = {1, 2, 0};
		long i = 0;
		if (m[5] > m[0])
		{
			i = 1;
		}
		if (m[10] > m[i * 5])
		{
			i = 2;
		}
		long const j = next[i];
		long const k = next[j];
		float const root = sqrtf(m[i * 5] - (m[j * 5] + m[k * 5]) + 1.0f);
		float const scale = 0.5f / root;
		q[i] = root * 0.5f;
		q[3] = (m[j * 4 + k] - m[k * 4 + j]) * scale;
		q[j] = (m[j * 4 + i] + m[i * 4 + j]) * scale;
		q[k] = (m[k * 4 + i] + m[i * 4 + k]) * scale;
	}
#endif
}
