// @flags /O2 /GL- /GX
// A tree collision agent keeps one entry per child that overlaps the other shape's search box.
// Each 12-byte entry pairs a child key with an agent. As the box moves, children that remain
// in the box keep their agents across queries.
#include "bounded_pair_queries.h"
#include "havok_tree_agent_filter.h"
#include "havok_agent_table.h"
#include "havok_agent_queries.h"
#include "havok_relative_bounds.h"
#include "havok_growable_array.h"

// @retail 0x2e9530
c_havok_bounded_pair_agent::~c_havok_bounded_pair_agent()
{
}

// @retail 0x2e95a0 deleting c_havok_bounded_pair_agent

// Both corners start at the largest finite float so the first query fills the cache.
// @retail 0x2e95d0
c_havok_bounded_pair_agent::c_havok_bounded_pair_agent(long value_) : c_havok_tree_agent_base(value_)
{
	minimum = maximum = _mm_set1_ps(3.402823466e+38f);
}

// The dispatcher passes the tree second. The agent saves only the fourth argument, the pair's
// contact manager, for use when it creates child agents.
// @retail 0x2e9620
c_havok_bounded_pair_agent *__cdecl havok_tree_agent_create(long other, long tree, long input, long value)
{
	return new c_havok_bounded_pair_agent(value);
}

// The reversed agent receives the tree first. The common filter update expects it second.
// @retail 0x2e9680
void c_havok_reversed_bounded_agent::update_filter(s_havok_tree_body_view const *description, s_havok_tree_type_view **other, s_havok_tree_filter_context const *context)
{
	havok_tree_agent_update_filter(other, description, context);
}

// This flag selects in-place updates. With the flag clear, the agent builds a temporary list.
bool g_havok_tree_update_in_place;

// Up to 128 keys fit in the array itself. The high bit marks storage the array must not free.
struct s_havok_overlapping_child_keys
{
	unsigned long *data;
	long size;
	unsigned long capacity_and_flags;
	unsigned long storage[128];

	s_havok_overlapping_child_keys() : data(storage), size(0), capacity_and_flags(128 | 0x80000000) {}
	~s_havok_overlapping_child_keys()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(unsigned long), 0x12);
		}
	}
};

// Slot 12 finds the child keys that overlap a box. The collection resolves each key to a shape.
struct s_havok_tree_shape_view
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
	virtual void overlapping_keys(s_havok_relative_bounds const *bounds, s_havok_overlapping_child_keys *keys) const {}
	char unknown4[8];
	s_havok_tree_child_collection const *container;
};

struct s_havok_tree_child_side
{
	s_havok_tree_type_view const *shape;
	unsigned long key;
	long placement;
	void const *parent;
};

// The last argument to the factory is the pair's contact manager.
typedef s_havok_tree_child_agent *(__cdecl *t_havok_child_agent_factory)(void const *a, void const *b, void const *input, long value);

// Successive children share the same parent and placement. The collection can reuse the buffer
// for shapes it builds on demand.
struct s_havok_tree_child_source
{
	s_havok_tree_child_collection const *container;
	s_havok_tree_child_side child;
	s_havok_tree_child_buffer buffer;

	s_havok_tree_child_source(s_havok_tree_body_view const *owner)
	{
		child.parent = owner;
		child.placement = owner->placement;
	}
};

// The filter sees the child body here. A later filter update passes the tree body in its place.
// A rejected child keeps its key and uses the shared empty agent.
__forceinline s_havok_tree_child_agent *havok_tree_create_child_agent(void const *a, s_havok_tree_child_source *children,
	s_havok_tree_filter_context const *context, unsigned long const *key, s_havok_pair_agent_factory query, long value)
{
	unsigned long const child_key = *key;
	children->child.shape = children->container->child(child_key, &children->buffer);
	children->child.key = child_key;
	if (context->filter->accept(context, (s_havok_tree_type_view **)a, (s_havok_tree_body_view const *)&children->child, children->container, *key).value)
	{
		return ((t_havok_child_agent_factory)query)(a, &children->child, context, value);
	}
	return (s_havok_tree_child_agent *)havok_get_empty_pair_agent();
}

