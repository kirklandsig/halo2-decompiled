/* Construct default records in caller-supplied storage. The joint records are s_physlib_ball_socket_description
   and s_physlib_spring_description in physlib_joint_types.h. Both pivots start at the origin in each joint.
   The sleep settings use s_physlib_deactivation_settings in physlib_motion_deactivator.h. */

#ifndef PHYSLIB_JOINT_AND_DEACTIVATOR_DEFAULTS_H
#define PHYSLIB_JOINT_AND_DEACTIVATOR_DEFAULTS_H

void __cdecl physlib_ball_socket_description_initialize(void *storage);

/* Set the default strict and relaxed sleep limits. Leave the squared shape radius unset, as -1.0f. */
void __cdecl physlib_deactivator_settings_initialize(void *storage);

/* Initialize a spring description with a rest length of zero.
   The rest length must be positive to pass validation. */
void __cdecl physlib_spring_description_initialize(void *storage);

#endif
