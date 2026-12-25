/* These callbacks transfer the filter setting and all 32 group masks between a live filter and its saved
   settings. */

#ifndef HAVOK_MASK_FILTER_CALLBACKS_H
#define HAVOK_MASK_FILTER_CALLBACKS_H

class c_havok_mask_filter_view;
struct s_havok_mask_filter_settings;

void __cdecl havok_mask_filter_export_settings(
	c_havok_mask_filter_view const *object, s_havok_mask_filter_settings *out);
void __cdecl havok_mask_filter_apply_settings(
	c_havok_mask_filter_view *object, const s_havok_mask_filter_settings *in);

#endif
