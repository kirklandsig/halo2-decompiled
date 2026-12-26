/* Shape pairs excluded by a collision filter share one empty agent in static storage. */

#ifndef HAVOK_EMPTY_AGENT_SINGLETON_H
#define HAVOK_EMPTY_AGENT_SINGLETON_H

struct s_havok_empty_agent_storage;

s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

#endif
