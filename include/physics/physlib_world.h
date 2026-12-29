/* The world of the physics library groups bodies into simulation islands that wake and sleep together.
   Start with c_physlib_world for the islands, listeners, collision system and pending operations.
   The records above it describe the arrays and the collision and solver settings for each step.
   While the world is locked, it queues requests to remove bodies and constraints. */

#ifndef PHYSLIB_WORLD_H
#define PHYSLIB_WORLD_H

#include "physlib_step_timing.h"
#include "base_definitions.h"
#include "physlib_referenced_objects.h"
#include "physlib_components.h"
#include "physlib_object_base.h"
#include "physlib_overlap_pair.h"

enum
{
	k_physlib_world_query_tag = 0x1a,
	k_physlib_world_allocation_tag = 0x2a,
	k_physlib_collision_step_settings_bytes = 0x20
};

enum s_physlib_world_step_flag
{
	physlib_world_step_flag_clear = 0
};

struct s_physlib_block_header;
class c_physlib_rigid_body;
class c_physlib_simulation_island;
class c_physlib_axis_sweep;
typedef c_physlib_axis_sweep c_physlib_world_broadphase;
struct s_physlib_collision_dispatcher;
class c_physlib_pair_dispatch_table;
class c_physlib_volume_pair_notifier;
class c_physlib_collection_collision_filter;
class c_physlib_default_collision_filter;
typedef c_physlib_collection_collision_filter c_physlib_world_collection_filter;
typedef c_physlib_default_collision_filter c_physlib_world_default_filter;
class c_physlib_world_pair_filter; /* Selects pairs for a contact time search (world_pair_filter.h). */
typedef c_physlib_world_pair_filter c_physlib_immovable_body_filter;
class c_physlib_collision_group_filter;
class c_physlib_island_listener;
struct s_physlib_world_option;
struct s_physlib_world_settings;
struct s_physlib_collision_step_settings;
struct s_physlib_collision_query_settings;

/* The world releases owned resources through the deleting destructor in slot 0.
   A flag of 1 also frees the storage. */
class c_physlib_world_resource_destructor
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

/* Declares name, a list of type that the world keeps. The high bit of capacity_and_flags marks storage that the
   list does not own. The destructor gives owned storage back with its full capacity in bytes. */
#define PHYSLIB_WORLD_ARRAY(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0) \
			{ \
				type *block = data; \
				g_physlib_block_allocator->release_block(block, \
					(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(type), \
					k_physlib_array_block_tag); \
			} \
		} \
	};

PHYSLIB_WORLD_ARRAY(s_physlib_groups, c_physlib_body_group *)
PHYSLIB_WORLD_ARRAY(s_physlib_merges, s_physlib_pending_island_merge)
PHYSLIB_WORLD_ARRAY(s_physlib_pointers, void *)
PHYSLIB_WORLD_ARRAY(s_physlib_references, c_physlib_referenced_object *)

/* Collision queries and the simulation step share the dispatcher, filter and contact settings. */
struct s_physlib_collision_input_fields
{
	void *dispatcher;
	c_physlib_world_collection_filter *filter;

	/* Contact margin in world units, stored as the bits of a float. */
	union
	{
		long contact_margin_bits;
		float contact_margin;
	};
	union
	{
		s_physlib_collision_step_settings *values;
		void *block;
	};
};

/* The world allocates one set of query settings and copies its fields into the step input. */
struct s_physlib_collision_query_settings : s_physlib_collision_input_fields
{
	static void *operator new(unsigned int size)
	{
		return g_physlib_block_allocator->allocate_block(size, k_physlib_world_query_tag);
	}

	static void operator delete(void *block, unsigned int size)
	{
		g_physlib_block_allocator->release_block(block, size, k_physlib_world_query_tag);
	}
};

typedef s_physlib_collision_query_settings s_physlib_world_query_settings;

/* The world sets the solver scales at creation and refreshes the timing for each simulation step.
   The solver reads the same record as s_physlib_solver_step (physlib_solver_dispatch.h), which explains the scales. */
struct s_physlib_solver_step_parameters
{
	float unused_solver_value; // The solver never reads this initial 1.0.
	float error_scale;
	float velocity_scale;

