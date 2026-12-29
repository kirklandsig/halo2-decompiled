// @flags /O2 /GL-
// The collision dispatcher lets a shape type use the handlers of an alternate type.
// The type mask also includes indirect alternatives.

#include "physlib_dispatcher_views.h"

// Registers an alternate shape type with the dispatcher and propagates its mask to dependent types.
// If agents are installed, the dispatcher rebuilds their tables before adding the new entry to alternate_types.
// Registering each pair moves it to the end of registrations, so the loop can skip shifted entries and revisit others.
// @retail 0x2e5e70
void s_physlib_collision_dispatcher::physlib_dispatcher_add_alternate_type(long type, long alternate)
{
	if (has_installed_agents)
	{
		((s_physlib_agent_reset_view *)this)->reset();
		unsigned char saved_checks_overrides = checks_overrides;
		for (long i = 0; i < registrations.size; ++i)
		{
			s_physlib_agent_registration const &entry = registrations[i];
			checks_overrides = entry.checks_overrides;
			// As in the original, shifting the entries can replace these handlers before the copy.
			physlib_agent_table_register_pair(&entry.handlers, entry.first_type, entry.second_type);
		}
		checks_overrides = saved_checks_overrides;
	}

	// Remove every previous occurrence of this ordered pair before propagating its mask.
	for (long i = 0; i < alternate_types.size; ++i)
	{
		if (alternate_types[i].type == type && alternate_types[i].alternate == alternate)
		{
			--alternate_types.size;
			for (long j = i; j < alternate_types.size; ++j)
			{
				alternate_types[j] = alternate_types[j + 1];
			}
			--i;
		}
	}
	((c_physlib_contact_factory_table *)this)->physlib_agent_table_merge_masks(type, alternate, 0);
	s_physlib_alternate_shape_type &entry = alternate_types.next_slot();
	entry.type = type;
	entry.alternate = alternate;
}
