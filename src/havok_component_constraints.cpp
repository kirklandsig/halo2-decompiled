// @flags /O2 /arch:SSE /Gr
/* Turns intact physics model joints into constraints between rigid bodies or between a body
   and the fixed world. Start with havok_component_build_constraints to see which joints qualify.
   joint_constraint_create builds each kind of joint from its pivots, axes and limits. */
#include "angles.h"
#include "base_definitions.h"
#include "havok_components.h"
#include "globals.h"
#include "havok_reference.h"
#include "havok_joint_types.h"
#include "havok_joint_descriptions.h"
#include <math.h>

#include "physics_constraint_iterator.h"
#include "havok_component_constraints.h"
#include "damage.h"
#include "physics_model_body_groups.h"
#include "havok_world_body_access.h"
#include "game_havok_world.h"
#include "havok_constraint_builders.h"

#define k_havok_component_constrained_to_world_flag 0x400

/* The joint's link lists overrides by kind and index. A nonzero strength replaces the friction
   of a limited hinge or ragdoll joint. Sliders always use their own friction. */
struct s_component_joint
{
	s_component_frame_pair frames;
	short override_index;
};

/* A spring specifies the distance between its anchors at rest. */
struct s_component_joint_spring
{
	byte unknown00[0x78];
	real rest_length;
};

/* A slider limits travel along its axis. */
struct s_component_joint_slider
{
	byte unknown00[0x78];
	real minimum_travel;
	real maximum_travel;
	real friction;
};

struct s_component_joint_physics
{
	byte unknown00[0x30];
	long override_count;
	s_component_joint_override_group *overrides;
	byte unknown38[0xb8 - 0x38];
	long angle_count;
	s_component_joint_angles *angles;
	byte unknownc0[0xe8 - 0xc0];
	long hinge_count;
	s_component_joint_hinge *hinges;
	byte unknownf0[0xf8 - 0xf0];
	long spring_count;
	s_component_joint_spring *springs;
	long slider_count;
	s_component_joint_slider *sliders;
};

struct s_component_joint_model_link
{
	byte unknown00[0x24];
	long physics_model_index;
};

// Joint tables in s_physics_node_matrices::physics_model_data. s_physics_model_owner in
// physics_model_body_assembly.cpp reads the body and link tables through the same pointer at 0x48.
#define s_physics_model_joint_owner_view s_physics_model_owner
struct s_physics_model_joint_owner_view
{
	byte unknown00[0x44];
	s_component_joint_model_link *model;
	s_component_joint_physics *physics_model_data;
};
#undef s_physics_model_joint_owner_view

/* Returns the component body index for a node, or NONE if no body maps to it.
   A node of NONE selects the shared slot for model bodies without a node. */
static __forceinline char rigid_body_list_get(s_list_rigid_bodies const *bodies, long node)
{
	return node == NONE ? bodies->unlisted : bodies->bodies[node];
}

/* Builds one joint in the coordinates of its two bodies. Angular limits may come in either
   order. Negate the limited hinge's angles before ordering them and converting to radians.
   Slider travel limits keep their given order. */
