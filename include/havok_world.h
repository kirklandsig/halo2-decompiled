// The Havok world groups bodies into simulation islands and holds the collision and solver settings
// for each step. While the world is locked, it queues requests to remove bodies and constraints.

#ifndef HAVOK_WORLD_H
#define HAVOK_WORLD_H

#include "base_definitions.h"
#include "havok_referenced_objects.h"
#include "havok_components.h"
#include "havok_bsp_surface_keys.h"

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

struct s_havok_cd_body;

/* Vehicles use only the main body. */
void __fastcall havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);

/* The game reserves the object counter and the storage for components and impacts before the first
   structure begins simulation. */
void havok_allocate_simulation_resources(void);

/* The overflow pools give back their borrowed memory before the main allocation is released. */
void havok_release_simulation_resources(void);

/* Only bipeds, vehicles, machines, crates and creatures need a free component slot. While components are
   disabled, the game limits those objects to 512. Other types always pass. */
bool __fastcall havok_object_type_can_have_component(long definition_index);

/* When a cluster becomes active, each newly active object sets bit 0 on its bodies' islands. The first
   change on an island each tick clears the previous tick's flags. */
void __fastcall havok_component_mark_islands_cluster_entered(long component_index);

/* An object leaving the active clusters sets bit 1. An island can record both changes in one tick. */
void __fastcall havok_component_mark_islands_cluster_exited(long component_index);

/* Collision damage skips the tick of a full component rebuild and the next three ticks. */
bool __fastcall havok_is_rebuild_recent(void);

long __fastcall havok_cd_body_shape_key_get(s_havok_cd_body const *body);

/* Deleting the component clears its owner's count flag. The separate test also covers objects counted
   while components were disabled. */
void __fastcall havok_object_detach(long object_index);

/* An object needs a root in a cluster and must be clear of the deletion flag (0x10). Eligible objects
   count toward the limit even while component creation is disabled. */
void __stdcall havok_object_attach(long object_index);

/* The walk attaches missing components to each object and its children. It stops following a child list if
   the list leads back to the starting parent. */
void __stdcall havok_object_attach_recursive(long parent_index, long object_index);

void __stdcall havok_object_rebuild_component(long object_index, dword flags);

/* Activation rebuilds a component that was created while its object was inactive. */
void __fastcall havok_object_on_activation(long object_index);

/* Two model permutations can share a physics region. Only a change in that region requires new bodies. */
void __fastcall havok_object_on_permutation_change(char const *variants, long object_index);

/* The eligible entity with the highest priority wins. */
bool __fastcall havok_evict_object(
	long attempt, bool search_active_islands, bool any_object, bool include_client_copies, long excluded_component_index);

/* An active island with more than 24 pairs of dynamic bodies can lose one object per pass. The first
   attempt with a candidate wins, and client copies are exempt. */
void __fastcall havok_trim_crowded_islands();

/* The entity must have a component. Only components in the world need a late object update. */
void __fastcall havok_entity_request_late_update(hkEntity const *entity);

/* When a surface breaks, the game sweeps a box between its two corners to wake nearby objects. The bounds
   hold a minimum and maximum for X, then Y, then Z. */
void __fastcall havok_wake_objects_in_bounds(real const *bounds);

/* Both the hit object and its root need components. */
bool __stdcall havok_object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *change_a,
	vector3f const *change_b, long *result_object, vector3f *linear, vector3f *angular);

/* The island listener leaves first. The overlap listener keeps a reference until it receives the world
   destruction event, so the game drops its own reference last. */
void __fastcall havok_world_dispose(void);

/* Wake each movable body overlapping a temporary box around the object. The box extends two contact
   margins beyond the object's radius in each direction. */
void __fastcall havok_object_wake_neighbors(long object_index);

/* Test a shape at a proposed position and orientation. The query ignores the excluded component and shapes
   whose materials carry a contact exclusion code. NONE excludes no component. */
bool __fastcall havok_shape_has_contact(
	transform4x3f const *matrix, void *shape, long excluded_component, long filter);

/* The report counts active, inactive and fixed entities separately. */
void __stdcall havok_report_statistics(long flags);

extern void *g_havok_memory_block;
extern hkWorld *g_physics_simulation_world;
extern long g_havok_world_entity_count;
extern short g_havok_entity_iteration_depth;

#endif
