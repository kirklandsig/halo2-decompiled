// @flags /O2 /arch:SSE /Gr
// The game creates a physics world for the loaded level section, called the BSP, before adding
// the level and object bodies. Start with havok_world_create below the supporting records.
// It sets up collision groups, contact handling and listeners for the world bounds and island activity.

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

// Reference-counted objects keep the block size in their header for the final release.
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

// This view of s_havok_world_settings uses game vectors for the padded level bounds to match the original's code.
#define s_havok_world_creation_settings_view s_havok_world_settings
struct s_havok_world_creation_settings_view
{
	hkVector4 gravity_vector;
	byte unknown10[0x10];
	hkVector4 bounds_minimum;
	hkVector4 bounds_maximum;
	long grid_subdivision_count;
	real solver_error_scale;
	real solver_velocity_scale;
	long solver_iteration_count;
	long unknown50;
	real penetration_limit;
	byte unknown58[8];
	real contact_margin;
	long unknown64;
	real contact_merge_distance;
	real contact_slide_limit;
	long weld_plane_tolerance;
	real weld_alignment_limit;
	byte unknown78[0x18];

	s_havok_world_creation_settings_view();
};
#undef s_havok_world_creation_settings_view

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
	c_havok_overlap_listener_storage_view(c_havok_boundary_world_view *owner_world);

	byte unknown00[0x14];
};
#undef c_havok_overlap_listener_storage_view

// The lists of c_havok_axis_sweep in havok_axis_sweep.h, which finds bodies whose bounding boxes overlap.
// The two sizes in bytes are those of s_havok_sweep_box and s_havok_sweep_endpoint.
#define k_havok_sweep_box_size 0x10
#define k_havok_sweep_endpoint_size 4
struct s_havok_axis_sweep_arrays
{
 byte unknown00[0x40];
 s_havok_array boxes;
 s_havok_array axis_endpoints[3];
};

// The offset of c_havok_component_listener::pair_filter, which havok_component_listener.h checks.
#define k_component_listener_pair_filter_offset 0x1c

// The library's default distances are in metres. A world unit is 3.048 metres long.
#define k_havok_world_units_per_meter 0.328f

extern hkWorld *g_physics_simulation_world;
extern c_havok_reference_counted *g_havok_island_listener;
extern c_havok_reference_counted *g_havok_overlap_listener;
byte g_havok_contact_threshold_enabled = 1;
byte g_havok_island_listener_enabled = 1;
real g_havok_contact_penetration_limit = -0.00984f; // The library's default of 0.03 metres, in world units.

PRIVATE __forceinline void havok_array_reserve(s_havok_array *array, long required, long element_size)
{
 long capacity = array->capacity_and_flags & k_havok_array_capacity_mask;
 if (capacity < required)
  havok_array_set_capacity(array, capacity * 2 > required ? capacity * 2 : required, element_size);
}

PRIVATE __forceinline bool havok_entity_has_property(hkEntity const *entity, dword key)
{
 for (long property_index = 0; property_index < entity->m_property_count; ++property_index)
  if (entity->m_properties[property_index].key == key)
   return true;
 return false;
}

