/* A tree agent checks each overlapping child against the collision filter. The collection supplies the
   child shape by key, and the dispatcher selects an agent for the pair of shape types when the filter
   accepts a new child. */

#ifndef HAVOK_TREE_AGENT_FILTER_H
#define HAVOK_TREE_AGENT_FILTER_H

#include <xmmintrin.h>

enum { k_havok_tree_child_buffer_vectors = 16 };

/* The collection can build a temporary child shape in this buffer. */
struct s_havok_tree_child_buffer
{
	__m128 storage[k_havok_tree_child_buffer_vectors];
};

/* The dispatcher reads the shape type when it needs a new child agent. */
struct s_havok_tree_type_view
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

/* The tree asks its collection to resolve a child key during a filter update. */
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

	/* The returned shape may occupy the caller's temporary buffer. */
	virtual s_havok_tree_type_view const *child(long key, s_havok_tree_child_buffer *buffer) const { return 0; }
};

/* The tree shape wraps the collection that supplies the child shapes. */
struct s_havok_tree_collection_wrapper
{
	char unknown0[0xc];
	void const *inner;
};

/* The parent body supplies the collection and world placement for the child test. */
struct s_havok_tree_body_view
{
	s_havok_tree_collection_wrapper const *shape;
	long key;
	long placement;
	s_havok_tree_body_view const *parent;
};

/* During a filter update the child uses the tree body's placement.
   shape holds the address returned by the collection for this key. */
struct s_havok_tree_child_body
{
	long shape;
	long key;
	long placement;
	s_havok_tree_body_view const *parent;
};

struct s_havok_tree_filter_context;

typedef long (__cdecl *s_havok_tree_child_factory)(s_havok_tree_type_view **other,
	s_havok_tree_child_body const *child, s_havok_tree_filter_context const *context, long contact_manager);

/* The other shape's type selects the row and the child's type selects the column.
   These are the creation handlers in s_havok_collision_dispatcher::handler_tables[0]. */
struct s_havok_tree_agent_dispatcher
{
	enum { k_shape_type_count = 32 };

	char unknown0[0x18c];
	s_havok_tree_child_factory handlers[k_shape_type_count][k_shape_type_count];
};

/* The filter returns true for a child that can collide with the other body. */
struct s_havok_tree_filter_result
{
	bool value;
};

/* The filter checks the child key even if its agent already exists.
   When creating an entry the agent passes the child body. When updating the filter it passes the tree body. */
struct s_havok_tree_child_filter
{
	virtual s_havok_tree_filter_result accept(s_havok_tree_filter_context const *context,
		s_havok_tree_type_view **other, s_havok_tree_body_view const *body,
		s_havok_tree_child_collection const *collection, long key) = 0;
};

/* The pair supplies the same context for filtering and agent creation. */
struct s_havok_tree_filter_context
{
	s_havok_tree_agent_dispatcher *dispatcher;
	s_havok_tree_child_filter *filter;
};

/* A child that remains accepted keeps its agent. On rejection the tree releases the agent
   and puts the shared empty agent in its place. */
struct s_havok_tree_child_agent
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void release() {}
	virtual void slot_6() {}
	virtual void refresh(s_havok_tree_type_view **other, s_havok_tree_child_body const *child,
		s_havok_tree_filter_context const *context) {}
};

#endif
