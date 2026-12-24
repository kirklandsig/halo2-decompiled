#ifndef WORLD_3101C0_H
#define WORLD_3101C0_H

#include "reference_counted_2d88a0.h"
#include "havok_components.h"
#include "havok_bsp_surface_keys.h"

struct s_havok_world_allocation;
void __cdecl havok_world_free_storage(s_havok_world_allocation *block);

class c_havok_rigid_body;
class c_havok_simulation_island;
class c_havok_axis_sweep;
typedef c_havok_axis_sweep class_2e4ff0;
struct s_havok_collision_dispatcher;
class c_havok_pair_dispatch_table;
class c_havok_volume_pair_notifier;
class c_havok_collection_collision_filter;
class c_havok_default_collision_filter;
typedef c_havok_collection_collision_filter settings_part_b_3101c0;
typedef c_havok_default_collision_filter settings_owner_3101c0;
class c_havok_world_pair_filter;
typedef c_havok_world_pair_filter last_object_3101c0;
class c_havok_collision_group_filter;
struct s_havok_world_option;
struct s_havok_world_settings;
struct s_havok_collision_step_settings;
struct s_havok_collision_query_settings;

// the deleting destructor, first in the vtable
class c_havok_world_resource_destructor
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Define an array that releases its owned buffer in units of the element size.
#define ARRAY_310A70(name, type) \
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

struct s_havok_pending_island_merge
{
	long first;
	long second;
};

ARRAY_310A70(groups_310a70, c_havok_body_group *)
ARRAY_310A70(pairs_310a70, s_havok_pending_island_merge)
ARRAY_310A70(pointers_310a70, void *)
ARRAY_310A70(counted_310a70, c_havok_referenced_object *)

// the solver's settings
struct s_havok_collision_input_fields
{
	void *dispatcher;
	settings_part_b_3101c0 *owner;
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

typedef s_havok_collision_query_settings settings_310a70;

struct s_havok_solver_step_parameters
{
	float field_0;
	float error_scale;
	float velocity_scale;
	float field_c;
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

enum s_havok_world_step_flag { state_3101c0_clear = 0 };

class c_havok_world : public c_a
{
public:
	groups_310a70 active_groups;
	groups_310a70 inactive_groups;
	pairs_310a70 pending;
	union { c_havok_simulation_island *fixed_island; c_havok_body_group *fixed_group; };
	long strict_sleep_check_time;
	long relaxed_sleep_check_time;
	hkEntity *fixed_body;
	pointers_310a70 array_3c;
	pointers_310a70 array_48;
	pointers_310a70 array_54;
	pointers_310a70 array_60;
	pointers_310a70 array_6c;
	pointers_310a70 array_78;
	pointers_310a70 array_84;
	pointers_310a70 array_90;
	pointers_310a70 array_9c;
	pointers_310a70 array_a8;
	pointers_310a70 array_b4;
	long final_post_simulation_listener;
	union { class_2e4ff0 *axis_sweep; c_havok_referenced_object *counted_c4; };
	union { s_havok_collision_dispatcher *dispatcher; c_havok_referenced_object *counted_c8; };
	s_havok_collision_query_settings *settings;
	union { settings_owner_3101c0 *settings_owner; c_havok_referenced_object *counted_d0; };
	char unknownd4[0xe0 - 0xd4];
	__m128 gravity;
	counted_310a70 waiting;
	pointers_310a70 array_fc;
	pointers_310a70 array_108;
	counted_310a70 released;
	pointers_310a70 volumes;
	union
	{
		struct { s_havok_world_step_flag is_locked : 8; s_havok_world_step_flag is_detecting_collisions : 8; };
		bool locked;
	};
	long next_id;
	long next_fixed_id;
	union { c_havok_pair_dispatch_table *slots; c_havok_pair_dispatch_table *helper; };
	union { c_havok_volume_pair_notifier *empty_entry; c_havok_world_resource_destructor *owned_13c; };
	s_havok_collision_input_fields settings_copy;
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
	union { last_object_3101c0 *pair_filter; c_havok_referenced_object *counted_250; };
	union { long contact_search_state; c_havok_world_resource_destructor *owned_254; };

	REFERENCED_NEW_WITH_RELEASE(0x2a, s_havok_world_allocation, havok_world_free_storage)
	c_havok_world(s_havok_world_settings const &description, long version);
	virtual ~c_havok_world();
	virtual void *v3();
	virtual void v4(dword object);
	void havok_world_set_collision_filter(c_havok_collision_group_filter *filter, s_havok_world_option mode);
	void havok_world_enable_contact_threshold(s_havok_world_option arg_0);
};

#endif
