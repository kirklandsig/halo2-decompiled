// @flags /O2 /GL-
// A constraint joins two bodies. The world assigns it to one simulation island, a group of bodies
// that are simulated together, and queues a merge if the bodies belong to different islands and neither is fixed.
// The class of the function below, hkWorld, c_havok_island_merge_queue and s_havok_event_listener_groups are all
// one object, the physics world. Each declares the part that one group of functions uses.

#include "havok_world_membership_events.h"
#include "havok_world_object_dispatch.h"
#include "havok_island_membership.h"
#include "havok_components.h"
#include "havok_simulation_island.h"

// This view of a body names the island that the body belongs to.
struct s_havok_constraint_body_island_view
{
	char unknown0[0x44];
	c_havok_island_membership *island;
};

// This view of a constraint names the two bodies that it joins.
struct s_havok_constraint_bodies_view
{
	char unknown0[0xc];
	s_havok_constraint_body_island_view *first_body;
	s_havok_constraint_body_island_view *second_body;
};

// This view of c_havok_world names the fixed island, which holds the immovable bodies.
struct s_havok_constraint_world_islands
{
	char unknown0[0x2c];
	c_havok_island_membership *fixed_island;
};

// Adds the constraint to the first movable body's island, waking it if needed, and returns the same constraint.
// At least one body must be movable. The world queues a merge if the bodies belong to
// different movable islands and notifies its listeners.
// @retail 0x30d2b0
void *s_havok_world_constraint_view::havok_world_add_constraint(void *constraint)
{
	s_havok_constraint_bodies_view *constraint_view = (s_havok_constraint_bodies_view *)constraint;
	c_havok_island_membership *first_island = constraint_view->first_body->island;
	c_havok_island_membership *second_island = constraint_view->second_body->island;
	if (first_island == ((s_havok_constraint_world_islands *)this)->fixed_island)
	{
		second_island->havok_island_add_constraint((c_havok_owned_island_constraint *)constraint_view);
		if (!second_island->active)
		{
			((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)second_island);
		}
	}
	else
	{
		if (second_island != ((s_havok_constraint_world_islands *)this)->fixed_island && first_island != second_island)
		{
			((c_havok_island_merge_queue *)this)->havok_world_queue_island_merge(
				(long)constraint_view->first_body, (long)constraint_view->second_body);
		}
		first_island->havok_island_add_constraint((c_havok_owned_island_constraint *)constraint_view);
		if (!first_island->active)
		{
			((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)first_island);
		}
	}
	havok_world_notify_constraint_inserted((s_havok_event_listener_groups *)this, constraint_view);
	return constraint_view;
}
