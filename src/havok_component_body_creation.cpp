// @flags /O2 /arch:SSE /Gr
// Creating the rigid bodies of a physics component: one body for a group of shapes of a physics model, and
// the single body that a character walks or lies with.
#include "base_definitions.h"
#include "havok_components.h"
#include "havok_reference.h"
#include <string.h>

struct s_physics_model_owner;
struct s_physics_body_groups;
struct s_havok_shape_wrapper;
class c_havok_rigid_body;
struct s_havok_sweep_body_view;
struct s_havok_sweep_builder;
c_havok_reference_counted *__stdcall physics_model_build_group_shape(s_havok_component *, s_physics_model_owner *, char const *, char *, long *, s_physics_body_groups *, long, dword *, real *, hkVector4 *, hkRotation *, bool *, long *, bool *, bool *);
long havok_component_select_collision_layer(s_havok_component *, long, s_physics_model_owner *, long, long);
c_havok_rigid_body *havok_component_create_rigid_body(s_havok_component *, s_havok_shape_wrapper *, bool, bool, hkVector4 const *, real, real, hkRotation const *, real, long, hkTransform const *, long, bool, real, real);
s_havok_sweep_body_view *havok_component_enable_body_sweep(s_havok_sweep_body_view *, s_havok_sweep_builder *, real);

// A body built from a physics model, and the model's bodies it stands for.
struct s_havok_model_body_result
{
 s_havok_sweep_body_view *rigid_body;
 char model_body_indices[64];
 long model_body_count;
 bool can_record_impacts;
};

// Creates one rigid body for the bodies of a node of the physics model and all bodies linked to them, and
// marks the nodes it has gone through. A node index of NONE stands for the bodies without a node. Returns
// false if there are none. motion_kinds holds the motion of each of the model's bodies: 2 to 5 move, 6 is
// keyframed and 7 fixed. The first body of the group decides for all, but a link that leads to no node makes
// the whole body fixed. The body starts in the pose of the first body's node. highest_level receives the
// highest level of the bodies, which the collision layer depends on.
// @retail 0x1d5bf0
bool havok_component_build_model_body(s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds,
 bool uses_sweep, long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups, s_havok_model_body_result *result)
{
 bool is_built = false;
 char body_indices[64];
 long body_count = 0;
 bool is_anchored = false, records_impacts = true, has_phantom = false;
 real mass;
 hkVector4 mass_center;
 hkRotation inertia;
 c_havok_reference_counted *shape = physics_model_build_group_shape(component, owner, motion_kinds, body_indices, &body_count,
  body_groups, node_index, visited_nodes, &mass, &mass_center, &inertia, &is_anchored, highest_level, &records_impacts, &has_phantom);
 if (shape)
 {
  byte *physics_model = *(byte **)((byte *)owner + 0x48);
  long first_body_index = body_indices[0];
  byte *first_definition = *(byte **)(physics_model + 0x3c) + first_body_index * 0x90;
  long motion_kind = is_anchored ? 7 : motion_kinds[first_body_index];
  long collision_layer = havok_component_select_collision_layer(component, motion_kind, owner, *highest_level, first_body_index);
  long first_node_index = *(short *)first_definition;
  transform4x3f *node_matrix = first_node_index == NONE ? (transform4x3f *)((byte *)owner + 8) :
   *(transform4x3f **)((byte *)owner + 0x50) + first_node_index;
  hkTransform transform;
  transform.m_rotation.m_col0.set(node_matrix->forward.i, node_matrix->forward.j, node_matrix->forward.k);
  transform.m_rotation.m_col1.set(node_matrix->left.i, node_matrix->left.j, node_matrix->left.k);
  transform.m_rotation.m_col2.set(node_matrix->up.i, node_matrix->up.j, node_matrix->up.k);
  hkVector4 translation;
  translation.set(node_matrix->position.x, node_matrix->position.y, node_matrix->position.z);
  transform.m_translation = translation;
  word definition_flags = *(word *)(first_definition + 0x18);
  // This value is never read. It is written this way to match the original's code.
  volatile bool is_flagged_or_vehicle;
  if ((definition_flags & 1) || ((1 << g_object_headers->data[(component->object_index & 0xffff) * 12 + 3]) & 2)) is_flagged_or_vehicle = true;
  else is_flagged_or_vehicle = false;
  s_havok_sweep_body_view *body = (s_havok_sweep_body_view *)havok_component_create_rigid_body(component, (s_havok_shape_wrapper *)shape,
   *(long *)(physics_model + 0x38) == 1, motion_kind == 7 || motion_kind == 6, &mass_center, 1.0f, 0.0f,
   &inertia, mass, motion_kind, &transform, collision_layer, (bool)((definition_flags >> 1) & 1),
   *(real *)(first_definition + 0x24), *(real *)(first_definition + 0x28));
  havok_reference_remove(shape);
  if (uses_sweep) body = havok_component_enable_body_sweep(body, (s_havok_sweep_builder *)component, 0.85f);
  result->rigid_body = body;
  memcpy(result->model_body_indices, body_indices, body_count);
  result->can_record_impacts = records_impacts;
  result->model_body_count = body_count;
  is_built = true;
  if (has_phantom) component->flags |= 0x4000;
 }
 return is_built;
}

