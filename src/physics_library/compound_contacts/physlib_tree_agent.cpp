// @flags /O2 /GL- /GX
// A tree collision agent (c_physlib_bounded_pair_agent) tests a body against a shape that holds a tree of child
// shapes. It keeps one entry per candidate child returned by the tree search.
// Its name says that it serves one pair of bodies and keeps the bounds of its last search.
// c_physlib_reversed_bounded_agent does the same for a pair with the tree first.
// Children that remain in the search results keep their agents across queries.
// Start at physlib_tree_agent_update_overlaps near the end, or physlib_tree_agent_update_swept_overlaps for casts.
// See physlib_tree_agent_register for how the dispatcher selects handlers for either body order.

#include "physlib_shape_type_names.h"
#include "bounded_pair_queries.h"
#include "physlib_tree_agent_filter.h"
#include "physlib_agent_table.h"
#include "physlib_agent_queries.h"
#include "physlib_relative_bounds.h"
#include "physlib_query_transform.h"
#include "sphere_box_contact.h"
#include "physlib_growable_array.h"
#include "physlib_tree_agent.h"
#include "physlib_empty_agent_singleton.h"
#include "physlib_tree_swapped_overlap.h"
#include "physlib_tree_swapped_distance_and_cast.h"
#include "physlib_tree_overlap.h"
#include "physlib_tree_distance_and_cast.h"

// Destroys the agent. The array of entries frees its own storage. physlib_tree_agent_cleanup releases the child
// agents before it deletes the agent.
// @retail 0x2e9530
c_physlib_bounded_pair_agent::~c_physlib_bounded_pair_agent()
{
}

// The compiler generates this function, the deleting destructor. It destroys the agent and frees its memory.
// @retail 0x2e95a0 deleting c_physlib_bounded_pair_agent

// Initializes the tree agent so its first overlap query must search the tree.
// Both corners of the cached box start at the largest finite float.
// @retail 0x2e95d0
c_physlib_bounded_pair_agent::c_physlib_bounded_pair_agent(long manager) : c_physlib_agent_with_contact_manager(manager)
{
	minimum = maximum = _mm_set1_ps(k_real_max);
}

// Returns a new collision agent for a pair with the tree second.
// The agent saves only the fourth argument, the pair's contact manager, for use when it creates child agents.
// @retail 0x2e9620
c_physlib_bounded_pair_agent *__cdecl physlib_tree_agent_create(long other, long tree, long input, long contact_manager)
{
	return new c_physlib_bounded_pair_agent(contact_manager);
}

// Updates the child agents when the collision filter changes.
// The reversed agent receives the tree first. The common filter update expects it second.
// @retail 0x2e9680
void c_physlib_reversed_bounded_agent::update_filter(
	s_physlib_tree_body_view const *tree_body, s_physlib_tree_type_view **other_body,
	s_physlib_tree_filter_context const *context)
{
	physlib_tree_agent_update_filter(other_body, tree_body, context);
}

// This flag selects in-place updates. With the flag clear, the agent builds a temporary list.
// Nothing sets the flag, so the game always uses physlib_child_agents_rebuild.
bool g_physlib_tree_update_in_place;

// The tree search returns unsigned child keys here. The agent stores each key in a signed long
// and compares it as an unsigned long. Direct queries use signed keys in s_physlib_key_array_with_buffer.
// An ordinary overlap update sorts the keys only for a merge. A cast sorts them for either update.
struct s_physlib_overlapping_child_keys
{
	unsigned long *data;
	long size;
	unsigned long capacity_and_flags;
	unsigned long storage[k_physlib_tree_inline_key_count];

	s_physlib_overlapping_child_keys() : data(storage), size(0), capacity_and_flags(k_physlib_tree_inline_key_count | k_physlib_array_unowned_flag) {}
	~s_physlib_overlapping_child_keys()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(unsigned long),
				k_physlib_array_block_tag);
		}
	}
};

// This view of a tree shape finds the children that may overlap a box. overlapping_keys, slot 12 of the
// virtual table, gives their keys. The collection in container resolves each key to a shape.
struct s_physlib_tree_shape_view
{
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_ray_hits_slot() {}
	virtual void unused_query_sphere_slot() {}
	virtual void unused_query_box_slot() {}
	virtual void overlapping_keys(s_physlib_relative_bounds const *bounds, s_physlib_overlapping_child_keys *keys) const {}
	char reference_data_and_user_value[8];
	s_physlib_tree_child_collection const *container;
};

