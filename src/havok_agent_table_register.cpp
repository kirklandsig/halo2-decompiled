// @flags /O2 /GL-
// Havok (third-party physics library): registering the four handlers for a pair of shape types with the
// collision dispatcher.
#include "havok_agent_table.h"

// Drops any earlier registration of the pair, records this one and installs it. The registrations are what
// havok_dispatcher_add_alternate_type installs again when a type is handled as another one from then on.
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
			i--;
		}
	}
	s_havok_agent_registration &registration = registrations.next_slot();
	registration.first_type = first_type;
	registration.second_type = second_type;
	registration.handlers = *handlers;
	registration.flag = checks_overrides;
	havok_agent_table_install_pair(handlers, first_type, second_type, first_type, second_type, false);
}
