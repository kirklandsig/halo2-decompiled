// @flags /O2 /GL-
// The description callback updates a shape list's user value and collision filters in place.

#include "havok_shape_list_import.h"

struct s_havok_shape_filter_entry
{
	long key;
	long value;
};

struct s_havok_shape_list_settings
{
	long field_0;
	char field_4[0xc];
	long *values;
	int count;
};

class c_havok_shape_list_filters
{
public:
	char field_0[0xc];
	s_havok_shape_filter_entry *entries;
	int count;

	void havok_shape_list_apply_filters(s_havok_shape_list_settings const *description);
};

// The child shapes stay in place. Filters change only if the description supplies one per child.
// @retail 0x2fde20
void __cdecl havok_shape_list_apply_description(c_havok_shape_list_filters *object, s_havok_shape_list_settings const *description)
{
	object->havok_shape_list_apply_filters(description);
}