static __forceinline s_havok_constraint_entities *joint_constraint_create(s_havok_component *component, s_physics_model_owner *owner,
	s_list_rigid_bodies *bodies, s_component_joint *joint, s_physics_constraint_iterator *iterator, long type, long index)
{
	/* Resolve the joint frames in both bodies and look up any friction override. */
	s_component_joint_override_group *group = &owner->physics_model_data->overrides[joint->override_index];
	hkTransform frame_a, frame_b;
	hkRigidBody *rigid_body_a, *rigid_body_b;
	real strength = 0.0f;
	havok_constraint_resolve_body_frames(&frame_a, component, (s_component_frame_owner *)owner,
		bodies, &frame_b, &rigid_body_a, &rigid_body_b, &joint->frames);
	for (long entry_index = 0; entry_index < group->count; entry_index++)
	{
		s_component_joint_override *entry = &group->entries[entry_index];
		if (entry->type == iterator->joint_key.type && entry->index == iterator->joint_key.index)
		{
			strength = entry->strength;
			break;
		}
	}

	/* Each initializer fills the frame or anchors at the start of its joint description.
	   Column 2 gives the hinge axle, ragdoll plane axis or slider axis. Column 1 gives
	   the hinge reference direction, ragdoll twist axis or slider perpendicular. */
	s_havok_constraint_entities *constraint;
	switch (type)
	{
	case _physics_joint_hinge:
		{
			s_havok_hinge_defaults info;
			((s_havok_hinge_frames *)&info)->havok_hinge_frames_initialize(rigid_body_a, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad);
			constraint = (s_havok_constraint_entities *)new c_havok_hinge(&info);
		}
		break;
	case _physics_joint_limited_hinge:
		{
			s_component_joint_hinge *hinge = &owner->physics_model_data->hinges[index];
			s_havok_limited_hinge_defaults info;
			((s_havok_limited_hinge_frames *)&info)->havok_limited_hinge_frames_initialize(rigid_body_a, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad,
				&frame_a.m_rotation.m_col1.m_quad, &frame_b.m_rotation.m_col1.m_quad);
			info.friction = strength == 0.0f ? hinge->strength : strength;
			real negated_minimum = 0.0f - hinge->minimum;
			real negated_maximum = 0.0f - hinge->maximum;
			info.angle_min = (negated_minimum > negated_maximum ? negated_maximum : negated_minimum) * k_radians_per_degree;
			// The two limits use separate reads of the model angles in the original.
			negated_minimum = 0.0f - hinge->minimum;
			negated_maximum = 0.0f - hinge->maximum;
			info.angle_max = (negated_minimum > negated_maximum ? negated_minimum : negated_maximum) * k_radians_per_degree;
			constraint = (s_havok_constraint_entities *)new c_havok_limited_hinge(&info);
		}
		break;
	case _physics_joint_ragdoll:
		{
			s_component_joint_angles *angles = &owner->physics_model_data->angles[index];
			s_havok_ragdoll_defaults info;
			((s_havok_ragdoll_frames *)&info)->havok_ragdoll_frames_initialize(rigid_body_a, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad,
				&frame_a.m_rotation.m_col1.m_quad, &frame_b.m_rotation.m_col1.m_quad);
			info.twist_low = (angles->twist_minimum > angles->twist_maximum ?
				angles->twist_maximum : angles->twist_minimum) * k_radians_per_degree;
			info.twist_high = (angles->twist_minimum > angles->twist_maximum ?
				angles->twist_minimum : angles->twist_maximum) * k_radians_per_degree;

			// The ragdoll uses sines for the plane limits and the cosine of the larger cone angle.
			info.plane_low = (real)sin((angles->plane_minimum > angles->plane_maximum ?
				angles->plane_maximum : angles->plane_minimum) * k_radians_per_degree);
			info.plane_high = (real)sin((angles->plane_minimum > angles->plane_maximum ?
				angles->plane_minimum : angles->plane_maximum) * k_radians_per_degree);
			info.cone_limit = (real)cos((angles->cone_minimum > angles->cone_maximum ?
				angles->cone_minimum : angles->cone_maximum) * k_radians_per_degree);
			info.friction = strength != 0.0f ? strength : angles->strength;
			constraint = (s_havok_constraint_entities *)new c_havok_ragdoll(&info);
		}
		break;
	case _physics_joint_spring:
		{
			s_component_joint_spring *spring = &owner->physics_model_data->springs[index];
			s_havok_spring_description info;
			((s_havok_spring_anchors *)&info)->havok_spring_anchors_initialize(rigid_body_a, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad);
			info.rest_length = spring->rest_length;
			constraint = (s_havok_constraint_entities *)new c_havok_spring(&info);
		}
		break;
	case _physics_joint_ball_and_socket:
		{
			s_havok_ball_socket_description info;
			info.body_a = rigid_body_a;
			info.body_b = rigid_body_b;
			info.pivot_a = frame_a.m_translation.m_quad;
			info.pivot_b = frame_b.m_translation.m_quad;
			constraint = (s_havok_constraint_entities *)new c_havok_ball_socket(&info);
		}
		break;
	case _physics_joint_slider:
		{
			s_component_joint_slider *slider = &owner->physics_model_data->sliders[index];
			s_havok_prismatic_description info;
			((s_havok_prismatic_frames *)&info)->havok_prismatic_frames_initialize(rigid_body_a, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad,
				&frame_a.m_rotation.m_col1.m_quad, &frame_b.m_rotation.m_col1.m_quad);
			info.maximum = slider->maximum_travel;
			info.minimum = slider->minimum_travel;
			info.friction = slider->friction;
			constraint = (s_havok_constraint_entities *)new c_havok_prismatic(&info);
		}
		break;
	default:
		__assume(0);
	}
	return constraint;
}

