/* An agent keeps what the physics library knows of a pair of bodies from one collision test to the next. The agent
   for a body made of rays (physlib_multiray_agents.h) uses these views to report ray hits on a convex shape
   and to release its contacts when it is deleted. A view is the agent itself under a smaller class:
   c_physlib_multiray_convex_agent casts its own this pointer to the view and calls the view's function.
   The members of the cleanup view therefore stand in the same order as the agent's own. */

#ifndef PHYSLIB_MULTIRAY_AGENT_VIEWS_H
#define PHYSLIB_MULTIRAY_AGENT_VIEWS_H

struct s_physlib_multiray_agent_body;
class c_physlib_multiray_agent_collector;
class c_physlib_multiray_cleanup_owner;
struct s_physlib_multiray_cleanup_entry;

/* The agent as the query for the closest points sees it. */
class c_physlib_multiray_closest_view
{
public:
	/* Hands each hit to the collector in world coordinates. The fourth component of its position is how far beyond the
	   end of the ray the hit lies, negative before the end. The body made of rays always comes first: the agent for
	   the other order of the two bodies swaps them before it calls. Nothing reads input. */
	void physlib_multiray_convex_agent_closest(
		s_physlib_multiray_agent_body const *ray_body, s_physlib_multiray_agent_body const *convex_body,
		void const *input, c_physlib_multiray_agent_collector *collector);
};

/* The agent as its cleanup sees it: one entry for each ray, with the ID of the ray's contact if it has one. */
class c_physlib_multiray_cleanup_view
{
public:
	/* Destroys the agent. Cleanup passes 1 in flags to free its memory as well. */
	virtual void destroy(int flags) = 0;

	long size_and_reference_count; /* The two shorts of c_sized_reference_base. */
	c_physlib_multiray_cleanup_owner *owner; /* The contact manager, which gave out the IDs. */
	s_physlib_multiray_cleanup_entry *entries;
	int count; /* of entries, also those of rays that hit nothing */

	/* Gives the ID of each contact back to the owner and deletes the agent. */
	void physlib_multiray_convex_agent_cleanup();
};

#endif
