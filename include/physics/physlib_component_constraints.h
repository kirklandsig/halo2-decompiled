/* Building joints between rigid bodies or anchoring a body to the world. */

#ifndef PHYSLIB_COMPONENT_CONSTRAINTS_H
#define PHYSLIB_COMPONENT_CONSTRAINTS_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_physlib_component;
struct s_physics_model_owner;

/* Each frame locates the joint in its node's coordinates. A world joint has node_b set to NONE. */
struct s_component_frame_pair
{
	long unknown00;
	short node_a;
	short node_b;
	transform4x3f frame_a;
	transform4x3f frame_b;
};

struct s_physics_model_tag;

/* A view of s_physics_node_matrices that reaches the bodies and nodes of the physics model. */
struct s_component_frame_owner
{
	byte unknown00[0x48];
	s_physics_model_tag *physics;
};

/* type is an e_physics_joint_kind. index selects a joint among the model's joints of that kind.
   A nonzero strength replaces the friction of a limited hinge or ragdoll joint.
   The other kinds of joint ignore it. */
struct s_component_joint_override
{
	short type;
	short index;
	long unknown04;
	real strength;
};

/* A link of the physics model, which connects two nodes or a node and the world. Its entries name the
   joints of the link, each with a strength. */
struct s_component_joint_override_group
{
	byte unknown00[8];
	long count;
	s_component_joint_override *entries;
	byte unknown10[8];
};

/* A limited hinge starts with an s_component_frame_pair and a link index at offset 0x70.
   Angles are in degrees, and strength is the friction of the joint. */
struct s_component_joint_limited_hinge
{
	byte unknown00[0x78];
	real strength;
	real minimum, maximum;
};

/* A ragdoll joint starts with an s_component_frame_pair and a link index at offset 0x70.
   Angles are in degrees, and strength is the friction of the joint. */
struct s_component_joint_ragdoll
{
	byte unknown00[0x78];
	real twist_minimum, twist_maximum;
	real cone_minimum, cone_maximum;
	real plane_minimum, plane_maximum;
	real strength;
};

/* Builds a constraint for each intact joint of the object's physics model. The caller passes
   the s_physics_node_matrices filled by object_model_bind_transforms as owner.
   The first node must map to a nonfixed body. The second must map to a different body or be
   NONE for a world joint. The component skips world joints if it contains a model body without
   a node, since NONE then maps to that body's component body.
   If the first world joint holds the main body, the component clears its main body and node indices. */
void __stdcall physlib_component_build_constraints(s_physlib_component *component, s_physics_model_owner *owner);

#endif
