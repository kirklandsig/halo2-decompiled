// @flags /O2 /Gr
// Builds the fixed physics body of the level.
#include "base_definitions.h"
#include "havok_components.h"
#include "havok_bsp_shape_owner.h"
#include "havok_bsp_rigid_body.h"
#include <new>

// The allocator of the physics library. Its last function here returns a block of size bytes; tag is a number
// for what the block is used for.
class c_havok_block_allocator
{
public:
 virtual void slot0() = 0;
 virtual void slot1() = 0;
 virtual void slot2() = 0;
 virtual void slot3() = 0;
 virtual void *havok_shape_create_swept_child(long size, long tag) = 0;
};
struct s_havok_shape_wrapper;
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
 hkVector4 field_20;
 c_component_rotation field_30;
 byte field_40[0x20];
 hkRotation field_60;
 hkVector4 field_90;
 real field_a0, field_a4, field_a8, field_ac, field_b0;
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
 c_havok_rigid_body(const s_havok_body_description *description);
};

struct s_havok_body_observer_list;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
// Puts the level's shape into a child shape wrapper. No code changes it.
volatile byte g_havok_bsp_wrap_shape_enabled = 1;
c_shape_owner *havok_bsp_create_shape_owner(c_havok_reference_counted *collection);
void havok_entity_component_index_set(hkEntity *entity, long component_index);

// Creates the fixed body (dynamics mode 7) from the collection of the level's surfaces and its search tree.
// The user value 0xcabcabb0 marks the level's shape for havok_cd_body_shape_key_get. The component index NONE
// says that the body belongs to no object. The references taken here are dropped at the end, because the body
// holds its own. Some fields are set before the constructors run, to match the original's code.
// @retail 0x1c3b70
void havok_bsp_create_fixed_body()
{
 c_shape_global_owner *collection = (c_shape_global_owner *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x30, 0x22);
 collection->flags = 0x30;
 collection = new (collection) c_shape_global_owner;
 c_shape_owner *shape_owner = havok_bsp_create_shape_owner((c_havok_reference_counted *)collection);
 *(volatile dword *)shape_owner->user_data = 0xcabcabb0;
 c_havok_child_shape_wrapper *wrapper = NULL;
 if (g_havok_bsp_wrap_shape_enabled)
 {
  c_havok_child_shape_wrapper *new_wrapper = (c_havok_child_shape_wrapper *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x10, 0x22);
  new_wrapper->user_value = 0;
  new_wrapper->flags = 0x10;
  new_wrapper->reference_count = 1;
  new_wrapper = new (new_wrapper) c_havok_child_shape_wrapper;
  new_wrapper->wrapped_shape = (c_havok_reference_counted *)shape_owner;
  ++shape_owner->reference_count;
  wrapper = new_wrapper;
  new_wrapper->user_value = 0xcabcabb0;
 }
 s_havok_body_description description;
 description.collision_shape = (s_havok_shape_wrapper *)(g_havok_bsp_wrap_shape_enabled ? (void *)wrapper : (void *)shape_owner);
 description.collision_filter = 1;
 description.dynamics_mode = 7;
 c_havok_rigid_body *body = (c_havok_rigid_body *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0xa0, 0x28);
 body->allocation_size = 0xa0;
 body = new (body) c_havok_rigid_body(&description);
 g_havok_bsp_rigid_body = (s_havok_body_observer_list *)body;
 havok_entity_component_index_set((hkEntity *)body, NONE);
 havok_reference_remove((c_havok_reference_counted *)shape_owner);
 havok_reference_remove((c_havok_reference_counted *)collection);
 if (g_havok_bsp_wrap_shape_enabled) havok_reference_remove((c_havok_reference_counted *)wrapper);
}
