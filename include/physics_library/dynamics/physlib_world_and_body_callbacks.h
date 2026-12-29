/* The physics library's type descriptors use these callbacks to initialize world settings and copy
   properties and motion between a rigid body and its description. */

#ifndef PHYSLIB_WORLD_AND_BODY_CALLBACKS_H
#define PHYSLIB_WORLD_AND_BODY_CALLBACKS_H

class c_physlib_body_motion_view;
struct s_physlib_body_motion_description;

/* Builds the default s_physlib_world_settings in block. The caller supplies the storage of 0x90 bytes.
   By default the solver uses four iterations and islands can sleep independently. An island is a group
   of bodies simulated together. */
void __cdecl physlib_world_settings_initialize(void *block);

/* Exports the body's properties, transform, velocities, mass and deactivation mode.
   The destination property list must start empty because export appends the properties.
   Zero inverse mass gives zero mass. */
void __cdecl physlib_body_export_description(
	c_physlib_body_motion_view const *object, s_physlib_body_motion_description *description);

/* Applies the description's properties and requests its motion type.
   The body's shape, broad phase type, position and rotation stay the same.
   The resulting motion type determines which settings apply. Fixed bodies skip changes
   to velocity, damping and the deactivator, which determines when the body goes to sleep.
   Only dynamic bodies take the new inertia, center of mass and mass. */
void __cdecl physlib_body_import_description(
	c_physlib_body_motion_view *object, s_physlib_body_motion_description const *description);

#endif
