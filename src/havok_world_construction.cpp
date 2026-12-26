// @flags /O2 /GL- /GX
// A Havok world builds its collision system and solver from the supplied settings.
// It starts with a fixed body that other bodies can use to anchor constraints to the world.
#include "havok_default_filter_construction.cpp"
#include "havok_world.h"
#include "havok_simulation_island.h"
#include "world_pair_filter.h"
#include "havok_text_stream.h"
#include "havok_axis_sweep.h"
#include "havok_contact_factories.h"
#include "havok_motion_description.h"
#include "havok_pair_dispatch.h"
#include "havok_volume_notifications.h"
#include "havok_reference.h"
#include "havok_components.h"
#include <xmmintrin.h>
#include <new>
#include "havok_empty_agent_singleton.h"
#include "havok_error_report.h"
#include "havok_world_body_access.h"

// The third slot sends a message to the game's error handler.
class c_havok_error_handler_interface
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void report(char const *title, unsigned long id, char const *message, char const *file, long line) {}
};

#include "havok_agent_table.h"

typedef s_havok_collision_dispatcher s_havok_world_collision_dispatcher;

// Each pair of collision response types selects a factory for its contact manager.
class c_havok_pair_factory_setup
{
public:
	void havok_world_register_contact_factories();
};

struct s_havok_body_description : s_havok_body_motion_description
{
	s_havok_body_description();
};

// The temporary description releases its own property storage once the body has copied it.
struct s_havok_fixed_body_description : s_havok_body_description
{
	~s_havok_fixed_body_description()
	{
		if ((pairs.capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(pairs.data,
				(pairs.capacity_and_flags & 0x7fffffff) * sizeof(s_havok_description_property), 0x12);
		}
	}
};

class c_havok_rigid_body : public hkEntity
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x28, s_havok_entity_allocation_header, havok_entity_free_block)

	char unknown3c[0xa0 - sizeof(hkEntity)];

	c_havok_rigid_body(s_havok_body_description const *description);
};

// These blocks use a pool tag and take their size from the delete call.
#define HAVOK_BLOCK_NEW(tag) \
	static void *operator new(unsigned int size) \
	{ \
		return g_havok_block_allocator->allocate_block(size, tag); \
	} \
	static void operator delete(void *block, unsigned int size) \
	{ \
		g_havok_block_allocator->release_block(block, size, tag); \
	}

typedef c_havok_volume_pair_notifier c_havok_world_volume_listener;

// Collision queries and simulation steps use the same tolerances for contacts and casts.
struct s_havok_collision_step_settings
{
	HAVOK_BLOCK_NEW(0x1a)

	bool can_cache_separation;
	float contact_merge_distance;
	float contact_slide_limit;
	long weld_plane_tolerance;
	long weld_alignment_limit;
	bool field_14;
	float cast_tolerance;
	long cast_iteration_count;

	s_havok_collision_step_settings()
	{
		can_cache_separation = true;
		contact_merge_distance = 0.1f;
		contact_slide_limit = 0.1f;
		weld_plane_tolerance = 0;
		field_14 = true;
		cast_tolerance = 0.01f;
		cast_iteration_count = 20;
	}
};

struct s_havok_world_option
{
	unsigned char field_0;
};

// Several floating-point settings are copied as raw words here. Their defaults and
// units are in havok_world_defaults.cpp.
struct s_havok_world_settings
{
	__m128 gravity_vector;
	bool uses_separate_islands;
	char unknown11[3];
	long pair_capacity;
	char unknown18[8];
	__m128 bounds_minimum;
	__m128 bounds_maximum;
	long grid_subdivision_count;
	float solver_error_scale;
	float solver_velocity_scale;
	long solver_iteration_count;
	bool uses_contact_threshold;
	s_havok_world_option registers_threshold_listener;
	char unknown52[2];
	float penetration_limit;
	float penetration_step_ratio;
	long minimum_search_step_time;
	long contact_margin;
	bool can_cache_separation;
	char unknown65[3];
	float contact_merge_distance;
	float contact_slide_limit;
	long weld_plane_tolerance;
	long weld_alignment_limit;
	bool field_78;
	char unknown79[3];
	float cast_tolerance;
	long cast_iteration_count;
	bool allows_island_sleep;
	char unknown85[3];
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;
};