// Closing the gap preserves the order of the remaining keys.
__forceinline void havok_child_agents_remove(s_havok_child_agent_array *elements, s_havok_child_agent_entry const *at)
{
	s_havok_child_agent_entry *const data = elements->data;
	elements->size--;
	for (int i = at - data; i < elements->size; i++)
	{
		elements->data[i] = elements->data[i + 1];
	}
}

// The array at least doubles its capacity whenever it grows.
__forceinline void havok_child_agents_reserve(s_havok_child_agent_array *elements, int request)
{
	int const capacity = elements->capacity_and_flags & 0x7fffffff;
	if (capacity < request)
	{
		int const doubled = capacity * 2;
		havok_array_set_capacity(elements, request < doubled ? doubled : request, sizeof(s_havok_child_agent_entry));
	}
}

// Copying from the end allows the source and destination to overlap when a gap opens.
__forceinline void havok_child_agents_copy_backward(s_havok_child_agent_entry *to, s_havok_child_agent_entry const *from, int count)
{
	for (int i = count - 1; i >= 0; i--)
	{
		to[i] = from[i];
	}
}

__forceinline void havok_child_agents_copy_forward(s_havok_child_agent_entry *to, s_havok_child_agent_entry const *from, int count)
{
	for (int i = 0; i < count; i++)
	{
		to[i] = from[i];
	}
}

// Insertion can move the array. The result points to the first new slot in the updated array.
__forceinline s_havok_child_agent_entry *havok_child_agents_open_gap(s_havok_child_agent_array *elements, int index, int count)
{
	int const new_size = count + elements->size;
	int const tail = elements->size - index;
	if (new_size > (int)(elements->capacity_and_flags & 0x7fffffff))
	{
		havok_child_agents_reserve(elements, new_size);
	}
	havok_child_agents_copy_backward(elements->data + index + count, elements->data + index, tail);
	elements->size = new_size;
	return elements->data + index;
}

__forceinline void havok_child_agents_resize(s_havok_child_agent_array *elements, int count)
{
	havok_child_agents_reserve(elements, count);
	elements->size = count;
}

// The high bit marks storage owned by the caller, including temporary arrays on the allocator stack.
__forceinline void havok_child_agents_free_storage(s_havok_child_agent_array *elements)
{
	if ((elements->capacity_and_flags & 0x80000000) == 0)
	{
		s_havok_child_agent_entry *const block = elements->data;
		g_havok_block_allocator->release_block(block, (elements->capacity_and_flags & 0x7fffffff) * sizeof(s_havok_child_agent_entry), 0x12);
	}
}

// The agent pointers remain valid after the temporary array releases its storage.
__forceinline void havok_child_agents_assign(s_havok_child_agent_array *to, s_havok_child_agent_array const *from)
{
	if ((int)(to->capacity_and_flags & 0x7fffffff) < from->size)
	{
		havok_child_agents_free_storage(to);
		to->data = (s_havok_child_agent_entry *)g_havok_block_allocator->allocate_block(from->size * sizeof(s_havok_child_agent_entry), 0x12);
		to->capacity_and_flags = from->size;
	}
	to->size = from->size;
	havok_child_agents_copy_forward(to->data, from->data, from->size);
}

__forceinline void havok_child_keys_sort_with_order(unsigned long *data, int size, s_havok_child_key_order order)
{
	if (size > 1)
	{
		int const first = 0;
		int const last = size - 1;
		havok_child_keys_sort_range(data, first, last, order);
	}
}

__forceinline void havok_child_keys_sort(unsigned long *data, int size)
{
	havok_child_keys_sort_with_order(data, size, s_havok_child_key_order());
}

