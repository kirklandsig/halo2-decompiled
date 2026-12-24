#ifndef RAY_PART_QUERIES_H
#define RAY_PART_QUERIES_H

struct s_havok_multiray_agent_body;
class c_havok_multiray_agent_collector;
class c_havok_multiray_cleanup_owner;
struct s_havok_multiray_cleanup_entry;

class c_havok_multiray_closest_view
{
public:
	void havok_multiray_convex_agent_closest(s_havok_multiray_agent_body const *a, s_havok_multiray_agent_body const *b, void const *input, c_havok_multiray_agent_collector *collector);
};

class c_havok_multiray_cleanup_view
{
public:
	virtual void slot0(int flags) = 0;

	long field_4;
	c_havok_multiray_cleanup_owner *owner;
	s_havok_multiray_cleanup_entry *entries;
	int count;

	void havok_multiray_convex_agent_cleanup();
};

#endif
