/* Collision agent of a pair whose second shape is a shape collection. */

#ifndef HAVOK_COLLECTION_SWAPPED_AGENT_H
#define HAVOK_COLLECTION_SWAPPED_AGENT_H

struct s_havok_collision_dispatcher;

/* Registers collections (type 2) against any type (-1) in both orders. The four handlers create the
   agent, look for penetrations, find closest points and cast. */
void __cdecl havok_collection_agent_register(s_havok_collision_dispatcher *dispatcher);

#endif