	/* Half the error scale. */
	float friction_scale;

	/* The duration of one iteration in seconds and its reciprocal. Each step sets them. */
	float substep_time;
	float inverse_substep_time;
	float coupling_scale;

	/* Must be nonzero. Each iteration advances the same fraction of the step. */
	long iteration_count;
	float inverse_iteration_count;
};

/* The world copies these two solver parameters together when the settings change. */
struct s_physlib_solver_iteration_factors
{
	float coupling_scale;
	float inverse_iteration_count;
};

/* Releases the world's storage if construction fails. The allocation header supplies the block size. */
void __cdecl physlib_world_free_storage(s_physlib_block_header *object);

/* The world owns the collision system, the fixed island and the lists of active and sleeping islands.
   broadphase finds overlapping bounding boxes. pair_dispatch_table selects the listener for each
   pair of endpoint types when an overlap starts or ends. dispatcher selects the collision tests
   for each pair of shape types. */
class c_physlib_world : public c_physlib_object_base
{
public:
	s_physlib_groups active_islands;
	s_physlib_groups inactive_islands;
	s_physlib_merges pending_island_merges;

	/* The fixed island belongs to neither list and has index -1. */
	union
	{
		c_physlib_simulation_island *fixed_island;
		c_physlib_body_group *fixed_island_bodies;
	};

	/* The timer thresholds in seconds for the strict and relaxed sleep tests. A test becomes due when its timer
	   exceeds its threshold. The strict test takes priority. The world copies the thresholds as words.
	   s_physlib_deactivation_periods (physlib_island_deactivation_tests.cpp) reads them as floats. */
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;

	/* Constraints anchored to the world use this body as one endpoint. */
	c_physlib_entity_view *fixed_body;

	/* Listeners can remove themselves during a callback. The world closes the gaps after dispatch. */
	s_physlib_pointers action_listeners;
	s_physlib_pointers entity_listeners;
	s_physlib_pointers volume_listeners;
	s_physlib_pointers constraint_listeners;

	/* Destruction listeners run after the world removes the volumes and bodies. */
	s_physlib_pointers destruction_listeners;
	s_physlib_pointers island_activation_listeners;
	s_physlib_pointers post_simulation_listeners;

	/* After pending merges and removals, post-collision listeners receive the world and step timing. */
	s_physlib_pointers post_collision_listeners;

	/* Each pass reports the island and step timing to its own listeners. Integration also reports
	   an island that went to sleep instead of moving. */
	s_physlib_pointers post_integration_island_listeners;
	s_physlib_pointers post_collision_island_listeners;

	/* Contact listeners receive point creation, removal and processing events. */
	s_physlib_pointers contact_listeners;

	/* Optional listener address. Called after the regular post-simulation list has been compacted. */
	long final_post_simulation_listener;

	union
	{
		c_physlib_world_broadphase *broadphase;
		c_physlib_referenced_object *broadphase_reference;
	};
	union
	{
		s_physlib_collision_dispatcher *dispatcher;
		c_physlib_referenced_object *dispatcher_reference;
	};
	s_physlib_collision_query_settings *collision_input;
	union
	{
		c_physlib_world_default_filter *collision_filter;
		c_physlib_referenced_object *collision_filter_reference;
	};
	char unknownd4[0xe0 - 0xd4];
	__m128 gravity;

	/* These queues defer body removal, constraint removal, island deactivation and list cleanup. */
	s_physlib_references pending_entity_removals;
	s_physlib_pointers pending_constraint_removals;
	s_physlib_pointers pending_deactivations;
	s_physlib_references pending_compactions;
	s_physlib_pointers volumes;

	/* is_locked and locked share a byte. The world locks during collision detection, integration
	   and body insertion. is_detecting_collisions clears while the island's post-collision
	   listeners run, but the world stays locked. */
	union
	{
		struct
		{
			s_physlib_world_step_flag is_locked : 8;
			s_physlib_world_step_flag is_detecting_collisions : 8;
		};
		bool locked;
	};

