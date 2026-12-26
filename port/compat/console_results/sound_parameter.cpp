// Check the signed 24-bit fixed-point encoding of a sound effect parameter. The port replaces the
// console's assembly multiplications with C++ and must leave the floating-point stack unchanged.

#include "../../../src/sound_dsp_fixed_point.cpp"
#include "check.h"

/* the float unit's tag word: 0xffff when its stack is empty */
static unsigned int port_tags(void)
{
	unsigned short state[14];
	__asm { fnstenv state }
	__asm { fldenv state }
	return state[4];
}

/* Call through a volatile pointer so the test also checks a subsequent floating-point return. */
static real port_twice(real x) { return x + x; }
static real (*volatile port_any)(real) = port_twice;

static void port_test(void)
{
	static real const value[] = { 0.0f, 0.25f, 0.5f, 1.0f, 2.0f, -0.25f, -1.0f, -3.0f, 0.125f, 0.75f };
	static long const console[] = { 0, 0x1fffff, 0x3fffff, 0x7fffff, 0x7fffff, 0xe00000, 0x800000, 0x800000,
		0xfffff, 0x5fffff };
	int wrong = 0, left = 0, lost = 0;

	for (int i = 0; i < 10; i++)
	{
		unsigned int before = port_tags();
		wrong += sound_dsp_encode_fixed24(value[i]) != console[i];
		left += port_tags() != before;
		lost += port_any(1.5f) != 3.0f;
	}
	printf("%d of 10 results wrong, %d of 10 calls leave a value on the float unit's stack, %d of 10 later results lost\n",
		wrong, left, lost);
	port_check(!wrong, "a sound effect's parameter in fixed point");
	port_check(!left && !lost, "the float unit's stack after it");
}
