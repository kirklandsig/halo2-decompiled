// @flags /O2 /arch:SSE /Gr
/* Builds a constraint of the physics library for every joint of an object's physics model whose two ends
   belong to two different rigid bodies of the component. */
#include "base_definitions.h"
#include "havok_components.h"
#include "globals.h"
#include "havok_reference.h"
#include "havok_joint_types.h"
#include "havok_joint_descriptions.h"
#include <math.h>

#include "physics_constraint_iterator.h"
bool damage_constraint_is_broken(long object_index, long key_a, long key_b);

/* the rigid body of the component that each node of the model belongs to, NONE for none; unlisted stands for
   the bodies without a node */
struct s_list_rigid_bodies
{
	long count;
	char lists[256];
	char unlisted;
};

s_list_rigid_bodies *havok_component_map_node_bodies(long object_index, s_list_rigid_bodies *rigid_bodies);

/* the place and axes of a joint in the frame of each of its two nodes; node_b is NONE for a joint that holds
   the body to the world */
struct s_component_frame_pair
{
	long unknown00;
	short node_a;
	short node_b;
	transform4x3f frame_a;
	transform4x3f frame_b;
};

struct s_component_node_body_model;

struct s_component_frame_owner
{
	byte unknown00[0x48];
	s_component_node_body_model *physics;
};

struct s_component_frame_map
{
	long unknown00;
	char bodies[256];
	char fallback;
};

void havok_constraint_resolve_body_frames(hkTransform *frame_a, s_havok_component *component,
	s_component_frame_owner *owner, s_component_frame_map const *mapping, hkTransform *frame_b,
	hkRigidBody **body_a, hkRigidBody **body_b, s_component_frame_pair const *pair);

/* A joint as the physics model holds it: its frames, then the link between nodes that it belongs to. The link
   (s_component_joint_override_group) lists its joints by kind and index, each with a friction that replaces
   the joint's own unless it is 0. */
struct s_component_joint
{
	s_component_frame_pair frames;
	short override_index;
};

struct s_component_joint_override
{
	short type;
	short index;
	long unknown04;
	real strength;
};

struct s_component_joint_override_group
{
	byte unknown00[8];
	long count;
	s_component_joint_override *entries;
	byte unknown10[8];
};

/* Angles are in degrees, and strength is the friction of the joint. */
struct s_component_joint_hinge
{
	byte unknown00[0x78];
	real strength;
	real minimum, maximum;
};

struct s_component_joint_angles
{
	byte unknown00[0x78];
	real twist_minimum, twist_maximum;
	real cone_minimum, cone_maximum;
	real plane_minimum, plane_maximum;
	real strength;
};

/* a spring */
struct s_component_joint_kind3
{
	byte unknown00[0x78];
	real rest_length;
};

/* a slider */
struct s_component_joint_kind5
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
	long kind3_count;
	s_component_joint_kind3 *kind3;
	long kind5_count;
	s_component_joint_kind5 *kind5;
};

struct s_component_joint_model_link
{
	byte unknown00[0x24];
	long physics_model_index;
};

struct s_physics_model_owner
{
	byte unknown00[0x44];
	s_component_joint_model_link *model;
	s_component_joint_physics *physics;
};

/* These functions fill the description of a constraint from the two bodies and the joint's frames in them. */
struct s_havok_hinge_frames
{
	void havok_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axle_a, __m128 const *axle_b);
};

struct s_havok_limited_hinge_frames
{
	void havok_limited_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axle_a,
		__m128 const *axle_b, __m128 const *reference_a, __m128 const *reference_b);
};

struct s_havok_ragdoll_frames
{
	void havok_ragdoll_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *plane_axis_a,
		__m128 const *plane_axis_b, __m128 const *twist_axis_a, __m128 const *twist_axis_b);
};

struct s_havok_spring_anchors
{
	void havok_spring_anchors_initialize(hkRigidBody *first_body, hkRigidBody *second_body, const __m128 *anchor_a, const __m128 *anchor_b);
};

struct s_havok_prismatic_frames
{
	void havok_prismatic_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *pivot_a, __m128 const *pivot_b, __m128 const *axis_a,
		__m128 const *axis_b, __m128 const *perpendicular_a, __m128 const *perpendicular_b);
};

