/* The collision dispatcher handles transform shapes on either side of a shape pair. */

#ifndef HAVOK_TRANSFORM_REGISTRATION_H
#define HAVOK_TRANSFORM_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Kind 21 selects the transform shape. The wildcard -1 matches kinds 1 through 31. The second registration
   gives two transform shapes the ordinary handlers. */
void __cdecl havok_transform_agent_register(s_havok_collision_dispatcher *table);

#endif
