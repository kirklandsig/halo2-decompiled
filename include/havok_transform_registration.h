/* Registers collision handlers with the dispatcher for transform shapes on either side of a shape pair. */

#ifndef HAVOK_TRANSFORM_REGISTRATION_H
#define HAVOK_TRANSFORM_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers swapped handlers when the transform shape comes second, then ordinary handlers when it comes first.
   Kind 21 selects the transform shape. The wildcard -1 matches kinds 1 through 31.
   Both registrations match a pair of transform shapes. The second gives that pair the ordinary handlers. */
void __cdecl havok_transform_agent_register(s_havok_collision_dispatcher *table);

#endif
