/* The collision dispatcher uses one empty agent in static storage as its fallback.
   Child shapes rejected by a filter also keep this agent in their slots. */

#ifndef PHYSLIB_EMPTY_AGENT_SINGLETON_H
#define PHYSLIB_EMPTY_AGENT_SINGLETON_H

struct s_physlib_empty_agent_storage;

s_physlib_empty_agent_storage *__cdecl physlib_get_empty_pair_agent();

#endif
