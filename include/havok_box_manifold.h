#ifndef HAVOK_BOX_MANIFOLD_H
#define HAVOK_BOX_MANIFOLD_H
// Havok (third-party physics library): the object kept for a pair of small
// boxes, holding a manifold of up to eight contacts. Retail's table is
// 0x412c90; slots 1, 2, 4 and 5 are the class's own (havok_box_box_agent_penetrations, havok_box_box_agent_closest,
// havok_box_box_agent_update and havok_box_box_agent_cleanup), and slots 3, 6 and 7 are the shared ones the pair
// agents' base gives (c_shape_pair_queries). The factory is in
// havok_box_box_queries.cpp.
#include "havok_transform_agent.h"
#include <stddef.h>

struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

// a manifold of up to eight contacts
class c_havok_box_contact_manifold
{
public:
	char unknown0[0x20];
	s_havok_box_manifold_entry entries[8];
	long field_50;
	int count;
	bool changed;

	c_havok_box_contact_manifold();
};

struct s_havok_box_pair_input
{
	long field_0;
	long field_4;
	float tolerance;
};

class c_havok_box_contact_collector;
class c_havok_box_overlap_collector;

class c_havok_box_pair_agent : public c_havok_transform_agent_base
{
public:
	long field_c;
	c_havok_box_contact_manifold manifold;
	long field_6c;

	__forceinline c_havok_box_pair_agent(long value) : c_havok_transform_agent_base(value) {}

	virtual void havok_box_box_agent_penetrations(s_havok_transform_agent_side const *a, s_havok_transform_agent_side const *b, s_havok_box_pair_input const *input, c_havok_box_overlap_collector *collector);
	virtual void havok_box_box_agent_closest(s_havok_transform_agent_side const *a, s_havok_transform_agent_side const *b, s_havok_box_pair_input const *input, c_havok_box_contact_collector *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		havok_pair_agent_linear_cast(a, b, input, collector, start);
	}
	virtual void havok_box_box_agent_update(s_havok_transform_agent_side const *a, s_havok_transform_agent_side const *b, s_havok_box_pair_input const *input, long arg_3);
	virtual void havok_box_box_agent_cleanup();
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input) { function_2dae30(a, b, input); }
};

typedef char assert_manifold_pair_2ef2f0_manifold[(offsetof(c_havok_box_pair_agent, manifold) == 0x10) ? 1 : -1];
typedef char assert_manifold_pair_2ef2f0_entries[(offsetof(c_havok_box_pair_agent, manifold.entries) == 0x30) ? 1 : -1];
typedef char assert_manifold_pair_2ef2f0_count[(offsetof(c_havok_box_pair_agent, manifold.count) == 0x64) ? 1 : -1];
typedef char assert_manifold_pair_2ef2f0_size[(sizeof(c_havok_box_pair_agent) == 0x70) ? 1 : -1];
#endif
