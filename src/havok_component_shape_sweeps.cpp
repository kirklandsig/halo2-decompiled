#include "base_definitions.h"
#include "havok_shape_extents.h"
#include "havok_components.h"
#include "havok_reference.h"
#include <new>
// @flags /O2 /arch:SSE /Gr

struct s_extent_bounds
{
	__m128 lower;
	__m128 upper;
};

class c_extent_shape
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual long shape_kind() { return 0; }
	virtual void bounds(s_extent_transform const *transform, real tolerance, s_extent_bounds *result) {}
	virtual void slot7() {}
	virtual void slot8() {}
	virtual void slot9() {}
	virtual void slot10() {}
	virtual long first_key() { return NONE; }
	virtual long next_key(long key) { return NONE; }
	virtual c_extent_shape *child(long key, void *buffer) { return 0; }
	virtual void slot14() {}
	virtual long vertex_count() { return 0; }
};

class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *havok_shape_create_swept_child(long arg_0, long arg_1) = 0;
};


struct c_child_transform : c_havok_reference_counted
{
 dword user;
 long field_c;
 hkTransform transform;
 c_child_transform(c_havok_reference_counted *child);
};
class c_physics_shape_list
{
public:
 c_physics_shape_list(c_havok_reference_counted **shapes, long count);
};
class hkShape;
class c_havok_swept_shape;
bool havok_shape_is_convex(hkShape const *shape);
real __stdcall havok_shape_get_dimensions(c_extent_shape *shape, real *minimum, real *maximum);
c_havok_swept_shape *havok_shape_create_swept_child(long arg_0, void *arg_1, real arg_2);
extern real g_havok_contact_margin;

struct s_havok_transformed_child
{
 byte field_0[0xc];
 c_extent_shape *wrapped_shape;
 hkTransform transform;
};

struct s_havok_sweep_builder
{
 c_extent_shape *havok_shape_build_swept_tree(c_extent_shape *arg_0, void *arg_1, real arg_2);
};

// Builds a swept collision shape while preserving nested lists and child transforms.
// @retail 0x1d7400
c_extent_shape *s_havok_sweep_builder::havok_shape_build_swept_tree(c_extent_shape *arg_0, void *arg_1, real arg_2)
{
 c_extent_shape *result;
 real local_1, local_0;
 havok_shape_get_dimensions(arg_0, &local_1, &local_0);
 real local_2 = (local_0 * arg_2 * 0.5f + g_havok_contact_margin) * g_game_time_globals->ticks_per_second;
 if (shape_kind_is_list(arg_0->shape_kind()))
 {
  c_extent_shape *local_4[32];
  long local_5 = 0;
  for (long local_6 = arg_0->first_key(); local_6 != NONE; local_6 = arg_0->next_key(local_6))
  {
   __m128 local_7[16];
   c_extent_shape *local_8 = arg_0->child(local_6, local_7);
   if (local_8->shape_kind() == 0x11)
    local_4[local_5] = local_8;
   else if (local_8->shape_kind() == 0x15)
   {
    /* retail calls the shape test here */
#pragma inline_depth(0)
    bool local_25 = havok_shape_is_convex((hkShape *)((s_havok_transformed_child *)local_8)->wrapped_shape);
#pragma inline_depth()
    if (local_25)
    {
     c_havok_reference_counted *local_10 = (c_havok_reference_counted *)havok_shape_create_swept_child((long)((s_havok_transformed_child *)local_8)->wrapped_shape, arg_1, local_2);
     void *local_18 = ((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x50, 0x22);
     c_child_transform *local_23 = local_18 ? new (local_18) c_child_transform(local_10) : NULL;
     local_23->transform = ((s_havok_transformed_child *)local_8)->transform;
     havok_reference_remove(local_10);
     local_4[local_5] = (c_extent_shape *)local_23;
    }
    else
    {
     c_extent_shape *local_27 = ((s_havok_transformed_child *)local_8)->wrapped_shape;
     c_havok_reference_counted *local_11 = (c_havok_reference_counted *)havok_shape_build_swept_tree(local_27, arg_1, arg_2);
     void *local_19 = ((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x50, 0x22);
     c_child_transform *local_20 = local_19 ? new (local_19) c_child_transform(local_11) : NULL;
     local_20->transform = ((s_havok_transformed_child *)local_8)->transform;
     havok_reference_remove(local_11);
     local_4[local_5] = (c_extent_shape *)local_20;
    }
   }
   else
   {
#pragma inline_depth(0)
    bool local_26 = havok_shape_is_convex((hkShape *)local_8);
#pragma inline_depth()
    if (local_26)
     local_4[local_5] = (c_extent_shape *)havok_shape_create_swept_child((long)local_8, arg_1, local_2);
    else
     local_4[local_5] = havok_shape_build_swept_tree(local_8, arg_1, arg_2);
   }
   local_5++;
  }
  void *local_12 = ((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x38, 0x22);
  ((c_havok_reference_counted *)local_12)->allocation_size = 0x38;
  result = (c_extent_shape *)new (local_12) c_physics_shape_list((c_havok_reference_counted **)local_4, local_5);
  for (long local_14 = 0; local_14 < local_5; ++local_14)
   if (local_4[local_14]->shape_kind() != 0x11)
    havok_reference_remove((c_havok_reference_counted *)local_4[local_14]);
 }
 else if (arg_0->shape_kind() == 0x11)
  result = arg_0;
 else if (arg_0->shape_kind() == 0x15)
 {
  c_havok_reference_counted *local_15 = (c_havok_reference_counted *)havok_shape_create_swept_child((long)((s_havok_transformed_child *)arg_0)->wrapped_shape, arg_1, local_2);
  void *local_21 = ((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x50, 0x22);
  c_child_transform *local_22 = local_21 ? new (local_21) c_child_transform(local_15) : NULL;
  local_22->transform = ((s_havok_transformed_child *)arg_0)->transform;
  havok_reference_remove(local_15);
  result = (c_extent_shape *)local_22;
 }
 else
  result = (c_extent_shape *)havok_shape_create_swept_child((long)arg_0, arg_1, local_2);
 return result;
}

extern byte g_havok_swept_collision_enabled;

struct s_havok_sweep_body_view
{
 byte field_0[0xc];
 c_extent_shape *collision_shape;
 byte field_10[0x2c];
 c_havok_body_motion_state *movement_state;
};

// Replaces a dynamic body shape with a swept shape when enabled and marks the component.
// @retail 0x1d7300
s_havok_sweep_body_view *havok_component_enable_body_sweep(s_havok_sweep_body_view *arg_0, s_havok_sweep_builder *arg_1, real arg_2)
{
 (void)&arg_1; (void)&arg_2;
 s_havok_sweep_builder *const *local_2 = &arg_1;
 if (g_havok_swept_collision_enabled && arg_0->movement_state->kind_code() != 7 && arg_0->movement_state->kind_code() != 6)
 {
  c_extent_shape *local_0 = arg_0->collision_shape;
  c_extent_shape *local_1 = (*local_2)->havok_shape_build_swept_tree(local_0, arg_0, arg_2);
  havok_reference_remove((c_havok_reference_counted *)local_0);
  arg_0->collision_shape = local_1;
  ((s_havok_component *)*local_2)->flags |= 0x10;
 }
 return arg_0;
}
