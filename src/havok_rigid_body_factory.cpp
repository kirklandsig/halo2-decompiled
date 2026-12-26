// @flags /O2 /arch:SSE /Gr
// Havok builds a rigid body from a component's collision shape, pose and physical properties.
#include "base_definitions.h"
#include "object_datum.h"
#include "havok_components.h"
#include "havok_shape_extents.h"
#include <new>
#include "havok_rigid_body_factory.h"

class c_havok_block_allocator
{
public:
 virtual void slot0() = 0;
 virtual void slot1() = 0;
 virtual void slot2() = 0;
 virtual void slot3() = 0;
 virtual void *allocate_block(long size, long memory_class) = 0;
};

class c_havok_shape_type
{
public:
 virtual void destroy() = 0;
 virtual void havok_shape_copy_name() = 0;
 virtual void havok_shape_set_name() = 0;
 virtual void havok_shape_get_type_descriptor() = 0;
 virtual void add_referenced_object() = 0;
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
 __m128 components;
 void havok_quaternion_normalize();
};
struct c_transformed_point
{
 __m128 value;
 void transform(const void *matrix, const __m128 *point);
};
// This view of havok_motion_description.h uses game vectors and float coefficients and frees its own
// property list. The destructor frees eight bytes per allocated slot in an owned list.
struct s_havok_body_description
{
 long collision_filter;
 s_havok_shape_wrapper *collision_shape;
 long broadphase_type;
 void *properties;
 long property_count;
 dword property_capacity_and_flags;
 byte field_18[8];
 hkVector4 transform_translation;
 c_component_rotation orientation;
 hkVector4 linear_velocity;
 hkVector4 angular_velocity;
 hkRotation local_inertia_matrix;
 hkVector4 local_center_of_mass;
 real inertial_mass, linear_damping, angular_damping, friction, restitution;
 byte dynamics_kind;
 s_havok_body_description();
 ~s_havok_body_description()
 {
  if (!(property_capacity_and_flags & 0x80000000))
   g_havok_memory_allocator->release_block((long)properties, (property_capacity_and_flags & 0x7fffffff) * 8, 0x12);
 }
};
class c_havok_rigid_body
{
public:
 long field_0;
 word allocation_size;
 byte field_6[0x9a];
 c_havok_rigid_body(const s_havok_body_description *description);
};

struct s_havok_object_motion_flags
{
 byte field_0[0xc0];
 word field_c0 : 5;
 word has_fixed_motion : 1;
 word field_c2 : 10;
};

// Fixed objects force motion mode 7. Layer 10 shares filter group 0x802 even if the layer changes to 2.
// Other bodies use the object slot plus one as their filter group.
// @retail 0x1d70d0
c_havok_rigid_body *havok_component_create_rigid_body(
 s_havok_component *component, s_havok_shape_wrapper *shape, bool fold_transform, bool keep_tree,
 const hkVector4 *mass_center, real surface_friction, real surface_restitution,
 const hkRotation *inertia, real mass, long motion_kind, const hkTransform *pose,
 long collision_layer, bool override_layer, real linear_drag, real angular_drag)
{
 // The indirect accesses match the original's code.
 const hkRotation *const *inertia_source = &inertia;
 volatile long *motion_override = &motion_kind;
 long filter_group = (component->object_index & 0xffff) + 1;
 s_havok_body_description description;
 c_component_rotation orientation;
 orientation.set(pose->m_rotation);
 byte *object = (byte *)OBJECT_DATUM_AT(component->object_index);
 if (TEST_FIELD_BIT(((s_havok_object_motion_flags *)object)->has_fixed_motion)) *motion_override = 7;
 if (collision_layer == 10) filter_group = 0x802;
 ((s_havok_rotation_quaternion *)&orientation)->havok_quaternion_normalize();
 description.local_center_of_mass = *mass_center;
 description.friction = surface_friction;
 description.restitution = surface_restitution;
 description.local_inertia_matrix = **inertia_source;
 description.inertial_mass = mass;
 description.transform_translation = pose->m_translation;
 description.collision_shape = shape;
 description.dynamics_kind = (byte)*motion_override;
 description.orientation = orientation;
 description.collision_filter = (filter_group << 16) | (override_layer ? 2 : collision_layer);
 description.linear_damping = linear_drag;
 description.angular_damping = angular_drag;

 // The model builder keeps the tree wrapper (0x13) when it requests fixed or keyframed motion.
 if (!keep_tree && description.collision_shape->havok_shape_get_kind() == 0x13)
  description.collision_shape = description.collision_shape->wrapped_shape;

 // For a model with one body, fold the transform wrapper (0x15) into the body's world pose.
 // Bit 6 tells the component to apply the saved inverse when reading the pose back.
 // The same inverse takes the center of mass into the child's frame.
 if (fold_transform && description.collision_shape->havok_shape_get_kind() == 0x15)
 {
  s_havok_shape_wrapper *wrapper = description.collision_shape;
  description.collision_shape = wrapper->wrapped_shape;
  s_extent_transform child_pose;
  child_pose.compose((const s_extent_transform *)pose, (const s_extent_transform *)&wrapper->local_transform);
  description.transform_translation.m_quad = child_pose.columns[3];
  description.orientation.set(*(hkRotation *)&child_pose);
  ((s_havok_rotation_quaternion *)&description.orientation)->havok_quaternion_normalize();
  component->flags |= 0x40;
  component->transform.transform_set_to_inverse(wrapper->local_transform);
  c_transformed_point child_center;
  child_center.transform(&component->transform, &description.local_center_of_mass.m_quad);
  description.local_center_of_mass.m_quad = child_center.value;
 }

 c_havok_rigid_body *storage = (c_havok_rigid_body *)
  ((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(0xa0, 0x28);
 storage->allocation_size = 0xa0;
 return new (storage) c_havok_rigid_body(&description);
}
