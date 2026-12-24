// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "havok_component_query_volumes.h"
#include "havok_bsp_surface_keys.h"
#include <float.h>
#include <xmmintrin.h>

struct s_batch_contact;
class c_query_collector
{
public:
 virtual ~c_query_collector() {}
 virtual void collect(s_batch_contact const *) = 0;
 static void operator delete(void *block)
 {
  g_havok_memory_allocator->allocate((long)block, 8, 0x1a);
 }
 real maximum;
};
struct s_query_collector_entries
{
 void *data;
 long count;
 dword capacity_and_flags;
 ~s_query_collector_entries()
 {
  if (!(capacity_and_flags & 0x80000000))
   g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * 0x30, 0x12);
 }
};
struct s_havok_found_contact;
class c_havok_contact_array_writer
{
public:
 void havok_contact_array_append(s_havok_found_contact const *source);
};

class c_query_array_collector : public c_query_collector
{
public:
 virtual ~c_query_array_collector();
 /* retail table 0x453b90 slot 1 (havok_contact_array_append): the contact appended to
    the array at +0x10; empty, every query here found nothing (havok_component_find_closest_point
    gave explosions no closest point, so their damage fell off as if
    from far away) */
 virtual void collect(s_batch_contact const *contact)
 {
  ((c_havok_contact_array_writer *)this)->havok_contact_array_append((s_havok_found_contact const *)contact);
 }
 byte unknown08[8];
 s_query_collector_entries entries;
};
class c_havok_sphere_shape : public c_a
{
public:
 c_havok_sphere_shape(real arg_0);
 long field_8;
 real field_c;
};
class c_havok_query_shape_view
{
public:
 virtual void function_0() {}
 virtual void function_1() {}
 virtual void function_2() {}
 virtual void function_3() {}
 virtual void function_4() {}
 virtual long function_5() { return 0; }
};
struct s_havok_query_body_view
{
 byte field_0[0xc];
 c_havok_query_shape_view *collision_shape;
 byte field_10[0x30];
 byte is_immovable;
};
struct s_havok_query_body_entry
{
 byte field_0[0x40];
 s_havok_query_body_view *rigid_body;
 byte field_44[0x1c];
};
struct s_havok_query_component_view
{
 long field_0;
 struct { dword field_0 : 5; dword is_in_world : 1; } flags;
 byte field_8[0x68];
 s_havok_query_body_entry *rigid_bodies;
 long rigid_body_count;
 byte field_78[0x28];
};
struct s_havok_distance_context;
typedef void (__cdecl *t_havok_shape_distance_query)(void const *, void const *, s_havok_distance_context *, c_query_collector *);
struct s_havok_distance_dispatch
{
 byte field_0[0x218c];
 t_havok_shape_distance_query closest_point_queries[32][32];
};
struct __declspec(align(16)) s_havok_distance_context
{
 s_havok_distance_dispatch *dispatcher;
 long field_4;
 real tolerance;
 long field_c;
};
struct s_havok_query_world_view
{
 byte field_0[0xcc];
 s_havok_distance_context *collision_settings;
};
struct s_havok_distance_contact
{
 __m128 position;
 __m128 normal;
 __m128 field_20;
};
class hkWorld;
extern hkWorld *g_physics_simulation_world;

struct s_havok_distance_collector
{
 c_query_array_collector collector;
 s_havok_distance_contact inline_contacts[8];
};

// Returns the nearest point and normal found by testing a small sphere against all nonfixed bodies.
// @retail 0x183910
bool havok_component_find_closest_point(long arg_0, point3f const *arg_1, point3f *arg_2, vector3f *arg_3)
{
 s_havok_distance_context *p = ((s_havok_query_world_view *)g_physics_simulation_world)->collision_settings;
 s_havok_distance_context local_0 = *p;
 s_havok_query_component_view *local_1 = &((s_havok_query_component_view *)g_havok_components->data)[arg_0 & 0xffff];
 bool local_2 = false;
 if (TEST_FIELD_BIT(local_1->flags.is_in_world))
 {
  _control87(0x9001f, 0x8001f);
  _mm_setcsr(_mm_getcsr() | 0x1f80);
  c_havok_sphere_shape local_3(0.05f);
  c_contact_query_transform_info local_4;
  local_4.transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
  local_4.transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
  local_4.transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
  local_4.transform.m_rotation.m_col0.m_quad.m128_f32[0] = 1.0f;
  local_4.transform.m_rotation.m_col1.m_quad.m128_f32[1] = 1.0f;
  local_4.transform.m_rotation.m_col2.m_quad.m128_f32[2] = 1.0f;
  local_4.transform.m_translation.m_quad.m128_f32[0] = arg_1->x;
  local_4.transform.m_translation.m_quad.m128_f32[1] = arg_1->y;
  local_4.transform.m_translation.m_quad.m128_f32[2] = arg_1->z;
  local_4.transform.m_translation.m_quad.m128_f32[3] = 0;
  local_4.shape = &local_3;
  c_contact_query_transform_volume local_5(&local_4);
  c_havok_query_shape_view *local_6 = *(c_havok_query_shape_view **)((byte *)&local_5 + 0xc);
  local_0.tolerance = FLT_MAX;
  real local_7 = FLT_MAX;
  for (long local_8 = 0; local_8 < local_1->rigid_body_count; ++local_8)
  {
   if (!local_1->rigid_bodies[local_8].rigid_body->is_immovable)
   {
    s_havok_distance_collector local_23;
    c_query_array_collector &local_10 = local_23.collector;
    local_10.entries.data = local_23.inline_contacts;
    local_10.entries.capacity_and_flags = 0x80000008;
    local_10.entries.count = 0;
    local_10.maximum = FLT_MAX;
    c_havok_query_shape_view **local_12 = &local_1->rigid_bodies[local_8].rigid_body->collision_shape;
    long local_13 = (*local_12)->function_5();
    long local_14 = local_6->function_5();
    local_0.dispatcher->closest_point_queries[local_14][local_13]((byte *)&local_5 + 0xc, local_12, &local_0, &local_10);
    s_havok_distance_contact *local_15 = (s_havok_distance_contact *)local_10.entries.data;
    for (long local_16 = 0; local_16 < local_10.entries.count; ++local_16)
    {
     if (local_7 > local_15[local_16].position.m128_f32[3])
     {
      local_7 = local_15[local_16].position.m128_f32[3];
      real local_17 = local_15[local_16].position.m128_f32[0];
      real local_18 = local_15[local_16].position.m128_f32[2];
      real local_19 = local_15[local_16].position.m128_f32[1];
      arg_2->x = local_17;
      arg_2->y = local_19;
      arg_2->z = local_18;
      real local_20 = local_15[local_16].normal.m128_f32[0];
      real local_21 = local_15[local_16].normal.m128_f32[2];
      real local_22 = local_15[local_16].normal.m128_f32[1];
      arg_3->i = local_20;
      arg_3->j = local_22;
      arg_3->k = local_21;
      local_2 = true;
     }
    }
   }
  }
  _mm_setcsr(_mm_getcsr() & ~0x3f);
  _clearfp();
  _control87(0x9001f, 0xfffff);
 }
 return local_2;
}
