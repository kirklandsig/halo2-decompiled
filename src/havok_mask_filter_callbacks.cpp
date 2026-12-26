// @flags /O2 /GL-
// These callbacks transfer the filter setting and all 32 group masks between a live filter
// and its saved settings.

#include "havok_mask_filter_callbacks.h"

// @retail 0x2fbaa0
void __cdecl havok_mask_filter_export_settings(c_havok_mask_filter_view const *object, s_havok_mask_filter_description *out)
{
	object->get(out);
}

// @retail 0x2fbab0
void __cdecl havok_mask_filter_apply_settings(c_havok_mask_filter_view *object, const s_havok_mask_filter_description *in)
{
	object->set(in);
}
