// @flags /O2 /arch:SSE /Gr
// Builds the rigid bodies of a physics component from the physics model of its object, and picks the main
// one.
#include "base_definitions.h"
#include "havok_components.h"
#include "bit_vector.h"
#include <string.h>

struct s_physics_node_matrices;
struct s_section_lists;
struct s_physics_model_owner;
struct s_physics_body_groups;
struct s_havok_sweep_body_view;

// A body built from a physics model, and the model's bodies it stands for.
struct s_havok_model_body_result
{
 s_havok_sweep_body_view *rigid_body;
 char model_body_indices[64];
 long model_body_count;
 bool can_record_impacts;
};

// What object_model_bind_transforms gathers about the object: field_4c is the permutation of each region and
// field_50 the matrices of the nodes.
struct s_havok_model_build_context
{
 byte field_0[0x48];
 byte *physics_model;
 byte *field_4c;
 transform4x3f *field_50;
};

// A rigid body of the physics model.
struct s_havok_model_body_definition
{
 short node_index;
 byte field_2[0x1a - 2];
 short simulation_mode;
 byte field_1c[0x90 - 0x1c];
};
struct s_havok_model_body_tables
{
 byte field_0[0x38];
 long rigid_body_count;
 s_havok_model_body_definition *rigid_bodies;
 byte field_40[0xc8 - 0x40];
 long node_count;
 byte *nodes;
};

// The model's bodies of each node; the last group has the bodies without a node.
struct s_havok_node_body_groups
{
 long field_0;
 struct { char field_0[64]; long field_40; } field_4[257];
};

bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);
s_section_lists *physics_model_build_node_section_lists(s_section_lists *lists, long object_index, bool all_sections);
bool havok_component_build_model_body(s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds,
 bool uses_sweep, long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups, s_havok_model_body_result *result);
void __cdecl havok_array_set_capacity(void *array, long capacity, long element_size);
void havok_component_rigid_body_add(hkRigidBody *body, s_havok_component *component, byte const *body_indices, long body_count, bool records_impacts);
void havok_component_select_main_body(s_havok_component *component, s_physics_model_owner *owner);

/* lists the model's bodies by node, only those of the object's active region permutations */
static inline void havok_component_list_active_sections(s_section_lists *lists, long object_index)
{
 physics_model_build_node_section_lists(lists, object_index, false);
}

