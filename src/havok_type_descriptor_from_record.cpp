// @flags /O2 /GL-
// Havok (third-party physics library): builds the eight-value object from a
// structure, with its second and third values swapped.
#include "eight_values_2d96c0.h"

// Describes a type by name, parent, callbacks, size and members and includes inherited entries in lookups.
// @retail 0x2d96c0
c_havok_type_descriptor::c_havok_type_descriptor(s_havok_type_descriptor_settings const &values)
{
	field_8 = values.value_0;
	field_c = values.value_8;
	field_10 = values.value_4;
	field_14 = values.value_c;
	field_18 = values.value_10;
	field_1c = values.value_14;
	field_20 = values.value_18;
	field_24 = values.value_1c;
}
