#ifndef HAVOK_KEYED_CHILD_AGENT_H
#define HAVOK_KEYED_CHILD_AGENT_H

class c_havok_list_child_agent;

/* One entry in the collection agent for a child that passed the filter. */
struct s_havok_keyed_child_agent
{
	long key;
	c_havok_list_child_agent *child;
};

/* Collection and multisphere cleanup need only the deleting destructor and the first
   two words of the child array. slot0 destroys the owner after the children are released. */
class c_havok_keyed_agent_owner
{
public:
	virtual void slot0(int flags) = 0;

	long field_4;
	long field_8;
	s_havok_keyed_child_agent *entries;
	int count;

	void havok_collection_agent_cleanup();
};

#endif
