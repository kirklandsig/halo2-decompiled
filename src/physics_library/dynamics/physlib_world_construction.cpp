// @flags /O2 /GL- /GX
// The physics world builds its collision system and solver from the supplied settings.
// Start with c_physlib_world::c_physlib_world below the settings and allocation definitions.
// An island groups bodies that wake and sleep together. The fixed island holds stationary bodies.
// The world starts with a fixed body that other bodies can use to anchor constraints to the world.
#include "physlib_world_factory.h"
#include "physlib_default_filter_construction.cpp" // The inline constructor of the default filter.
#include "physlib_world.h"
#include "physlib_world_option.h"
#include "physlib_simulation_island.h"
#include "world_pair_filter.h"
#include "physlib_text_stream.h"
#include "physlib_axis_sweep.h"
#include "physlib_contact_factories.h"
#include "physlib_motion_description.h"
#include "physlib_pair_dispatch.h"
#include "physlib_volume_notifications.h"
#include "physlib_reference.h"
#include "physlib_components.h"
#include <xmmintrin.h>
#include <new>
#include "physlib_empty_agent_singleton.h"
#include "physlib_error_report.h"
#include "physlib_world_body_access.h"

#include "physlib_agent_table.h"
#include "physlib_entity_registry.h"
#include "boundary_overlap_listener.h"
#include "physlib_shape_owner.h"

typedef s_physlib_collision_dispatcher s_physlib_world_collision_dispatcher;

// The temporary description releases its own property storage once the body has copied it.
struct s_physlib_fixed_body_description : s_physlib_body_description
{
	~s_physlib_fixed_body_description()
	{
		if ((properties.capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(properties.data,
				(properties.capacity_and_flags & k_physlib_array_capacity_mask) *
				sizeof(s_physlib_description_property), k_physlib_array_block_tag);
		}
	}
};

// This view of c_physlib_rigid_body gives the fixed body the c_physlib_entity_view base and its
// allocator to match the original's code.
#define c_physlib_fixed_body_view c_physlib_rigid_body
class c_physlib_fixed_body_view : public c_physlib_entity_view
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_entity_allocation_tag)

	char unknown48[0xa0 - sizeof(c_physlib_entity_view)];

	c_physlib_fixed_body_view(s_physlib_body_description const *description);
};
#undef c_physlib_fixed_body_view

// These blocks use a pool tag and take their size from the delete call.
#define PHYSLIB_BLOCK_NEW(tag) \
	static void *operator new(unsigned int size) \
	{ \
		return g_physlib_block_allocator->allocate_block(size, tag); \
	} \
	static void operator delete(void *block, unsigned int size) \
	{ \
		g_physlib_block_allocator->release_block(block, size, tag); \
	}

typedef c_physlib_volume_pair_notifier c_physlib_world_volume_listener;

// The description replaces these initial values before the first query.
#define k_physlib_initial_contact_merge_distance 0.1f
#define k_physlib_initial_contact_slide_limit 0.1f
#define k_physlib_initial_cast_tolerance 0.01f
enum { k_physlib_initial_cast_iterations = 20 };

// The contact and cast settings that collision queries and simulation steps share.
// A new contact point within contact_merge_distance of a saved point with a similar normal keeps that point's ID.
// A saved point is dropped once it has slid sideways by contact_slide_limit.
// Contact welding discards contacts hidden by neighboring shapes. Its two fields hold floats, stored as words.
// collision_step_flag defaults to true. The world copies it from the description and
// exports it again. Its effect on collision processing is unknown.
struct s_physlib_collision_step_settings
{
	PHYSLIB_BLOCK_NEW(k_physlib_world_query_tag)

	bool can_cache_separation;
	float contact_merge_distance;
	float contact_slide_limit;
	long weld_plane_tolerance;
	long weld_alignment_limit;
	bool collision_step_flag;
	float cast_tolerance;
	long cast_iteration_count;

	s_physlib_collision_step_settings()
	{
		can_cache_separation = true;
		contact_merge_distance = k_physlib_initial_contact_merge_distance;
		contact_slide_limit = k_physlib_initial_contact_slide_limit;
		weld_plane_tolerance = 0;
		collision_step_flag = true;
		cast_tolerance = k_physlib_initial_cast_tolerance;
		cast_iteration_count = k_physlib_initial_cast_iterations;
	}
};
CHECK_SIZE(s_physlib_collision_step_settings, k_physlib_collision_step_settings_bytes);

