#include "base_definitions.h"
#include "havok_components.h"
#include <math.h>
#include "vector_products.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

void havok_component_remove_from_world(s_havok_component *arg_0);
void __stdcall havok_component_release_bodies(s_havok_component *arg_0);
void __stdcall object_refresh_nodes_and_bounds(long arg_0);
void havok_component_build_for_object(long arg_0);
void havok_component_add_to_world(s_havok_component *arg_0);
transform4x3f *object_compute_world_transform(long arg_0, transform4x3f *arg_1);
bool __stdcall biped_get_lunge_height_offset(long arg_0, real *arg_1);
void havok_component_rigid_body_matrix_set(long arg_0, s_havok_component *arg_1, transform4x3f const *arg_2);
void havok_component_object_matrix_get(s_havok_component *arg_0, transform4x3f *arg_1);
void matrix4x3_invert(transform4x3f const *arg_0, transform4x3f *arg_1);
int __fastcall matrix4x3_concatenate(transform4x3f const *arg_0, transform4x3f const *arg_1, transform4x3f *arg_2);

PRIVATE __forceinline vector3f *vector3f_normalize_axis(vector3f *arg_0)
{
 real squared = length_sq3f(arg_0);
 real local_0 = (real)sqrt(squared);
 if (!(fabs(local_0) < 0.0001f))
 {
  real local_1 = 1.0f / local_0;
  arg_0->i = local_1 * arg_0->i;
  arg_0->j = arg_0->j * local_1;
  arg_0->k = arg_0->k * local_1;
 }
 return arg_0;
}

/* the same normalization for a transform's forward axis, reached through the transform */
PRIVATE __forceinline vector3f *transform_forward_normalize_1d3fc0(transform4x3f *matrix)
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

/* Matches retail byte for byte. Three forms below look odd and are what the match
   needs; VC 7.1 puts the younger of two fields first in every float product and sum here, and a field's age is set by
   how the code first reaches it (a field named directly is oldest, then the first component of a vector whose address
   goes straight to an inline helper, then the other components in the order the code reads them):
   - the forward axis is normalized through the transform (transform_forward_normalize_1d3fc0), so forward's i is
     reached at a non-zero offset and ranks after up's i: retail multiplies `forward.i * up.i` in the dot;
   - the projection's k row reads the matrix field, which makes forward's k the oldest field and stops its load before
     the short-vector test (retail scales it as `inverse * [k]` and reloads it on the short path);
   - the dot is written `i + (j + k)`: retail sums its terms j, k, i. */
// @retail 0x1d3fc0
void __stdcall havok_component_reposition_bodies(long arg_0, s_havok_component *arg_1)
{
 real local_0;
 transform4x3f local_1[6];
 if (TEST_FIELD_BIT(arg_1->is_constrained_to_world))
 {
  bool was_active = havok_component_begin_rebuild(arg_1);
  object_refresh_nodes_and_bounds(arg_1->object_index);
  havok_component_build_for_object(arg_0);
  havok_component_end_rebuild(arg_1, was_active);
 }
 else if (TEST_FIELD_BIT(arg_1->is_single_root_body))
 {
  object_compute_world_transform(arg_1->object_index, &local_1[0]);
  byte *local_8 = (byte *)g_object_headers->data;
  if (((1 << local_8[(arg_1->object_index & 0xffff) * 12 + 3]) & 1) &&
      biped_get_lunge_height_offset(arg_1->object_index, &local_0))
   local_1[0].position.z -= local_0;
  havok_component_rigid_body_matrix_set(0, arg_1, &local_1[0]);
 }
 else
 {
  havok_component_object_matrix_get(arg_1, &local_1[4]);
  object_compute_world_transform(arg_1->object_index, &local_1[2]);
  matrix4x3_invert(&local_1[4], &local_1[1]);
  matrix4x3_concatenate(&local_1[2], &local_1[1], &local_1[5]);
  for (long local_9 = 0; local_9 < arg_1->rigid_bodies.size; ++local_9)
  {
   arg_1->rigid_body_matrix_get(local_9, &local_1[3]);
   matrix4x3_concatenate(&local_1[5], &local_1[3], &local_1[0]);
   if (arg_1->flags & 0x10000)
   {
    vector3f *forward = transform_forward_normalize_1d3fc0(&local_1[0]);
    vector3f *up = vector3f_normalize_axis(&local_1[0].up);
    real local_10 = forward->i * up->i + (forward->j * up->j + forward->k * up->k);
    up->i -= forward->i * local_10;
    up->j -= forward->j * local_10;
    up->k -= local_1[0].forward.k * local_10;
    vector3f_normalize_axis(up);
    cross3f(up, forward, &local_1[0].left);
    vector3f_normalize_axis(&local_1[0].left);
   }
   havok_component_rigid_body_matrix_set(local_9, arg_1, &local_1[0]);
  }
  arg_1->flags |= 0x10000;
 }
}