// The body made for a child. This is the record of s_physlib_tree_child_body with a typed shape.
struct s_physlib_tree_child_side
{
	s_physlib_tree_type_view const *shape;
	unsigned long key;
	long placement;
	void const *parent;
};

// The update routines receive physlib_create_pair_agent as factory. It selects the child agent
// from the two shape types and passes the pair's contact manager to the new agent.
typedef s_physlib_tree_child_agent *(__cdecl *t_physlib_child_agent_factory)(
	void const *other_body, void const *child_body, void const *input, long contact_manager);

// Successive children share the same parent and placement. The collection can reuse the buffer
// for shapes it builds on demand.
struct s_physlib_tree_child_source
{
	s_physlib_tree_child_collection const *container;
	s_physlib_tree_child_side child;
	s_physlib_tree_child_buffer buffer;

	s_physlib_tree_child_source(s_physlib_tree_body_view const *owner)
	{
		child.parent = owner;
		child.placement = owner->placement;
	}
};

// Returns a new agent for an accepted child or the shared empty agent for a rejected child.
// A rejected child keeps its key. The filter sees the child body here.
// A later filter update passes the tree body in its place.
__forceinline s_physlib_tree_child_agent *physlib_tree_create_child_agent(
	void const *other_body, s_physlib_tree_child_source *children, s_physlib_tree_filter_context const *context,
	unsigned long const *key, t_physlib_pair_agent_factory factory, long contact_manager)
{
	unsigned long const child_key = *key;
	children->child.shape = children->container->child(child_key, &children->buffer);
	children->child.key = child_key;
	if (context->filter->accept(context, (s_physlib_tree_type_view **)other_body,
		(s_physlib_tree_body_view const *)&children->child, children->container, *key).value)
	{
		// This view of the factory takes the manager address as a word and returns a typed agent.
		return ((t_physlib_child_agent_factory)factory)(other_body, &children->child, context, contact_manager);
	}
	return (s_physlib_tree_child_agent *)physlib_get_empty_pair_agent();
}

// Removes the entry at the supplied position and shifts later entries down one slot.
// This preserves the order of the remaining keys. The caller releases the agent separately.
__forceinline void physlib_child_agents_remove(s_physlib_child_agent_array *elements,
	s_physlib_child_agent_entry const *at)
{
	s_physlib_child_agent_entry *const data = elements->data;
	elements->size--;
	for (int i = at - data; i < elements->size; i++)
	{
		elements->data[i] = elements->data[i + 1];
	}
}

// Ensures the array has room for at least the requested number of entries.
// If the array grows, its capacity at least doubles.
__forceinline void physlib_child_agents_reserve(s_physlib_child_agent_array *elements, int request)
{
	int const capacity = elements->capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < request)
	{
		int const doubled = capacity * 2;
		physlib_array_set_capacity(elements,
			request < doubled ? doubled : request, sizeof(s_physlib_child_agent_entry));
	}
}

// Copies count child agent entries from the last entry to the first.
// This lets the source overlap a destination further up the array when a gap opens.
__forceinline void physlib_child_agents_copy_backward(s_physlib_child_agent_entry *to, s_physlib_child_agent_entry const *from, int count)
{
	for (int i = count - 1; i >= 0; i--)
	{
		to[i] = from[i];
	}
}

// Copies count child agent entries from the first entry to the last.
__forceinline void physlib_child_agents_copy_forward(s_physlib_child_agent_entry *to, s_physlib_child_agent_entry const *from, int count)
{
	for (int i = 0; i < count; i++)
	{
		to[i] = from[i];
	}
}

// Opens count slots at index and returns a pointer to the first new slot.
// Insertion can move the array. The pointer refers to the updated array.
__forceinline s_physlib_child_agent_entry *physlib_child_agents_open_gap(s_physlib_child_agent_array *elements, int index, int count)
{
	int const new_size = count + elements->size;
	int const tail = elements->size - index;
	if (new_size > (int)(elements->capacity_and_flags & k_physlib_array_capacity_mask))
	{
		physlib_child_agents_reserve(elements, new_size);
	}
	physlib_child_agents_copy_backward(elements->data + index + count, elements->data + index, tail);
	elements->size = new_size;
	return elements->data + index;
}

// Sets the number of entries and makes room for them. New entries stay uninitialized.
__forceinline void physlib_child_agents_resize(s_physlib_child_agent_array *elements, int count)
{
	physlib_child_agents_reserve(elements, count);
	elements->size = count;
}

