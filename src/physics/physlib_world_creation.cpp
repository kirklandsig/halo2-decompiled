// @flags /O2 /arch:SSE /Gr
// physlib_world_create creates the physics world for the loaded level section (BSP)
// before the game adds bodies. It chooses which collision layers can touch and sets up contact handling,
// a world bounds listener and an optional island activity listener.
// Bodies on a simulation island wake and sleep together.

#include "physlib_world_factory.h"
#include "physlib_world_view.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "physlib_reference.h"
#include "physics_allocator.h"
#include <new>
#include "physlib_world_creation.h"
#include "physlib_collision_dispatch.h"
#include "physlib_component_insertion.h"
#include "impacts.h"
#include "physlib_world_body_access.h"
#include "physlib_collision_listeners.h"
#include "physlib_growable_array.h"
#include "physlib_contact_speed_limiter.h"
#include "physlib_component_listener.h"
#include "physlib_axis_sweep.h"
#include "physlib_component_body_creation.h"
#include "physics_model_body_assembly.h"

// Allocates and returns a block for a reference-counted object.
// It stores the block size in the object's header for the final release.
PRIVATE __forceinline void *physlib_allocate_sized_block(long size, long tag)
{
	void *block = ((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(size, tag);
	((c_physlib_reference_counted *)block)->allocation_size = (word)size;
	return block;
}

#include "contact_rule_filter.h"

inline void *c_physlib_bsp_collision_filter::operator new(size_t size)
{
	return physlib_allocate_sized_block(size, k_physlib_collision_allocation_tag);
}

// This view of s_physlib_world_settings uses game vectors for the gravity and the padded level bounds
// to match the original's code. physlib_world_settings.h explains the settings.
#define s_physlib_world_creation_settings_view s_physlib_world_settings
struct s_physlib_world_creation_settings_view
{
	s_physlib_vector4 gravity_vector;
	bool uses_separate_islands;
	byte unknown11[3];
	long pair_capacity;
	byte unknown18[8];
	s_physlib_vector4 bounds_minimum;
	s_physlib_vector4 bounds_maximum;
	long grid_subdivision_count;
	real solver_error_scale;
	real solver_velocity_scale;
	long solver_iteration_count;
	bool uses_contact_threshold;
	bool uses_threshold_listener;
	byte unknown52[2];
	real penetration_limit;
	real penetration_step_ratio;
	real minimum_time_fraction;
	real contact_margin;
	bool can_cache_separation; // Allows reuse of the gap found between two shapes.
	byte unknown65[3];
	real contact_merge_distance;
	real contact_slide_limit;
	real weld_plane_tolerance;
	real weld_alignment_limit;
	bool collision_step_flag;
	byte unknown79[3];
	real cast_tolerance;
	long cast_iteration_count;
	bool allows_island_sleep;
	byte unknown85[3];
	real strict_sleep_test_time;
	real relaxed_sleep_test_time;

	s_physlib_world_creation_settings_view();
};
#undef s_physlib_world_creation_settings_view
CHECK_OFFSET(s_physlib_world_settings, uses_contact_threshold, 0x50);
CHECK_OFFSET(s_physlib_world_settings, can_cache_separation, 0x64);
CHECK_OFFSET(s_physlib_world_settings, weld_plane_tolerance, 0x70);
CHECK_SIZE(s_physlib_world_settings, 0x90);

// This view of s_physlib_world_option has the constructor from a bool and the copy constructor to match the
// original's code.
#define s_physlib_world_option_bool_view s_physlib_world_option
struct s_physlib_world_option_bool_view
{
	byte is_enabled;

	s_physlib_world_option_bool_view(bool enabled) : is_enabled(enabled) {}
	s_physlib_world_option_bool_view(s_physlib_world_option_bool_view const &other) : is_enabled(other.is_enabled) {}
};
#undef s_physlib_world_option_bool_view

// This view of c_physlib_overlap_listener is plain storage for construction in place, to match the original's code.
#define c_physlib_overlap_listener_storage_view c_physlib_overlap_listener
class c_physlib_overlap_listener_storage_view
{
public:
	c_physlib_overlap_listener_storage_view(c_physlib_world_destruction_subscription *owner_world);

	byte listener_storage[0x14];
};
#undef c_physlib_overlap_listener_storage_view

// The start of c_physlib_axis_sweep in physlib_axis_sweep.h, which finds bodies whose bounding boxes overlap.
// The three vectors convert world positions to the sweep's own coordinates.
struct s_physlib_axis_sweep_arrays
{
	byte header[0x10];
	real lower_offset[k_physlib_sweep_vector_size];
	real upper_offset[k_physlib_sweep_vector_size];
	real scale[k_physlib_sweep_vector_size];
	s_physlib_array boxes;
	s_physlib_array axis_endpoints[k_physlib_sweep_axis_count];
};
CHECK_OFFSET(s_physlib_axis_sweep_arrays, boxes, 0x40);

enum
{
	_collision_layer_unassigned = 13,
	k_physlib_world_sweep_boxes = 0x400,
	k_physlib_world_axis_endpoints = 0x800,
	k_physlib_world_solver_iterations = 8
};

#define k_physlib_level_padding 64.0f
#define k_physlib_world_error_scale 0.6f
// The dot product of the contact normals must fall below this threshold to discard a hidden contact.
#define k_physlib_world_weld_alignment 0.995f

// The library's default distances are in meters. A world unit is 3.048 meters long.
#define k_physlib_world_units_per_meter 0.328f

extern c_physlib_game_world *g_physics_simulation_world;
extern c_physlib_reference_counted *g_physlib_island_listener;
extern c_physlib_reference_counted *g_physlib_overlap_listener;
byte g_physlib_contact_threshold_enabled = 1;
byte g_physlib_island_listener_enabled = 1;
real g_physlib_contact_penetration_limit = -0.00984f; // The library's default of -0.03 meters, in world units.

// Makes room for at least the required number of elements. A list that has to grow at least doubles.
PRIVATE __forceinline void physlib_array_reserve(s_physlib_array *array, long required, long element_size)
{
	long capacity = array->capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < required)
		physlib_array_set_capacity(array, capacity * 2 > required ? capacity * 2 : required, element_size);
}

// Returns true if the entity has a property with this key.
PRIVATE __forceinline bool physlib_entity_has_property(c_physlib_entity_view const *entity, dword key)
{
	for (long property_index = 0; property_index < entity->m_property_count; ++property_index)
		if (entity->m_properties[property_index].key == key)
			return true;
	return false;
}

// Creates the physics world for the loaded BSP and stores it in g_physics_simulation_world.
// The world starts with zero gravity and extends 64 world units past each face of the BSP bounds.
// The game doubles the default solver iteration count. It supplies the contact margin and penetration
// limit in world units and converts the library's contact slide limit and merge distance from meters.
// @retail 0x1c2d40
void physlib_world_create()
{
	c_physlib_bsp_collision_filter *filter = new c_physlib_bsp_collision_filter;
	s_physlib_world_settings settings;
	settings.gravity_vector.m_quad = _mm_setzero_ps();
	s_structure_bsp_tag const *level = g_loaded_level_section;
	s_physlib_vector4 padding;
	padding.set(k_physlib_level_padding, k_physlib_level_padding, k_physlib_level_padding);
	settings.bounds_minimum.set(level->physics_lower.x, level->physics_lower.y, level->physics_lower.z);
	settings.bounds_maximum.set(level->physics_upper.x, level->physics_upper.y, level->physics_upper.z);
	settings.bounds_minimum.m_quad = _mm_sub_ps(settings.bounds_minimum.m_quad, padding.m_quad);
	settings.bounds_maximum.m_quad = _mm_add_ps(settings.bounds_maximum.m_quad, padding.m_quad);
	settings.solver_error_scale = k_physlib_world_error_scale;
	settings.solver_velocity_scale = 1.0f;
	settings.contact_margin = g_physlib_contact_margin;
	settings.penetration_limit = g_physlib_contact_penetration_limit;
	settings.contact_slide_limit *= k_physlib_world_units_per_meter;
	settings.solver_iteration_count = k_physlib_world_solver_iterations;
	settings.contact_merge_distance *= k_physlib_world_units_per_meter;
	settings.weld_alignment_limit = k_physlib_world_weld_alignment;
	// The tag 0x2a is k_physlib_world_allocation_tag in physlib_world.h. That header declares c_physlib_world in full
	// and cannot stand beside the view in physlib_world_view.h.
	c_physlib_world *world = new (physlib_allocate_sized_block((long)sizeof(c_physlib_world), 0x2a))
		c_physlib_world(settings, k_physlib_world_version);
	g_physics_simulation_world = (c_physlib_game_world *)world;

	// The broad phase compares bounding boxes to find possible collisions.
	// Reserve room for 1024 boxes, including the sweep's sentinel box, and for both ends
	// of every box on each axis.
	s_physlib_axis_sweep_arrays *sweep = world->axis_sweep_arrays;
	physlib_array_reserve(&sweep->boxes, k_physlib_world_sweep_boxes, (long)sizeof(s_physlib_sweep_box));
	s_physlib_array *endpoints = sweep->axis_endpoints;
	long axes_left = k_physlib_sweep_axis_count;
	do
	{
		physlib_array_reserve(endpoints, k_physlib_world_axis_endpoints, (long)sizeof(s_physlib_sweep_endpoint));
		++endpoints;
	} while (--axes_left);

	// The world's fixed body belongs to no game object. An absent component index reads as zero.
	// Erase any old value first because entity_property_put leaves an existing key unchanged.
	c_physlib_entity_view *fixed_body =
		(c_physlib_entity_view *)physlib_world_get_fixed_body(g_physics_simulation_world);
	s_physlib_property_word no_component(NONE);
	if (physlib_entity_has_property(fixed_body, PHYSLIB_PROPERTY_COMPONENT_INDEX))
		fixed_body->entity_property_erase(PHYSLIB_PROPERTY_COMPONENT_INDEX);
	fixed_body->entity_property_put(PHYSLIB_PROPERTY_COMPONENT_INDEX, no_component);

	g_physlib_overlap_listener = (c_physlib_reference_counted *)new (
		physlib_allocate_sized_block((long)sizeof(c_physlib_overlap_listener), k_physlib_reference_memory_class))
		c_physlib_overlap_listener((c_physlib_world_destruction_subscription *)g_physics_simulation_world);
	if (g_physlib_contact_threshold_enabled)
	{
		// The component listener's filter decides which body pairs need a search for the time of first contact.
		// The world asks it only about pairs with a contact manager in which at least one body is neither
		// fixed nor keyframed.
		// Passing true registers a listener that flags new contacts for rejection
		// when signed separation falls below the threshold set by the search.
		((c_physlib_world *)g_physics_simulation_world)->physlib_world_set_pair_filter(
			(c_physlib_world_pair_filter *)&((c_physlib_component_listener *)g_physlib_component_listener)->pair_filter);
		((c_physlib_world *)g_physics_simulation_world)->physlib_world_enable_contact_threshold(s_physlib_world_option(true));
	}
	else
		((c_physlib_world *)g_physics_simulation_world)->physlib_world_disable_contact_threshold();

	// Let all 32 collision layers touch each other, then list the pairs that pass through each other.
	// NONE stands for all layers. Each exclusion works both ways. The filter's functions call a layer a group.
	// The low five bits of a body's filter key select its layer.
	// physlib_component_select_collision_layer chooses the layer of a body that comes from a physics model:
	// - Fixed motion selects fixed (1), except for vehicles, which use vehicle (12). A later switch to fixed
	//   motion keeps the layer.
	// - For a crate that is not fixed, the highest body level in the physics model group selects crate_low_level (4)
	//   for levels up to 1, crate_mid_level (3) for 2 to 4 and crate_high_level (5) above 4.
	// - Machines use machine (6), machine_no_level (7) or machine_keyframed (8).
	// - Biped models use biped (9) or biped_depleted (11).
	// - Vehicles use vehicle (12) or vehicle_no_level (14).
	// Flag bit 1 of the first model body then replaces any choice with override (2).
	// Creatures request creature (15) unless physics flag bit 6 selects biped_fallen (10).
	// The unused layer unassigned (13) ignores override, crate_low_level and all three biped layers.
	filter->physlib_mask_filter_enable_groups(NONE, NONE);
	filter->physlib_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_creature);
	filter->physlib_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_biped);
	filter->physlib_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_vehicle);
	filter->physlib_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_unassigned);
	filter->physlib_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_vehicle_no_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_creature, _collision_layer_creature);
	filter->physlib_mask_filter_disable_pair(_collision_layer_creature, _collision_layer_biped);
	// A biped's character body normally uses biped (9), biped_fallen (10) when fallen or
	// biped_depleted (11) when fallen with a frozen ragdoll. A fallen biped that gets no bodies
	// from its physics model uses biped_fallen. Physics flag bit 6 forces biped_fallen in either state.
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen,
		_physlib_collision_layer_biped_fallen);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_biped_depleted);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_biped);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_creature);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_vehicle);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_unassigned);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_crate_low_level);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_crate_mid_level);
	filter->physlib_mask_filter_disable_pair(_physlib_collision_layer_biped_fallen, _collision_layer_vehicle_no_level);
	// The repeated exclusion of biped_fallen (10) and biped_depleted (11) matches the original's code.
	// The earlier call with the two in the other order already cleared both directions.
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _physlib_collision_layer_biped_fallen);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_biped_depleted);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_biped);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_creature);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_vehicle);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_unassigned);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_crate_low_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_crate_mid_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_crate_high_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_vehicle_no_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_machine_keyframed);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_machine);
	filter->physlib_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_machine_no_level);
	// The level uses layer 1. Certain vehicle bodies (14) and machine bodies (7 and 8) ignore it.
	filter->physlib_mask_filter_disable_pair(_collision_layer_vehicle_no_level, _collision_layer_fixed);
	filter->physlib_mask_filter_disable_pair(_collision_layer_machine_keyframed, _collision_layer_machine_keyframed);
	filter->physlib_mask_filter_disable_pair(_collision_layer_machine_keyframed, _collision_layer_fixed);
	filter->physlib_mask_filter_disable_pair(_collision_layer_machine_no_level, _collision_layer_fixed);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_biped_depleted);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _physlib_collision_layer_biped_fallen);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_biped);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_vehicle);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_unassigned);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_crate_mid_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_crate_high_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_crate_low_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_creature);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_machine_keyframed);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_machine);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_machine_no_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_override, _collision_layer_vehicle_no_level);
	filter->physlib_mask_filter_disable_pair(_collision_layer_unassigned, _collision_layer_biped);

	// The world takes a reference to the filter and skips the refresh of existing pairs.
	((c_physlib_world *)g_physics_simulation_world)->physlib_world_set_collision_filter(filter, s_physlib_world_option(false));
	physlib_reference_remove((c_physlib_reference_counted *)filter);
	physlib_register_collision_agents(((c_physlib_world *)g_physics_simulation_world)->dispatcher);
	if (g_physlib_swept_collision_enabled)
		physlib_contact_speed_limiter_create(g_physics_simulation_world);
	if (g_physlib_island_listener_enabled)
	{
		c_physlib_island_listener *island_listener = new c_physlib_island_listener;
		g_physlib_island_listener = (c_physlib_reference_counted *)island_listener;
		((c_physlib_world *)g_physics_simulation_world)->physlib_world_add_island_listener(island_listener);
	}
}
