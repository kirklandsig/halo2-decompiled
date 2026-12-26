/* Contact calculations use the motion of a point on a component's main body and the material properties of
   the shape or entity it touches. */

#ifndef HAVOK_CONTACT_PROPERTIES_H
#define HAVOK_CONTACT_PROPERTIES_H

#include "base_definitions.h"

union vector3f;
union point3f;
struct transform4x3f;
struct matrix3x3;
class c_material_shape;
class hkEntity;

/* Returns false without writing outputs for NONE or a missing main body. Otherwise writes the body
   transform, velocity at the world point and change from previous_velocity, then saves the new velocity.
   The relative rotation computed from transform is overwritten with the identity. */
bool __fastcall havok_component_sample_point_motion(
	long component_index, vector3f *previous_velocity, point3f const *point, transform4x3f const *transform,
	transform4x3f *matrix, vector3f *velocity, vector3f *delta_velocity, matrix3x3 *rotation);

/* Looks through a swept shape to its child. Surfaces require a valid global material index. Other
   shapes use their material pointer or fall back to the living or dead biped or creature material.
   The default material gives friction 1 and restitution 0. */
void __fastcall havok_get_contact_material(
	c_material_shape *shape, hkEntity const *entity, real *friction, real *restitution, short *material);

#endif
