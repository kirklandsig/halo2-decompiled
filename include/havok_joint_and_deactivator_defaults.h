/* Initialize joint descriptions and sleep limits in caller-supplied storage. Both joint pivots start at the origin. */

#ifndef HAVOK_JOINT_AND_DEACTIVATOR_DEFAULTS_H
#define HAVOK_JOINT_AND_DEACTIVATOR_DEFAULTS_H

void __cdecl havok_ball_socket_description_initialize(void *storage);

/* Set the default strict and relaxed sleep limits. Leave the squared shape radius unset, as -1.0f. */
void __cdecl havok_deactivator_settings_initialize(void *storage);

/* Initialize a spring description with a rest length of zero.
   The rest length must be positive to pass validation. */
void __cdecl havok_spring_description_initialize(void *storage);

#endif
