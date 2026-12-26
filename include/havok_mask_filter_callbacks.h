/* Copy the leading word and all 32 collision masks between a live filter and its saved settings.
   Each mask has one bit for every group its group can collide with. */

#ifndef HAVOK_MASK_FILTER_CALLBACKS_H
#define HAVOK_MASK_FILTER_CALLBACKS_H

class c_havok_mask_filter_view;
struct s_havok_mask_filter_settings;

void __cdecl havok_mask_filter_export_settings(
	c_havok_mask_filter_view const *object, s_havok_mask_filter_settings *out);
void __cdecl havok_mask_filter_apply_settings(
	c_havok_mask_filter_view *object, const s_havok_mask_filter_settings *in);

#endif
