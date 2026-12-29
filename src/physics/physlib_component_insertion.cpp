// @flags /O2 /arch:SSE /Gr
// Puts the bodies, joints and query volumes of an object's physics component into the physics world.
// A query volume detects overlaps. Keyframed bodies follow prescribed motion.
#include "base_definitions.h"
#include "model_tag.h"
#include "tag_links.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "physics_model_blocks.h"
#include "globals.h"
#include "physlib_components.h"
#include "physics_allocator.h"
#include "physlib_object_base.h"
#include "physlib_reference.h"
#include "physlib_motion_deactivator.h"
#include <new>
#include "physlib_component_insertion.h"
#include "game_physlib_world.h"
#include "physlib_entity_insertion.h"
#include "physlib_constraint_entities.h"
#include "physlib_world_object_dispatch.h"
#include "physlib_body_motion_entity.h"

// All object bodies share this c_physlib_component_listener.
byte *g_physlib_component_listener;

// Adds the component's query volumes, bodies and joints to the physics world. Insertion can evict other objects.
// Each body gets a listener for wake and sleep notifications. An object at rest asks for its bodies to start
// asleep. The object's velocities are copied to the nonfixed bodies afterward. That wakes a sleeping body but
// leaves a queued sleep request in place. The copy skips angular velocity when rotation is locked.
// @retail 0x1d1540
void physlib_component_add_to_world(s_physlib_component *component)
{
 if (component->query_bounds_volume_address)
  ((c_contact_query_world *)g_physics_simulation_world)->add((void *)component->query_bounds_volume_address);
 if (component->query_shape_volume)
  ((c_contact_query_world *)g_physics_simulation_world)->add(component->query_shape_volume);

 s_object_common_datum *object = (s_object_common_datum *)physlib_object_get(component->object_index);
 for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
 {
  __declspec(align(16)) c_physlib_rigid_body_view *body = component->rigid_bodies.data[body_index].rigid_body;
  ((s_physlib_body_activation_registration_view *)body)->physlib_body_add_activation_listener(g_physlib_component_listener);
  // Fixed and keyframed bodies skip contact reports.
  // A zero delay reports every step.
  if (TEST_FIELD_BIT(component->tracks_contacts) && !body->m_fixed && body->m_motion->kind_code() != _physlib_motion_kind_keyframed)
  {
   ((s_physlib_body_observer_list *)body)->physlib_body_add_contact_listener(
    (long)(g_physlib_component_listener ? g_physlib_component_listener + k_contact_listener_offset : NULL));
   ((c_physlib_rigid_body *)body)->contact_report_delay = 0;
  }
  physlib_world_add_entity(body, TEST_FIELD_BIT((object->rigid_body_flags >> (long)_object_physics_at_rest_bit) & 1));
  physlib_component_rigid_body_linear_velocity_set(body_index, component, &object->linear_velocity);
  physlib_component_rigid_body_angular_velocity_set(body_index, component, &object->angular_velocity);

  // Each body's deactivator tests whether it can sleep. If the component uses a physics model,
  // the model scales the limits on movement and rotation for the strict and relaxed tests.
  c_physlib_object_deactivator *deactivator =
   (c_physlib_object_deactivator *)((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
    (long)sizeof(c_physlib_object_deactivator), k_physlib_deactivator_tag);
  deactivator->size_and_flags = (word)sizeof(c_physlib_object_deactivator);
  long object_index = component->object_index;
  deactivator = ::new(deactivator) c_physlib_object_deactivator((c_physlib_entity_view *)body, object_index);
  if (TEST_FIELD_BIT(component->uses_physics_model))
  {
   s_object_common_datum *model_object = (s_object_common_datum *)physlib_object_get(component->object_index);
   s_object_definition *object_definition = (s_object_definition *)g_tag_instances[model_object->definition_index & k_tag_index_mask].bytes;
   s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & k_tag_index_mask].bytes;
   s_physics_model_tag *physics_model = (s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
   // The strict scale here and the relaxed ones below are read by their offsets to match the original's code.
   if (*(real *)((byte *)physics_model + (long)offsetof(s_physics_model_tag, strict_sleep_scale)) != 1.0f ||
     physics_model->relaxed_sleep_scale != 1.0f)
   {
    s_physlib_deactivation_settings sleep_limits;
    deactivator->export_description(&sleep_limits);
    sleep_limits.strict_distance_limit *= physics_model->strict_sleep_scale;
    sleep_limits.strict_rotation_distance_limit *= physics_model->strict_sleep_scale;
    sleep_limits.relaxed_distance_limit *= *(real *)((byte *)physics_model + (long)offsetof(s_physics_model_tag, relaxed_sleep_scale));
    sleep_limits.relaxed_rotation_distance_limit *= *(real *)((byte *)physics_model + (long)offsetof(s_physics_model_tag, relaxed_sleep_scale));
    deactivator->import_description(&sleep_limits);
   }
  }

  // Replace the body's reference to its deactivator, then drop the constructor's reference.
  c_physlib_reference_counted *new_deactivator = (c_physlib_reference_counted *)deactivator;
  if (new_deactivator) ++new_deactivator->reference_count;
  c_physlib_reference_counted *old_deactivator = ((s_physlib_body_deactivator_slot *)body)->deactivator;
  if (old_deactivator) physlib_reference_remove(old_deactivator);
  ((s_physlib_body_deactivator_slot *)body)->deactivator = new_deactivator;
  physlib_reference_remove(new_deactivator);
 }

 for (long constraint_index = 0; constraint_index < component->constraints.size; ++constraint_index)
  ((s_physlib_world_constraint_view *)g_physics_simulation_world)->physlib_world_add_constraint(
   component->constraints.data[constraint_index].constraint);

 // Set is_in_world and clear the same bit that on_entity_activated clears when a body wakes.
 component->flags = (component->flags & ~k_physlib_component_cleared_on_wake_flag) | k_physlib_component_in_world_flag;
}