// The first pass releases agents whose keys have disappeared and keeps the rest in their old order.
// If the counts still differ, the second pass inserts new agents at their positions in the query
// result. It assumes the retained keys appear in the same relative order.
__forceinline void havok_child_agents_refresh_in_place(s_havok_child_agent_array *elements, s_havok_overlapping_child_keys *keys, void const *a,
	s_havok_tree_child_source *children, s_havok_tree_filter_context const *context, s_havok_pair_agent_factory query, long value)
{
	{
		s_havok_child_agent_entry *entry = elements->data;
		s_havok_child_agent_entry *end = elements->data + elements->size;
		unsigned long *key = keys->data;
		unsigned long *const keys_end = keys->data + keys->size;
		for (; entry != end; entry++)
		{
			if (key != keys_end && (unsigned long)entry->key == *key)
			{
				key++;
				continue;
			}
			// The key may have moved. Search the whole result before releasing its agent.
			for (key = keys->data; key != keys_end; key++)
			{
				if ((unsigned long)entry->key == *key)
				{
					key++;
					goto kept;
				}
			}
			((s_havok_tree_child_agent *)entry->agent)->release();
			havok_child_agents_remove(elements, entry);
			entry--;
			end--;
		kept:;
		}
	}
	if (keys->size != elements->size)
	{
		s_havok_child_agent_entry *entry = elements->data;
		s_havok_child_agent_entry *entries_end = elements->data + elements->size;
		unsigned long *key = keys->data;
		unsigned long *const keys_end = keys->data + keys->size;
		for (; key != keys_end; key++)
		{
			if (entry != entries_end && (unsigned long)entry->key == *key)
			{
				entry++;
				continue;
			}
			int const index = key - keys->data;
			entry = havok_child_agents_open_gap(elements, index, 1);
			entry->agent = (long)havok_tree_create_child_agent(a, children, context, key, query, value);
			entry->key = *key;
			entries_end = elements->data + elements->size;
			entry++;
		}
	}
}

// A merge of the two sorted lists keeps agents for matching keys, creates agents for new keys
// and releases agents for keys that have left the search box.
__forceinline void havok_child_agents_rebuild(c_havok_bounded_pair_agent *self, s_havok_overlapping_child_keys *keys, void const *a,
	s_havok_tree_child_source *children, s_havok_tree_filter_context const *context, s_havok_pair_agent_factory query, long value)
{
	s_havok_child_agent_entry *old = self->elements.data;
	s_havok_child_agent_entry *const old_end = self->elements.data + self->elements.size;
	unsigned long *key = keys->data;
	unsigned long *const keys_end = keys->data + keys->size;
	s_havok_stack_child_agents fresh(keys->size);
	havok_child_agents_resize(&fresh, keys->size);
	s_havok_child_agent_entry *out = fresh.data;
	while (old != old_end && key != keys_end)
	{
		if (*key == (unsigned long)old->key)
		{
			*out = *old;
			out++;
			old++;
			key++;
			continue;
		}
		if (*key < (unsigned long)old->key)
		{
			out->agent = (long)havok_tree_create_child_agent(a, children, context, key, query, value);
			out->key = *key;
			out++;
			key++;
			continue;
		}
		{
			if (old->agent)
			{
				((s_havok_tree_child_agent *)old->agent)->release();
			}
			old++;
		}
	}
	while (old != old_end)
	{
		if (old->agent)
		{
			((s_havok_tree_child_agent *)old->agent)->release();
		}
		old++;
	}
	while (key != keys_end)
	{
		out->agent = (long)havok_tree_create_child_agent(a, children, context, key, query, value);
		out->key = *key;
		out++;
		key++;
	}
	havok_child_agents_assign(&self->elements, &fresh);
}

// The inverse product expresses the second transform in the first transform's frame.
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

struct s_havok_tree_side_placement
{
	char unknown0[0x20];
	c_query_transform transform;
};

