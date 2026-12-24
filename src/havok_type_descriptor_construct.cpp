// @flags /O2 /GL-
// Havok (third-party physics library): builds the eight-value object from
// eight arguments.
#include "eight_values_2d96c0.h"

// Describes a type by name, parent, callbacks, size and members and includes inherited entries in lookups.
// @retail 0x2d9750
c_havok_type_descriptor::c_havok_type_descriptor(long a, long b, descriptor_callback const *c, long d, long e, long f, long g, long h)
	: type_name(a), field_c(b), callbacks(c), description_size(d), declared_items(e), declared_item_count(f), members(g), member_count(h)
{
}
