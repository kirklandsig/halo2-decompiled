// @flags /O2 /GL-
// Havok (third-party physics library): registering the four handlers for a pair of shape types with the
// collision dispatcher.
#include "havok_agent_table.h"

enum
{
	k_havok_exact_match_level = 0
};

// Replaces earlier registrations of this ordered pair and installs its handlers. The saved flag lets
// havok_dispatcher_add_alternate_type restore the override check when it registers the pair again.
// @retail 0x2e5d50
void s_havok_collision_dispatcher::havok_agent_table_register_pair(s_havok_agent_callbacks const *handlers, long first_type, long second_type)
{
	for (int i = 0; i < registrations.size; i++)
	{
		if (registrations.data[i].first_type == first_type && registrations.data[i].second_type == second_type)
		{
			registrations.size--;
			for (int j = i; j < registrations.size; j++)
			{
				registrations.data[j] = registrations.data[j + 1];
			}
			// Check the entry that just shifted into this slot as well.
			i--;
		}
	}

	// Re-registering a pair moves it to the end of the list.
	s_havok_agent_registration &registration = registrations.next_slot();
	registration.first_type = first_type;
	registration.second_type = second_type;
	// As in the original, shifting the list can leave handlers pointing at another pair's callbacks.
	registration.handlers = *handlers;
	registration.checks_overrides = checks_overrides;
	havok_agent_table_install_pair(handlers, first_type, second_type, first_type, second_type, k_havok_exact_match_level);
}
