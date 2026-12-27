// Check the signed 24-bit fixed-point encoding of a sound effect parameter. The port replaces the
// console's assembly multiplications with C++ and must leave the floating-point stack unchanged.

#include "../../../src/sound_dsp_fixed_point.cpp"
#include "check.h"

/* Return the tag word that records which floating-point registers are empty.
   It is 0xffff when the stack is empty. In the 28-byte environment saved by fnstenv,
   the tag word starts at byte 8, which is state[4]. Restore the environment after reading it. */
static unsigned int port_tags(void)
{
	unsigned short state[14];
	__asm { fnstenv state }
	__asm { fldenv state }
	return state[4];
}

/* Return twice the input. The test calls this function through a volatile pointer
   to check that a later floating-point call still returns the right value. */
static real port_twice(real x) { return x + x; }
static real (*volatile port_twice_indirect)(real) = port_twice;

static void port_test(void)
{
	static real const value[] = { 0.0f, 0.25f, 0.5f, 1.0f, 2.0f, -0.25f, -1.0f, -3.0f, 0.125f, 0.75f };
	static long const console[] = { 0, 0x1fffff, 0x3fffff, 0x7fffff, 0x7fffff, 0xe00000, 0x800000, 0x800000,
		0xfffff, 0x5fffff };
	int const count = NUMBEROF(value);
	static_assert(NUMBEROF(value) == NUMBEROF(console), "each parameter needs a console result");
	int wrong = 0, changed_tags = 0, wrong_later_results = 0;

	for (int i = 0; i < count; i++)
	{
		unsigned int before = port_tags();
		wrong += sound_dsp_encode_fixed24(value[i]) != console[i];
		changed_tags += port_tags() != before;
		wrong_later_results += port_twice_indirect(1.5f) != 3.0f;
	}
	printf("%d of %d results wrong, %d of %d calls leave a value on the float unit's stack, %d of %d later results lost\n",
		wrong, count, changed_tags, count, wrong_later_results, count);
	port_check(!wrong, "a sound effect's parameter in fixed point");
	port_check(!changed_tags && !wrong_later_results, "the float unit's stack after it");
}
