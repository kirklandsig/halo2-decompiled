// @flags /O2 /GL-
// Havok (third-party physics library): setting an object from a
// description: its first value, and its entries' values when the counts
// agree.

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	void havok_shape_set_user_value(long const *value);
};

struct s_havok_shape_filter_entry
{
	long key;
	long value;
};

struct s_havok_shape_list_settings
{
	long user_value;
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

	void havok_shape_list_apply_filters(s_havok_shape_list_settings const *arg_0);
};

// Sets the user value and copies the supplied filters only when there is one per child.
// @retail 0x2fc0e0
void c_havok_shape_list_filters::havok_shape_list_apply_filters(s_havok_shape_list_settings const *arg_0)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&arg_0->user_value);
	int n = count;
	if (arg_0->count == n)
	{
		for (int i = 0; i < n; i++)
		{
			entries[i].value = arg_0->values[i];
		}
	}
}
