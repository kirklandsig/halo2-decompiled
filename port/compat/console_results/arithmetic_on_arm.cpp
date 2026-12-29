// Tests the C replacements for x86 instructions used on ARM. Checks out-of-range conversions from floats to
// integers and the order in which the squares of a wheel direction's components are added.
// @flags -DPORT_X86_IN_C

#include "../../../src/vehicles/vehicle_ground_forces.cpp"
#include "check.h"

static void port_whole_numbers(void)
{
	// NaN, both infinities, two out-of-range values and the smallest signed 32-bit integer.
	const dword values[] = { 0x7fc00000, 0x7f800000, 0xff800000, 0x4f000000, 0xcf000001, 0xcf000000 };

	for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
		port_check(real_truncate(*(real *)&values[i]) == (long)0x80000000, "the signed lower limit");
	port_check(real_truncate(2147483520.0f) == 2147483520 && real_truncate(-1.875f) == -1, "drop only the fraction");
}

static void port_wheel_direction(void)
{
	// With the first square added last, the length rounds to 1.0f.
	vector3f v = { 1.0f, 1.074e-6f, 0.00034526531817391515f };

	port_check(contact_normalize(&v) == 1.0f, "add the first square last");
}

static void port_test(void)
{
	port_whole_numbers();
	port_wheel_direction();
}
