// @flags /O2 /GL-
#include "dispatcher_views_2e5990.h"

// Rebuild registered handlers before changing the alternate-type graph,
// remove duplicate edges, propagate the mask, then append the new edge.
// @retail 0x2e5e70
void s_havok_collision_dispatcher::havok_dispatcher_add_alternate_type(long type, long alternate)
{
	if (field_4d8c)
	{
		((s_havok_agent_reset_view *)this)->reset();
		unsigned char saved_flag = field_4d8d;
		for (long i = 0; i < registrations.size; ++i)
		{
			s_havok_agent_registration const &entry = registrations[i];
			field_4d8d = entry.flag;
			havok_agent_table_register_pair(&entry.handlers, entry.first_type, entry.second_type);
		}
		field_4d8d = saved_flag;
	}
	for (long i = 0; i < alternate_types.size; ++i)
	{
		if (alternate_types[i].type == type && alternate_types[i].alternate == alternate)
		{
			--alternate_types.size;
			for (long j = i; j < alternate_types.size; ++j)
				alternate_types[j] = alternate_types[j + 1];
			--i;
		}
	}
	((c_havok_contact_factory_table *)this)->havok_agent_table_merge_masks(type, alternate, 0);
	s_havok_alternate_shape_type &entry = alternate_types.next_slot();
	entry.type = type;
	entry.alternate = alternate;
}
