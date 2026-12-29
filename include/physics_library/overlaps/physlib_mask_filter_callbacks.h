/* Copy leading_word and all 32 group masks between a live collision group filter and its saved settings.
   A set bit j in enabled[i] allows group i to collide with group j under the group mask test. */

#ifndef PHYSLIB_MASK_FILTER_CALLBACKS_H
#define PHYSLIB_MASK_FILTER_CALLBACKS_H

enum
{
	k_collision_group_count = 32
};

#define k_all_collision_groups_mask 0xffffffff

struct s_physlib_mask_filter_settings
{
	long leading_word; /* It starts at zero and only travels with the masks. */
	unsigned long enabled[k_collision_group_count];
};

// The callbacks only need the data after the interfaces of c_physlib_collision_group_filter.
class c_physlib_mask_filter_view
{
public:
	char filter_base_bytes[0x18]; /* pair_filter_base holds the reference count and four filter interfaces. */
	long leading_word;
	unsigned long enabled[k_collision_group_count];

	void get(s_physlib_mask_filter_settings *out) const;
	void set(const s_physlib_mask_filter_settings *in);
};

void __cdecl physlib_mask_filter_export_settings(
	c_physlib_mask_filter_view const *object, s_physlib_mask_filter_settings *out);
void __cdecl physlib_mask_filter_apply_settings(
	c_physlib_mask_filter_view *object, const s_physlib_mask_filter_settings *in);

#endif
