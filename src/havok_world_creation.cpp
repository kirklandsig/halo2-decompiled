#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_reference.h"
#include <new>
// @flags /O2 /arch:SSE /Gr

class c_havok_world_allocator
{
public:
 virtual void havok_allocate_sized_block() = 0;
 virtual void havok_array_reserve() = 0;
 virtual void havok_entity_has_property() = 0;
 virtual void function_1c2d44() = 0;
 virtual void *function_1c2d45(long arg_0, long arg_1) = 0;
};

PRIVATE __forceinline void *havok_allocate_sized_block(long arg_0, long arg_1)
{
 void *local_0 = ((c_havok_world_allocator *)g_havok_memory_allocator)->function_1c2d45(arg_0, arg_1);
 ((c_havok_reference_counted *)local_0)->allocation_size = (word)arg_0;
 return local_0;
}

#include "contact_rule_filter.h"

inline void *c_havok_bsp_collision_filter::operator new(size_t size)
{
 return havok_allocate_sized_block(size, 0x22);
}

struct s_havok_world_settings
{
 hkVector4 gravity_vector;
 byte field_10[0x10];
 hkVector4 bounds_minimum;
 hkVector4 bounds_maximum;
 long field_40;
 real solver_error_scale;
 real solver_velocity_scale;
 long solver_iteration_count;
 long field_50;
 real penetration_limit;
 byte field_58[8];
 real contact_margin;
 long field_64;
 real contact_merge_distance;
 real contact_slide_limit;
 long field_70;
 real weld_alignment_limit;
 byte field_78[0x18];
 s_havok_world_settings();
};
struct s_havok_world_option
{
 byte is_enabled;
 s_havok_world_option(bool arg_0) : is_enabled(arg_0) {}
 s_havok_world_option(s_havok_world_option const &arg_0) : is_enabled(arg_0.is_enabled) {}
};
struct s_havok_axis_sweep_arrays
{
 byte field_0[0x40];
 s_havok_array boxes;
 s_havok_array axis_endpoints[3];
};
struct s_havok_collision_dispatcher;
void havok_register_collision_agents(s_havok_collision_dispatcher *arg_0);
struct s_havok_island_collision_view;
class c_havok_island_listener
{
public:
 virtual ~c_havok_island_listener();
 virtual void slot1(s_havok_island_collision_view *group);
 virtual void slot2(s_havok_island_collision_view *group);
};
class c_havok_world
{
public:
 c_havok_world(s_havok_world_settings const &arg_0, long arg_1);
 void havok_world_set_pair_filter(byte *arg_0);
 void havok_world_enable_contact_threshold(s_havok_world_option arg_0);
 void havok_world_disable_contact_threshold();
 void havok_world_set_collision_filter(c_havok_collision_group_filter *arg_0, s_havok_world_option arg_1);
 void havok_world_add_island_listener(c_havok_island_listener *arg_0);
 byte field_0[0xc4];
 s_havok_axis_sweep_arrays *axis_sweep_arrays;
 s_havok_collision_dispatcher *collision_dispatcher;
 byte field_cc[0x260 - 0xcc];
};
class c_havok_boundary_world_view;
class c_havok_overlap_listener
{
public:
 c_havok_overlap_listener(c_havok_boundary_world_view *arg_0);
 byte field_0[0x14];
};
extern hkWorld *g_physics_simulation_world;
extern c_havok_reference_counted *g_havok_island_listener;
extern c_havok_reference_counted *g_havok_overlap_listener;
extern byte *g_havok_component_listener;
extern byte g_havok_swept_collision_enabled;
extern real g_havok_contact_margin;
byte g_havok_contact_threshold_enabled = 1;
byte g_havok_island_listener_enabled = 1;
real g_havok_contact_penetration_limit = -0.009840000420808792f;
byte *__fastcall havok_world_get_fixed_body(hkWorld *world);
void __cdecl havok_array_set_capacity(void *array, long capacity, long element_size);
void __cdecl havok_contact_speed_limiter_create(hkWorld *arg_0);

PRIVATE __forceinline void havok_array_reserve(s_havok_array *arg_0, long arg_1, long arg_2)
{
 long local_0 = arg_0->capacity_and_flags & 0x7fffffff;
 if (local_0 < arg_1)
  havok_array_set_capacity(arg_0, local_0 * 2 > arg_1 ? local_0 * 2 : arg_1, arg_2);
}

PRIVATE __forceinline bool havok_entity_has_property(hkEntity const *arg_0, dword arg_1)
{
 for (long local_0 = 0; local_0 < arg_0->m_property_count; ++local_0)
  if (arg_0->m_properties[local_0].m_key == arg_1)
   return true;
 return false;
}

