/* This header declares the part of c_havok_world, the physics world, that installs its filters and listeners.
   The game also uses it to reserve space for the broad phase of a new world.
   The broad phase searches for bodies whose bounding boxes overlap.
   havok_world.h declares the same class in full. A file cannot include both headers. */

#ifndef HAVOK_WORLD_VIEW_H
#define HAVOK_WORLD_VIEW_H

#include "havok_world_contact_events.h"
#include "layout_checks.h"

class c_havok_island_listener;
class c_havok_collision_group_filter;
struct s_havok_world_option;
struct s_havok_world_settings;
class c_havok_counted_world_filter;
class c_havok_world_pair_filter;
class c_havok_contact_threshold_listener;
class c_havok_owned_contact_listener;
class c_havok_collection_collision_filter;
class c_havok_default_collision_filter;
struct s_havok_collision_dispatcher;
struct s_havok_axis_sweep_arrays;

HAVOK_GROWABLE_ARRAY(s_havok_world_callback_array, c_havok_island_listener *);

/* The start of s_havok_collision_input_fields in havok_world.h. */
struct s_havok_collision_filter_slot
{
	long dispatcher;
	c_havok_collection_collision_filter *filter;
};

/* The methods that change the world's listeners and filters are defined on this view of c_havok_world.
   It has no virtual methods and no array destructors to match the original's code. */
#define c_havok_world_view c_havok_world
class c_havok_world_view
{
public:
	c_havok_world_view(s_havok_world_settings const &description, long version);

	/* Install the filter that decides which pairs collide in queries and in the simulation.
	   Null restores the default, which accepts all pairs. The refresh option applies the new
	   filter to existing pairs and query volume overlaps. */
	void havok_world_set_collision_filter(c_havok_collision_group_filter *filter, s_havok_world_option refresh);

	/* Enable the contact time search and create a listener that rejects new contacts whose
	   signed separation falls below the limit set by the search. The registration option
	   controls whether the world adds the listener to contact_listeners.
	   Further calls have no effect until the test is disabled. */
	void havok_world_enable_contact_threshold(s_havok_world_option registration);

	/* Turns that test off and frees its listener. */
	void havok_world_disable_contact_threshold();

	/* Adds a listener for islands, groups of bodies simulated together, that wake or go to sleep. */
	void havok_world_add_island_listener(c_havok_island_listener *island_listener);

	/* Install and retain the filter that chooses which pairs get a search for the time of first
	   contact within a step. The filter must not be null. */
	void havok_world_set_pair_filter(c_havok_world_pair_filter *filter);

	char unknown0[0x78];
	s_havok_world_callback_array island_activation_listeners;
	char unknown84[0xb4 - 0x84];
	s_havok_world_pointer_list contact_listeners;
	char unknownc0[4];
	s_havok_axis_sweep_arrays *axis_sweep_arrays;
	s_havok_collision_dispatcher *dispatcher;
	s_havok_collision_filter_slot *collision_input;
	c_havok_default_collision_filter *collision_filter;
	char unknownd4[0x144 - 0xd4];
	c_havok_collection_collision_filter *step_collision_filter;
	char unknown148[0x23e - 0x148];
	bool is_contact_threshold_enabled;
	byte uses_threshold_listener;
	bool is_listener_registered;
	char unknown241[0x250 - 0x241];
	c_havok_counted_world_filter *pair_filter;
	/* Registration needs the contact interface. Cleanup deletes through the reference-counted base. */
	union
	{
		c_havok_contact_threshold_listener *threshold_listener;
		c_havok_owned_contact_listener *owned_threshold_listener;
	};
	char unknown258[8];
};

CHECK_OFFSET(c_havok_world_view, contact_listeners, 0xb4);
CHECK_OFFSET(c_havok_world_view, axis_sweep_arrays, 0xc4);
CHECK_OFFSET(c_havok_world_view, step_collision_filter, 0x144);
CHECK_OFFSET(c_havok_world_view, pair_filter, 0x250);
CHECK_OFFSET(c_havok_world_view, threshold_listener, 0x254);
CHECK_SIZE(c_havok_world_view, 0x260);
#undef c_havok_world_view

#endif