// Slot 6 computes the shape's bounds in the given frame and expands them by the tolerance.
struct s_havok_shape_bounds_interface
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void bounds_in(c_query_transform const *transform, float tolerance, s_havok_relative_bounds *bounds) const {}
};

struct s_havok_tree_pair_side
{
	void const *shape;
	long key;
	s_havok_tree_side_placement const *placement;
	void const *parent;
};

struct s_havok_tree_query_tolerance
{
	void *dispatcher;
	void *filter;
	float tolerance;
};

// Clearing this flag forces a new tree search even when the bounds have barely moved.
bool g_havok_tree_agent_reuse_enabled = true;

// The mask clears the sign bit in each of the four lanes.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

struct s_havok_closeness_result
{
	bool value;
};

// Only the three spatial coordinates count. A difference equal to the limit still passes.
__forceinline s_havok_closeness_result havok_corner_is_within_limit(__m128 const &kept, __m128 fresh, float limit)
{
	__m128 difference = _mm_sub_ps(kept, fresh);
	difference = _mm_and_ps(difference, *(__m128 const *)havok_vector_absolute_mask);
	__m128 const limits = _mm_set1_ps(limit);
	int const apart = _mm_movemask_ps(_mm_cmplt_ps(limits, difference)) & 7;
	s_havok_closeness_result close;
	close.value = apart == 0;
	return close;
}

// The search box encloses the first shape in the tree's frame with a margin of 1.5 times the tolerance.
// The extra half lets the agent reuse the previous result while both corners stay within
// half the tolerance of their cached positions on each axis.
// @retail 0x2e96a0
void c_havok_tree_overlap_updater::havok_tree_agent_update_overlaps(void const *a, void const *b, void const *input, s_havok_pair_agent_factory query)
{
	c_havok_bounded_pair_agent *self = (c_havok_bounded_pair_agent *)this;
	s_havok_tree_pair_side const *side_a = (s_havok_tree_pair_side const *)a;
	s_havok_tree_pair_side const *side_b = (s_havok_tree_pair_side const *)b;
	s_havok_relative_bounds bounds;
	{
		c_query_transform transform;
		{
			s_havok_tree_side_placement const *const placement_b = side_b->placement;
			s_havok_tree_side_placement const *const placement_a = side_a->placement;
			transform.inverse_product(&placement_b->transform, &placement_a->transform);
		}
		{
			float const half = ((s_havok_tree_query_tolerance const *)input)->tolerance * 0.5f;
			((s_havok_shape_bounds_interface const *)side_a->shape)->bounds_in(&transform, ((s_havok_tree_query_tolerance const *)input)->tolerance + half, &bounds);
			if (g_havok_tree_agent_reuse_enabled && havok_corner_is_within_limit(self->maximum, bounds.maximum, half).value && havok_corner_is_within_limit(self->minimum, bounds.minimum, half).value)
			{
				return;
			}
			self->minimum = bounds.minimum;
			self->maximum = bounds.maximum;
		}
	}
	s_havok_tree_shape_view const *tree = (s_havok_tree_shape_view const *)side_b->shape;
	s_havok_overlapping_child_keys keys;
	{
		tree->overlapping_keys(&bounds, &keys);
	}
	{
		s_havok_tree_child_collection const *const container = tree->container;
		s_havok_tree_child_source children((s_havok_tree_body_view const *)b);
		children.container = container;
		if (g_havok_tree_update_in_place)
		{
			havok_child_agents_refresh_in_place(&self->elements, &keys, a, &children, (s_havok_tree_filter_context const *)input, query, self->value);
		}
		else
		{
			havok_child_keys_sort(keys.data, keys.size);
			havok_child_agents_rebuild(self, &keys, a, &children, (s_havok_tree_filter_context const *)input, query, self->value);
		}
	}
}

