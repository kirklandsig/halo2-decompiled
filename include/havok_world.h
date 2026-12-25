// The Havok world groups bodies into simulation islands and holds the collision and solver settings
// for each step. While the world is locked, it queues requests to remove bodies and constraints.

#ifndef HAVOK_WORLD_H
#define HAVOK_WORLD_H

#include "base_definitions.h"
#include "havok_referenced_objects.h"
#include "havok_components.h"
#include "havok_object_base.h"

struct s_havok_world_allocation;
void __cdecl havok_world_free_storage(s_havok_world_allocation *block);

class c_havok_rigid_body;
class c_havok_simulation_island;
class c_havok_axis_sweep;
typedef c_havok_axis_sweep c_havok_world_broadphase;
struct s_havok_collision_dispatcher;
class c_havok_pair_dispatch_table;
class c_havok_volume_pair_notifier;
class c_havok_collection_collision_filter;
class c_havok_default_collision_filter;
typedef c_havok_collection_collision_filter c_havok_world_collection_filter;
typedef c_havok_default_collision_filter c_havok_world_default_filter;
class c_havok_world_pair_filter;
typedef c_havok_world_pair_filter c_havok_immovable_body_filter;
class c_havok_collision_group_filter;
struct s_havok_world_option;
struct s_havok_world_settings;
struct s_havok_collision_step_settings;
struct s_havok_collision_query_settings;

// The world releases owned resources through the deleting destructor in slot 0.
class c_havok_world_resource_destructor
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// The high bit marks borrowed storage. For owned storage the allocator needs the full capacity in bytes.
#define HAVOK_WORLD_ARRAY(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(0x80000000) {} \
		~name() \
		{ \
			if ((capacity_and_flags & 0x80000000) == 0) \
			{ \
				type *block = data; \
				g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(type), 0x12); \
			} \
		} \
	};

// Each request stores two body pointers so the world can find their current islands at merge time.
struct s_havok_pending_island_merge
{
	long first;
	long second;
};

HAVOK_WORLD_ARRAY(s_havok_groups, c_havok_body_group *)
HAVOK_WORLD_ARRAY(s_havok_merges, s_havok_pending_island_merge)
HAVOK_WORLD_ARRAY(s_havok_pointers, void *)
HAVOK_WORLD_ARRAY(s_havok_references, c_havok_referenced_object *)

// Collision queries and the simulation step share the dispatcher, filter and contact settings.
struct s_havok_collision_input_fields
{
	void *dispatcher;
	c_havok_world_collection_filter *filter;
	long tolerance;
	union { s_havok_collision_step_settings *values; void *block; };
};

struct s_havok_collision_query_settings : s_havok_collision_input_fields
{
	static void *operator new(unsigned int size)
	{
		return g_havok_block_allocator->allocate_block(size, 0x1a);
	}
	static void operator delete(void *block, unsigned int size)
	{
		g_havok_block_allocator->release_block(block, size, 0x1a);
	}
};

typedef s_havok_collision_query_settings s_havok_world_query_settings;

struct s_havok_solver_step_parameters
{
	float field_0;
	float error_scale;
	float velocity_scale;
	float friction_scale;
	char unknown10[8];
	float coupling_scale;
	long iteration_count;
	float inverse_iteration_count;
};

struct s_havok_solver_iteration_factors
{
	float coupling_scale;
	float inverse_iteration_count;
};

enum s_havok_world_step_flag { havok_world_step_flag_clear = 0 };

class c_havok_world : public c_havok_object_base
{
public:
	s_havok_groups active_islands;
	s_havok_groups inactive_islands;
	s_havok_merges pending;
	// The fixed island belongs to neither list and has index -1.
	union { c_havok_simulation_island *fixed_island; c_havok_body_group *fixed_island_bodies; };
	long strict_sleep_check_time;
	long relaxed_sleep_check_time;
	hkEntity *fixed_body;
	// The first four lists receive action, entity, volume and constraint events, in that order.
	s_havok_pointers action_listeners;
	s_havok_pointers entity_listeners;
	s_havok_pointers volume_listeners;
	s_havok_pointers constraint_listeners;
	// The next three lists receive world destruction, island activity and post-simulation events.
	s_havok_pointers destruction_listeners;
	s_havok_pointers island_activation_listeners;
	s_havok_pointers post_simulation_listeners;
	// After pending merges and removals, post-collision listeners receive the world and step timing.
	s_havok_pointers post_collision_listeners;
	// The next two lists receive island events after integration and collision detection, respectively.
	s_havok_pointers post_integration_island_listeners;
	s_havok_pointers post_collision_island_listeners;
	// Contact listeners receive point creation, removal and processing events.
	s_havok_pointers contact_listeners;
	long final_post_simulation_listener;
	union { c_havok_world_broadphase *broadphase; c_havok_referenced_object *broadphase_reference; };
	union { s_havok_collision_dispatcher *dispatcher; c_havok_referenced_object *dispatcher_reference; };
	s_havok_collision_query_settings *collision_input;
	union { c_havok_world_default_filter *collision_filter; c_havok_referenced_object *collision_filter_reference; };
	char unknownd4[0xe0 - 0xd4];
	__m128 gravity;
	// These queues defer body removal, constraint removal, island deactivation and list cleanup.
	s_havok_references waiting;
	s_havok_pointers pending_constraint_removals;
	s_havok_pointers pending_deactivations;
	s_havok_references pending_compactions;
	s_havok_pointers volumes;
	union
	{
		struct { s_havok_world_step_flag is_locked : 8; s_havok_world_step_flag is_detecting_collisions : 8; };
		bool locked;
	};
	long next_id;
	long next_fixed_id;
	union { c_havok_pair_dispatch_table *slots; c_havok_pair_dispatch_table *helper; };
	union { c_havok_volume_pair_notifier *volume_pair_listener; c_havok_world_resource_destructor *volume_pair_listener_destructor; };
	s_havok_collision_input_fields step_collision_input;
	long step_time;
	char unknown154[0x160 - 0x154];
	s_havok_solver_step_parameters solver_parameters;
	char unknown184[0x1a8 - 0x184];
	s_havok_solver_iteration_factors iteration_factors;
	char unknown1b0[0x210 - 0x1b0];
	__m128 broadphase_minimum;
	__m128 broadphase_maximum;
	long sweep_division_count;
	long pair_capacity;
	long update_pair_capacity;
	bool uses_separate_islands;
	bool allows_island_deactivation;
	bool is_contact_threshold_enabled;
	char unknown23f;
	bool is_listener_registered;
	char unknown241[3];
	float penetration_limit;
	float penetration_increment;
	long minimum_time_fraction;
	union { c_havok_immovable_body_filter *pair_filter; c_havok_referenced_object *pair_filter_reference; };
	union { long contact_threshold_listener; c_havok_world_resource_destructor *contact_threshold_listener_destructor; };

	REFERENCED_NEW_WITH_RELEASE(0x2a, s_havok_world_allocation, havok_world_free_storage)
	c_havok_world(s_havok_world_settings const &description, long version);
	virtual ~c_havok_world();
	// The type descriptor identifies the world and supplies its settings callbacks.
	virtual void *get_type_descriptor();
	// The object's type decides how to add it to the world. A filter replaces the current one.
	virtual void add_referenced_object(dword object);
	// The mode option makes the new filter recheck existing pairs and volume overlaps.
	void havok_world_set_collision_filter(c_havok_collision_group_filter *filter, s_havok_world_option mode);
	void havok_world_enable_contact_threshold(s_havok_world_option register_listener);
};

#endif
