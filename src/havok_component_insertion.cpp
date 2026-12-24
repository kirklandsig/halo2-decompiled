#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_bsp_surface_keys.h"
#include "havok_reference.h"
#include "havok_joint_types.h"
#include <new>
// @flags /O2 /arch:SSE /Gr

class c_havok_object_deactivator : public c_havok_motion_deactivator
{
public:
	long field_60;
	long field_64;
	c_havok_object_deactivator(hkEntity *arg_0, long arg_1);
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *arg_0);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *arg_0);
	static void operator delete(void *arg_0)
	{
		g_havok_memory_allocator->allocate((long)arg_0, ((c_havok_object_deactivator *)arg_0)->flags, 0x26);
	}
};

class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *havok_shape_create_swept_child(long arg_0, long arg_1) = 0;
};


struct c_contact_query_world { void *add(void *arg_0); };
struct s_havok_body_observer_list { void havok_body_add_contact_listener(long arg_0); };
struct s_havok_body_contact_listeners { void havok_body_add_activation_listener(void *arg_0); };
struct s_havok_world_constraint_view { void *havok_world_add_constraint(void *arg_0); };
extern hkWorld *g_physics_simulation_world;
byte *g_havok_component_listener;
void __stdcall havok_world_add_entity(void *arg_0, bool arg_1);
void havok_component_rigid_body_linear_velocity_set(long arg_0, s_havok_component *arg_1, vector3f const *arg_2);
void havok_component_rigid_body_angular_velocity_set(long arg_0, s_havok_component *arg_1, vector3f const *arg_2);

// havok_component_add_to_world: match. havok_world_add_entity takes a one-byte bool (retail's `and ecx, 0xffffff01`). Needed besides it (reduced image, each put
// back alone): the named object index of the constructor 89, the one-bit test of flag0 9, the object's flag read from its word
// at +0xc0 8. The flag11 test as a shift of unknown04 matches too. At 8 the four scale products load the pointer's value first:
// a product's operands are sorted by rank, and the rank of the read through `local_7 + 8` depends on how many distinct values
// the function computes before it (see the PR).
// @retail 0x1d1540
void havok_component_add_to_world(s_havok_component *arg_0)
{
 if (arg_0->query_bounds_volume) ((c_contact_query_world *)g_physics_simulation_world)->add((void *)arg_0->query_bounds_volume);
 if (arg_0->rigid_body) ((c_contact_query_world *)g_physics_simulation_world)->add(arg_0->rigid_body);
 byte *local_0 = (byte *)havok_object_get(arg_0->object_index);
 for (long local_1 = 0; local_1 < arg_0->rigid_bodies.size; ++local_1)
 {
  __declspec(align(16)) hkRigidBody *local_2 = arg_0->rigid_bodies.data[local_1].rigid_body;
  ((s_havok_body_contact_listeners *)local_2)->havok_body_add_activation_listener(g_havok_component_listener);
  if (TEST_FIELD_BIT(arg_0->tracks_contacts) && !local_2->m_fixed && local_2->m_motion->kind_code() != 6)
  {
   ((s_havok_body_observer_list *)local_2)->havok_body_add_contact_listener((long)(g_havok_component_listener ? g_havok_component_listener + 4 : NULL));
   *(word *)((byte *)local_2 + 0x5c) = 0;
  }
  havok_world_add_entity(local_2, TEST_FIELD_BIT((*(word *)(local_0 + 0xc0) >> 8) & 1));
  havok_component_rigid_body_linear_velocity_set(local_1, arg_0, (vector3f *)(local_0 + 0x88));
  havok_component_rigid_body_angular_velocity_set(local_1, arg_0, (vector3f *)(local_0 + 0x94));
  c_havok_object_deactivator *local_3 = (c_havok_object_deactivator *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x70, 0x26);
  local_3->flags = 0x70;
  long object_index = arg_0->object_index;
  local_3 = ::new(local_3) c_havok_object_deactivator((hkEntity *)local_2, object_index);
  if (TEST_FIELD_BIT(arg_0->uses_physics_model))
  {
   byte *local_4 = (byte *)havok_object_get(arg_0->object_index);
   byte *local_5 = g_tag_instances[*(long *)local_4 & 0xffff].bytes;
   byte *local_6 = g_tag_instances[*(long *)(local_5 + 0x38) & 0xffff].bytes;
   byte *local_7 = g_tag_instances[*(long *)(local_6 + 0x24) & 0xffff].bytes;
   if (*(real *)(local_7 + 8) != 1.0f || *(real *)(local_7 + 0xc) != 1.0f)
   {
    s_havok_deactivation_settings local_8;
    local_3->export_description(&local_8);
    local_8.strict_distance_limit *= *(real *)(local_7 + 8);
    local_8.strict_angle_limit *= *(real *)(local_7 + 8);
    local_8.relaxed_distance_limit *= *(real *)(local_7 + 0xc);
    local_8.relaxed_angle_limit *= *(real *)(local_7 + 0xc);
    local_3->import_description(&local_8);
   }
  }
  c_havok_reference_counted *local_9 = (c_havok_reference_counted *)local_3;
  if (local_9) ++local_9->reference_count;
  c_havok_reference_counted *local_10 = *(c_havok_reference_counted **)((byte *)local_2 + 0x54);
  if (local_10) havok_reference_remove(local_10);
  *(c_havok_reference_counted **)((byte *)local_2 + 0x54) = local_9;
  havok_reference_remove(local_9);
 }
 for (long local_11 = 0; local_11 < arg_0->constraints.size; ++local_11)
  ((s_havok_world_constraint_view *)g_physics_simulation_world)->havok_world_add_constraint(arg_0->constraints.data[local_11].contact);
 arg_0->flags = (arg_0->flags & ~8) | 0x20;
}