// This view of s_physlib_world_settings declares minimum_time_fraction, contact_margin, both weld fields and both
// sleep test times as words to match the original's code. In s_physlib_world_settings they are floats.
// Their defaults are in physlib_world_defaults.cpp.
#define s_physlib_world_construction_settings_view s_physlib_world_settings
struct s_physlib_world_construction_settings_view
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
	s_physlib_world_option uses_threshold_listener;
	char unknown52[2];
	float penetration_limit;
	float penetration_step_ratio;
	long minimum_time_fraction;
	long contact_margin;
	bool can_cache_separation;
	char unknown65[3];
	float contact_merge_distance;
	float contact_slide_limit;
	long weld_plane_tolerance;
	long weld_alignment_limit;
	bool collision_step_flag;
	char unknown79[3];
	float cast_tolerance;
	long cast_iteration_count;
	bool allows_island_sleep;
	char unknown85[3];
	long strict_sleep_test_time;
	long relaxed_sleep_test_time;
};
#undef s_physlib_world_construction_settings_view

enum
{
	k_physlib_version_message_bytes = 0x200,
	k_physlib_version_error_line = 0xa74,
	k_physlib_world_version_error = 0x53c94b42,
	k_physlib_first_fixed_id = 0xfffffff,
	k_physlib_body_volume_slot =
		_physlib_collidable_kind_rigid_body * k_physlib_broadphase_kind_count + k_physlib_broadphase_volume_kind,
	k_physlib_volume_body_slot =
		k_physlib_broadphase_volume_kind * k_physlib_broadphase_kind_count + _physlib_collidable_kind_rigid_body,
	k_physlib_volume_volume_slot =
		k_physlib_broadphase_volume_kind * k_physlib_broadphase_kind_count + k_physlib_broadphase_volume_kind
};

// The solver can solve two contact normals as a pair. This factor scales the term that links the two.
#define k_physlib_solver_coupling_scale 0.99f

