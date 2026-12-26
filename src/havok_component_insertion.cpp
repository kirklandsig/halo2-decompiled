// @flags /O2 /arch:SSE /Gr
// Puts the bodies, joints and query volumes of an object's physics component into the physics world.
#include "base_definitions.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "physics_model_blocks.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_object_base.h"
#include "havok_reference.h"
#include "havok_motion_deactivator.h"
#include <new>
#include "havok_component_insertion.h"
#include "game_havok_world.h"
#include "havok_entity_insertion.h"
#include "havok_constraint_entities.h"

// The deactivator tests whether this body of the object can sleep.
class c_havok_object_deactivator : public c_havok_motion_deactivator
{
public:
	long object_index;
	long rigid_body_index;
	c_havok_object_deactivator(hkEntity *entity, long owner_object_index);
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *body);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *body);
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_havok_object_deactivator *)block)->size_and_flags, k_havok_deactivator_tag);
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
	virtual void *allocate_block(long size, long tag) = 0;
};

struct c_contact_query_world
{
	void *add(void *volume);
};

struct s_havok_body_activation_listeners
{
	void havok_body_add_activation_listener(void *listener);
};

struct s_havok_world_constraint_view
{
	void *havok_world_add_constraint(void *constraint);
};

// All object bodies share this c_havok_component_listener.
byte *g_havok_component_listener;

// Registers each body for wake and sleep events. Insertion can evict other objects.
// Bit 8 of rigid_body_flags requests sleep. The velocity setters leave queued sleep requests
// intact and copy the object's velocities to nonfixed bodies, skipping angular velocity when rotation is locked.
// @retail 0x1d1540
void havok_component_add_to_world(s_havok_component *component)
{
 if (component->query_bounds_volume)
  ((c_contact_query_world *)g_physics_simulation_world)->add((void *)component->query_bounds_volume);
 if (component->query_shape_volume)
  ((c_contact_query_world *)g_physics_simulation_world)->add(component->query_shape_volume);

 s_object_common_datum *object = (s_object_common_datum *)havok_object_get(component->object_index);
 for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
 {
  __declspec(align(16)) hkRigidBody *body = component->rigid_bodies.data[body_index].rigid_body;
  ((s_havok_body_activation_listeners *)body)->havok_body_add_activation_listener(g_havok_component_listener);
  // Fixed and keyframed bodies skip contact reports.
  // A zero delay reports every step.
  if (TEST_FIELD_BIT(component->tracks_contacts) && !body->m_fixed && body->m_motion->kind_code() != _havok_motion_kind_keyframed)
  {
   ((s_havok_body_observer_list *)body)->havok_body_add_contact_listener(
    (long)(g_havok_component_listener ? g_havok_component_listener + k_contact_listener_offset : NULL));
   *(word *)((byte *)body + 0x5c) = 0;
  }
  havok_world_add_entity(body, TEST_FIELD_BIT((object->rigid_body_flags >> 8) & 1));
  havok_component_rigid_body_linear_velocity_set(body_index, component, &object->linear_velocity);
  havok_component_rigid_body_angular_velocity_set(body_index, component, &object->angular_velocity);

  // Give each body its own sleep tests, scaled by the physics model when present.
  c_havok_object_deactivator *deactivator =
   (c_havok_object_deactivator *)((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(0x70, k_havok_deactivator_tag);
  deactivator->size_and_flags = 0x70;
  long object_index = component->object_index;
  deactivator = ::new(deactivator) c_havok_object_deactivator((hkEntity *)body, object_index);
  if (TEST_FIELD_BIT(component->uses_physics_model))
  {
   byte *model_object = (byte *)havok_object_get(component->object_index);
   s_object_definition *object_definition = (s_object_definition *)g_tag_instances[*(long *)model_object & 0xffff].bytes;
   s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & 0xffff].bytes;
   s_shape_block_table *physics_model = (s_shape_block_table *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
   // The reads at +8 and +0xc are strict_sleep_scale and relaxed_sleep_scale.
   if (*(real *)((byte *)physics_model + 8) != 1.0f || physics_model->relaxed_sleep_scale != 1.0f)
   {
    s_havok_deactivation_settings sleep_limits;
    deactivator->export_description(&sleep_limits);
    sleep_limits.strict_distance_limit *= physics_model->strict_sleep_scale;
    sleep_limits.strict_angle_limit *= physics_model->strict_sleep_scale;
    sleep_limits.relaxed_distance_limit *= *(real *)((byte *)physics_model + 0xc);
    sleep_limits.relaxed_angle_limit *= *(real *)((byte *)physics_model + 0xc);
    deactivator->import_description(&sleep_limits);
   }
  }

  // Replace the body's reference at +0x54, then drop the constructor's reference.
  c_havok_reference_counted *new_deactivator = (c_havok_reference_counted *)deactivator;
  if (new_deactivator) ++new_deactivator->reference_count;
  c_havok_reference_counted *old_deactivator = *(c_havok_reference_counted **)((byte *)body + 0x54);
  if (old_deactivator) havok_reference_remove(old_deactivator);
  *(c_havok_reference_counted **)((byte *)body + 0x54) = new_deactivator;
  havok_reference_remove(new_deactivator);
 }

 for (long constraint_index = 0; constraint_index < component->constraints.size; ++constraint_index)
  ((s_havok_world_constraint_view *)g_physics_simulation_world)->havok_world_add_constraint(
   component->constraints.data[constraint_index].constraint);

 // Set is_in_world and clear the same bit that on_entity_activated clears when a body wakes.
 component->flags = (component->flags & ~8) | k_havok_component_in_world_flag;
}
