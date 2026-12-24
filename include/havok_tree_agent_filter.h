// A tree agent checks each overlapping child against the collision filter.
// The collection supplies the child shape by key, and the dispatcher selects an agent
// for the pair of shape types when the filter accepts a new child.
#ifndef HAVOK_TREE_AGENT_FILTER_H
#define HAVOK_TREE_AGENT_FILTER_H

#include <xmmintrin.h>

struct s_havok_empty_agent_storage;
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

// The collection can build a temporary child shape in this buffer.
struct s_havok_tree_child_buffer
{
	__m128 storage[16];
};

struct s_havok_tree_type_view
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

struct s_havok_tree_child_collection
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	virtual s_havok_tree_type_view const *child(long key, s_havok_tree_child_buffer *buffer) const { return 0; }
};

// The tree shape wraps the collection that supplies the child shapes.
struct s_havok_tree_collection_wrapper
{
	char unknown0[0xc];
	void const *inner;
};

struct s_havok_tree_body_view
{
	s_havok_tree_collection_wrapper const *shape;
	long key;
	long placement;
	s_havok_tree_body_view const *parent;
};

// The key field holds the child shape pointer and the index field holds its key in the collection.
// The child inherits its parent's placement.
struct s_havok_tree_child_body
{
	long key;
	long index;
	long placement;
	s_havok_tree_body_view const *parent;
};

struct s_havok_tree_filter_context;

typedef long (__cdecl *s_havok_tree_child_factory)(s_havok_tree_type_view **other, s_havok_tree_child_body const *child, s_havok_tree_filter_context const *context, long contact_manager);

// The other shape's type selects the row and the child's type selects the column.
struct s_havok_tree_agent_dispatcher
{
	char unknown0[0x18c];
	s_havok_tree_child_factory handlers[1][32];
};

struct s_havok_tree_filter_result
{
	bool value;
};

struct s_havok_tree_child_filter
{
	virtual s_havok_tree_filter_result accept(s_havok_tree_filter_context const *context, s_havok_tree_type_view **other, s_havok_tree_body_view const *parent, s_havok_tree_child_collection const *shape, long key) = 0;
};

struct s_havok_tree_filter_context
{
	s_havok_tree_agent_dispatcher *dispatcher;
	s_havok_tree_child_filter *filter;
};

// The filter update releases a child's agent through slot 5 if the filter now rejects the child.
// Slot 7 refreshes an existing agent for a child that remains accepted.
struct s_havok_tree_child_agent
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void release() {}
	virtual void slot_6() {}
	virtual void refresh(s_havok_tree_type_view **other, s_havok_tree_child_body const *child, s_havok_tree_filter_context const *context) {}
};

#endif
