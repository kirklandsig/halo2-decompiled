/* Registering collision handlers for a shape collection on either side of a pair. */

#ifndef HAVOK_COLLECTION_SWAPPED_AGENT_H
#define HAVOK_COLLECTION_SWAPPED_AGENT_H

struct s_havok_collision_dispatcher;

/* Registers collections (type 2) against types 1 through 31 (wildcard -1) in both orders.
   Two collections get the collection-first handlers because those are registered last.
   The four handlers create the agent, look for penetrations, find closest points and cast. */
void __cdecl havok_collection_agent_register(s_havok_collision_dispatcher *dispatcher);

#endif
