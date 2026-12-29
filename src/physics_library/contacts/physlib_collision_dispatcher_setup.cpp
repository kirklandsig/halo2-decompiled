// @flags /O2 /GL-
// Creating the collision dispatcher, which picks the routines for a pair of shapes by their two types. An agent tests
// one pair for contacts. The dispatcher also picks a contact factory, which makes the contact manager for two bodies,
// by their collision response types. A response type says whether contacts keep the bodies apart, are only reported or
// are ignored.
#include "physlib_dispatcher_views.h"

// Sets the fallback agent factory and installs the initial contact factory for every pair of
// response types, adding one reference per slot. Each shape type matches only itself at first.
// @retail 0x2e5fd0
s_physlib_collision_dispatcher::s_physlib_collision_dispatcher(void *default_agent_factory, c_physlib_referenced_object *default_contact_factory)
	: c_physlib_dispatcher_base(default_agent_factory)
{
	has_installed_agents = false;
	checks_overrides = true;
	for (int first_response_type = 0; first_response_type < k_physlib_response_type_count; first_response_type++)
	{
		for (int second_response_type = 0; second_response_type < k_physlib_response_type_count; second_response_type++)
		{
			contact_factories[first_response_type][second_response_type] = default_contact_factory;
			if (default_contact_factory)
			{
				default_contact_factory->reference_count++;
			}
		}
	}
	for (int shape_type = 0; shape_type < k_physlib_shape_type_count; shape_type++)
	{
		type_mask[shape_type] = 1 << shape_type;
	}

	// Give every shape pair the fallback factory and three empty query handlers.
	((s_physlib_agent_reset_view *)this)->reset();
}
