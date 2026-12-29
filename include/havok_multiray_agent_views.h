/* The physics library keeps an agent for each pair of bodies that it tests against each other. The agent
   for a body made of rays (havok_multiray_agents.h) uses these views to report ray hits on a convex shape
   and to release its contacts when it is deleted. A view is the agent itself under a smaller class:
   c_havok_multiray_convex_agent casts its own this pointer to the view and calls the view's function.
   The members of the cleanup view therefore stand in the same order as the agent's own. */

#ifndef HAVOK_MULTIRAY_AGENT_VIEWS_H
#define HAVOK_MULTIRAY_AGENT_VIEWS_H

struct s_havok_multiray_agent_body;
class c_havok_multiray_agent_collector;
class c_havok_multiray_cleanup_owner;
struct s_havok_multiray_cleanup_entry;

/* The agent receives the ray body first, including when the dispatcher swaps the pair. */
class c_havok_multiray_closest_view
{
public:
	/* Reports each hit in world coordinates. The fourth position component gives signed distance
	   from the ray end, negative before the end. The query input is unused. */
	void havok_multiray_convex_agent_closest(
		s_havok_multiray_agent_body const *ray_body, s_havok_multiray_agent_body const *convex_body,
		void const *input, c_havok_multiray_agent_collector *collector);
};

/* The agent keeps one contact entry per ray. The contact manager owns the active IDs. */
class c_havok_multiray_cleanup_view
{
public:
	/* Destroys the agent. Cleanup passes 1 in flags to free its memory as well. */
	virtual void destroy(int flags) = 0;

	long size_and_reference_count; /* The two shorts of c_sized_reference_base. */
	c_havok_multiray_cleanup_owner *owner;
	s_havok_multiray_cleanup_entry *entries;
	int count;

	/* Returns each active contact ID to the owner and deletes the agent. */
	void havok_multiray_convex_agent_cleanup();
};

#endif
