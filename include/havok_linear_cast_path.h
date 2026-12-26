#ifndef HAVOK_LINEAR_CAST_PATH_H
#define HAVOK_LINEAR_CAST_PATH_H

#include <xmmintrin.h>
#include "layout_checks.h"

// The path stores the displacement and its length. Setting it replaces the contact margin in the
// copy of the world settings with the requested tolerance.
class c_havok_linear_cast_path
{
public:
	char unknown0[8];
	long tolerance;
	char unknownc[4];
	__m128 vector;
	char minimum_approach[4];
	float length;

	void set(__m128 const *displacement, long tolerance_bits);
};

CHECK_OFFSET(c_havok_linear_cast_path, minimum_approach, 0x20);
CHECK_OFFSET(c_havok_linear_cast_path, length, 0x24);

#endif