extern transform4x3f *g_real_math_identity_matrix4x3;
point3f *object_get_world_position(long, point3f *);
bool __stdcall biped_get_lunge_height_offset(long, real *);
void havok_component_rigid_body_add(hkRigidBody *, s_havok_component *, byte const *, long, bool);

class c_havok_character_shape
{
public:
 virtual void function_0() = 0;
 virtual void function_1() = 0;
 virtual void function_2() = 0;
 virtual void function_3() = 0;
 virtual void function_4() = 0;
 virtual long function_5() = 0;
};

class c_havok_character_motion
{
public:
 virtual void function_0() = 0;
 virtual void function_1() = 0;
 virtual void function_2() = 0;
 virtual void function_3() = 0;
 virtual void function_4() = 0;
 virtual void function_5() = 0;
 virtual void function_6() = 0;
 virtual void function_7() = 0;
 virtual void function_8() = 0;
 virtual void function_9() = 0;
 virtual void function_a() = 0;
 virtual void function_b() = 0;
 virtual void function_c(hkRotation *) = 0;
};

struct s_character_shape_reference
{
 c_havok_character_shape *living_collider;
};

// The shape of a standing or a crouched character: its capsule, or its sphere if it has no capsules.
PRIVATE __forceinline s_character_shape_reference character_physics_get_living_shape(void *character_physics, long is_crouched)
{
 long shape_index = (byte)is_crouched != 0;
 s_character_shape_reference reference;
 if (*(long *)((byte *)character_physics + 0x28))
  reference.living_collider = (c_havok_character_shape *)(*(byte **)((byte *)character_physics + 0x2c) + shape_index * 0x50 + 0x20);
 else reference.living_collider = (c_havok_character_shape *)(*(byte **)((byte *)character_physics + 0x34) + shape_index * 0x80 + 0x30);
 return reference;
}

// Whether an animation moves the character (the physics modes 4 and 5).
PRIVATE __forceinline bool character_physics_is_point_tracked(long physics_mode)
{
 return physics_mode == 4 || physics_mode == 5;
}