	/* Moving bodies and volumes count up from 1. Fixed bodies count down from 0xfffffff. */
	long next_id;
	long next_fixed_id;
	c_physlib_pair_dispatch_table *pair_dispatch_table;
	union
	{
		c_physlib_volume_pair_notifier *volume_pair_listener;
		c_physlib_world_resource_destructor *volume_pair_listener_destructor;
	};
	s_physlib_collision_input_fields step_collision_input;

	/* Step duration in seconds and its reciprocal. */
	float delta_time;
	float inverse_delta_time;
	char unknown158[0x160 - 0x158];
	s_physlib_solver_step_parameters solver_parameters;

	char unknown184[0x198 - 0x184];

	/* The stepper stores the substep and full step durations here, each followed by its reciprocal. */
	s_physlib_solver_step_times step_times;
	s_physlib_solver_iteration_factors iteration_factors;
	char unknown1b0[0x210 - 0x1b0];
	__m128 broadphase_minimum;
	__m128 broadphase_maximum;

	/* The sweep rounds the requested X subdivision count down to a power of two. Zero selects one cell. */
	long sweep_division_count;

	/* Initial buffer capacity in pairs for insertion, removal and overlap queries. */
	long pair_capacity;

	/* Bounds updates use separate added and removed buffers, each initially half that capacity. */
	long update_pair_capacity;
	bool uses_separate_islands;
	bool allows_island_deactivation;
	bool is_contact_threshold_enabled;

	/* The requested setting survives when disabling the threshold clears is_listener_registered. */
	char uses_threshold_listener;
	bool is_listener_registered;
	char unknown241[3];

	/* Initial signed separation threshold for the contact time search, in world units.
	   Negative values allow penetration. */
	float penetration_limit;

	/* Penetration limit multiplied by the step ratio in the world settings. */
	float penetration_increment;

	/* The contact time search stops halving its interval when the step reaches this fraction
	   of the full simulation step. Stored as the bits of a float. */
	long minimum_time_fraction;

	/* This filter selects pairs for a contact time search. The collision filter decides which pairs collide. */
	union
	{
		c_physlib_immovable_body_filter *pair_filter;
		c_physlib_referenced_object *pair_filter_reference;
	};
	union
	{
		long contact_threshold_listener;
		c_physlib_world_resource_destructor *contact_threshold_listener_destructor;
	};

	PHYSLIB_REFERENCED_NEW(k_physlib_world_allocation_tag)

	/* Builds a world from settings with a nonzero solver iteration count.
	   A version other than k_physlib_world_version (physlib_world_factory.h) triggers a report and construction
	   continues. */
	c_physlib_world(s_physlib_world_settings const &description, long version);

	/* Finish pending merges and remove volumes and bodies before notifying destruction listeners. */
	virtual ~c_physlib_world();

	/* Returns the type descriptor that all worlds of the physics library share.
	   It identifies the world type and supplies its settings callbacks. */
	virtual void *get_type_descriptor();

	/* Insert a body, volume, constraint or action. A filter replaces the current one and refreshes pairs.
	   Ignore other types. */
	virtual void add_referenced_object(dword object);

	/* Replaces the collision filter used by queries and simulation steps.
	   A null filter restores the default that accepts all pairs and rays.
	   Request a refresh to recheck existing pairs and volume overlaps. */
	void physlib_world_set_collision_filter(c_physlib_collision_group_filter *filter, s_physlib_world_option refresh);

	/* Create the listener that flags new contacts below the separation threshold for rejection.
	   Registration is optional. Ignore calls while enabled. */
	void physlib_world_enable_contact_threshold(s_physlib_world_option registration);
	/* Turns off the contact threshold and frees its listener.
	   If the listener is registered, the world removes it from the contact list first.
	   The world also frees a listener that was never registered. */
	void physlib_world_disable_contact_threshold();

	/* Adds a listener for islands that wake or go to sleep. */
	void physlib_world_add_island_listener(c_physlib_island_listener *island_listener);

	/* Replaces the filter that selects pairs for a search for the time of first contact.
	   The caller must supply a nonnull filter. The world takes a reference to it before
	   releasing the old filter, so the caller can install the same filter again. */
	void physlib_world_set_pair_filter(c_physlib_world_pair_filter *filter);
};

#endif
