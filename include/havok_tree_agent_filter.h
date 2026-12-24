#ifndef HAVOK_TREE_AGENT_FILTER_H
#define HAVOK_TREE_AGENT_FILTER_H
// Havok (third-party physics library): what the object holding an array of
// 12-byte elements (0x2e9530) works with when it brings the objects it keeps
// for a shape's children up to date (havok_tree_agent_update_filter): the shape is a wrapper whose
// collection hands out children by key, a filter decides which children are
// wanted, and a table picks the handler that makes a child's object.
#include <xmmintrin.h>

struct s_havok_empty_agent_storage;
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

// room for a child shape the collection builds on request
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

// a shape holding children it hands out by key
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

// a shape that wraps another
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

struct s_havok_tree_child_body
{
	long key;
	long index;
	long placement;
	s_havok_tree_body_view const *parent;
};

struct s_havok_tree_filter_context;

typedef long (__cdecl *s_havok_tree_child_factory)(s_havok_tree_type_view **other, s_havok_tree_child_body const *child, s_havok_tree_filter_context const *context, long arg_3);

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

// a child's object: let go through its sixth slot, brought up to date through
// its eighth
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