// Builds a constraint for each intact joint between two different bodies or between a body and the world.
// The first body must be nonfixed. A joint without a second node is one to the world. It is skipped if a
// component body has a model body without a node, since NONE then stands for that body.
// If the first world joint holds the main body, the component is left without a main body.
// @retail 0x1d77d0
void __stdcall havok_component_build_constraints(s_havok_component *component, s_physics_model_owner *owner)
{
	long component_object_index = component->object_index;
	s_list_rigid_bodies bodies;
	havok_component_map_node_bodies(component_object_index, &bodies);
	s_physics_constraint_iterator iterator;
	long physics_model_index = owner->model->physics_model_index;
	iterator.physics = g_tag_instances[physics_model_index & k_tag_index_mask].bytes;
	s_component_joint *joint;
	long element_size;

	for (physics_model_constraint_iterator_begin(&iterator);
		(joint = (s_component_joint *)physics_model_constraint_iterator_get_element(&iterator, &element_size)) != NULL;
		physics_model_constraint_iterator_advance(&iterator))
	{
		long index = iterator.joint_key.index;
		long object_index = component->object_index;
		long type = iterator.joint_key.type;
		if (!damage_constraint_is_broken(object_index, type, index) && joint->frames.node_a != NONE)
		{
			// Several nodes can already belong to one body. A joint inside that body is redundant.
			long body_a = rigid_body_list_get(&bodies, joint->frames.node_a);
			long body_b = rigid_body_list_get(&bodies, joint->frames.node_b);
			if (body_a != body_b && body_a != NONE &&
				!component->rigid_bodies.data[body_a].rigid_body->m_fixed &&
				(body_b == NONE) == (joint->frames.node_b == NONE))
			{
				s_havok_constraint_entities *constraint =
					joint_constraint_create(component, owner, &bodies, joint, &iterator, type, index);
				havok_component_add_constraint(component, constraint, (short)type, (short)index);
			}
		}
	}
	// Only the first world constraint sets is_constrained_to_world and gets checked
	// against the main body. If it holds that body, the component clears both main indices.
	component->flags &= ~k_havok_component_constrained_to_world_flag;
	for (long constraint_index = 0; constraint_index < component->constraints.size; constraint_index++)
	{
		hkEntity *second_entity = component->constraints.data[constraint_index].constraint->entity_b;
		if (second_entity == (hkEntity *)havok_world_get_fixed_body(g_physics_simulation_world))
		{
			if (component->main_rigid_body_index != NONE &&
				(hkEntity *)component->rigid_bodies.data[component->main_rigid_body_index].rigid_body ==
					component->constraints.data[constraint_index].constraint->entity_a)
			{
				component->main_rigid_body_index = NONE;
				component->main_body_node_index = NONE;
			}
			component->flags |= k_havok_component_constrained_to_world_flag;
			return;
		}
	}
}
