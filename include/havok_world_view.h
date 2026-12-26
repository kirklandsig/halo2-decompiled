/* The game reserves space in the broad phase and installs filters and listeners on a new world. */

#ifndef HAVOK_WORLD_VIEW_H
#define HAVOK_WORLD_VIEW_H

#include "havok_world_contact_events.h"
#include "layout_checks.h"

class c_havok_island_listener;
class c_havok_counted_world_filter;
class c_havok_contact_threshold_listener;
class c_havok_owned_contact_listener;
class c_havok_collection_collision_filter;
class c_havok_default_collision_filter;
struct s_havok_collision_dispatcher;
struct s_havok_axis_sweep_arrays;

HAVOK_GROWABLE_ARRAY(s_havok_world_callback_array, c_havok_island_listener *);

struct s_havok_collision_filter_slot
{
	long field_0;
	c_havok_collection_collision_filter *filter;
};

/* This view of c_havok_world omits virtual methods and array destructors to match the original's code. */
class c_havok_world_view
{
public:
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
	/* Registration tests a bool. Cleanup compares the stored byte with 1. */
	union
	{
		bool is_contact_threshold_enabled;
		char contact_threshold_flag;
	};
	byte uses_threshold_listener;
	bool is_listener_registered;
	char unknown241[0x250 - 0x241];
	c_havok_counted_world_filter *held_pair_filter;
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
CHECK_OFFSET(c_havok_world_view, held_pair_filter, 0x250);
CHECK_OFFSET(c_havok_world_view, threshold_listener, 0x254);
CHECK_SIZE(c_havok_world_view, 0x260);

/* The constructor and the listener and filter methods link under the world's name. */
#define HAVOK_WORLD_LISTENERS_AND_FILTERS
#include "havok_world.h"
#undef HAVOK_WORLD_LISTENERS_AND_FILTERS

#endif
