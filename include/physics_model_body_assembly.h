/* Joins the rigid bodies of an object's physics model into the bodies that are simulated: which links
   between nodes still hold after damage, which bodies they connect, the shape and mass of each
   connected group, and the layer it collides in. */

#ifndef PHYSICS_MODEL_BODY_ASSEMBLY_H
#define PHYSICS_MODEL_BODY_ASSEMBLY_H

#include "base_definitions.h"

struct s_havok_component;
struct s_physics_model_owner;
class c_havok_reference_counted;
struct s_physics_body_groups;
struct hkVector4;
struct hkRotation;

/* Fixed bodies (kind 7) use layer 12 for vehicles and 1 for all other objects. */
long __fastcall havok_component_select_collision_layer(
	s_havok_component *component, long kind, s_physics_model_owner *owner, long level,
	long rigid_body_index);

/* Returns NULL for an empty group or the original shape for a single body. */
c_havok_reference_counted *__stdcall physics_model_build_group_shape(
	s_havok_component *component, s_physics_model_owner *owner, char const *kinds, char *output,
	long *output_count, s_physics_body_groups *groups, long current, dword *visited, real *mass,
	hkVector4 *center, hkRotation *inertia, bool *anchored_to_world, long *maximum, bool *can_record_impacts, bool *has_phantom);

#endif
