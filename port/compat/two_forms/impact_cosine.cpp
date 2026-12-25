// port/compat/two_forms/impact_cosine.cpp: the cosine that an impact is held against, g_impact_matching_normal_cosine.
// @part a agree: the cosine of an impact

#include "../../../src/impacts.cpp"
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