// Releases the array's storage only if the array owns it.
// The high bit marks storage owned by the caller, including temporary arrays on the allocator stack.
__forceinline void physlib_child_agents_free_storage(s_physlib_child_agent_array *elements)
{
	if ((elements->capacity_and_flags & k_physlib_array_unowned_flag) == 0)
	{
		s_physlib_child_agent_entry *const block = elements->data;
		g_physlib_block_allocator->release_block(block,
			(elements->capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_child_agent_entry), k_physlib_array_block_tag);
	}
}

// Copies the temporary array's entries into the tree agent's array, growing it if needed.
// The agent pointers remain valid after the temporary array releases its storage.
__forceinline void physlib_child_agents_assign(s_physlib_child_agent_array *to, s_physlib_child_agent_array const *from)
{
	if ((int)(to->capacity_and_flags & k_physlib_array_capacity_mask) < from->size)
	{
		physlib_child_agents_free_storage(to);
		to->data = (s_physlib_child_agent_entry *)g_physlib_block_allocator->allocate_block(
			from->size * sizeof(s_physlib_child_agent_entry), k_physlib_array_block_tag);
		to->capacity_and_flags = from->size;
	}
	to->size = from->size;
	physlib_child_agents_copy_forward(to->data, from->data, from->size);
}

// Sorts all size keys in ascending order. The order object is empty and only passed on.
__forceinline void physlib_child_keys_sort_with_order(unsigned long *data, int size, s_physlib_child_key_order order)
{
	if (size > 1)
	{
		int const first = 0;
		int const last = size - 1;
		physlib_child_keys_sort_range(data, first, last, order);
	}
}

// Sorts all size keys in ascending order. physlib_child_agents_rebuild needs them so for its merge.
__forceinline void physlib_child_keys_sort(unsigned long *data, int size)
{
	physlib_child_keys_sort_with_order(data, size, s_physlib_child_key_order());
}

// Updates the child agent array in place to match the latest tree search.
// The first pass releases agents whose keys have disappeared and keeps the rest in their old order.
// If the counts still differ, the second pass inserts new agents at their positions in the query
// result. It assumes the retained keys appear in the same relative order.
__forceinline void physlib_child_agents_refresh_in_place(s_physlib_child_agent_array *elements, s_physlib_overlapping_child_keys *keys,
	void const *other_body, s_physlib_tree_child_source *children, s_physlib_tree_filter_context const *context,
	t_physlib_pair_agent_factory factory, long contact_manager)
{
	{
		s_physlib_child_agent_entry *entry = elements->data;
		s_physlib_child_agent_entry *end = elements->data + elements->size;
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
			((s_physlib_tree_child_agent *)entry->agent)->release();
			physlib_child_agents_remove(elements, entry);
			entry--;
			end--;
		kept:;
		}
	}

	// Each missing key opens a gap at its position in the search result.
	if (keys->size != elements->size)
	{
		s_physlib_child_agent_entry *entry = elements->data;
		s_physlib_child_agent_entry *entries_end = elements->data + elements->size;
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
			entry = physlib_child_agents_open_gap(elements, index, 1);
			entry->agent = (long)physlib_tree_create_child_agent(other_body, children, context, key, factory, contact_manager);
			entry->key = *key;
			entries_end = elements->data + elements->size;
			entry++;
		}
	}
}

// Updates the child agent array to match the latest tree search by building a new list in a temporary array.
// A merge of the two sorted lists keeps agents for matching keys, creates agents for new keys
// and releases agents for keys missing from the new search results.
__forceinline void physlib_child_agents_rebuild(c_physlib_bounded_pair_agent *self,
	s_physlib_overlapping_child_keys *keys,
	void const *other_body, s_physlib_tree_child_source *children, s_physlib_tree_filter_context const *context,
	t_physlib_pair_agent_factory factory, long contact_manager)
{
	s_physlib_child_agent_entry *old = self->elements.data;
	s_physlib_child_agent_entry *const old_end = self->elements.data + self->elements.size;
	unsigned long *key = keys->data;
	unsigned long *const keys_end = keys->data + keys->size;
	s_physlib_stack_child_agents fresh(keys->size);
	physlib_child_agents_resize(&fresh, keys->size);
	s_physlib_child_agent_entry *out = fresh.data;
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
			out->agent = (long)physlib_tree_create_child_agent(other_body, children, context, key, factory, contact_manager);
			out->key = *key;
			out++;
			key++;
			continue;
		}
		{
			if (old->agent)
			{
				((s_physlib_tree_child_agent *)old->agent)->release();
			}
			old++;
		}
	}

	// Only one list can have entries left after the merge.
	while (old != old_end)
	{
		if (old->agent)
		{
			((s_physlib_tree_child_agent *)old->agent)->release();
		}
		old++;
	}
	while (key != keys_end)
	{
		out->agent = (long)physlib_tree_create_child_agent(other_body, children, context, key, factory,
			contact_manager);
		out->key = *key;
		out++;
		key++;
	}
	physlib_child_agents_assign(&self->elements, &fresh);
}

