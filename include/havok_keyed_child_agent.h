/* Collection and multisphere shapes are tested child by child. The agents for both keep their child agents
   in an array of the same layout, so one cleanup function serves them. */

#ifndef HAVOK_KEYED_CHILD_AGENT_H
#define HAVOK_KEYED_CHILD_AGENT_H

class c_havok_list_child_agent;

/* A collection agent pairs the shape key of each child that passed the filter with the agent that tests
   this child against the other body. */
struct s_havok_keyed_child_agent
{
	long key;
	c_havok_list_child_agent *child;
};

/* The part of either agent that cleanup needs: the deleting destructor and the first two words of the
   child array. */
class c_havok_keyed_agent_owner
{
public:
	virtual void destroy(int flags) = 0;

	unsigned short size_and_flags;
	unsigned short reference_count;
	long contact_manager;
	s_havok_keyed_child_agent *entries;
	int count;

	/* Releases every child agent and then destroys the agent itself. */
	void havok_collection_agent_cleanup();
};

#endif
