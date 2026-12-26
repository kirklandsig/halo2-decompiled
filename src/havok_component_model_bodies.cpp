// @flags /O2 /arch:SSE /Gr
// Builds the rigid bodies of a physics component from the physics model of its object, and picks the main
// one.
#include "object_kinds.h"
#include "base_definitions.h"
#include "havok_components.h"
#include "bit_vector.h"
#include <string.h>
#include "havok_component_model_bodies.h"
#include "object_model_transforms.h"
#include "physics_model_body_groups.h"
#include "havok_component_body_creation.h"
#include "havok_growable_array.h"
#include "havok_component_constraints.h"
#if GAME_BUILD
#include "game_notes.h"
#endif

enum
{
	k_maximum_assembled_bodies = 32,
	k_maximum_signed_long = 0x7fffffff
};

#define k_havok_component_single_root_body_flag 0x200

struct s_physics_node_matrices;
struct s_physics_model_owner;

// What object_model_bind_transforms gathers about the object: field_4c is the permutation of each region and
// field_50 the matrices of the nodes.
struct s_havok_model_build_context
{
	byte field_0[0x48];
	byte *physics_model_data;
	byte *field_4c;
	transform4x3f *field_50;
};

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

void havok_component_select_main_body(s_havok_component *component, s_physics_model_owner *owner);

/* Lists bodies by node for the object's active region permutations only. */
static inline void havok_component_list_active_model_bodies(s_physics_node_body_lists *lists, long object_index)
{
	physics_model_build_node_body_lists(lists, object_index, false);
}

