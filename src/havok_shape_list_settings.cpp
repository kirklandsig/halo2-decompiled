// @flags /O2 /GL-
// A shape list can take new collision filters from a description without replacing its children.

struct c_havok_shape_user_value
{
	char reference_header[8];
	long user_value;

	void havok_shape_set_user_value(long const *value);
};

struct s_havok_shape_filter_entry
{
	long key;
	long value;
};

// Filter updates copy the second array of s_havok_shape_list_info as filter values.
struct s_havok_shape_list_settings
{
	long user_value;
	char child_shapes[0xc];
	struct
	{
		long *data;
		int size;
	} child_filters;
};

class c_havok_shape_list_filters
{
public:
	char field_0[0xc];
	s_havok_shape_filter_entry *entries;
	int count;

	void havok_shape_list_apply_filters(s_havok_shape_list_settings const *description);
};

// The list always takes the supplied user value. A mismatched filter count leaves all filters intact.
// @retail 0x2fc0e0
void c_havok_shape_list_filters::havok_shape_list_apply_filters(s_havok_shape_list_settings const *description)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&description->user_value);
	int child_count = count;
	if (description->child_filters.size == child_count)
	{
		for (int i = 0; i < child_count; i++)
		{
			entries[i].value = description->child_filters.data[i];
		}
	}
}