// Gives a character its single, main rigid body. physics_state starts with the physics mode; for a fallen
// character its byte 0x23 chooses the collision sphere, and for one that an animation moves the place is at
// +0x10. Bit 6 of the flags of the character's physics puts the body on collision layer 10, and bit 5 means
// that it has no body. The body cannot turn. It is fixed (motion kind 7) while the object is not in the
// active set, and has friction only when the character has fallen. The component's flags say that it keeps
// contacts (1), does not turn (2), ignores gravity (4) and moving surfaces (0x40000) while it lives, is moved
// by an animation (0x100) and has a single body (0x200).
// @retail 0x1d6d00
void __stdcall havok_component_add_character_body(s_havok_component *component, void *character_physics, byte *physics_state,
 long living_layer, long fallen_layer, bool is_crouched, bool is_fallen)
{
 if (!is_fallen) component->flags |= 0x40000;
 else component->flags &= ~0x40000;
 dword physics_flags = *(dword *)character_physics;
 if ((bool)((physics_flags >> 6) & 1)) fallen_layer = living_layer = 10;
 if ((bool)((physics_flags >> 5) & 1))
 {
  component->main_rigid_body_index = (char)0xff;
  return;
 }
 long owner_object_index = component->object_index;
 long motion_kind = (~((long)g_object_headers->data[(owner_object_index & 0xffff) * 12 + 2] << 1) & 2) | 5;
 transform4x3f matrix = *g_real_math_identity_matrix4x3;
 byte no_node = 0xff;
 hkVector4 working_vector;
 working_vector.set(0.0f, 0.0f, 0.0f);
 c_havok_character_shape *shape;
 if (is_fallen) shape = (c_havok_character_shape *)(*(byte **)((byte *)character_physics + 0x24) + physics_state[0x23] * 0x80 + 0x30);
 else shape = character_physics_get_living_shape(character_physics, is_crouched).living_collider;
 hkRotation zero_inertia;
 zero_inertia.m_col0 = working_vector;
 zero_inertia.m_col1 = working_vector;
 zero_inertia.m_col2 = working_vector;
 if (!is_fallen) component->flags |= 4;
 else component->flags &= ~4;
 component->flags |= 0x203;
 if (character_physics_is_point_tracked(physics_state[0])) component->flags |= 0x100;
 else component->flags &= ~0x100;
 if (character_physics_is_point_tracked(physics_state[0])) matrix.position = *(point3f *)(physics_state + 0x10);
 else
 {
  object_get_world_position(owner_object_index, &matrix.position);
  if ((1 << g_object_headers->data[(owner_object_index & 0xffff) * 12 + 3]) & 1)
  {
   real lunge_offset;
   if (biped_get_lunge_height_offset(component->object_index, &lunge_offset)) matrix.position.z -= lunge_offset;
  }
 }
 hkTransform transform;
 ((real *)&transform.m_rotation.m_col0)[0] = matrix.forward.i;
 ((real *)&transform.m_rotation.m_col0)[1] = matrix.forward.j;
 ((real *)&transform.m_rotation.m_col0)[2] = matrix.forward.k;
 ((real *)&transform.m_rotation.m_col1)[0] = matrix.left.i;
 ((real *)&transform.m_rotation.m_col1)[1] = matrix.left.j;
 ((real *)&transform.m_rotation.m_col1)[2] = matrix.left.k;
 ((real *)&transform.m_rotation.m_col2)[0] = matrix.up.i;
 ((real *)&transform.m_rotation.m_col2)[1] = matrix.up.j;
 ((real *)&transform.m_rotation.m_col2)[2] = matrix.up.k;
 working_vector.set(matrix.position.x, matrix.position.y, matrix.position.z);
 ((real *)&transform.m_rotation.m_col0)[3] = 0.0f;
 ((real *)&transform.m_rotation.m_col1)[3] = 0.0f;
 ((real *)&transform.m_rotation.m_col2)[3] = 0.0f;
 transform.m_translation = working_vector;
 // The center of mass: the middle between the ends of a capsule (7), the place of a shape that is moved by a
 // transform (0x15), else the origin.
 if (shape->function_5() == 7)
 {
  __m128 half = _mm_set_ss(0.5f);
  working_vector.m_quad = _mm_mul_ps(_mm_shuffle_ps(half, half, 0), _mm_add_ps(*(__m128 *)((byte *)shape + 0x10), *(__m128 *)((byte *)shape + 0x20)));
 }
 else if (shape->function_5() == 0x15) working_vector.m_quad = *(__m128 *)((byte *)shape + 0x40);
 else
 {
  ((real *)&working_vector)[0] = g_real_math_origin3d->x;
  ((real *)&working_vector)[1] = g_real_math_origin3d->y;
  ((real *)&working_vector)[2] = g_real_math_origin3d->z;
  ((real *)&working_vector)[3] = 0.0f;
 }
 long collision_layer;
 real friction;
 if (is_fallen) { collision_layer = fallen_layer; friction = 1.0f; }
 else { collision_layer = living_layer; friction = 0.0f; }
 hkRigidBody *body = (hkRigidBody *)havok_component_create_rigid_body(component, (s_havok_shape_wrapper *)shape, false, false,
  &working_vector, friction, 0.0f, &transform.rotation_part(), *(real *)((byte *)character_physics + 0x10),
  motion_kind, &transform, collision_layer, false, 0.0f, 0.0f);
 // no inverse inertia: nothing can turn the body
 if (!body->m_fixed) ((c_havok_character_motion *)body->m_motion)->function_c(&zero_inertia);
 if (!(bool)((component->flags >> 8) & 1)) body = (hkRigidBody *)havok_component_enable_body_sweep((s_havok_sweep_body_view *)body, (s_havok_sweep_builder *)component, 0.85f);
 havok_component_rigid_body_add(body, component, &no_node, 1, true);
 component->main_rigid_body_index = 0;
}
