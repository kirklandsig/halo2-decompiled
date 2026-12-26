/* The Havok type descriptors use these callbacks to initialize world settings and copy properties and
   motion between a rigid body and its description. */

#ifndef HAVOK_WORLD_AND_BODY_CALLBACKS_H
#define HAVOK_WORLD_AND_BODY_CALLBACKS_H

class c_havok_body_motion_view;
struct s_havok_body_motion_description;

/* Build the defaults in 0x90 bytes of caller storage. Islands can sleep independently and the solver
   uses four iterations. */
void __cdecl havok_world_settings_initialize(void *block);

/* Start with an empty property list. Export appends the body's properties and copies its transform,
   velocities, mass and deactivation mode. Zero inverse mass gives zero mass. */
void __cdecl havok_body_export_description(
	c_havok_body_motion_view const *object, s_havok_body_motion_description *description);

/* The body's shape, broad phase type, position and rotation stay the same. Apply the properties and request
   the motion type. The resulting type determines which settings apply. Fixed bodies skip velocity,
   damping and deactivator changes. Only dynamic bodies take the new inertia, center of mass and mass. */
void __cdecl havok_body_import_description(
	c_havok_body_motion_view *object, s_havok_body_motion_description const *description);

#endif
