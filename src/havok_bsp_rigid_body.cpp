#include "base_definitions.h"
#include "havok_components.h"
#include "havok_bsp_shape_owner.h"
#include "havok_bsp_rigid_body.h"
#include <new>
// @flags /O2 /Gr

class c_havok_block_allocator
{
public:
 virtual void slot0() = 0;
 virtual void slot1() = 0;
 virtual void slot2() = 0;
 virtual void slot3() = 0;
 virtual void *havok_shape_create_swept_child(long arg_0, long arg_1) = 0;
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
 long field_0;
 s_havok_shape_wrapper *field_4;
 long field_8;
 void *field_c;
 long field_10;
 dword field_14;
 byte field_18[8];
 hkVector4 field_20;
 c_component_rotation field_30;
 byte field_40[0x20];
 hkRotation field_60;
 hkVector4 field_90;
 real field_a0, field_a4, field_a8, field_ac, field_b0;
 byte field_b4;
 s_havok_body_description();
 ~s_havok_body_description()
 {
  if (!(field_14 & 0x80000000))
   g_havok_memory_allocator->allocate((long)field_c, (field_14 & 0x7fffffff) * 8, 0x12);
 }
};
class c_havok_rigid_body
{
public:
 long field_0;
 word field_4;
 byte field_6[0x9a];
 c_havok_rigid_body(const s_havok_body_description *arg_0);
};


struct s_havok_body_observer_list;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
volatile byte g_havok_bsp_wrap_shape_enabled = 1;
c_shape_owner *havok_bsp_create_shape_owner(c_havok_reference_counted *arg_0);
void havok_entity_component_index_set(hkEntity *entity, long component_index);

// Creates a fixed rigid body for the BSP shape and marks it as having no object component.
// @retail 0x1c3b70
void havok_bsp_create_fixed_body()
{
 c_shape_global_owner *local_0 = (c_shape_global_owner *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x30, 0x22);
 local_0->flags = 0x30;
 local_0 = new (local_0) c_shape_global_owner;
 c_shape_owner *local_1 = havok_bsp_create_shape_owner((c_havok_reference_counted *)local_0);
 *(volatile dword *)local_1->field_8 = 0xcabcabb0;
 c_havok_child_shape_wrapper *local_2 = NULL;
 if (g_havok_bsp_wrap_shape_enabled)
 {
  c_havok_child_shape_wrapper *local_6 = (c_havok_child_shape_wrapper *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x10, 0x22);
  local_6->field_8 = 0;
  local_6->flags = 0x10;
  local_6->unknown06 = 1;
  local_6 = new (local_6) c_havok_child_shape_wrapper;
  local_6->field_c = (c_havok_reference_counted *)local_1;
  ++local_1->unknown06;
  local_2 = local_6;
  local_6->field_8 = 0xcabcabb0;
 }
 s_havok_body_description local_3;
 local_3.field_4 = (s_havok_shape_wrapper *)(g_havok_bsp_wrap_shape_enabled ? (void *)local_2 : (void *)local_1);
 local_3.field_0 = 1;
 local_3.field_b4 = 7;
 c_havok_rigid_body *local_4 = (c_havok_rigid_body *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0xa0, 0x28);
 local_4->field_4 = 0xa0;
 local_4 = new (local_4) c_havok_rigid_body(&local_3);
 g_havok_bsp_rigid_body = (s_havok_body_observer_list *)local_4;
 havok_entity_component_index_set((hkEntity *)local_4, NONE);
 havok_reference_remove((c_havok_reference_counted *)local_1);
 havok_reference_remove((c_havok_reference_counted *)local_0);
 if (g_havok_bsp_wrap_shape_enabled) havok_reference_remove((c_havok_reference_counted *)local_2);
}