// Builds bodies and joints and returns the highest body level, or zero if the model is unavailable.
// Bodies without a node come first. Each remaining group starts at a node no earlier group visited.
// uses_sweep requests swept shapes for movable bodies when swept collision is enabled.
// @retail 0x1d5940
long __stdcall havok_component_build_from_model(s_havok_component *component, bool all_fixed, bool all_keyframed, bool uses_sweep)
{
 long highest_level = 0;
 long body_level;
 dword visited_nodes[k_node_mask_dword_count];
 s_havok_model_build_context context;
 char motion_kinds[k_maximum_model_rigid_bodies];
 s_havok_model_body_result built_bodies[k_maximum_assembled_bodies];
 s_physics_body_groups body_groups;
 byte *object_header = (byte *)g_object_headers->data + (component->object_index & 0xffff) * 12;
 // Outside the active set, only machines (type 7) can keep nonfixed bodies.
 if (!(object_header[2] & 1) && !((1 << object_header[3]) & k_object_machine_flag))
  all_fixed = true;
 if (object_model_bind_transforms((s_physics_node_matrices *)&context, component->object_index))
 {
#if GAME_BUILD
  /* The tables here end at 64 bodies and 256 nodes, and the console writes past them. An object with more than that is
     treated like one without a physics model. */
  s_havok_model_body_tables const *model = (s_havok_model_body_tables const *)context.physics_model_data;
  if (model->rigid_body_count > k_maximum_model_rigid_bodies || model->node_count > k_maximum_physics_model_nodes)
  {
   port_game_note("this level has an object with more than 64 solid parts or 256 bones: all of its solid parts are left out");
   return highest_level;
  }
#endif
  havok_component_list_active_model_bodies((s_physics_node_body_lists *)&body_groups, component->object_index);
  s_havok_model_body_tables *tables = (s_havok_model_body_tables *)context.physics_model_data;
  memset(visited_nodes, 0, sizeof(visited_nodes));
  for (long definition_index = 0; definition_index < tables->rigid_body_count; ++definition_index)
  {
   s_havok_model_body_definition *definition = &tables->rigid_bodies[definition_index];
   long motion_kind;
   // Kinds 2 through 5 move freely, 6 is keyframed and 7 is fixed. all_fixed takes precedence.
   // all_keyframed leaves fixed bodies and bodies whose node has bit 0 set unchanged.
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

  // Start with the bodies without a node. Each build also visits the linked nodes
  // whose bodies it combines into the same simulated body.
  body_level = 0;
  long built_count = 0;
  if (havok_component_build_model_body(component, (s_physics_model_owner *)&context, motion_kinds, uses_sweep,
       NONE, &body_level, visited_nodes, &body_groups, &built_bodies[built_count]))
   built_count = 1;
  if (body_level >= 0)
   highest_level = body_level;
  for (long current_node = 0; current_node < ((s_havok_model_body_tables *)context.physics_model_data)->node_count; ++current_node)
  {
   if (!bit_vector_test(visited_nodes, current_node))
   {
#if GAME_BUILD /* The console writes the 33rd body past the end of built_bodies. */
    if (built_count == NUMBEROF(built_bodies))
    {
     if (body_groups.lists[current_node].count == 0)
      continue;
     port_game_note("this level has an object with more than 32 solid parts that move alone: the rest of them are left out");
     break;
    }
#endif
    body_level = 0;
    if (havok_component_build_model_body(component, (s_physics_model_owner *)&context, motion_kinds, uses_sweep,
         current_node, &body_level, visited_nodes, &body_groups, &built_bodies[built_count]))
     ++built_count;
    if (highest_level <= body_level)
     highest_level = body_level;
   }
  }

  // Reserve space for the simulated bodies and attach each one's list of model body indices.
  if (built_count > 0)
  {
   s_havok_component_rigid_body_array *body_array = &component->rigid_bodies;
   if ((body_array->capacity_and_flags & k_havok_array_capacity_mask) < built_count)
    havok_array_set_capacity(body_array, built_count, (long)sizeof(s_havok_component_rigid_body));
   for (long built_index = 0; built_index < built_count; ++built_index)
    havok_component_rigid_body_add((hkRigidBody *)built_bodies[built_index].rigid_body, component,
     (byte const *)built_bodies[built_index].model_body_indices, built_bodies[built_index].model_body_count,
     built_bodies[built_index].can_record_impacts);
  }
  havok_component_select_main_body(component, (s_physics_model_owner *)&context);
  component->flags |= k_havok_component_uses_physics_model_flag;
 }
 return highest_level;
}

/* Uses the first model body in each group to pick the main body. A group without a node wins,
   otherwise the lowest node index wins. A lone body without a node sets is_single_root_body.
   Building the joints can clear the choice if the first world joint holds the chosen body. */
// @retail 0x1d6ad0
void havok_component_select_main_body(s_havok_component *component, s_physics_model_owner *model_owner)
{
	s_havok_model_build_context *owner = (s_havok_model_build_context *)model_owner;
	long rigid_body_count = component->rigid_bodies.size;
	component->main_rigid_body_index = NONE;
	component->main_body_node_index = NONE;
	long lowest_node_index = k_maximum_signed_long;
	for (long body_index = 0; body_index < component->rigid_bodies.size; body_index++)
	{
		s_havok_component_rigid_body const *body = &component->rigid_bodies.data[body_index];
		if (body->model_body_count > 0)
		{
			// The first model body's node is the candidate.
			s_havok_model_body_definition *model_body =
				&((s_havok_model_body_tables *)owner->physics_model_data)->rigid_bodies[body->model_body_indices[0]];
			if (model_body->node_index == NONE)
			{
				component->main_rigid_body_index = (char)body_index;
				component->main_body_node_index = (char)model_body->node_index;
				break;
			}
			if (model_body->node_index < lowest_node_index)
			{
				component->main_rigid_body_index = (char)body_index;
				lowest_node_index = model_body->node_index;
				component->main_body_node_index = (char)lowest_node_index;
			}
		}
	}
	if (rigid_body_count == 1 && component->main_body_node_index == NONE)
	{
		component->flags |= k_havok_component_single_root_body_flag;
	}
	else
	{
		component->flags &= ~k_havok_component_single_root_body_flag;
	}
	havok_component_build_constraints(component, model_owner);
}