// Builds the bodies and joints of a component from the physics model and returns the highest level of the
// bodies. First come the bodies without a node, then those of each node that no earlier body included. The
// bodies' motion kinds are 2 to 5 for movable ones, 6 for keyframed and 7 for fixed. All are fixed if
// all_fixed is set, or if the object is outside the active set and is no machine (object type 7). With
// all_keyframed only the bodies whose node has flag 1 keep their own kind. uses_sweep gives the movable
// bodies swept shapes.
// @retail 0x1d5940
long __stdcall havok_component_build_from_model(s_havok_component *component, bool all_fixed, bool all_keyframed, bool uses_sweep)
{
 long highest_level = 0;
 long body_level;
 dword visited_nodes[8];
 s_havok_model_build_context context;
 char motion_kinds[64];
 s_havok_model_body_result built_bodies[32];
 s_havok_node_body_groups body_groups;
 byte *object_header = (byte *)g_object_headers->data + (component->object_index & 0xffff) * 12;
 if (!(object_header[2] & 1) && !((1 << object_header[3]) & 0x80))
  all_fixed = true;
 if (object_model_bind_transforms((s_physics_node_matrices *)&context, component->object_index))
 {
  havok_component_list_active_sections((s_section_lists *)&body_groups, component->object_index);
  s_havok_model_body_tables *tables = (s_havok_model_body_tables *)context.physics_model;
  memset(visited_nodes, 0, sizeof(visited_nodes));
  for (long definition_index = 0; definition_index < tables->rigid_body_count; ++definition_index)
  {
   s_havok_model_body_definition *definition = &tables->rigid_bodies[definition_index];
   long motion_kind;
   switch (definition->simulation_mode)
   {
   case 0: motion_kind = 2; break;
   case 1: motion_kind = 3; break;
   case 2: motion_kind = 4; break;
   case 3: motion_kind = 5; break;
   case 4: motion_kind = 6; break;
   case 5: motion_kind = 7; break;
   default: __assume(0);
   }
   if (all_fixed)
    motion_kind = 7;
   if (all_keyframed && motion_kind != 7 &&
       (definition->node_index == NONE || !(tables->nodes[definition->node_index * 12 + 4] & 1)))
    motion_kind = 6;
   motion_kinds[definition_index] = (char)motion_kind;
  }
  body_level = 0;
  long built_count = 0;
  if (havok_component_build_model_body(component, (s_physics_model_owner *)&context, motion_kinds, uses_sweep,
       NONE, &body_level, visited_nodes, (s_physics_body_groups *)&body_groups, &built_bodies[built_count]))
   built_count = 1;
  if (body_level >= 0)
   highest_level = body_level;
  for (long current_node = 0; current_node < ((s_havok_model_body_tables *)context.physics_model)->node_count; ++current_node)
  {
   if (!bit_vector_test(visited_nodes, current_node))
   {
    body_level = 0;
    if (havok_component_build_model_body(component, (s_physics_model_owner *)&context, motion_kinds, uses_sweep,
         current_node, &body_level, visited_nodes, (s_physics_body_groups *)&body_groups, &built_bodies[built_count]))
     ++built_count;
    if (highest_level <= body_level)
     highest_level = body_level;
   }
  }
  if (built_count > 0)
  {
   s_havok_array60 *body_array = &component->rigid_bodies;
   if ((body_array->capacity_and_flags & 0x7fffffff) < built_count)
    havok_array_set_capacity(body_array, built_count, 0x60);
   for (long built_index = 0; built_index < built_count; ++built_index)
    havok_component_rigid_body_add((hkRigidBody *)built_bodies[built_index].rigid_body, component,
     (byte const *)built_bodies[built_index].model_body_indices, built_bodies[built_index].model_body_count, built_bodies[built_index].can_record_impacts);
  }
  havok_component_select_main_body(component, (s_physics_model_owner *)&context);
  component->flags |= 0x800;
 }
 return highest_level;
}

void __stdcall havok_component_build_constraints(s_havok_component *component, s_physics_model_owner *owner);

/* Picks the main body: a body without a node, or else the one with the lowest node, and keeps that node in
   main_body_node_index. A lone body without a node sets the flag 0x200 (is_single_root_body). Then it builds
   the joints. */
// @retail 0x1d6ad0
void havok_component_select_main_body(s_havok_component *component, s_physics_model_owner *model_owner)
{
 s_havok_model_build_context *owner = (s_havok_model_build_context *)model_owner;
 long count = component->rigid_bodies.size;
 component->main_rigid_body_index = NONE;
 component->main_body_node_index = NONE;
 long lowest = 0x7fffffff;
 for (long i = 0; i < component->rigid_bodies.size; i++)
 {
  s_havok_component_rigid_body const *body = &component->rigid_bodies.data[i];
  if (body->node_count > 0)
  {
   s_havok_model_body_definition *node = &((s_havok_model_body_tables *)owner->physics_model)->rigid_bodies[body->nodes[0]];
   if (node->node_index == NONE)
   {
    component->main_rigid_body_index = (char)i;
    component->main_body_node_index = (char)node->node_index;
    break;
   }
   if (node->node_index < lowest)
   {
    component->main_rigid_body_index = (char)i;
    lowest = node->node_index;
    component->main_body_node_index = (char)lowest;
   }
  }
 }
 if (count == 1 && component->main_body_node_index == NONE)
  component->flags |= 0x200;
 else
  component->flags &= ~0x200;
 havok_component_build_constraints(component, model_owner);
}

