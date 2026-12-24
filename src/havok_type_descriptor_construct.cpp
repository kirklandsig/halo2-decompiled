// @flags /O2 /GL-
// Havok builds its static type descriptors from eight arguments. The lists contain only the items
// and members declared by this type. Lookups follow the parent link for inherited entries.
#include "havok_type_descriptor.h"

// The parent comes before the callback table here. The settings record puts the callbacks first.
// @retail 0x2d9750
c_havok_type_descriptor::c_havok_type_descriptor(long a, long b, descriptor_callback const *c, long d, long e, long f, long g, long h)
	: type_name(a), parent_type(b), callbacks(c), description_size(d), declared_items(e), declared_item_count(f), members(g), member_count(h)
{
}
