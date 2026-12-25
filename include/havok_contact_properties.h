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

/* Reports the change since the previous velocity sample and saves the current sample. The returned
   rotation is always the identity on success, even after computing the relative rotation. */
bool __fastcall havok_component_sample_point_motion(
	long component_index, vector3f *previous_velocity, point3f const *point, transform4x3f const *transform,
	transform4x3f *matrix, vector3f *velocity, vector3f *delta_velocity, matrix3x3 *rotation);

/* A swept shape uses its child for the material lookup. */
void __fastcall havok_get_contact_material(
	c_material_shape *shape, hkEntity const *entity, real *friction, real *restitution, short *material);

#endif
