/* Registering collision handlers for a shape collection on either side of a pair. */

#ifndef PHYSLIB_COLLECTION_SWAPPED_AGENT_H
#define PHYSLIB_COLLECTION_SWAPPED_AGENT_H

struct s_physlib_collision_dispatcher;

/* Registers collections (type 2) against types 1 through 31 (wildcard -1) in both orders.
   Two collections get the collection-first handlers because those are registered last.
   The four handlers create the agent, look for penetrations, find closest points and cast. */
void __cdecl physlib_collection_agent_register(s_physlib_collision_dispatcher *dispatcher);

#endif