// Builds the world's collision system, fixed island, anchor body and solver from the description.
// The world starts with one reference, the 1 passed to its base.
// The solver iteration count must be nonzero. The version says which build of the physics library the caller expects.
// A mismatch triggers a report before the world sets up collision detection and its fixed island.
// @retail 0x3101c0
c_physlib_world::c_physlib_world(s_physlib_world_settings const &description, long version) : c_physlib_object_base(1)
{
	if (version != k_physlib_world_version)
	{
		char buffer[k_physlib_version_message_bytes];
		c_physlib_text_stream stream(buffer, sizeof(buffer), s_physlib_boolean_flag(true));
		stream.physlib_text_stream_write_string("** Havok libs built with version [")
			->physlib_text_stream_write_integer(k_physlib_world_version)
			->physlib_text_stream_write_string("], used with code built with [")
			->physlib_text_stream_write_unsigned(version)
			->physlib_text_stream_write_string("]. **");
		g_physlib_error_handler->report("Error", k_physlib_world_version_error, buffer, ".\\world\\hkWorld.cpp", k_physlib_version_error_line);
	}

	// Fixed body IDs count down. Other bodies and query volumes share the counter that counts up.
	next_id = 1;
	next_fixed_id = k_physlib_first_fixed_id;
	gravity = description.gravity_vector;
	uses_separate_islands = description.uses_separate_islands;
	allows_island_deactivation = description.allows_island_sleep;
	strict_sleep_test_time = description.strict_sleep_test_time;
	relaxed_sleep_test_time = description.relaxed_sleep_test_time;

	// The broad phase tracks overlapping boxes before any detailed shape test.
	broadphase_minimum = description.bounds_minimum;
	broadphase_maximum = description.bounds_maximum;
	sweep_division_count = description.grid_subdivision_count;
	// physlib_axis_sweep_create takes the addresses of the two corners as words.
	broadphase = physlib_axis_sweep_create((long)&broadphase_minimum, (long)&broadphase_maximum, description.grid_subdivision_count);
	pair_capacity = description.pair_capacity;
	update_pair_capacity = pair_capacity / 2;
	pair_dispatch_table = new c_physlib_pair_dispatch_table();
	volume_pair_listener = new c_physlib_world_volume_listener();

	// The 8 by 8 table selects an overlap listener by the two object types. All slots start with
	// the same listener, which does nothing. A body has type 1 and a volume has type 2.
	// The volume listener tells each volume in the pair when the overlap begins or ends.
	// Slots 10, 17 and 18 cover both orders of a body and a volume, and pairs of volumes.
	pair_dispatch_table->physlib_broadphase_set_pair_listener(k_physlib_body_volume_slot, volume_pair_listener);
	pair_dispatch_table->physlib_broadphase_set_pair_listener(k_physlib_volume_body_slot, volume_pair_listener);
	pair_dispatch_table->physlib_broadphase_set_pair_listener(k_physlib_volume_volume_slot, volume_pair_listener);

	c_physlib_contact_constraint_factory *default_contact_factory = new c_physlib_contact_constraint_factory(this);
	// The dispatcher chooses collision tests by shape type and a contact factory by the two bodies'
	// response types. The factory supplies the pair's contact manager. Pairs that ignore contacts
	// share one manager.
	// Each of the 64 response type pairs starts with a reference to the default factory.
	dispatcher = new s_physlib_world_collision_dispatcher(physlib_get_empty_pair_agent, (c_physlib_referenced_object *)default_contact_factory);
	physlib_reference_remove((c_physlib_reference_counted *)default_contact_factory);
	collision_filter = new c_physlib_world_default_filter();
	collision_input = new s_physlib_collision_query_settings();
	collision_input->dispatcher = dispatcher;
	collision_input->contact_margin_bits = description.contact_margin;
	collision_input->values = new s_physlib_collision_step_settings();
	collision_input->values->contact_merge_distance = description.contact_merge_distance;
	collision_input->values->contact_slide_limit = description.contact_slide_limit;
	collision_input->values->weld_plane_tolerance = description.weld_plane_tolerance;
	collision_input->values->weld_alignment_limit = description.weld_alignment_limit;
	collision_input->values->can_cache_separation = description.can_cache_separation;
	collision_input->values->collision_step_flag = description.collision_step_flag;
	collision_input->values->cast_tolerance = description.cast_tolerance;
	collision_input->values->cast_iteration_count = description.cast_iteration_count;
	collision_input->filter = collision_filter;
	((c_physlib_pair_factory_setup *)this)->physlib_world_register_contact_factories();

	// The fixed island stays outside the lists of active and inactive islands.
	// Its first body, fixed_body, never moves. The explicit constructor calls that set the two flags stand
	// to match the original's code.
	fixed_island = new c_physlib_simulation_island((long)this);
	fixed_island->list_index = NONE;
	fixed_island->is_awake.s_physlib_island_state_flag::s_physlib_island_state_flag(false);
	fixed_island->can_add_pairs_directly.s_physlib_island_state_flag::s_physlib_island_state_flag(true);
	{
		s_physlib_fixed_body_description fixed;
		fixed.dynamics_kind = _physlib_motion_kind_fixed;
		fixed.inertial_mass = 0.0f;
		fixed_body = new c_physlib_rigid_body(&fixed);
		((c_physlib_game_world *)this)->entity_world_insert(fixed_body);
	}

	// The simulation step takes a copy of the query input and shares its contact and cast settings.
	step_collision_input = *(s_physlib_collision_input_fields *)collision_input;

	// Each solver iteration takes an equal share of the step.
	s_physlib_solver_step_parameters &parameters = solver_parameters;
	parameters.unused_solver_value = 1.0f;
	parameters.error_scale = description.solver_error_scale;
	parameters.velocity_scale = description.solver_velocity_scale;
	parameters.friction_scale = description.solver_error_scale * 0.5f;
	parameters.iteration_count = description.solver_iteration_count;
	parameters.inverse_iteration_count = 1.0f / description.solver_iteration_count;
	parameters.coupling_scale = k_physlib_solver_coupling_scale;
	s_physlib_solver_iteration_factors &factors = iteration_factors;
	factors.inverse_iteration_count = parameters.inverse_iteration_count;
	factors.coupling_scale = parameters.coupling_scale;
	delta_time = 0;

	// The threshold listener can reject new contacts based on their separation.
	contact_threshold_listener = 0;
	is_contact_threshold_enabled = false;
	is_listener_registered = false;
	// As in the original, uses_threshold_listener stays unset until threshold testing is enabled.
	if (description.uses_contact_threshold)
	{
		physlib_world_enable_contact_threshold(description.uses_threshold_listener);
	}
	penetration_increment = (penetration_limit = description.penetration_limit) * description.penetration_step_ratio;
	minimum_time_fraction = description.minimum_time_fraction;
	pair_filter = new c_physlib_immovable_body_filter();
	final_post_simulation_listener = 0;
	is_locked = physlib_world_step_flag_clear;
	is_detecting_collisions = physlib_world_step_flag_clear;
}