// A linear cast searches the tree with the first shape's bounds extended along the entire path.
// Here the second body supplies the child shapes. New child bodies use the first body as their
// parent and take its placement.
// @retail 0x2e9d90
void c_havok_tree_swept_updater::havok_tree_agent_update_swept_overlaps(void const *a, void const *b, void const *input, s_havok_pair_agent_factory query)
{
	c_havok_bounded_pair_agent *self = (c_havok_bounded_pair_agent *)this;
	s_havok_relative_bounds bounds;
	havok_compute_swept_bounds(a, b, input, &bounds);
	self->minimum = bounds.minimum;
	self->maximum = bounds.maximum;
	s_havok_tree_shape_view const *tree = *(s_havok_tree_shape_view const *const *)b;
	s_havok_overlapping_child_keys keys;
	{
		tree->overlapping_keys(&bounds, &keys);
	}
	s_havok_tree_child_collection const *const container = tree->container;
	{
		havok_child_keys_sort(keys.data, keys.size);
		s_havok_tree_child_source children((s_havok_tree_body_view const *)a);
		children.container = container;
		if (g_havok_tree_update_in_place)
		{
			havok_child_agents_refresh_in_place(&self->elements, &keys, a, &children, (s_havok_tree_filter_context const *)input, query, self->value);
		}
		else
		{
			// This path sorts the keys a second time to match the original's code.
			havok_child_keys_sort(keys.data, keys.size);
			havok_child_agents_rebuild(self, &keys, a, &children, (s_havok_tree_filter_context const *)input, query, self->value);
		}
	}
}

// The reversed agent swaps the bodies for each query and turns the results back into the caller's order.
// @retail 0x2eb4e0
c_havok_reversed_bounded_agent *__cdecl havok_tree_agent_create_swapped(long tree, long other, long input, long value)
{
	return new c_havok_reversed_bounded_agent(value);
}

struct s_havok_child_query_body;
class c_havok_bounded_pair_agent;
class c_havok_reversed_bounded_agent;
struct s_havok_distance_query_input;
c_havok_reversed_bounded_agent *__cdecl havok_tree_agent_create_swapped(long tree, long other, long input, long value);
void __cdecl havok_tree_query_penetrations_swapped(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_tree_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value);
void __cdecl havok_tree_query_linear_cast_swapped(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_bounded_pair_agent *__cdecl havok_tree_agent_create(long other, long tree, long input, long value);
void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);
void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// The dispatcher pairs tree type 3 with every shape type in both orders. The wildcard -1 covers
// types 1 through 31.
// @retail 0x2eb540
void __cdecl havok_tree_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_tree_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_tree_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_tree_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_tree_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, 3, -1);
	handlers.handler[0] = (s_havok_agent_callback)havok_tree_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_tree_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_tree_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_tree_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, -1, 3);
}

// @retail 0x2ebae0 destructor c_havok_reversed_bounded_agent

#if GAME_BUILD
// The PC game calls these seven methods through the agent's virtual table. They follow the
// destructor in the same order as in the original table at 0x412a98.
void c_havok_bounded_pair_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_tree_penetration_query *)this)->havok_tree_agent_penetrations(a, b, input, collector);
}

void c_havok_bounded_pair_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_tree_closest_points *)this)->havok_tree_agent_closest_points(a, b, input, collector);
}

void c_havok_bounded_pair_agent::linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((c_havok_tree_linear_cast *)this)->havok_tree_agent_linear_cast(a, b, input, collector, start);
}

void c_havok_bounded_pair_agent::process_collision(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	((c_havok_tree_contact_view *)this)->havok_tree_agent_collect_contacts(a, b, input, collector);
}

void c_havok_bounded_pair_agent::cleanup()
{
	havok_tree_agent_cleanup();
}

// The original symmetry check shares the code of c_havok_stream_writer::query, which reports false.
void c_havok_bounded_pair_agent::is_symmetric(bool *result)
{
	*result = false;
}

void c_havok_bounded_pair_agent::update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context)
{
	havok_tree_agent_update_filter((s_havok_tree_type_view **)a, (s_havok_tree_body_view const *)b, context);
}
#endif
