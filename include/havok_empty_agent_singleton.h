/* The collision dispatcher uses one empty agent in static storage as its fallback.
   Child shapes rejected by a filter also keep this agent in their slots. */

#ifndef HAVOK_EMPTY_AGENT_SINGLETON_H
#define HAVOK_EMPTY_AGENT_SINGLETON_H

struct s_havok_empty_agent_storage;

s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

#endif