/* the constraints of the joint kinds 3, 4 and 5 */
typedef c_havok_spring c_component_joint_3;
typedef c_havok_ball_socket c_component_joint_4;
typedef c_havok_prismatic c_component_joint_5;

void havok_component_add_constraint(s_havok_component *component, s_havok_contact_entities *contact, short a, short b);
byte *__fastcall havok_world_get_fixed_body(hkWorld *world);
extern hkWorld *g_physics_simulation_world;

/* the rigid body a node of the model belongs to */
static __forceinline char rigid_body_list_get(s_list_rigid_bodies const *bodies, long node)
{
	return node == NONE ? bodies->unlisted : bodies->lists[node];
}

/* Builds the constraint of one joint between its two rigid bodies. The kinds are 0 hinge, 1 hinge with
   limits, 2 ragdoll joint, 3 spring, 4 ball and socket, 5 slider. Angles change from degrees to radians, and
   a pair of limits may stand in either order. The limits of a hinge also change their sign. */
static __forceinline s_havok_contact_entities *joint_constraint_create(s_havok_component *component, s_physics_model_owner *owner,
	s_list_rigid_bodies *bodies, s_component_joint *joint, s_physics_constraint_iterator *iterator, long type, long index)
{
	s_component_joint_override_group *group = &owner->physics->overrides[joint->override_index];
	hkTransform frame_a, frame_b;
	hkRigidBody *first_joint_body, *rigid_body_b;
	real strength = 0.0f;
	havok_constraint_resolve_body_frames(&frame_a, component, (s_component_frame_owner *)owner,
		(s_component_frame_map const *)bodies, &frame_b, &first_joint_body, &rigid_body_b, &joint->frames);
	for (long i = 0; i < group->count; i++)
	{
		s_component_joint_override *entry = &group->entries[i];
		if (entry->type == iterator->type && entry->index == iterator->index)
		{
			strength = entry->strength;
			break;
		}
	}
	s_havok_contact_entities *constraint;
	switch (type)
	{
	case 0:
		{
			c_component_joint_snapshot_0 info;
			((s_havok_hinge_frames *)&info)->havok_hinge_frames_initialize(first_joint_body, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad);
			constraint = (s_havok_contact_entities *)new c_havok_hinge(&info);
		}
		break;
	case 1:
		{
			s_component_joint_hinge *hinge = &owner->physics->hinges[index];
			c_component_joint_snapshot_1 info;
			((s_havok_limited_hinge_frames *)&info)->havok_limited_hinge_frames_initialize(first_joint_body, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad,
				&frame_a.m_rotation.m_col1.m_quad, &frame_b.m_rotation.m_col1.m_quad);
			info.friction = strength == 0.0f ? hinge->strength : strength;
			real lower = 0.0f - hinge->minimum;
			real upper = 0.0f - hinge->maximum;
			info.angle_min = (lower > upper ? upper : lower) * 0.01745329238474369f;
			lower = 0.0f - hinge->minimum;
			upper = 0.0f - hinge->maximum;
			info.angle_max = (lower > upper ? lower : upper) * 0.01745329238474369f;
			constraint = (s_havok_contact_entities *)new c_havok_limited_hinge(&info);
		}
		break;
	case 2:
		{
			s_component_joint_angles *angles = &owner->physics->angles[index];
			c_component_joint_snapshot_2 info;
			((s_havok_ragdoll_frames *)&info)->havok_ragdoll_frames_initialize(first_joint_body, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad,
				&frame_a.m_rotation.m_col1.m_quad, &frame_b.m_rotation.m_col1.m_quad);
			info.twist_low = (angles->twist_minimum > angles->twist_maximum ? angles->twist_maximum : angles->twist_minimum) * 0.01745329238474369f;
			info.twist_high = (angles->twist_minimum > angles->twist_maximum ? angles->twist_minimum : angles->twist_maximum) * 0.01745329238474369f;
			info.plane_low = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_maximum : angles->plane_minimum) * 0.01745329238474369f);
			info.plane_high = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_minimum : angles->plane_maximum) * 0.01745329238474369f);
			info.cone_limit = (real)cos((angles->cone_minimum > angles->cone_maximum ? angles->cone_minimum : angles->cone_maximum) * 0.01745329238474369f);
			info.friction = strength != 0.0f ? strength : angles->strength;
			constraint = (s_havok_contact_entities *)new c_havok_ragdoll(&info);
		}
		break;
	case 3:
		{
			s_component_joint_kind3 *joint3 = &owner->physics->kind3[index];
			c_component_joint_snapshot_3 info;
			((s_havok_spring_anchors *)&info)->havok_spring_anchors_initialize(first_joint_body, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad);
			info.length = joint3->rest_length;
			constraint = (s_havok_contact_entities *)new c_component_joint_3(&info);
		}
		break;
	case 4:
		{
			c_component_joint_snapshot_4 info;
			info.body_a = first_joint_body;
			info.body_b = rigid_body_b;
			info.pivot_a = frame_a.m_translation.m_quad;
			info.pivot_b = frame_b.m_translation.m_quad;
			constraint = (s_havok_contact_entities *)new c_component_joint_4(&info);
		}
		break;
	case 5:
		{
			s_component_joint_kind5 *joint5 = &owner->physics->kind5[index];
			c_component_joint_snapshot_5 info;
			((s_havok_prismatic_frames *)&info)->havok_prismatic_frames_initialize(first_joint_body, rigid_body_b,
				&frame_a.m_translation.m_quad, &frame_b.m_translation.m_quad,
				&frame_a.m_rotation.m_col2.m_quad, &frame_b.m_rotation.m_col2.m_quad,
				&frame_a.m_rotation.m_col1.m_quad, &frame_b.m_rotation.m_col1.m_quad);
			info.maximum = joint5->maximum_travel;
			info.minimum = joint5->minimum_travel;
			info.friction = joint5->friction;
			constraint = (s_havok_contact_entities *)new c_component_joint_5(&info);
		}
		break;
	default:
		__assume(0);
	}
	return constraint;
}

