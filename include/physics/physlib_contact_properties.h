/* Two separate lookups. A component holds the rigid bodies of one game object. The first function samples the
   velocity of a point that moves with a component's main body. The walking code uses it for the object that
   carries a character. The second gives the material index, friction and restitution for one side of a contact. */

#ifndef PHYSLIB_CONTACT_PROPERTIES_H
#define PHYSLIB_CONTACT_PROPERTIES_H

#include "base_definitions.h"

union vector3f;
union point3f;
struct transform4x3f;
struct matrix3x3;
class c_material_shape;
class c_physlib_entity_view;

/* Returns true when it samples the motion of a world point on the component's main body.
   Writes the velocity at the point and its change from previous_velocity. Then it stores the new velocity
   in previous_velocity and writes the body transform. The relative rotation computed from reference_transform
   is overwritten with the identity.
   Returns false without writing outputs for NONE or a missing main body. */
bool __fastcall physlib_component_sample_point_motion(
	long component_index, vector3f *previous_velocity, point3f const *point, transform4x3f const *reference_transform,
	transform4x3f *body_transform_out, vector3f *velocity, vector3f *delta_velocity, matrix3x3 *rotation);

/* Gets the material index, friction and restitution for one side of a contact.
   Looks through a swept shape to its child. Surfaces require a valid global material index. Other
   shapes use their material pointer if present. User data from 1 through 16 is a shape number.
   Without a pointer, bipeds and creatures supply friction and restitution from the entity and a
   living or dead material index from the definition. All other cases use the default index,
   friction 1 and restitution 0. */
void __fastcall physlib_get_contact_material(
	c_material_shape *shape, c_physlib_entity_view const *entity, real *friction, real *restitution, short *material);

#endif
