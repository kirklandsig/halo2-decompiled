/* The collision agent in havok_multiray_agents.h uses these views to report ray hits on a convex
   shape and release contacts when the agent is deleted. */

#ifndef RAY_PART_QUERIES_H
#define RAY_PART_QUERIES_H

struct s_havok_multiray_agent_body;
class c_havok_multiray_agent_collector;
class c_havok_multiray_cleanup_owner;
struct s_havok_multiray_cleanup_entry;

class c_havok_multiray_closest_view
{
public:
	/* Casts each ray of a against the convex shape of b and reports each hit in world coordinates. */
	void havok_multiray_convex_agent_closest(s_havok_multiray_agent_body const *a, s_havok_multiray_agent_body const *b, void const *input, c_havok_multiray_agent_collector *collector);
};

class c_havok_multiray_cleanup_view
{
public:
	/* Calling the destructor with 1 also frees the memory. */
	virtual void slot0(int flags) = 0;

	long field_4;
	c_havok_multiray_cleanup_owner *owner;
	/* Each ray has one entry. */
	s_havok_multiray_cleanup_entry *entries;
	int count;

	/* Returns each active contact ID to the owner and deletes the agent. */
	void havok_multiray_convex_agent_cleanup();
};

#endif
