/* Tells the collision dispatcher which functions handle a shape inside a bounding volume (shape type
   0x11). */

#ifndef HAVOK_BOUNDING_VOLUME_REGISTRATION_H
#define HAVOK_BOUNDING_VOLUME_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Register both body orders against shape types 1 through 31 using the wildcard -1.
   The ordinary handlers go in last, so they handle a pair of bounding volumes. */
void __cdecl havok_bounding_volume_agent_register(s_havok_collision_dispatcher *table);

#endif