// Adds a constraint for each joint of the model that damage has not broken, if its ends belong to two
// different bodies and the first one is not fixed. A joint whose second node has no body is left out. The
// component gets the flag 0x400 (is_constrained_to_world) when a joint holds one of its bodies to the world,
// and it has no main body any more when that is the main body.
// @retail 0x1d77d0
void __stdcall havok_component_build_constraints(s_havok_component *component, s_physics_model_owner *owner)
{
	long component_object_index = component->object_index;
	s_list_rigid_bodies bodies;
	havok_component_map_node_bodies(component_object_index, &bodies);
	s_physics_constraint_iterator iterator;
	long physics_model_index = owner->model->physics_model_index;
	iterator.physics = g_tag_instances[physics_model_index & 0xffff].bytes;
	s_component_joint *joint;
	long element_size;
	for (physics_model_constraint_iterator_begin(&iterator); (joint = (s_component_joint *)damage_constraint_element(&iterator, &element_size)) != NULL;
		physics_model_constraint_iterator_advance(&iterator))
	{
		long index = iterator.index;
		long object_index = component->object_index;
		long type = iterator.type;
		if (!damage_constraint_is_broken(object_index, type, index) && joint->frames.node_a != NONE)
		{
			long body_a = rigid_body_list_get(&bodies, joint->frames.node_a);
			long body_b = rigid_body_list_get(&bodies, joint->frames.node_b);
			if (body_a != body_b && body_a != NONE &&
				!component->rigid_bodies.data[body_a].rigid_body->m_fixed &&
				(body_b == NONE) == (joint->frames.node_b == NONE))
			{
				s_havok_contact_entities *constraint = joint_constraint_create(component, owner, &bodies, joint, &iterator, type, index);
				havok_component_add_constraint(component, constraint, (short)type, (short)index);
			}
		}
	}
	component->flags &= ~0x400;
	for (long i = 0; i < component->constraints.size; i++)
	{
		hkEntity *entity = component->constraints.data[i].contact->entity_b;
		if (entity == (hkEntity *)havok_world_get_fixed_body(g_physics_simulation_world))
		{
			if (component->main_rigid_body_index != NONE &&
				(hkEntity *)component->rigid_bodies.data[component->main_rigid_body_index].rigid_body == component->constraints.data[i].contact->entity_a)
			{
				component->main_rigid_body_index = NONE;
				component->main_body_node_index = NONE;
			}
			component->flags |= 0x400;
			return;
		}
	}
}
