#include "base_definitions.h"
#include "havok_components.h"
#include "havok_shape_extents.h"
#include <new>
// @flags /O2 /arch:SSE /Gr

class c_havok_block_allocator
{
public:
 virtual void slot0() = 0;
 virtual void slot1() = 0;
 virtual void slot2() = 0;
 virtual void slot3() = 0;
 virtual void *havok_shape_create_swept_child(long arg_0, long arg_1) = 0;
};

class c_havok_shape_type
{
public:
 virtual void havok_component_create_rigid_body() = 0;
 virtual void function_1d70d1() = 0;
 virtual void function_1d70d2() = 0;
 virtual void function_1d70d3() = 0;
 virtual void function_1d70d4() = 0;
 virtual long havok_shape_get_kind() = 0;
};

struct s_havok_shape_wrapper : c_havok_shape_type
{
 byte field_4[8];
 s_havok_shape_wrapper *wrapped_shape;
 hkTransform local_transform;
};

class c_component_rotation
{
public:
 hkVector4 value;
 void set(hkRotation const &rotation);
};
struct s_havok_rotation_quaternion
{
 __m128 field_0;
 void havok_quaternion_normalize();
};
struct c_transformed_point
{
 __m128 value;
 void transform(const void *matrix, const __m128 *point);
};
struct s_havok_body_description
{
 long collision_filter;
 s_havok_shape_wrapper *collision_shape;
 long field_8;
 void *properties;
 long field_10;
 dword property_capacity_and_flags;
 byte field_18[8];
 hkVector4 position;
 c_component_rotation rotation;
 byte field_40[0x20];
 hkRotation rotational_inertia_matrix;
 hkVector4 local_center_of_mass;
 real inertial_mass, linear_damping, angular_damping, friction, restitution;
 byte dynamics_mode;
 s_havok_body_description();
 ~s_havok_body_description()
 {
  if (!(property_capacity_and_flags & 0x80000000))
   g_havok_memory_allocator->allocate((long)properties, (property_capacity_and_flags & 0x7fffffff) * 8, 0x12);
 }
};
class c_havok_rigid_body
{
public:
 long field_0;
 word allocation_size;
 byte field_6[0x9a];
 c_havok_rigid_body(const s_havok_body_description *arg_0);
};

struct s_havok_object_motion_flags
{
 byte field_0[0xc0];
 word field_c0 : 5;
 word has_fixed_motion : 1;
 word field_c2 : 10;
};

// Builds a rigid body with its collision filter and optionally folds the shape transform into the body pose.
// @retail 0x1d70d0
c_havok_rigid_body *havok_component_create_rigid_body(s_havok_component *arg_0, s_havok_shape_wrapper *arg_1, bool arg_2, bool arg_3,
 const hkVector4 *arg_4, real arg_5, real arg_6, const hkRotation *arg_7, real arg_8, long arg_9,
 const hkTransform *arg_10, long arg_11, bool arg_12, real arg_13, real arg_14)
{
 const hkRotation *const *local_8 = &arg_7;
 volatile long *local_9 = &arg_9;
 long local_0 = (arg_0->object_index & 0xffff) + 1;
 s_havok_body_description local_1;
 c_component_rotation local_2;
 local_2.set(arg_10->m_rotation);
 byte *local_3 = *(byte **)(g_object_headers->data + (arg_0->object_index & 0xffff) * 12 + 8);
 if (TEST_FIELD_BIT(((s_havok_object_motion_flags *)local_3)->has_fixed_motion)) *local_9 = 7;
 if (arg_11 == 10) local_0 = 0x802;
 ((s_havok_rotation_quaternion *)&local_2)->havok_quaternion_normalize();
 local_1.local_center_of_mass = *arg_4;
 local_1.friction = arg_5;
 local_1.restitution = arg_6;
 local_1.rotational_inertia_matrix = **local_8;
 local_1.inertial_mass = arg_8;
 local_1.position = arg_10->m_translation;
 local_1.collision_shape = arg_1;
 local_1.dynamics_mode = (byte)*local_9;
 local_1.rotation = local_2;
 local_1.collision_filter = (local_0 << 16) | (arg_12 ? 2 : arg_11);
 local_1.linear_damping = arg_13;
 local_1.angular_damping = arg_14;
 if (!arg_3 && local_1.collision_shape->havok_shape_get_kind() == 0x13)
  local_1.collision_shape = local_1.collision_shape->wrapped_shape;
 if (arg_2 && local_1.collision_shape->havok_shape_get_kind() == 0x15)
 {
  s_havok_shape_wrapper *local_4 = local_1.collision_shape;
  local_1.collision_shape = local_4->wrapped_shape;
  s_extent_transform local_5;
  local_5.compose((const s_extent_transform *)arg_10, (const s_extent_transform *)&local_4->local_transform);
  local_1.position.m_quad = local_5.rows[3];
  local_1.rotation.set(*(hkRotation *)&local_5);
  ((s_havok_rotation_quaternion *)&local_1.rotation)->havok_quaternion_normalize();
  arg_0->flags |= 0x40;
  arg_0->transform.transform_set_to_inverse(local_4->local_transform);
  c_transformed_point local_6;
  local_6.transform(&arg_0->transform, &local_1.local_center_of_mass.m_quad);
  local_1.local_center_of_mass.m_quad = local_6.value;
 }
 c_havok_rigid_body *local_7 = (c_havok_rigid_body *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0xa0, 0x28);
 local_7->allocation_size = 0xa0;
 return new (local_7) c_havok_rigid_body(&local_1);
}
