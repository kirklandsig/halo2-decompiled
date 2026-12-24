/* Two functions of the agent that the physics library keeps for a shape made of rays and a convex shape
   (havok_multiray_agents.h). The classes show only the fields that the functions use. */

#ifndef RAY_PART_QUERIES_H
#define RAY_PART_QUERIES_H

struct s_havok_multiray_agent_body;
class c_havok_multiray_agent_collector;
class c_havok_multiray_cleanup_owner;
struct s_havok_multiray_cleanup_entry;

class c_havok_multiray_closest_view
{
public:
	/* casts each ray of a against the convex shape of b and gives every hit to the collector */
	void havok_multiray_convex_agent_closest(s_havok_multiray_agent_body const *a, s_havok_multiray_agent_body const *b, void const *input, c_havok_multiray_agent_collector *collector);
};

class c_havok_multiray_cleanup_view
{
public:
	/* the destructor; with 1 it also frees the memory */
	virtual void slot0(int flags) = 0;

	long field_4;
	c_havok_multiray_cleanup_owner *owner;
	/* one entry for each ray */
	s_havok_multiray_cleanup_entry *entries;
	int count;

	/* hands the contact id of every ray that has one back to the owner and deletes the agent */
	void havok_multiray_convex_agent_cleanup();
};

#endif