// This view of a shape has only its bounds query. bounds_in, slot 6 of the virtual table, computes the
// shape's bounds in the given frame and expands them by the tolerance.
struct s_physlib_shape_bounds_interface
{
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void bounds_in(c_query_transform const *transform, float tolerance, s_physlib_relative_bounds *bounds) const {}
};

// One body of the pair. This is the record of s_physlib_tree_body_view with a typed placement.
struct s_physlib_tree_pair_side
{
	void const *shape;
	long key;
	s_physlib_query_placement const *placement;
	void const *parent;
};

// Clearing this flag forces a new tree search even when the bounds have barely moved.
// physlib_world_step clears it before advancing the world. Nothing sets it again.
bool g_physlib_tree_agent_reuse_enabled = true;

// The mask clears the sign bit in each of the four lanes.
extern __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_matrix_lane_count];

struct s_physlib_closeness_result
{
	bool value;
};

// Returns true if the two corners differ by at most the limit on each of the x, y and z axes.
// A difference equal to the limit still passes.
__forceinline s_physlib_closeness_result physlib_corner_is_within_limit(__m128 const &kept, __m128 fresh, float limit)
{
	__m128 difference = _mm_sub_ps(kept, fresh);
	difference = _mm_and_ps(difference, *(__m128 const *)g_physlib_vector_absolute_value_mask);
	__m128 const limits = _mm_set1_ps(limit);
	int const apart = _mm_movemask_ps(_mm_cmplt_ps(limits, difference)) & k_physlib_vector_xyz_mask;
	s_physlib_closeness_result close;
	close.value = apart == 0;
	return close;
}

// Updates the agents for children that may overlap the first shape.
// The search box encloses that shape in the tree's frame with a margin of 1.5 times the tolerance.
// The extra half lets the agent keep the current list without searching again when reuse is enabled
// and both corners stay within half the tolerance of their cached positions on each axis.
// @retail 0x2e96a0
void c_physlib_tree_overlap_updater::physlib_tree_agent_update_overlaps(
	void const *other_body, void const *tree_body, void const *input, t_physlib_pair_agent_factory factory)
{
	c_physlib_bounded_pair_agent *self = (c_physlib_bounded_pair_agent *)this;
	s_physlib_tree_pair_side const *other_side = (s_physlib_tree_pair_side const *)other_body;
	s_physlib_tree_pair_side const *tree_side = (s_physlib_tree_pair_side const *)tree_body;
	s_physlib_relative_bounds bounds;
	{
		c_query_transform transform;
		{
			s_physlib_query_placement const *const tree_placement = tree_side->placement;
			s_physlib_query_placement const *const other_placement = other_side->placement;
			transform.inverse_product(&tree_placement->transform, &other_placement->transform);
		}
		{
			float const half = ((s_physlib_contact_query_input const *)input)->tolerance * 0.5f;
			((s_physlib_shape_bounds_interface const *)other_side->shape)->bounds_in(&transform,
				((s_physlib_contact_query_input const *)input)->tolerance + half, &bounds);
			if (g_physlib_tree_agent_reuse_enabled &&
				physlib_corner_is_within_limit(self->maximum, bounds.maximum, half).value &&
				physlib_corner_is_within_limit(self->minimum, bounds.minimum, half).value)
			{
				return;
			}
			self->minimum = bounds.minimum;
			self->maximum = bounds.maximum;
		}
	}

	// A fresh search supplies keys for either an in-place update or a sorted merge.
	s_physlib_tree_shape_view const *tree = (s_physlib_tree_shape_view const *)tree_side->shape;
	s_physlib_overlapping_child_keys keys;
	{
		tree->overlapping_keys(&bounds, &keys);
	}
	{
		s_physlib_tree_child_collection const *const container = tree->container;
		s_physlib_tree_child_source children((s_physlib_tree_body_view const *)tree_body);
		children.container = container;
		if (g_physlib_tree_update_in_place)
		{
			physlib_child_agents_refresh_in_place(&self->elements, &keys, other_body, &children,
				(s_physlib_tree_filter_context const *)input, factory, self->contact_manager);
		}
		else
		{
			physlib_child_keys_sort(keys.data, keys.size);
			physlib_child_agents_rebuild(self, &keys, other_body, &children,
				(s_physlib_tree_filter_context const *)input, factory, self->contact_manager);
		}
	}
}

