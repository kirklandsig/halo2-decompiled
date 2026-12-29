// @flags /O2 /arch:SSE /Gr
// havok_world_create creates the physics world for the loaded level section (BSP)
// before the game adds bodies. It chooses which collision layers can touch and sets up contact handling,
// a world bounds listener and an optional island activity listener.
// Bodies on a simulation island wake and sleep together.

#include "havok_world_factory.h"
#include "havok_world_view.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_reference.h"
#include "physics_allocator.h"
#include <new>
#include "havok_world_creation.h"
#include "havok_collision_dispatch.h"
#include "havok_component_insertion.h"
#include "impacts.h"
#include "havok_world_body_access.h"
#include "havok_collision_listeners.h"
#include "havok_growable_array.h"
#include "havok_contact_speed_limiter.h"
#include "havok_component_listener.h"
#include "havok_axis_sweep.h"
#include "havok_component_body_creation.h"
#include "physics_model_body_assembly.h"

// Allocates and returns a block for a reference-counted object.
// It stores the block size in the object's header for the final release.
PRIVATE __forceinline void *havok_allocate_sized_block(long size, long tag)
{
	void *block = ((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(size, tag);
	((c_havok_reference_counted *)block)->allocation_size = (word)size;
	return block;
}

#include "contact_rule_filter.h"

inline void *c_havok_bsp_collision_filter::operator new(size_t size)
{
	return havok_allocate_sized_block(size, k_havok_collision_allocation_tag);
}

// This view of s_havok_world_settings uses game vectors for the gravity and the padded level bounds
// to match the original's code. havok_world_settings.h explains the settings.
#define s_havok_world_creation_settings_view s_havok_world_settings
struct s_havok_world_creation_settings_view
{
	hkVector4 gravity_vector;
	bool uses_separate_islands;
	byte unknown11[3];
	long pair_capacity;
	byte unknown18[8];
	hkVector4 bounds_minimum;
	hkVector4 bounds_maximum;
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

	s_havok_world_creation_settings_view();
};
#undef s_havok_world_creation_settings_view
CHECK_OFFSET(s_havok_world_settings, uses_contact_threshold, 0x50);
CHECK_OFFSET(s_havok_world_settings, can_cache_separation, 0x64);
CHECK_OFFSET(s_havok_world_settings, weld_plane_tolerance, 0x70);
CHECK_SIZE(s_havok_world_settings, 0x90);

// This view of s_havok_world_option has the constructor from a bool and the copy constructor to match the
// original's code.
#define s_havok_world_option_bool_view s_havok_world_option
struct s_havok_world_option_bool_view
{
	byte is_enabled;

	s_havok_world_option_bool_view(bool enabled) : is_enabled(enabled) {}
	s_havok_world_option_bool_view(s_havok_world_option_bool_view const &other) : is_enabled(other.is_enabled) {}
};
#undef s_havok_world_option_bool_view

// This view of c_havok_overlap_listener is plain storage for construction in place, to match the original's code.
#define c_havok_overlap_listener_storage_view c_havok_overlap_listener
class c_havok_overlap_listener_storage_view
{
public:
	c_havok_overlap_listener_storage_view(c_havok_world_destruction_subscription *owner_world);

	byte listener_storage[0x14];
};
#undef c_havok_overlap_listener_storage_view

// The start of c_havok_axis_sweep in havok_axis_sweep.h, which finds bodies whose bounding boxes overlap.
// The three vectors convert world positions to the sweep's own coordinates.
struct s_havok_axis_sweep_arrays
{
	byte header[0x10];
	real lower_offset[k_havok_sweep_vector_size];
	real upper_offset[k_havok_sweep_vector_size];
	real scale[k_havok_sweep_vector_size];
	s_havok_array boxes;
	s_havok_array axis_endpoints[k_havok_sweep_axis_count];
};
CHECK_OFFSET(s_havok_axis_sweep_arrays, boxes, 0x40);

enum
{
	_collision_layer_unassigned = 13,
	k_havok_world_sweep_boxes = 0x400,
	k_havok_world_axis_endpoints = 0x800,
	k_havok_world_solver_iterations = 8
};

#define k_havok_level_padding 64.0f
#define k_havok_world_error_scale 0.6f
// The dot product of the contact normals must reach this threshold to discard a hidden contact.
#define k_havok_world_weld_alignment 0.995f

// The library's default distances are in metres. A world unit is 3.048 metres long.
#define k_havok_world_units_per_meter 0.328f

extern hkWorld *g_physics_simulation_world;
extern c_havok_reference_counted *g_havok_island_listener;
extern c_havok_reference_counted *g_havok_overlap_listener;
byte g_havok_contact_threshold_enabled = 1;
byte g_havok_island_listener_enabled = 1;
real g_havok_contact_penetration_limit = -0.00984f; // The library's default of -0.03 meters, in world units.

// Makes room for at least the required number of elements. A list that has to grow at least doubles.
PRIVATE __forceinline void havok_array_reserve(s_havok_array *array, long required, long element_size)
{
	long capacity = array->capacity_and_flags & k_havok_array_capacity_mask;
	if (capacity < required)
		havok_array_set_capacity(array, capacity * 2 > required ? capacity * 2 : required, element_size);
}

// Returns true if the entity has a property with this key.
PRIVATE __forceinline bool havok_entity_has_property(hkEntity const *entity, dword key)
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
void havok_world_create()
{
	c_havok_bsp_collision_filter *filter = new c_havok_bsp_collision_filter;
	s_havok_world_settings settings;
	settings.gravity_vector.m_quad = _mm_setzero_ps();
	s_structure_bsp_tag const *level = g_loaded_level_section;
	hkVector4 padding;
	padding.set(k_havok_level_padding, k_havok_level_padding, k_havok_level_padding);
	settings.bounds_minimum.set(level->physics_lower.x, level->physics_lower.y, level->physics_lower.z);
	settings.bounds_maximum.set(level->physics_upper.x, level->physics_upper.y, level->physics_upper.z);
	settings.bounds_minimum.m_quad = _mm_sub_ps(settings.bounds_minimum.m_quad, padding.m_quad);
	settings.bounds_maximum.m_quad = _mm_add_ps(settings.bounds_maximum.m_quad, padding.m_quad);
	settings.solver_error_scale = k_havok_world_error_scale;
	settings.solver_velocity_scale = 1.0f;
	settings.contact_margin = g_havok_contact_margin;
	settings.penetration_limit = g_havok_contact_penetration_limit;
	settings.contact_slide_limit *= k_havok_world_units_per_meter;
	settings.solver_iteration_count = k_havok_world_solver_iterations;
	settings.contact_merge_distance *= k_havok_world_units_per_meter;
	settings.weld_alignment_limit = k_havok_world_weld_alignment;
	// The tag 0x2a is k_havok_world_allocation_tag in havok_world.h. That header declares c_havok_world in full
	// and cannot stand beside the view in havok_world_view.h.
	c_havok_world *world = new (havok_allocate_sized_block((long)sizeof(c_havok_world), 0x2a))
		c_havok_world(settings, k_havok_world_version);
	g_physics_simulation_world = (hkWorld *)world;

	// The broad phase compares bounding boxes to find possible collisions.
	// Reserve room for 1024 boxes, including the sweep's sentinel box, and for both ends
	// of every box on each axis.
	s_havok_axis_sweep_arrays *sweep = world->axis_sweep_arrays;
	havok_array_reserve(&sweep->boxes, k_havok_world_sweep_boxes, (long)sizeof(s_havok_sweep_box));
	s_havok_array *endpoints = sweep->axis_endpoints;
	long axes_left = k_havok_sweep_axis_count;
	do
	{
		havok_array_reserve(endpoints, k_havok_world_axis_endpoints, (long)sizeof(s_havok_sweep_endpoint));
		++endpoints;
	} while (--axes_left);

	// The world's fixed body belongs to no game object. An absent component index reads as zero.
	// Erase any old value first because entity_property_put leaves an existing key unchanged.
	hkEntity *fixed_body = (hkEntity *)havok_world_get_fixed_body(g_physics_simulation_world);
	s_havok_property_word no_component(NONE);
	if (havok_entity_has_property(fixed_body, HAVOK_PROPERTY_COMPONENT_INDEX))
		fixed_body->entity_property_erase(HAVOK_PROPERTY_COMPONENT_INDEX);
	fixed_body->entity_property_put(HAVOK_PROPERTY_COMPONENT_INDEX, no_component);

	g_havok_overlap_listener = (c_havok_reference_counted *)new (
		havok_allocate_sized_block((long)sizeof(c_havok_overlap_listener), k_havok_reference_memory_class))
		c_havok_overlap_listener((c_havok_world_destruction_subscription *)g_physics_simulation_world);
	if (g_havok_contact_threshold_enabled)
	{
		// The component listener's filter decides which body pairs need a search for the time of first contact.
		// The world asks it only about pairs with a contact manager in which at least one body is neither
		// fixed nor keyframed.
		// Passing true registers a listener that flags new contacts for rejection
		// when signed separation falls below the threshold set by the search.
		((c_havok_world *)g_physics_simulation_world)->havok_world_set_pair_filter(
			(c_havok_world_pair_filter *)&((c_havok_component_listener *)g_havok_component_listener)->pair_filter);
		((c_havok_world *)g_physics_simulation_world)->havok_world_enable_contact_threshold(s_havok_world_option(true));
	}
	else
		((c_havok_world *)g_physics_simulation_world)->havok_world_disable_contact_threshold();

	// Let all 32 collision layers touch each other, then list the pairs that pass through each other.
	// NONE stands for all layers. Each exclusion works both ways. The filter's functions call a layer a group.
	// The low five bits of a body's filter key select its layer.
	// havok_component_select_collision_layer chooses the layer of a body that comes from a physics model:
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
	filter->havok_mask_filter_enable_groups(NONE, NONE);
	filter->havok_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_creature);
	filter->havok_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_biped);
	filter->havok_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_vehicle);
	filter->havok_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_unassigned);
	filter->havok_mask_filter_disable_pair(_collision_layer_crate_low_level, _collision_layer_vehicle_no_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_creature, _collision_layer_creature);
	filter->havok_mask_filter_disable_pair(_collision_layer_creature, _collision_layer_biped);
	// A biped's character body normally uses biped (9), biped_fallen (10) in ragdoll physics or
	// biped_depleted (11) when frozen. An empty physics model or physics flag bit 6 selects biped_fallen.
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _havok_collision_layer_biped_fallen);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_biped_depleted);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_biped);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_creature);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_vehicle);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_unassigned);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_crate_low_level);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_crate_mid_level);
	filter->havok_mask_filter_disable_pair(_havok_collision_layer_biped_fallen, _collision_layer_vehicle_no_level);
	// The repeated exclusion of biped_fallen (10) and biped_depleted (11) matches the original's code.
	// The earlier call with the two in the other order already cleared both directions.
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _havok_collision_layer_biped_fallen);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_biped_depleted);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_biped);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_creature);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_vehicle);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_unassigned);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_crate_low_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_crate_mid_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_crate_high_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_vehicle_no_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_machine_keyframed);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_machine);
	filter->havok_mask_filter_disable_pair(_collision_layer_biped_depleted, _collision_layer_machine_no_level);
	// The level uses layer 1. Certain vehicle bodies (14) and machine bodies (7 and 8) ignore it.
	filter->havok_mask_filter_disable_pair(_collision_layer_vehicle_no_level, _collision_layer_fixed);
	filter->havok_mask_filter_disable_pair(_collision_layer_machine_keyframed, _collision_layer_machine_keyframed);
	filter->havok_mask_filter_disable_pair(_collision_layer_machine_keyframed, _collision_layer_fixed);
	filter->havok_mask_filter_disable_pair(_collision_layer_machine_no_level, _collision_layer_fixed);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_biped_depleted);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _havok_collision_layer_biped_fallen);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_biped);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_vehicle);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_unassigned);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_crate_mid_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_crate_high_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_crate_low_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_creature);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_machine_keyframed);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_machine);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_machine_no_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_override, _collision_layer_vehicle_no_level);
	filter->havok_mask_filter_disable_pair(_collision_layer_unassigned, _collision_layer_biped);

	// The world takes a reference to the filter and skips the refresh of existing pairs.
	((c_havok_world *)g_physics_simulation_world)->havok_world_set_collision_filter(filter, s_havok_world_option(false));
	havok_reference_remove((c_havok_reference_counted *)filter);
	havok_register_collision_agents(((c_havok_world *)g_physics_simulation_world)->dispatcher);
	if (g_havok_swept_collision_enabled)
		havok_contact_speed_limiter_create(g_physics_simulation_world);
	if (g_havok_island_listener_enabled)
	{
		c_havok_island_listener *island_listener = new c_havok_island_listener;
		g_havok_island_listener = (c_havok_reference_counted *)island_listener;
		((c_havok_world *)g_physics_simulation_world)->havok_world_add_island_listener(island_listener);
	}
}
