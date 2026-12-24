#include "base_definitions.h"
#include "havok_components.h"
#include "bit_vector.h"
#include <string.h>
// @flags /O2 /arch:SSE /Gr

struct s_physics_node_matrices;
struct s_section_lists;
struct s_physics_model_owner;
struct s_physics_body_groups;
struct s_havok_sweep_body_view;
struct s_havok_model_body_result
{
 s_havok_sweep_body_view *field_0;
 char field_4[64];
 long field_44;
 bool field_48;
};
struct s_havok_model_build_context
{
 byte field_0[0x48];
 byte *field_48;
 byte *field_4c;
 transform4x3f *field_50;
};
struct s_havok_model_body_definition
{
 short field_0;
 byte field_2[0x1a - 2];
 short field_1a;
 byte field_1c[0x90 - 0x1c];
};
struct s_havok_model_body_tables
{
 byte field_0[0x38];
 long field_38;
 s_havok_model_body_definition *field_3c;
 byte field_40[0xc8 - 0x40];
 long field_c8;
 byte *field_cc;
};
struct s_havok_node_body_groups
{
 long field_0;
 struct { char field_0[64]; long field_40; } field_4[257];
};

bool object_model_bind_transforms(s_physics_node_matrices *arg_1, long arg_0);
s_section_lists *physics_model_build_node_section_lists(s_section_lists *arg_0, long arg_1, bool arg_2);
bool havok_component_build_model_body(s_havok_component *arg_0, s_physics_model_owner *arg_1, char const *arg_2,
 bool arg_3, long arg_4, long *arg_5, dword *arg_6, s_physics_body_groups *arg_7, s_havok_model_body_result *arg_8);
void __cdecl havok_array_set_capacity(void *arg_0, long arg_1, long arg_2);
void havok_component_rigid_body_add(hkRigidBody *arg_0, s_havok_component *arg_1, byte const *arg_2, long arg_3, bool arg_4);
void havok_component_select_main_body(s_havok_component *arg_0, s_physics_model_owner *arg_1);

/* the object's section lists, not all of them */
static inline void object_section_lists_1d5940(s_section_lists *lists, long object_index)
{
 physics_model_build_node_section_lists(lists, object_index, false);
}

// Builds bodies and constraints from the active model sections and returns the highest body level.
// @retail 0x1d5940
long __stdcall havok_component_build_from_model(s_havok_component *arg_0, bool arg_1, bool arg_2, bool arg_3)
{
 long local_0 = 0;
 long local_1;
 dword local_2[8];
 s_havok_model_build_context local_3;
 char local_4[64];
 s_havok_model_body_result local_5[32];
 s_havok_node_body_groups local_6;
 byte *local_7 = (byte *)g_object_headers->data + (arg_0->object_index & 0xffff) * 12;
 if (!(local_7[2] & 1) && !((1 << local_7[3]) & 0x80))
  arg_1 = true;
 if (object_model_bind_transforms((s_physics_node_matrices *)&local_3, arg_0->object_index))
 {
  object_section_lists_1d5940((s_section_lists *)&local_6, arg_0->object_index);
  s_havok_model_body_tables *local_8 = (s_havok_model_body_tables *)local_3.field_48;
  memset(local_2, 0, sizeof(local_2));
  for (long local_9 = 0; local_9 < local_8->field_38; ++local_9)
  {
   s_havok_model_body_definition *local_10 = &local_8->field_3c[local_9];
   long local_11;
   switch (local_10->field_1a)
   {
   case 0: local_11 = 2; break;
   case 1: local_11 = 3; break;
   case 2: local_11 = 4; break;
   case 3: local_11 = 5; break;
   case 4: local_11 = 6; break;
   case 5: local_11 = 7; break;
   default: __assume(0);
   }
   if (arg_1)
    local_11 = 7;
   if (arg_2 && local_11 != 7 &&
       (local_10->field_0 == NONE || !(local_8->field_cc[local_10->field_0 * 12 + 4] & 1)))
    local_11 = 6;
   local_4[local_9] = (char)local_11;
  }
  local_1 = 0;
  long local_12 = 0;
  if (havok_component_build_model_body(arg_0, (s_physics_model_owner *)&local_3, local_4, arg_3,
       NONE, &local_1, local_2, (s_physics_body_groups *)&local_6, &local_5[local_12]))
   local_12 = 1;
  if (local_1 >= 0)
   local_0 = local_1;
  for (long local_13 = 0; local_13 < ((s_havok_model_body_tables *)local_3.field_48)->field_c8; ++local_13)
  {
   if (!bit_vector_test(local_2, local_13))
   {
    local_1 = 0;
    if (havok_component_build_model_body(arg_0, (s_physics_model_owner *)&local_3, local_4, arg_3,
         local_13, &local_1, local_2, (s_physics_body_groups *)&local_6, &local_5[local_12]))
     ++local_12;
    if (local_0 <= local_1)
     local_0 = local_1;
   }
  }
  if (local_12 > 0)
  {
   s_havok_array60 *local_15 = &arg_0->rigid_bodies;
   if ((local_15->capacity_and_flags & 0x7fffffff) < local_12)
    havok_array_set_capacity(local_15, local_12, 0x60);
   for (long local_14 = 0; local_14 < local_12; ++local_14)
    havok_component_rigid_body_add((hkRigidBody *)local_5[local_14].field_0, arg_0,
     (byte const *)local_5[local_14].field_4, local_5[local_14].field_44, local_5[local_14].field_48);
  }
  havok_component_select_main_body(arg_0, (s_physics_model_owner *)&local_3);
  arg_0->unknown04 |= 0x800;
 }
 return local_0;
}

void __stdcall havok_component_build_constraints(s_havok_component *arg_0, s_physics_model_owner *arg_1);

/* picks the rigid body that drives the lowest node of the model (unknown18)
   and that node (unknown19); a lone body without a node sets flag 0x200 */
// @retail 0x1d6ad0
void havok_component_select_main_body(s_havok_component *arg_0, s_physics_model_owner *arg_1)
{
 s_havok_model_build_context *owner = (s_havok_model_build_context *)arg_1;
 long count = arg_0->rigid_bodies.size;
 arg_0->unknown18 = NONE;
 arg_0->unknown19 = NONE;
 long lowest = 0x7fffffff;
 for (long i = 0; i < arg_0->rigid_bodies.size; i++)
 {
  s_havok_component_rigid_body const *body = &arg_0->rigid_bodies.data[i];
  if (body->node_count > 0)
  {
   s_havok_model_body_definition *node = &((s_havok_model_body_tables *)owner->field_48)->field_3c[body->nodes[0]];
   if (node->field_0 == NONE)
   {
    arg_0->unknown18 = (char)i;
    arg_0->unknown19 = (char)node->field_0;
    break;
   }
   if (node->field_0 < lowest)
   {
    arg_0->unknown18 = (char)i;
    lowest = node->field_0;
    arg_0->unknown19 = (char)lowest;
   }
  }
 }
 if (count == 1 && arg_0->unknown19 == NONE)
  arg_0->unknown04 |= 0x200;
 else
  arg_0->unknown04 &= ~0x200;
 havok_component_build_constraints(arg_0, arg_1);
}

