// @flags /O2 /GL-
// Havok saves and restores the 32 collision group masks and the word that precedes them.

enum
{
	k_collision_group_count = 32
};

struct s_havok_mask_filter_settings
{
	long field_0;
	unsigned long masks[k_collision_group_count];
};

class c_havok_mask_filter_view
{
public:
	char unknown0[0x18];
	long field_18;
	unsigned long masks[k_collision_group_count];

	void get(s_havok_mask_filter_settings *out) const;
	void set(const s_havok_mask_filter_settings *in);
};

// @retail 0x2df840
void c_havok_mask_filter_view::get(s_havok_mask_filter_settings *out) const
{
	for (int i = 0; i < k_collision_group_count; i++)
	{
		out->masks[i] = masks[i];
	}
	out->field_0 = field_18;
}

// @retail 0x2df870
void c_havok_mask_filter_view::set(const s_havok_mask_filter_settings *in)
{
	for (int i = 0; i < k_collision_group_count; i++)
	{
		masks[i] = in->masks[i];
	}
	field_18 = in->field_0;
}
