// @flags /O2 /GL-
// These callbacks transfer the filter setting and all 32 group masks between a live filter
// and its saved settings.

#include "havok_mask_filter_callbacks.h"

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

// @retail 0x2fbaa0
void __cdecl havok_mask_filter_export_settings(c_havok_mask_filter_view const *object, s_havok_mask_filter_settings *out)
{
	object->get(out);
}

// @retail 0x2fbab0
void __cdecl havok_mask_filter_apply_settings(c_havok_mask_filter_view *object, const s_havok_mask_filter_settings *in)
{
	object->set(in);
}