// Creates the physics world for the loaded BSP and stores it in g_physics_simulation_world.
// The world starts with zero gravity and extends 64 world units past each face of the BSP bounds.
// The game doubles the default solver iteration count and converts the contact distances to world units.
// @retail 0x1c2d40
void havok_world_create()
{
 c_havok_bsp_collision_filter *filter = new c_havok_bsp_collision_filter;
 s_havok_world_settings settings;
 settings.gravity_vector.m_quad = _mm_setzero_ps();
 s_structure_bsp_tag const *level = g_loaded_level_section;
 hkVector4 padding;
 padding.set(64.0f, 64.0f, 64.0f);
 settings.bounds_minimum.set(level->physics_lower.x, level->physics_lower.y, level->physics_lower.z);
 settings.bounds_maximum.set(level->physics_upper.x, level->physics_upper.y, level->physics_upper.z);
 settings.bounds_minimum.m_quad = _mm_sub_ps(settings.bounds_minimum.m_quad, padding.m_quad);
 settings.bounds_maximum.m_quad = _mm_add_ps(settings.bounds_maximum.m_quad, padding.m_quad);
 settings.solver_error_scale = 0.6f;
 settings.solver_velocity_scale = 1.0f;
 settings.contact_margin = g_havok_contact_margin;
 settings.penetration_limit = g_havok_contact_penetration_limit;
 settings.contact_slide_limit *= k_havok_world_units_per_meter;
 settings.solver_iteration_count = 8;
 settings.contact_merge_distance *= k_havok_world_units_per_meter;
 settings.weld_alignment_limit = 0.995f;
 // The tag 0x2a is k_havok_world_allocation_tag in havok_world.h. That header declares c_havok_world in full
 // and cannot stand beside the view in havok_world_view.h.
 c_havok_world *world = new (havok_allocate_sized_block((long)sizeof(c_havok_world), 0x2a))
  c_havok_world(settings, k_havok_world_version);
 g_physics_simulation_world = (hkWorld *)world;
 // The broad phase gets room for 1024 boxes, including the sweep's sentinel box, and on each axis for
 // the two ends of every box.
 s_havok_axis_sweep_arrays *sweep = world->axis_sweep_arrays;
 havok_array_reserve(&sweep->boxes, 0x400, k_havok_sweep_box_size);
 s_havok_array *endpoints = sweep->axis_endpoints;
 long axes_left = 3;
 do
 {
  havok_array_reserve(endpoints, 0x800, k_havok_sweep_endpoint_size);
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
  c_havok_overlap_listener((c_havok_boundary_world_view *)g_physics_simulation_world);
 if (g_havok_contact_threshold_enabled)
 {
  // The component listener decides which pairs need a search for the time of first contact.
  // The world takes the small filter object inside the listener, which passes each question on to it.
  ((c_havok_world *)g_physics_simulation_world)->havok_world_set_pair_filter(
   g_havok_component_listener + k_component_listener_pair_filter_offset);
  ((c_havok_world *)g_physics_simulation_world)->havok_world_enable_contact_threshold(s_havok_world_option(true));
 }
 else
  ((c_havok_world *)g_physics_simulation_world)->havok_world_disable_contact_threshold();

 // The low five bits of a body's filter key select its collision layer. NONE enables all
 // 32 layers here. Each exclusion disables a pair of layers in both directions.
 // Movable crates use layer 4 for body levels up to 1, 3 for levels 2 to 4 and 5 for higher levels.
 // Fixed crates use layer 1. Layer 2 overrides the normal layer. Creatures use layer 15.
 // Machines use layers 6 to 8, bipeds 9 to 11 and vehicles 12 or 14.
 // Layer 13 ignores layers 2 and 4 and all three biped layers, but nothing in the source puts a body on it.
 // physics_model_body_assembly.h has names for most of the layers.
 filter->havok_mask_filter_enable_groups(NONE, NONE);
 filter->havok_mask_filter_disable_pair(4, 15);
 filter->havok_mask_filter_disable_pair(4, 9);
 filter->havok_mask_filter_disable_pair(4, 12);
 filter->havok_mask_filter_disable_pair(4, 13);
 filter->havok_mask_filter_disable_pair(4, 14);
 filter->havok_mask_filter_disable_pair(15, 15);
 filter->havok_mask_filter_disable_pair(15, 9);
 // A biped with a single body normally uses layer 9 while alive, 10 when fallen
 // and 11 when its ragdoll is at rest.
 filter->havok_mask_filter_disable_pair(10, 10);
 filter->havok_mask_filter_disable_pair(10, 11);
 filter->havok_mask_filter_disable_pair(10, 9);
 filter->havok_mask_filter_disable_pair(10, 15);
 filter->havok_mask_filter_disable_pair(10, 12);
 filter->havok_mask_filter_disable_pair(10, 13);
 filter->havok_mask_filter_disable_pair(10, 4);
 filter->havok_mask_filter_disable_pair(10, 3);
 filter->havok_mask_filter_disable_pair(10, 14);
 // The repeated exclusion of groups 10 and 11 matches the original's code. The earlier (10, 11) call already cleared
 // both directions.
 filter->havok_mask_filter_disable_pair(11, 10);
 filter->havok_mask_filter_disable_pair(11, 11);
 filter->havok_mask_filter_disable_pair(11, 9);
 filter->havok_mask_filter_disable_pair(11, 15);
 filter->havok_mask_filter_disable_pair(11, 12);
 filter->havok_mask_filter_disable_pair(11, 13);
 filter->havok_mask_filter_disable_pair(11, 4);
 filter->havok_mask_filter_disable_pair(11, 3);
 filter->havok_mask_filter_disable_pair(11, 5);
 filter->havok_mask_filter_disable_pair(11, 14);
 filter->havok_mask_filter_disable_pair(11, 8);
 filter->havok_mask_filter_disable_pair(11, 6);
 filter->havok_mask_filter_disable_pair(11, 7);
 // The level uses layer 1. Certain vehicle bodies (14) and machine bodies (7 and 8) ignore it.
 filter->havok_mask_filter_disable_pair(14, 1);
 filter->havok_mask_filter_disable_pair(8, 8);
 filter->havok_mask_filter_disable_pair(8, 1);
 filter->havok_mask_filter_disable_pair(7, 1);
 filter->havok_mask_filter_disable_pair(2, 11);
 filter->havok_mask_filter_disable_pair(2, 10);
 filter->havok_mask_filter_disable_pair(2, 9);
 filter->havok_mask_filter_disable_pair(2, 12);
 filter->havok_mask_filter_disable_pair(2, 13);
 filter->havok_mask_filter_disable_pair(2, 3);
 filter->havok_mask_filter_disable_pair(2, 5);
 filter->havok_mask_filter_disable_pair(2, 4);
 filter->havok_mask_filter_disable_pair(2, 15);
 filter->havok_mask_filter_disable_pair(2, 8);
 filter->havok_mask_filter_disable_pair(2, 6);
 filter->havok_mask_filter_disable_pair(2, 7);
 filter->havok_mask_filter_disable_pair(2, 14);
 filter->havok_mask_filter_disable_pair(13, 9);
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