// The version identifies the Havok build used by the caller. A mismatch triggers a report
// before the world sets up collision detection and creates its fixed island.
// @retail 0x3101c0
c_havok_world::c_havok_world(s_havok_world_settings const &description, long version) : c_havok_object_base(1)
{
	if (version != 0x4f4c)
	{
		char buffer[0x200];
		c_havok_text_stream stream(buffer, sizeof(buffer), s_havok_boolean_flag(true));
		stream.havok_text_stream_write_string("** Havok libs built with version [")
			->havok_text_stream_write_integer(0x4f4c)
			->havok_text_stream_write_string("], used with code built with [")
			->havok_text_stream_write_unsigned(version)
			->havok_text_stream_write_string("]. **");
		g_havok_error_handler->report("Error", 0x53c94b42, buffer, ".\\world\\hkWorld.cpp", 0xa74);
	}

	// Fixed body IDs count down. Other bodies and query volumes share the counter that counts up.
	next_id = 1;
	next_fixed_id = 0xfffffff;
	gravity = description.gravity_vector;
	uses_separate_islands = description.uses_separate_islands;
	allows_island_deactivation = description.allows_island_sleep;
	strict_sleep_check_time = description.strict_sleep_test_time;
	relaxed_sleep_check_time = description.relaxed_sleep_test_time;
	broadphase_minimum = description.bounds_minimum;
	broadphase_maximum = description.bounds_maximum;
	sweep_division_count = description.grid_subdivision_count;
	broadphase = havok_axis_sweep_create((long)&broadphase_minimum, (long)&broadphase_maximum, description.grid_subdivision_count);
	pair_capacity = description.pair_capacity;
	update_pair_capacity = pair_capacity / 2;
	slots = new c_havok_pair_dispatch_table();
	volume_pair_listener = new c_havok_world_volume_listener();
	// The 8 by 8 table starts with default_contact_factory listeners. A body has type 1 and a volume has type 2.
	// Slots 10, 17 and 18 cover both orders of a body and a volume, and pairs of volumes.
	slots->havok_broadphase_set_pair_listener(10, volume_pair_listener);
	slots->havok_broadphase_set_pair_listener(17, volume_pair_listener);
	slots->havok_broadphase_set_pair_listener(18, volume_pair_listener);
	c_havok_contact_constraint_factory *default_contact_factory = new c_havok_contact_constraint_factory(this);
	// Each of the dispatcher's 64 response pairs takes a reference to the default contact factory.
	dispatcher = new s_havok_world_collision_dispatcher(havok_get_empty_pair_agent, (c_havok_referenced_object *)default_contact_factory);
	havok_reference_remove((c_havok_reference_counted *)default_contact_factory);
	collision_filter = new c_havok_world_default_filter();
	collision_input = new s_havok_collision_query_settings();
	collision_input->dispatcher = dispatcher;
	collision_input->tolerance = description.contact_margin;
	collision_input->values = new s_havok_collision_step_settings();
	collision_input->values->contact_merge_distance = description.contact_merge_distance;
	collision_input->values->contact_slide_limit = description.contact_slide_limit;
	collision_input->values->weld_plane_tolerance = description.weld_plane_tolerance;
	collision_input->values->weld_alignment_limit = description.weld_alignment_limit;
	collision_input->values->can_cache_separation = description.can_cache_separation;
	collision_input->values->field_14 = description.field_78;
	collision_input->values->cast_tolerance = description.cast_tolerance;
	collision_input->values->cast_iteration_count = description.cast_iteration_count;
	collision_input->filter = collision_filter;
	((c_havok_pair_factory_setup *)this)->havok_world_register_contact_factories();
	// The fixed island belongs to neither list. Motion kind 7 fixes the body in place.
	fixed_island = new c_havok_simulation_island((long)this);
	fixed_island->list_index = NONE;
	fixed_island->is_awake.s_havok_island_state_flag::s_havok_island_state_flag(false);
	fixed_island->can_add_pairs_directly.s_havok_island_state_flag::s_havok_island_state_flag(true);
	{
		s_havok_fixed_body_description fixed;
		fixed.dynamics_kind = 7;
		fixed.inertial_mass = 0.0f;
		fixed_body = new c_havok_rigid_body(&fixed);
		((hkWorld *)this)->entity_world_insert((hkEntity *)fixed_body);
	}

	// The simulation step takes a copy of the query input and shares its contact and cast settings.
	step_collision_input = *(s_havok_collision_input_fields *)collision_input;
	s_havok_solver_step_parameters &steps = solver_parameters;
	steps.field_0 = 1.0f;
	steps.error_scale = description.solver_error_scale;
	steps.velocity_scale = description.solver_velocity_scale;
	steps.friction_scale = description.solver_error_scale * 0.5f;
	steps.iteration_count = description.solver_iteration_count;
	steps.inverse_iteration_count = 1.0f / description.solver_iteration_count;
	steps.coupling_scale = 0.99f;
	s_havok_solver_iteration_factors &pair = iteration_factors;
	pair.inverse_iteration_count = steps.inverse_iteration_count;
	pair.coupling_scale = steps.coupling_scale;
	step_time = 0;
	contact_threshold_listener = 0;
	is_contact_threshold_enabled = false;
	is_listener_registered = false;
	if (description.uses_contact_threshold)
	{
		havok_world_enable_contact_threshold(description.registers_threshold_listener);
	}
	penetration_increment = (penetration_limit = description.penetration_limit) * description.penetration_step_ratio;
	minimum_time_fraction = description.minimum_search_step_time;
	pair_filter = new c_havok_immovable_body_filter();
	final_post_simulation_listener = 0;
	is_locked = havok_world_step_flag_clear;
	is_detecting_collisions = havok_world_step_flag_clear;
}
