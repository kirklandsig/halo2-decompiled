// @flags /O2 /GL-
// These callbacks transfer the leading word and all 32 group masks between a live filter
// and its saved settings.

#include "physlib_mask_filter_callbacks.h"

// @retail 0x2fbaa0
void __cdecl physlib_mask_filter_export_settings(c_physlib_mask_filter_view const *object, s_physlib_mask_filter_settings *out)
{
	object->get(out);
}

// @retail 0x2fbab0
void __cdecl physlib_mask_filter_apply_settings(c_physlib_mask_filter_view *object,
	const s_physlib_mask_filter_settings *in)
{
	object->set(in);
}
