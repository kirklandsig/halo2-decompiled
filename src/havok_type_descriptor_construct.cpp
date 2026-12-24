// @flags /O2 /GL-
// Havok (third-party physics library): builds the eight-value object from
// eight arguments.
#include "eight_values_2d96c0.h"

// Describes a type by name, parent, callbacks, size and members and includes inherited entries in lookups.
// @retail 0x2d9750
c_havok_type_descriptor::c_havok_type_descriptor(long a, long b, descriptor_callback const *c, long d, long e, long f, long g, long h)
	: field_8(a), field_c(b), field_10(c), field_14(d), field_18(e), field_1c(f), field_20(g), field_24(h)
{
}
