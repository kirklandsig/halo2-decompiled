/* What the PC version does with a weapon or arms that have more bones in first person than the 64 that the game keeps
   places for. As a level loads, port/runtime/level_data.cpp leaves out the rest of the bones, of the model and of its
   animations. The model can then have bones that its animations lack. The console would show neither the weapon nor the
   arms. The PC version lets such a bone hang on its parent as it does at rest. */

#ifndef FIRST_PERSON_LIMITS_H
#define FIRST_PERSON_LIMITS_H

#include "port_differences.h"

#if GAME_BUILD

#include "animation_graph_lookups.h"
#include "first_person_storage.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "render_model_tag.h"
#include "scratch_pose.h"

/* For a bone of the model that the animations lack, returns the animated bone that its parent is mapped to, or NONE.
   The map already has the bones in front of this one. Only animations that fill their table can have lost a bone. */
inline long first_person_animated_parent(s_render_model_tag_view const *model, s_graph_tag const *graph, long const *node_map,
	long bone)
{
	long parent = model->nodes[bone].parent_node_index;

	return graph->node_count == MAXIMUM_FIRST_PERSON_NODES && parent >= 0 && parent < bone ? node_map[parent] : NONE;
}

/* Returns true if a bone of the model has no animated bone of its own and the map gives it that of its parent. */
inline bool first_person_bone_hangs_on_parent(s_render_model_tag_view const *model, long const *node_map, long bone)
{
	long parent = model->nodes[bone].parent_node_index;

	return node_map[bone] != NONE && parent >= 0 && parent < bone && node_map[bone] == node_map[parent] &&
		model->nodes[bone].name != model->nodes[parent].name;
}

/* Places a bone that hangs on its parent, whose matrix has to be there already, and returns true. Leaves any other bone
   alone and returns false. */
inline bool first_person_bone_place_on_parent(s_render_model_tag_view const *model, long const *node_map, long bone,
	transform4x3f *matrices)
{
	s_render_model_node const *node = &model->nodes[bone];
	rigid_transform_scaled rest;
	transform4x3f on_parent;

	if (!first_person_bone_hangs_on_parent(model, node_map, bone))
		return false;
	rest.rotation = node->default_rotation;
	rest.position = node->default_translation;
	rest.scale = 1.0f;
	matrix4x3_from_rigid_transform(&on_parent, &rest);
	matrix4x3_concatenate(&matrices[node->parent_node_index], &on_parent, &matrices[bone]);
	return true;
}

#endif

#endif
