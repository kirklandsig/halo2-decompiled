// Checks the cosine threshold for combining contacts into one impact.
// The x87 instruction takes the literal angle 45 in radians.
// @part a agree: the cosine of an impact

#include "../../../src/weapons/impacts.cpp"
#include "numbers.h"

static void port_test(void)
{
	double volatile angle = 45.0;
	real console;

	__asm { fld angle }
	__asm { fcos }
	__asm { fstp console }
	port_put('a', true, port_bits(console), port_bits(g_impact_matching_normal_cosine));
}
