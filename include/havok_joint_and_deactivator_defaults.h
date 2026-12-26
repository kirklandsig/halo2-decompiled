/* Initialize joint descriptions and sleep limits in caller-supplied storage. Both joint pivots start at the origin. */

#ifndef HAVOK_JOINT_AND_DEACTIVATOR_DEFAULTS_H
#define HAVOK_JOINT_AND_DEACTIVATOR_DEFAULTS_H

void __cdecl havok_ball_socket_description_initialize(void *storage);

/* Start with the default strict and relaxed limits and no cached shape radius. */
void __cdecl havok_deactivator_settings_initialize(void *storage);

/* The spring starts at zero length. It needs a positive length to pass validation. */
void __cdecl havok_spring_description_initialize(void *storage);

#endif
