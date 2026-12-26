// @flags /O2 /GL-
// Havok saves and restores the 32 collision group masks and the word that precedes them.

#include "havok_mask_filter_callbacks.h"

// @retail 0x2df840
void c_havok_mask_filter_view::get(s_havok_mask_filter_settings *out) const
{
	for (int i = 0; i < k_collision_group_count; i++)
	{
		out->enabled[i] = enabled[i];
	}
	out->leading_word = leading_word;
}

// @retail 0x2df870
void c_havok_mask_filter_view::set(const s_havok_mask_filter_settings *in)
{
	for (int i = 0; i < k_collision_group_count; i++)
	{
		enabled[i] = in->enabled[i];
	}
	leading_word = in->leading_word;
}