// Updates the child agents for a linear cast along the first shape's entire path.
// The search extends that shape's bounds along the path. The second body supplies the child shapes.
// When creating agents, new child bodies use the first body as their parent and take its placement.
// During the cast itself, the child bodies use the tree as their parent and take its placement.
// @retail 0x2e9d90
void c_physlib_tree_swept_updater::physlib_tree_agent_update_swept_overlaps(
	void const *other_body, void const *tree_body, void const *input, t_physlib_pair_agent_factory factory)
{
	c_physlib_bounded_pair_agent *self = (c_physlib_bounded_pair_agent *)this;
	s_physlib_relative_bounds bounds;
	physlib_compute_swept_bounds(other_body, tree_body, input, &bounds);
	self->minimum = bounds.minimum;
	self->maximum = bounds.maximum;
	s_physlib_tree_shape_view const *tree =
		(s_physlib_tree_shape_view const *)((s_physlib_tree_pair_side const *)tree_body)->shape;
	s_physlib_overlapping_child_keys keys;
	{
		tree->overlapping_keys(&bounds, &keys);
	}
	s_physlib_tree_child_collection const *const container = tree->container;
	{
		physlib_child_keys_sort(keys.data, keys.size);
		s_physlib_tree_child_source children((s_physlib_tree_body_view const *)other_body);
		children.container = container;
		if (g_physlib_tree_update_in_place)
		{
			physlib_child_agents_refresh_in_place(&self->elements, &keys, other_body, &children,
				(s_physlib_tree_filter_context const *)input, factory, self->contact_manager);
		}
		else
		{
			// This path sorts the keys a second time to match the original's code.
			physlib_child_keys_sort(keys.data, keys.size);
			physlib_child_agents_rebuild(self, &keys, other_body, &children,
				(s_physlib_tree_filter_context const *)input, factory, self->contact_manager);
		}
	}
}

// Returns a new collision agent for a pair with the tree first.
// The agent swaps the bodies for each query and turns the results back into the caller's order.
// @retail 0x2eb4e0
c_physlib_reversed_bounded_agent *__cdecl physlib_tree_agent_create_swapped(long tree, long other, long input, long contact_manager)
{
	return new c_physlib_reversed_bounded_agent(contact_manager);
}

// Registers the agent factory and the penetration, closest point and linear cast queries
// for a tree paired with every shape type in both orders.
// The tree, _physlib_shape_type_tree, gets the swapped handlers when it comes first and the ordinary handlers
// when it comes second. The wildcard _physlib_shape_type_all covers types 1 through 31.
// Both registrations cover a pair of trees, so the second gives that pair the ordinary handlers.
// @retail 0x2eb540
void __cdecl physlib_tree_agent_register(s_physlib_collision_dispatcher *table)
{
	// The table stores all four signatures as generic callbacks.
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_tree_agent_create_swapped;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_tree_query_penetrations_swapped;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_tree_query_closest_points_swapped;
	handlers.handler[_physlib_agent_handler_linear_cast] =
		(s_physlib_agent_callback)physlib_tree_query_linear_cast_swapped;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_tree, _physlib_shape_type_all);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_tree_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_tree_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_tree_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_tree_query_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all, _physlib_shape_type_tree);
}

// The compiler generates the destructor of the reversed agent from the class.
// @retail 0x2ebae0 destructor c_physlib_reversed_bounded_agent

// Defines the methods of the ordinary tree agent in the order of the original's table at 0x412a98.
// Only the PC version needs them. In the matching build the macro is empty.
// The tree is the second body.
DEFINE_PHYSLIB_AGENT_METHODS(c_physlib_bounded_pair_agent,
	((c_physlib_tree_penetration_query *)this)->physlib_tree_agent_penetrations(a, b, input, collector),
	((c_physlib_tree_closest_points *)this)->physlib_tree_agent_closest_points(a, b, input, collector),
	((c_physlib_tree_linear_cast *)this)->physlib_tree_agent_linear_cast(a, b, input, collector, start_collector),
	((c_physlib_tree_contact_view *)this)->physlib_tree_agent_collect_contacts(a, b, input, output),
	physlib_tree_agent_cleanup(),
	physlib_tree_agent_update_filter((s_physlib_tree_type_view **)a, (s_physlib_tree_body_view const *)b, context))
