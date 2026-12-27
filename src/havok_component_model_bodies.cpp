// @flags /O2 /arch:SSE /Gr
// Builds the rigid bodies of a physics component from the physics model of its object, and picks the main
// one. havok_component_build_from_model groups the bodies and havok_component_select_main_body
// chooses the one that supplies the object pose and builds the joints.
#include "object_kinds.h"
#include "base_definitions.h"
#include "havok_components.h"
#include "bit_vector.h"
#include <string.h>
#include "havok_component_model_bodies.h"
#include "object_model_transforms.h"
#include "object_datum.h"
#include "object_lifecycle.h"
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

// The tag numbers its motion modes separately from the motion kinds used by Havok.
enum
{
	_model_body_simulation_sphere = 0,
	_model_body_simulation_scaled_sphere = 1,
	_model_body_simulation_diagonal_inertia = 2,
	_model_body_simulation_mean_velocity = 3,
	_model_body_simulation_keyframed = 4,
	_model_body_simulation_fixed = 5
};

/* s_physics_model_node::flags. The bodies of such a node keep their own motion when the rest is keyframed. */
#define k_physics_node_keeps_motion_flag 1

struct s_physics_model_owner;

/* The parts of the physics model tag that this file reads: its bodies and its nodes. s_shape_block_table in
   physics_model_blocks.h and s_physics_rigid_body in physics_model_body_assembly.h describe the rest. */
struct s_havok_model_body_definition
{
	short node_index;
	byte field_2[0x1a - 2];
	short simulation_mode;
	byte field_1c[0x90 - 0x1c];
};

struct s_physics_model_node
{
	byte unknown00[4];
	byte flags;
	byte unknown05;
	short parent;
	short sibling;
	short child;
};
CHECK_SIZE(s_physics_model_node, 0xc);

struct s_havok_model_body_tables
{
	byte field_0[0x38];
	long rigid_body_count;
	s_havok_model_body_definition *rigid_bodies;
	byte field_40[0xc8 - 0x40];
	long node_count;
	s_physics_model_node *nodes;
};

void havok_component_select_main_body(s_havok_component *component, s_physics_model_owner *owner);

/* Lists bodies by node for the version of each model region that the object currently uses.
   These versions are called the active region permutations. */
static inline void havok_component_list_active_model_bodies(s_physics_node_body_lists *lists, long object_index)
{
	physics_model_build_node_body_lists(lists, object_index, false);
}

// Builds the component's bodies and joints from its object's physics model. Returns the highest level
// among the model bodies used, or zero if the model is unavailable. Each model body has a level.
// The highest level for the whole object helps decide which phantoms act on it. A phantom is a volume
// that tracks and can push objects inside it. For a crate, each group's highest level helps select
// that group's collision layer.
// Bodies without a node come first. Each remaining group starts at a node no earlier group visited.
// uses_sweep requests swept shapes for movable bodies when swept collision is enabled.
// @retail 0x1d5940
long __stdcall havok_component_build_from_model(s_havok_component *component, bool all_fixed, bool all_keyframed, bool uses_sweep)
{
 long highest_level = 0;
 long body_level;
 dword visited_nodes[k_node_mask_dword_count];
 s_physics_node_matrices context;
 char motion_kinds[k_maximum_model_rigid_bodies];
 s_havok_model_body_result built_bodies[k_maximum_assembled_bodies];
 s_physics_body_groups body_groups;
 // The byte sum matches the original's code.
 s_object_header_datum *object_header = (s_object_header_datum *)(g_object_headers->data +
  (component->object_index & k_record_pool_index_mask) * (long)sizeof(s_object_header_datum));
 // Outside the active set, only machines can keep nonfixed bodies.
 if (!(object_header->flags & k_object_header_active) && !((1 << object_header->type) & k_object_machine_flag))
  all_fixed = true;
 if (object_model_bind_transforms(&context, component->object_index))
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
   // Keyframed bodies follow prescribed motion.
   // The model's simulation mode gives the kind of motion. Modes 0 through 3 move freely. all_fixed takes
   // precedence. all_keyframed leaves fixed bodies unchanged and those whose node keeps its motion.
   switch (definition->simulation_mode)
   {
   case _model_body_simulation_sphere: motion_kind = _havok_motion_kind_sphere; break;
   case _model_body_simulation_scaled_sphere: motion_kind = _havok_motion_kind_scaled_sphere; break;
   case _model_body_simulation_diagonal_inertia: motion_kind = _havok_motion_kind_diagonal_inertia; break;
   case _model_body_simulation_mean_velocity: motion_kind = _havok_motion_kind_mean_velocity; break;
   case _model_body_simulation_keyframed: motion_kind = _havok_motion_kind_keyframed; break;
   case _model_body_simulation_fixed: motion_kind = _havok_motion_kind_fixed; break;
   default: __assume(0);
   }
   if (all_fixed)
    motion_kind = _havok_motion_kind_fixed;
   if (all_keyframed && motion_kind != _havok_motion_kind_fixed &&
       (definition->node_index == NONE || !(tables->nodes[definition->node_index].flags & k_physics_node_keeps_motion_flag)))
    motion_kind = _havok_motion_kind_keyframed;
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
	s_physics_node_matrices *owner = (s_physics_node_matrices *)model_owner;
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
