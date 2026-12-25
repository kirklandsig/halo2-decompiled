// @flags /O2 /arch:SSE /Gr
/* The arccosine for a cosine that may lie a little outside its range. */

#include "base_definitions.h"
#include <math.h>
#include "clamped_arccosine.h"

// The angle in radians, from 0 to pi, of a cosine; one below -1 counts as -1 and one above 1 as 1.
// @retail 0x50650
real arccosine_clamped(real cosine)
{
	real value;
	if (-1.0f > cosine)
		value = -1.0f;
	else
		value = cosine > 1.0f ? 1.0f : cosine;
	return (real)acos(value);
}
