// @flags /O2 /arch:SSE /Gr
// Puts the bodies, joints and query volumes of an object's physics component into the physics world.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_bsp_surface_keys.h"
#include "havok_reference.h"
#include "havok_joint_types.h"
#include <new>

// Decides when a body of an object may fall asleep (src/havok_body_deactivation.cpp). field_60 is the
// object's index and field_64 the body's place in the component.
class c_havok_object_deactivator : public c_havok_motion_deactivator
{
public:
	long field_60;
	long field_64;
	c_havok_object_deactivator(hkEntity *entity, long owner_object_index);
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *body);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *body);
	static void operator delete(void *block)
	{
		// This gives the memory back, although the allocator's function is named allocate.
		g_havok_memory_allocator->allocate((long)block, ((c_havok_object_deactivator *)block)->flags, 0x26);
	}
};

// The physics memory allocator. Its last function here allocates a block of a size with a tag.
class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *havok_shape_create_swept_child(long size, long tag) = 0;
};

struct c_contact_query_world { void *add(void *volume); };
struct s_havok_body_observer_list { void havok_body_add_contact_listener(long listener); };
struct s_havok_body_contact_listeners { void havok_body_add_activation_listener(void *listener); };
struct s_havok_world_constraint_view { void *havok_world_add_constraint(void *constraint); };
extern hkWorld *g_physics_simulation_world;

// the listener of all bodies of objects, a c_havok_component_listener
byte *g_havok_component_listener;
void __stdcall havok_world_add_entity(void *entity, bool starts_asleep);
void havok_component_rigid_body_linear_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity);
void havok_component_rigid_body_angular_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity);

// Puts a component into the world. Each body gets the object's velocities, tells the listener when it wakes
// or falls asleep, and starts asleep if the object is at rest (bit 8 of its word at +0xc0). A body that can
// move, in a component that keeps contacts, also tells the listener about its contacts at every step; the
// listener's part for contacts lies 4 bytes into it. The physics model can scale how little a body must move
// before it falls asleep: the factor at +8 is for the strict limits and that at +0xc for the relaxed ones.
// @retail 0x1d1540
void havok_component_add_to_world(s_havok_component *component)
{
 if (component->query_bounds_volume) ((c_contact_query_world *)g_physics_simulation_world)->add((void *)component->query_bounds_volume);
 if (component->rigid_body) ((c_contact_query_world *)g_physics_simulation_world)->add(component->rigid_body);
 byte *object = (byte *)havok_object_get(component->object_index);
 for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
 {
  __declspec(align(16)) hkRigidBody *body = component->rigid_bodies.data[body_index].rigid_body;
  ((s_havok_body_contact_listeners *)body)->havok_body_add_activation_listener(g_havok_component_listener);
  if (TEST_FIELD_BIT(component->tracks_contacts) && !body->m_fixed && body->m_motion->kind_code() != 6)
  {
   ((s_havok_body_observer_list *)body)->havok_body_add_contact_listener((long)(g_havok_component_listener ? g_havok_component_listener + 4 : NULL));
   *(word *)((byte *)body + 0x5c) = 0;
  }
  havok_world_add_entity(body, TEST_FIELD_BIT((*(word *)(object + 0xc0) >> 8) & 1));
  havok_component_rigid_body_linear_velocity_set(body_index, component, (vector3f *)(object + 0x88));
  havok_component_rigid_body_angular_velocity_set(body_index, component, (vector3f *)(object + 0x94));
  c_havok_object_deactivator *deactivator = (c_havok_object_deactivator *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x70, 0x26);
  deactivator->flags = 0x70;
  long object_index = component->object_index;
  deactivator = ::new(deactivator) c_havok_object_deactivator((hkEntity *)body, object_index);
  if (TEST_FIELD_BIT(component->uses_physics_model))
  {
   byte *model_object = (byte *)havok_object_get(component->object_index);
   byte *object_definition = g_tag_instances[*(long *)model_object & 0xffff].bytes;
   byte *model = g_tag_instances[*(long *)(object_definition + 0x38) & 0xffff].bytes;
   byte *physics_model = g_tag_instances[*(long *)(model + 0x24) & 0xffff].bytes;
   if (*(real *)(physics_model + 8) != 1.0f || *(real *)(physics_model + 0xc) != 1.0f)
   {
    s_havok_deactivation_settings sleep_limits;
    deactivator->export_description(&sleep_limits);
    sleep_limits.strict_distance_limit *= *(real *)(physics_model + 8);
    sleep_limits.strict_angle_limit *= *(real *)(physics_model + 8);
    sleep_limits.relaxed_distance_limit *= *(real *)(physics_model + 0xc);
    sleep_limits.relaxed_angle_limit *= *(real *)(physics_model + 0xc);
    deactivator->import_description(&sleep_limits);
   }
  }
  c_havok_reference_counted *new_deactivator = (c_havok_reference_counted *)deactivator;
  if (new_deactivator) ++new_deactivator->reference_count;
  c_havok_reference_counted *old_deactivator = *(c_havok_reference_counted **)((byte *)body + 0x54);
  if (old_deactivator) havok_reference_remove(old_deactivator);
  *(c_havok_reference_counted **)((byte *)body + 0x54) = new_deactivator;
  havok_reference_remove(new_deactivator);
 }
 for (long constraint_index = 0; constraint_index < component->constraints.size; ++constraint_index)
  ((s_havok_world_constraint_view *)g_physics_simulation_world)->havok_world_add_constraint(component->constraints.data[constraint_index].contact);
 component->flags = (component->flags & ~8) | 0x20;
}
