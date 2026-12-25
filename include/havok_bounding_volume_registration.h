/* Tells the collision dispatcher which functions handle a shape inside a bounding volume (shape type
   0x11). */

#ifndef HAVOK_BOUNDING_VOLUME_REGISTRATION_H
#define HAVOK_BOUNDING_VOLUME_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers the functions against every shape type (-1 stands for any), once for each order of the pair. */
void __cdecl havok_bounding_volume_agent_register(s_havok_collision_dispatcher *table);

#endif
