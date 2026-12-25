// port/compat/console_results/arithmetic_on_arm.cpp: without x86 instructions, as on ARM: a float that becomes a
// whole number (include/real_math_types.h) and the length of a wheel's direction (src/vehicle_ground_forces.cpp).
// @flags -DPORT_X86_IN_C

#include "../../../src/vehicle_ground_forces.cpp"
#include "check.h"

static void port_whole_numbers(void)
{
	const dword values[] = { 0x7fc00000, 0x7f800000, 0xff800000, 0x4f000000, 0xcf000001, 0xcf000000 };

	for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
		port_check(real_truncate(*(real *)&values[i]) == (long)0x80000000, "the signed lower limit");
	port_check(real_truncate(2147483520.0f) == 2147483520 && real_truncate(-1.875f) == -1, "drop only the fraction");
}

static void port_wheel_direction(void)
{
	// The root is halfway between two floats when the first component is added last.
	vector3f v = { 1.0f, 1.074e-6f, 0.00034526531817391515f };

	port_check(contact_normalize(&v) == 1.0f, "add the first square last");
}

static void port_test(void)
{
	port_whole_numbers();
	port_wheel_direction();
}
