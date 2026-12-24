// @flags /O2 /Ob1 /arch:SSE /Gr
// Moves the rigid bodies of a physics component to where its object is now.
#include "base_definitions.h"
#include "havok_components.h"
#include <math.h>
#include "vector_products.h"

void havok_component_remove_from_world(s_havok_component *component);
void __stdcall havok_component_release_bodies(s_havok_component *component);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
void havok_component_build_for_object(long component_index);
void havok_component_add_to_world(s_havok_component *component);
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);
bool __stdcall biped_get_lunge_height_offset(long object_index, real *offset);
void havok_component_rigid_body_matrix_set(long rigid_body_index, s_havok_component *component, transform4x3f const *matrix);
void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *matrix);
void matrix4x3_invert(transform4x3f const *matrix, transform4x3f *inverse);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

// Brings a vector to length 1. One shorter than 0.0001 stays as it is.
PRIVATE __forceinline vector3f *vector3f_normalize_axis(vector3f *axis)
{
 real squared = length_sq3f(axis);
 real length = (real)sqrt(squared);
 if (!(fabs(length) < 0.0001f))
 {
  real inverse = 1.0f / length;
  axis->i = inverse * axis->i;
  axis->j = axis->j * inverse;
  axis->k = axis->k * inverse;
 }
 return axis;
}

/* The same for a transform's forward axis. It is a function of its own to match the original's code. */
PRIVATE __forceinline vector3f *havok_component_normalize_forward(transform4x3f *matrix)
{
 real length = (real)sqrt(length_sq3f(&matrix->forward));
 if (!(fabs(length) < 0.0001f))
 {
  real inverse = 1.0f / length;
  matrix->forward.i = inverse * matrix->forward.i;
  matrix->forward.j = matrix->forward.j * inverse;
  matrix->forward.k = matrix->forward.k * inverse;
 }
 return &matrix->forward;
}

// Takes the component out of the world, if it is there, and releases its bodies. Returns whether it was
// there, for havok_component_end_rebuild.
static inline bool havok_component_begin_rebuild(s_havok_component *component)
{
 bool was_active = TEST_FIELD_BIT(component->is_in_world);
 if (was_active)
  havok_component_remove_from_world(component);
 havok_component_release_bodies(component);
 return was_active;
}

static inline void havok_component_end_rebuild(s_havok_component *component, bool was_active)
{
 if (was_active)
  havok_component_add_to_world(component);
}

/* Puts the bodies in the place of the object after it has moved. A component that a joint holds to the world
   is built again from the start. A single body takes the matrix of the object; for a biped the height offset
   of a lunge is subtracted. Several bodies all make the move that takes the main body's old place to the new
   one; from the second such move on (flag 0x10000), the axes of each body are made square and of length 1
   again, so that errors do not add up.
   matrices holds: 0 the new matrix of a body, 1 the inverse of 4, 2 the object's new matrix, 3 the body's old
   matrix, 4 the object's old matrix as its main body gives it, 5 the move from 4 to 2.
   The square axes are computed in this odd form to match the original's code. */
// @retail 0x1d3fc0
void __stdcall havok_component_reposition_bodies(long component_index, s_havok_component *component)
{
 real lunge_offset;
 transform4x3f matrices[6];
 if (TEST_FIELD_BIT(component->is_constrained_to_world))
 {
  bool was_active = havok_component_begin_rebuild(component);
  object_refresh_nodes_and_bounds(component->object_index);
  havok_component_build_for_object(component_index);
  havok_component_end_rebuild(component, was_active);
 }
 else if (TEST_FIELD_BIT(component->is_single_root_body))
 {
  object_compute_world_transform(component->object_index, &matrices[0]);
  byte *object_headers = (byte *)g_object_headers->data;
  if (((1 << object_headers[(component->object_index & 0xffff) * 12 + 3]) & 1) &&
      biped_get_lunge_height_offset(component->object_index, &lunge_offset))
   matrices[0].position.z -= lunge_offset;
  havok_component_rigid_body_matrix_set(0, component, &matrices[0]);
 }
 else
 {
  havok_component_object_matrix_get(component, &matrices[4]);
  object_compute_world_transform(component->object_index, &matrices[2]);
  matrix4x3_invert(&matrices[4], &matrices[1]);
  matrix4x3_concatenate(&matrices[2], &matrices[1], &matrices[5]);
  for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
  {
   component->rigid_body_matrix_get(body_index, &matrices[3]);
   matrix4x3_concatenate(&matrices[5], &matrices[3], &matrices[0]);
   if (component->flags & 0x10000)
   {
    vector3f *forward = havok_component_normalize_forward(&matrices[0]);
    vector3f *up = vector3f_normalize_axis(&matrices[0].up);
    real projection = forward->i * up->i + (forward->j * up->j + forward->k * up->k);
    up->i -= forward->i * projection;
    up->j -= forward->j * projection;
    up->k -= matrices[0].forward.k * projection;
    vector3f_normalize_axis(up);
    cross3f(up, forward, &matrices[0].left);
    vector3f_normalize_axis(&matrices[0].left);
   }
   havok_component_rigid_body_matrix_set(body_index, component, &matrices[0]);
  }
  component->flags |= 0x10000;
 }
}