// Creates a world around the BSP and installs its collision filters, dispatch routines and listeners.
// @retail 0x1c2d40
void havok_world_create()
{
 c_havok_bsp_collision_filter *local_0 = new c_havok_bsp_collision_filter;
 s_havok_world_settings local_1;
 local_1.gravity_vector.m_quad = _mm_setzero_ps();
 real const *local_2 = (real const *)((byte *)g_loaded_level_section + 0x1ec);
 hkVector4 local_3;
 local_3.set(64.0f, 64.0f, 64.0f);
 local_1.bounds_minimum.set(local_2[0], local_2[1], local_2[2]);
 local_1.bounds_maximum.set(local_2[3], local_2[4], local_2[5]);
 local_1.bounds_minimum.m_quad = _mm_sub_ps(local_1.bounds_minimum.m_quad, local_3.m_quad);
 local_1.bounds_maximum.m_quad = _mm_add_ps(local_1.bounds_maximum.m_quad, local_3.m_quad);
 local_1.solver_error_scale = 0.6f;
 local_1.solver_velocity_scale = 1.0f;
 local_1.contact_margin = g_havok_contact_margin;
 local_1.penetration_limit = g_havok_contact_penetration_limit;
 local_1.contact_slide_limit *= 0.328f;
 local_1.solver_iteration_count = 8;
 local_1.contact_merge_distance *= 0.328f;
 local_1.weld_alignment_limit = 0.995f;
 c_havok_world *local_4 = new (havok_allocate_sized_block(0x260, 0x2a)) c_havok_world(local_1, 0x4f4c);
 g_physics_simulation_world = (hkWorld *)local_4;
 s_havok_axis_sweep_arrays *local_5 = local_4->axis_sweep_arrays;
 havok_array_reserve(&local_5->boxes, 0x400, 0x10);
 s_havok_array *local_6 = local_5->axis_endpoints;
 long local_7 = 3;
 do
 {
  havok_array_reserve(local_6, 0x800, 4);
  ++local_6;
 } while (--local_7);
 hkEntity *local_8 = (hkEntity *)havok_world_get_fixed_body(g_physics_simulation_world);
 s_havok_property_word local_9(NONE);
 if (havok_entity_has_property(local_8, 0x2001))
  local_8->entity_property_erase(0x2001);
 local_8->entity_property_put(0x2001, local_9);
 g_havok_overlap_listener = (c_havok_reference_counted *)new (havok_allocate_sized_block(0x14, 0x10)) c_havok_overlap_listener((c_havok_boundary_world_view *)g_physics_simulation_world);
 if (g_havok_contact_threshold_enabled)
 {
  ((c_havok_world *)g_physics_simulation_world)->havok_world_set_pair_filter(g_havok_component_listener + 0x1c);
  ((c_havok_world *)g_physics_simulation_world)->havok_world_enable_contact_threshold(s_havok_world_option(true));
 }
 else
  ((c_havok_world *)g_physics_simulation_world)->havok_world_disable_contact_threshold();
 local_0->havok_mask_filter_enable_groups(NONE, NONE);
 local_0->havok_mask_filter_disable_pair(4, 15);
 local_0->havok_mask_filter_disable_pair(4, 9);
 local_0->havok_mask_filter_disable_pair(4, 12);
 local_0->havok_mask_filter_disable_pair(4, 13);
 local_0->havok_mask_filter_disable_pair(4, 14);
 local_0->havok_mask_filter_disable_pair(15, 15);
 local_0->havok_mask_filter_disable_pair(15, 9);
 local_0->havok_mask_filter_disable_pair(10, 10);
 local_0->havok_mask_filter_disable_pair(10, 11);
 local_0->havok_mask_filter_disable_pair(10, 9);
 local_0->havok_mask_filter_disable_pair(10, 15);
 local_0->havok_mask_filter_disable_pair(10, 12);
 local_0->havok_mask_filter_disable_pair(10, 13);
 local_0->havok_mask_filter_disable_pair(10, 4);
 local_0->havok_mask_filter_disable_pair(10, 3);
 local_0->havok_mask_filter_disable_pair(10, 14);
 local_0->havok_mask_filter_disable_pair(11, 10);
 local_0->havok_mask_filter_disable_pair(11, 11);
 local_0->havok_mask_filter_disable_pair(11, 9);
 local_0->havok_mask_filter_disable_pair(11, 15);
 local_0->havok_mask_filter_disable_pair(11, 12);
 local_0->havok_mask_filter_disable_pair(11, 13);
 local_0->havok_mask_filter_disable_pair(11, 4);
 local_0->havok_mask_filter_disable_pair(11, 3);
 local_0->havok_mask_filter_disable_pair(11, 5);
 local_0->havok_mask_filter_disable_pair(11, 14);
 local_0->havok_mask_filter_disable_pair(11, 8);
 local_0->havok_mask_filter_disable_pair(11, 6);
 local_0->havok_mask_filter_disable_pair(11, 7);
 local_0->havok_mask_filter_disable_pair(14, 1);
 local_0->havok_mask_filter_disable_pair(8, 8);
 local_0->havok_mask_filter_disable_pair(8, 1);
 local_0->havok_mask_filter_disable_pair(7, 1);
 local_0->havok_mask_filter_disable_pair(2, 11);
 local_0->havok_mask_filter_disable_pair(2, 10);
 local_0->havok_mask_filter_disable_pair(2, 9);
 local_0->havok_mask_filter_disable_pair(2, 12);
 local_0->havok_mask_filter_disable_pair(2, 13);
 local_0->havok_mask_filter_disable_pair(2, 3);
 local_0->havok_mask_filter_disable_pair(2, 5);
 local_0->havok_mask_filter_disable_pair(2, 4);
 local_0->havok_mask_filter_disable_pair(2, 15);
 local_0->havok_mask_filter_disable_pair(2, 8);
 local_0->havok_mask_filter_disable_pair(2, 6);
 local_0->havok_mask_filter_disable_pair(2, 7);
 local_0->havok_mask_filter_disable_pair(2, 14);
 local_0->havok_mask_filter_disable_pair(13, 9);
 ((c_havok_world *)g_physics_simulation_world)->havok_world_set_collision_filter(local_0, s_havok_world_option(false));
 havok_reference_remove((c_havok_reference_counted *)local_0);
 havok_register_collision_agents(((c_havok_world *)g_physics_simulation_world)->collision_dispatcher);
 if (g_havok_swept_collision_enabled)
  havok_contact_speed_limiter_create(g_physics_simulation_world);
 if (g_havok_island_listener_enabled)
 {
  c_havok_island_listener *local_10 = new c_havok_island_listener;
  g_havok_island_listener = (c_havok_reference_counted *)local_10;
  ((c_havok_world *)g_physics_simulation_world)->havok_world_add_island_listener(local_10);
 }
}
