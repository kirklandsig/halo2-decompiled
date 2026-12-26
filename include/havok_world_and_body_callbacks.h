/* The Havok type descriptors use these callbacks to initialize world settings and copy properties and
   motion between a rigid body and its description. */

#ifndef HAVOK_WORLD_AND_BODY_CALLBACKS_H
#define HAVOK_WORLD_AND_BODY_CALLBACKS_H

class c_havok_body_motion_view;
struct s_havok_body_motion_description;

/* Build the defaults in caller storage. Islands can sleep independently and the solver uses four iterations. */
void __cdecl havok_world_settings_initialize(void *block);

/* The description includes the body's transform, velocities, mass and deactivation mode. */
void __cdecl havok_body_export_description(
	c_havok_body_motion_view const *object, s_havok_body_motion_description *description);

/* Apply the entity properties and motion type. Fixed bodies skip velocity and damping changes.
   Only dynamic bodies take the new inertia, center of mass and mass. */
void __cdecl havok_body_import_description(
	c_havok_body_motion_view *object, s_havok_body_motion_description const *description);

#endif
